#include "qidi_catalog_parse.h"
#include "qidi_record.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace {
constexpr uint16_t MAX_TAG_ID = UINT8_MAX;
constexpr uint16_t MAX_CATALOG_TEMP_C = 500;
constexpr size_t MAX_CFG_LINE_BYTES = 512;
constexpr uint8_t MATERIAL_KEYS = (1u << 6) - 1;

using Kind = QidiCatalogKind;
using View = std::string_view;

enum class Section { None, Material, Color, Vendor };

struct Parser {
  QidiCatalogData& out;
  uint8_t seen[QIDI_CATALOG_KIND_COUNT][(MAX_TAG_ID + 1) / 8] = {};
  size_t count = 0;
  Section section = Section::None;
  QidiCatalogEntry material = {};
  uint8_t materialKeys = 0;
  bool colorsSeen = false, vendorsSeen = false, qidiVendorSeen = false;
};

View trim(View text) {
  const auto start = text.find_first_not_of(" \t\r");
  if (start == View::npos) return {};
  return text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
}

bool number(View text, uint16_t max, uint16_t& out) {
  if (text.empty()) return false;
  unsigned value = 0;
  for (char ch : text) {
    if (ch < '0' || ch > '9') return false;
    value = value * 10 + (ch - '0');
    if (value > max) return false;
  }
  out = value;
  return true;
}

template <size_t N>
bool copyText(View text, char (&dest)[N]) {
  if (text.size() >= N) return false;
  std::copy(text.begin(), text.end(), dest);
  dest[text.size()] = '\0';
  return true;
}

bool markId(Parser& p, Kind kind, uint16_t id) {
  uint8_t& byte = p.seen[static_cast<size_t>(kind)][id / 8];
  const uint8_t bit = 1u << (id % 8);
  if (byte & bit) return false;
  byte |= bit;
  return true;
}

bool addEntry(Parser& p, Kind kind, const QidiCatalogEntry& entry) {
  if (p.count == QIDI_CATALOG_MAX_ENTRIES) return false;
  const size_t group = static_cast<size_t>(kind);
  size_t start = 0;
  for (size_t i = 0; i < group; ++i) start += p.out.counts[i];
  auto* first = p.out.entries + start;
  auto* last = first + p.out.counts[group];
  auto* at = std::lower_bound(first, last, entry.id, [](const auto& current, uint16_t id) {
    return current.id < id;
  });
  auto* end = p.out.entries + p.count;
  std::move_backward(at, end, end + 1);
  *at = entry;
  ++p.out.counts[group];
  ++p.count;
  return true;
}

bool finishMaterial(Parser& p) {
  if (p.section != Section::Material) return true;
  const auto& m = p.material;
  if (!m.name[0]) return !m.type[0] && !m.minTempC && !m.maxTempC &&
                         !m.boxMinTempC && !m.boxMaxTempC;
  if (p.materialKeys != MATERIAL_KEYS) return false;
  if (!m.type[0]) return false;
  if (m.maxTempC && m.minTempC > m.maxTempC) return false;
  if (m.boxMaxTempC && m.boxMinTempC > m.boxMaxTempC) return false;
  return addEntry(p, Kind::Material, m);
}

bool startSection(Parser& p, View line) {
  if (line.back() != ']' || !finishMaterial(p)) return false;
  const View section = trim(line.substr(1, line.size() - 2));
  if (section == "colordict" && !p.colorsSeen) {
    p.colorsSeen = true;
    p.section = Section::Color;
    return true;
  }
  if (section == "vendor_list" && !p.vendorsSeen) {
    p.vendorsSeen = true;
    p.section = Section::Vendor;
    return true;
  }
  p.material = {};
  p.materialKeys = 0;
  p.section = Section::Material;
  return section.substr(0, 4) == "fila" &&
         number(section.substr(4), QIDI_MATERIAL_ID_MAX, p.material.id) &&
         p.material.id && markId(p, Kind::Material, p.material.id);
}

bool materialValue(Parser& p, View key, View value) {
  constexpr View keys[] = {"filament", "type", "min_temp", "max_temp", "box_min_temp", "box_max_temp"};
  const auto* found = std::find(std::begin(keys), std::end(keys), key);
  if (found == std::end(keys)) return false;
  const size_t field = found - keys;
  const uint8_t flag = 1u << field;
  if (p.materialKeys & flag) return false;
  p.materialKeys |= flag;
  auto& m = p.material;
  if (field == 0) return copyText(value, m.name);
  if (field == 1) return copyText(value, m.type);
  uint16_t* targets[] = {&m.minTempC, &m.maxTempC, &m.boxMinTempC, &m.boxMaxTempC};
  return value.empty() || number(value, MAX_CATALOG_TEMP_C, *targets[field - 2]);
}

bool isHex(char ch) {
  return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || (ch >= 'a' && ch <= 'f');
}

bool tableValue(Parser& p, View key, View value) {
  const bool color = p.section == Section::Color;
  const Kind kind = color ? Kind::Color : Kind::Vendor;
  QidiCatalogEntry entry = {};
  if (!number(key, color ? QIDI_COLOR_ID_MAX : MAX_TAG_ID, entry.id) ||
      (color && !entry.id) || !markId(p, kind, entry.id)) return false;
  if (color && (value.size() != 7 || value[0] != '#' ||
                !std::all_of(value.begin() + 1, value.end(), isHex))) return false;
  if (!color && entry.id == 1 && value == "QIDI") p.qidiVendorSeen = true;
  return !value.empty() && copyText(value, entry.name) && addEntry(p, kind, entry);
}

bool parseLine(Parser& p, View line) {
  if (line.size() > MAX_CFG_LINE_BYTES) return false;
  for (unsigned char ch : line) {
    if ((ch < ' ' && ch != '\r' && ch != '\t') || ch == 127) return false;
  }
  line = trim(line);
  if (line.empty() || line[0] == '#' || line[0] == ';') return true;
  if (line[0] == '[') return line.size() > 2 && startSection(p, line);
  const auto equals = line.find('=');
  if (equals == View::npos || p.section == Section::None) return false;
  const View key = trim(line.substr(0, equals)), value = trim(line.substr(equals + 1));
  if (p.section == Section::Material) return materialValue(p, key, value);
  return tableValue(p, key, value);
}

}  // namespace

bool qidiCatalogParse(const char* cfg, size_t size, QidiCatalogData& out) {
  if (!cfg || !size || size > QIDI_CFG_MAX_BYTES) return false;
  std::fill(std::begin(out.counts), std::end(out.counts), 0);
  Parser parser{out};
  View text(cfg, size);
  if (text.substr(0, 3) == "\xef\xbb\xbf") text.remove_prefix(3);
  bool valid = true;
  while (valid && !text.empty()) {
    const auto end = text.find('\n');
    valid = parseLine(parser, text.substr(0, end));
    if (end == View::npos) break;
    text.remove_prefix(end + 1);
  }
  return valid && finishMaterial(parser) && out.counts[0] && out.counts[1] &&
         parser.qidiVendorSeen;
}
