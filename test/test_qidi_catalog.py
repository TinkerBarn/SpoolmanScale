"""Test the QIDI CFG parser and dual-slot flash catalog with a fake partition.

Checks the supplied Plus 4 CFG against the embedded table.
"""
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).parents[1]
headers = {
    'Arduino.h': '#include <cstddef>\n#include <cstdint>\nclass String;\n',
    'ArduinoJson.h': 'class JsonArrayConst;\n',
    'esp_heap_caps.h': '''
#include <cstdlib>
constexpr unsigned MALLOC_CAP_SPIRAM = 1;
inline void* heap_caps_malloc(size_t size, unsigned) { return malloc(size); }
inline void heap_caps_free(void* p) { free(p); }
''',
    'esp_partition.h': '''
#include <cstddef>
struct esp_partition_t { size_t size; };
constexpr int ESP_OK = 0;
constexpr int ESP_PARTITION_TYPE_DATA = 1;
constexpr int ESP_PARTITION_SUBTYPE_DATA_SPIFFS = 2;
const esp_partition_t* esp_partition_find_first(int, int, const char*);
int esp_partition_read(const esp_partition_t*, size_t, void*, size_t);
int esp_partition_write(const esp_partition_t*, size_t, const void*, size_t);
int esp_partition_erase_range(const esp_partition_t*, size_t, size_t);
''',
    'esp_rom_crc.h': '''
#include <cstdint>
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* bytes, uint32_t size);
''',
}

source = r'''
#include "services/qidi_catalog.cpp"
#include "services/qidi_record.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static std::vector<uint8_t> flash(STORE_END, 0xff);
static const esp_partition_t part = {STORE_END};
static bool failErase = false;
static size_t failWriteAt = STORE_END;
static size_t corruptReadAt = STORE_END;
static size_t failReadAt = STORE_END;

const esp_partition_t* esp_partition_find_first(int, int, const char*) {
  return &part;
}

int esp_partition_erase_range(const esp_partition_t*, size_t offset, size_t size) {
  assert(offset % 4096 == 0 && size % 4096 == 0 && offset + size <= flash.size());
  if (failErase) return -1;
  std::fill_n(flash.begin() + offset, size, 0xff);
  return ESP_OK;
}

int esp_partition_read(const esp_partition_t*, size_t offset, void* data, size_t size) {
  assert(offset + size <= flash.size());
  if (failReadAt == offset) return -1;
  memcpy(data, flash.data() + offset, size);
  if (corruptReadAt == offset) static_cast<uint8_t*>(data)[0] ^= 1;
  return ESP_OK;
}

int esp_partition_write(const esp_partition_t*, size_t offset, const void* data, size_t size) {
  assert(offset + size <= flash.size());
  const bool fail = offset == failWriteAt;
  const uint8_t* src = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < (fail ? size / 2 : size); ++i) {
    assert((flash[offset + i] & src[i]) == src[i]);
    flash[offset + i] = src[i];
  }
  return fail ? -1 : ESP_OK;
}

uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* bytes, uint32_t size) {
  crc = ~crc;
  while (size--) {
    crc ^= *bytes++;
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

void logSD(const char*) {}
void logSDf(const char*, ...) {}

static auto import(QidiModel model, const std::string& cfg) {
  return qidiCatalogImport(model, cfg.data(), cfg.size());
}

static void restart() {
  for (auto& store : stores) store = {};
}

static const std::string stock =
    "\xef\xbb\xbf# exported catalog\r\n[fila27]\r\nfilament = PA12-CF\r\ntype=PA12-CF\r\nmin_temp=260\r\nmax_temp=320\r\n"
    "box_min_temp=0\r\nbox_max_temp=0\r\n"
    "[fila9]\nfilament=\ntype=\nmin_temp=\nmax_temp=\nbox_min_temp=\nbox_max_temp=\n"
    "[fila1]\nfilament=PLA Basic\ntype=PLA\nmin_temp=190\nmax_temp=240\n"
    "box_min_temp=\nbox_max_temp=0\n"
    "[colordict]\n24=#b87f2B\n1=#FAFAFA\n"
    "[vendor_list]\n1=QIDI\n0=Generic";

static void parser() {
  QidiCatalogData parsed;
  assert(qidiCatalogParse(stock.data(), stock.size(), parsed));
  assert(parsed.counts[0] == 2 && parsed.counts[1] == 2 && parsed.counts[2] == 2);
  assert(parsed.entries[0].id == 1 && parsed.entries[0].minTempC == 190);
  assert(parsed.entries[1].id == 27 && strcmp(parsed.entries[1].name, "PA12-CF") == 0);
  assert(strcmp(parsed.entries[3].name, "#b87f2B") == 0);
  assert(parsed.entries[4].id == 0 && strcmp(parsed.entries[4].name, "Generic") == 0);

  const std::string blankWithOmittedFields =
      "[fila1]\nfilament=PLA\ntype=PLA\nmin_temp=190\nmax_temp=240\nbox_min_temp=0\nbox_max_temp=0\n"
      "[fila2]\nfilament=\nmin_temp=\nbox_min_temp=\nbox_max_temp=\ntype=\n"
      "[colordict]\n1=#FFFFFF\n[vendor_list]\n1=QIDI\n";
  assert(qidiCatalogParse(blankWithOmittedFields.data(), blankWithOmittedFields.size(), parsed));
  assert(parsed.counts[0] == 1);

  const char* invalid[] = {
      "", "[printer]\nfoo=a", "[fila256]\nfilament=PLA\ntype=PLA\n",
      "[fila1]\nfilament=PLA\n[colordict]\n1=#234234\n[vendor_list]\n0=Generic",
  };
  for (const char* value : invalid) assert(!qidiCatalogParse(value, strlen(value), parsed));
  for (const std::string& value : {
      stock + "\n1=Duplicate", stock + "\n[fila09]\nfilament=PLA",
      stock + "\n[colordict]\n2=#eeeeee", stock + "\n2=" + std::string(48, 'a'),
      stock + "\n[fila255]\nfilament=PLA\ntype=PLA\nmin_temp=240\nmax_temp=190",
  }) assert(!qidiCatalogParse(value.data(), value.size(), parsed));
  std::string empty(stock);
  empty[120] = '\0';
  assert(!qidiCatalogParse(empty.data(), empty.size(), parsed));
}

static void storeCatalogs() {
  constexpr auto plus4 = QidiModel::Plus4;
  constexpr auto q2 = QidiModel::Q2;
  constexpr auto max4 = QidiModel::Max4;
  constexpr auto material = QidiCatalogKind::Material;
  QidiCatalogEntry entry;
  assert(qidiCatalogRevision(plus4) == 1 && qidiCatalogUsingFactory(plus4));
  assert(import(plus4, stock) == QidiCatalogImport::Ok);
  assert(import(q2, stock) == QidiCatalogImport::Ok);
  assert(qidiCatalogRevision(max4) == 0);
  assert(qidiCatalogLookup(plus4, material, 27, entry));
  assert(!qidiCatalogLookup(plus4, material, 9, entry));
  assert(!qidiCatalogAt(plus4, material, 2, entry));

  assert(import(plus4, stock.substr(0, stock.find("1=QIDI") + 4)) == QidiCatalogImport::Invalid);
  assert(import(plus4, std::string(QIDI_CFG_MAX_BYTES + 1, ' ')) == QidiCatalogImport::Invalid);
  auto updated = stock;
  updated.replace(updated.find("PLA Basic"), 9, "PLA Rapido");
  assert(import(plus4, "malformed") == QidiCatalogImport::Invalid);
  assert(qidiCatalogRevision(plus4) == 2);

  const auto checkPrevious = [&]() {
    restart();
    assert(qidiCatalogRevision(plus4) == 2 && qidiCatalogRevision(q2) == 2);
    assert(qidiCatalogLookup(plus4, material, 1, entry) && !strcmp(entry.name, "PLA Basic"));
  };
  checkPrevious();

  const size_t next = slotOffset(0, 1);
  failErase = true;
  assert(import(plus4, updated) == QidiCatalogImport::StorageError);
  failErase = false;
  checkPrevious();
  failWriteAt = next + sizeof(Header);
  assert(import(plus4, updated) == QidiCatalogImport::StorageError);
  failWriteAt = STORE_END;
  checkPrevious();
  failWriteAt = next;
  assert(import(plus4, updated) == QidiCatalogImport::StorageError);
  failWriteAt = STORE_END;
  checkPrevious();
  corruptReadAt = next;
  assert(import(plus4, updated) == QidiCatalogImport::StorageError);
  corruptReadAt = STORE_END;

  checkPrevious();

  assert(import(plus4, updated) == QidiCatalogImport::Ok);
  assert(qidiCatalogRevision(plus4) == 3 && qidiCatalogRevision(q2) == 2);
  restart();
  assert(qidiCatalogLookup(plus4, material, 1, entry) && !strcmp(entry.name, "PLA Rapido"));
  assert(qidiCatalogLookup(q2, material, 1, entry) && !strcmp(entry.name, "PLA Basic"));

  // After restart a read error provides no evidence that a flash slot is
  // empty. Neither install nor reset may erase a slot before retry succeeds.
  for (size_t readFailure : {next, next + sizeof(Header)}) {
    restart();
    failReadAt = readFailure;
    assert(qidiCatalogRevision(plus4) == 0);
    assert(qidiCatalogCount(plus4, material) == 0);
    assert(import(plus4, stock) == QidiCatalogImport::StorageError);
    assert(qidiCatalogReset(plus4) == QidiCatalogImport::StorageError);
    failReadAt = STORE_END;
    assert(qidiCatalogRevision(plus4) == 3);
    assert(qidiCatalogLookup(plus4, material, 1, entry) && !strcmp(entry.name, "PLA Rapido"));
  }

  flash[next + sizeof(Header)] ^= 1;
  restart();
  assert(qidiCatalogRevision(plus4) == 2);
  assert(qidiCatalogLookup(plus4, material, 1, entry) && !strcmp(entry.name, "PLA Basic"));
}

static void officialCatalog(const char* path) {
  constexpr auto plus4 = QidiModel::Plus4;
  std::ifstream input(path, std::ios::binary);
  const std::string cfg{std::istreambuf_iterator<char>(input), {}};
  QidiCatalogData parsed;
  assert(qidiCatalogParse(cfg.data(), cfg.size(), parsed));
  assert(qidiCatalogReset(plus4) == QidiCatalogImport::Ok);
  restart();
  assert(qidiCatalogUsingFactory(plus4));
  size_t offset = 0;
  for (size_t group = 0; group < QIDI_CATALOG_KIND_COUNT; group++) {
    auto kind = static_cast<QidiCatalogKind>(group);
    assert(qidiCatalogCount(plus4, kind) == parsed.counts[group]);
    for (uint16_t i = 0; i < parsed.counts[group]; i++, offset++) {
      QidiCatalogEntry entry;
      assert(qidiCatalogAt(plus4, kind, i, entry));
      assert(entry.id == parsed.entries[offset].id);
      assert(!strcmp(entry.name, parsed.entries[offset].name));
      assert(entry.minTempC == parsed.entries[offset].minTempC);
    }
  }
}

static void recordAndMapping() {
  assert(qidiUsesInventoryMetadata("QIDI"));
  assert(!qidiUsesInventoryMetadata(""));  // Bambu's own decoder leaves this empty.
  assert(!qidiUsesInventoryMetadata("Creality"));
  assert(!qidiUsesInventoryMetadata("Snapmaker"));
  const uint8_t sample[QIDI_RECORD_BYTES] = {1, 8, 1};  // QIDI guide PLA, yellow, QIDI
  QidiRecord record;
  assert(qidiDecodeRecord(sample, record) == QidiRecordStatus::Decoded);
  assert(record.material == 1 && record.color == 8 && record.vendor == 1);
  uint8_t authenticated[QIDI_RECORD_BYTES] = {1, 8, 1};
  authenticated[15] = 0xA5;
  assert(qidiDecodeAuthenticatedRecord(authenticated, record) == QidiRecordStatus::Decoded);
  assert(qidiDecodeRecord(authenticated, record) == QidiRecordStatus::OtherData);
  assert(qidiDecodeRecord(sample, record) == QidiRecordStatus::Decoded);
  uint8_t encoded[QIDI_RECORD_BYTES];
  qidiEncodeRecord(record, encoded);
  assert(!memcmp(encoded, sample, sizeof(sample)));
  const uint8_t outsideRange[QIDI_RECORD_BYTES] = {255, 255, 1};
  assert(qidiDecodeRecord(outsideRange, record) == QidiRecordStatus::Invalid);
  const uint8_t unknownProfile[QIDI_RECORD_BYTES] = {9, 8, 1};
  assert(qidiDecodeRecord(unknownProfile, record) == QidiRecordStatus::Decoded);
  encoded[QIDI_RECORD_BYTES - 1] = 1;
  assert(qidiDecodeRecord(encoded, record) == QidiRecordStatus::OtherData);
  assert(qidiProfileValid(QidiModel::Plus4, {1, 8, 1}));
  assert(!qidiProfileValid(QidiModel::Plus4, {9, 8, 1}));
  assert(!qidiProfileValid(QidiModel::Plus4, {1, 8, 50}));
  auto proposal = qidiSuggestProfile(QidiModel::Plus4, "pla", "SUNLU PLA Yellow", "#DFD628", "");
  assert(proposal.record.material == 1 && proposal.record.color == 8);
  assert(proposal.materialExact && proposal.colorExact);
  proposal = qidiSuggestProfile(QidiModel::Plus4, "PLA", "SUNLU PLA Silk Gold", "#DFD629", "");
  assert(proposal.record.material == 4 && !proposal.colorExact);
  proposal = qidiSuggestProfile(QidiModel::Plus4, "PLA", "SUNLU PLA-CF Yellow", "", "Gelb");
  assert(proposal.record.material == 5 && !proposal.materialExact);
  proposal = qidiSuggestProfile(QidiModel::Plus4, "ABS", "Fiber ABS-GF", "", "");
  assert(proposal.record.material == 12 && !proposal.materialExact);
  proposal = qidiSuggestProfile(QidiModel::Plus4, "ABS-CF", "ABS-CF", "", "Transparent");
  assert(proposal.record.material == 0 && proposal.record.color == 0);
  proposal = qidiSuggestProfile(QidiModel::Plus4, "pla-cf", "PLA Carbon", "", "Gelb");
  assert(proposal.record.material == 5 && proposal.record.color == 8 && !proposal.colorExact);
}

int main(int argc, char** argv) {
  assert(argc == 2);
  parser();
  storeCatalogs();
  officialCatalog(argv[1]);
  recordAndMapping();
  return 0;
}

'''

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    for name, text in headers.items():
        (tmp / name).write_text(text)
    main, binary = tmp / 'main.cpp', tmp / 'test'
    main.write_text(source)
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                    f'-I{tmp}', f'-I{root / "src"}', str(main),
                    *(str(root / 'src/services' / name) for name in (
                        'qidi_catalog_parse.cpp', 'qidi_profile.cpp', 'tag_color_match.cpp',
                        'color_family.cpp')), '-o', str(binary)],
                   check=True)
    subprocess.run([str(binary), str(root / 'data/qidi/plus4_officiall_filas_list.cfg')], check=True)
print('QIDI catalog parser and flash rollback OK')
