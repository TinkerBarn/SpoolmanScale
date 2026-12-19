#include "qidi_record.h"

#include <ctype.h>
#include <limits.h>
#include <string.h>
#include <strings.h>

#include "tag_color_match.h"

namespace {
constexpr size_t NAME_BYTES = sizeof(QidiCatalogEntry::name);

void normalize(const char* name, char (&out)[NAME_BYTES]) {
  size_t used = 0;
  for (; name && *name; ++name) {
    const auto ch = static_cast<unsigned char>(*name);
    if (!isalnum(ch) && ch != '+' && ch != '/') continue;
    if (used == sizeof(out) - 1) {
      out[0] = '\0';
      return;
    }
    out[used++] = static_cast<char>(tolower(ch));
  }
  out[used] = '\0';
}

const char* alias(const char* material) {
  if (strcmp(material, "petgtough") == 0) return "petgthough";
  if (strcmp(material, "pla+") == 0 || strcmp(material, "plaplus") == 0) return "pla";
  return material;
}

bool nameHasProfile(const char* filament, const char* profile) {
  if (!filament || !profile[0]) return false;
  const auto size = strlen(profile);
  for (const char* start = filament; *start; ++start) {
    if (start != filament && isalnum(static_cast<unsigned char>(start[-1]))) continue;
    const char* at = start;
    size_t i = 0;
    for (; *at && i < size; ++at) {
      const auto ch = static_cast<unsigned char>(*at);
      if (!isalnum(ch) && ch != '+' && ch != '/') continue;
      if (tolower(ch) != profile[i]) break;
      ++i;
    }
    if (i == size && !isalnum(static_cast<unsigned char>(*at))) return true;
  }
  return false;
}

uint8_t matchMaterial(QidiModel model, const char* material, const char* filament, bool& exact) {
  char materialKey[NAME_BYTES], filamentKey[NAME_BYTES];
  normalize(material, materialKey);
  normalize(filament, filamentKey);
  if (!materialKey[0]) return 0;
  const char* wanted = alias(materialKey);
  const auto group = QidiCatalogKind::Material;
  const uint16_t count = qidiCatalogCount(model, group);
  uint8_t base = 0, named = 0;
  bool duplicateBase = false, duplicateNamed = false, inferred = false;
  size_t longest = 0;
  for (uint16_t i = 0; i < count; ++i) {
    QidiCatalogEntry entry;
    if (!qidiCatalogAt(model, group, i, entry)) continue;
    char name[NAME_BYTES], type[NAME_BYTES];
    normalize(entry.name, name);
    normalize(entry.type, type);
    if (strcmp(name, wanted) == 0) {
      duplicateBase |= base != 0;
      base = static_cast<uint8_t>(entry.id);
    }
    const size_t length = strlen(name);
    const bool sameType = !strcmp(type, wanted);
    const bool relatedVariant = length > strlen(wanted) && !strncmp(name, wanted, strlen(wanted));
    if ((!sameType && !relatedVariant) || length < longest) continue;
    if (strcmp(name, alias(filamentKey)) && !nameHasProfile(filament, name)) continue;
    duplicateNamed = length == longest && named != 0;
    if (duplicateNamed) continue;
    named = static_cast<uint8_t>(entry.id);
    longest = length;
    inferred = !sameType;
  }
  if (duplicateNamed) return 0;
  const uint8_t best = named ? named : (!duplicateBase ? base : 0);
  exact = best && !inferred && (strcmp(materialKey, wanted) == 0 || strcmp(wanted, "petgthough") == 0);
  return best;
}

const char* namedColor(const char* colorName) {
  constexpr struct { const char* name; const char* hex; } colors[] = {
    {"black", "000000"}, {"white", "FFFFFF"}, {"grey", "808080"}, {"gray", "808080"},
    {"red", "FF0000"}, {"yellow", "FFFF00"}, {"gelb", "FFFF00"}, {"jaune", "FFFF00"},
    {"blue", "0000FF"}, {"green", "008000"}, {"orange", "FFA500"}, {"pink", "FFC0CB"},
    {"purple", "800080"}, {"brown", "964B00"},
  };
  char name[NAME_BYTES];
  normalize(colorName, name);
  for (const auto& color : colors) {
    if (strcmp(name, color.name) == 0) return color.hex;
  }
  return nullptr;
}

bool specialColor(const char* colorName) {
  char name[NAME_BYTES];
  normalize(colorName, name);
  return strstr(name, "clear") || strstr(name, "transparent") || strstr(name, "translucent") ||
         strstr(name, "multicolor") || strstr(name, "rainbow") || strstr(name, "tricolor") ||
         strstr(name, "dualcolor") || strstr(name, "mehrfarbig");
}

uint8_t matchColor(QidiModel model, const char* colorHex, const char* colorName, bool& exact) {
  if (specialColor(colorName)) return 0;
  const bool fromHex = colorHex && colorHex[0];
  const char* hex = fromHex ? colorHex : namedColor(colorName);
  if (!hex) return 0;
  if (*hex == '#') ++hex;
  if (strlen(hex) != 6) return 0;
  for (const char* ch = hex; *ch; ++ch) {
    if (!isxdigit(static_cast<unsigned char>(*ch))) return 0;
  }
  const auto group = QidiCatalogKind::Color;
  const uint16_t count = qidiCatalogCount(model, group);
  uint8_t best = 0;
  int distance = INT_MAX;
  bool tied = false, bestExact = false;
  for (uint16_t i = 0; i < count; ++i) {
    QidiCatalogEntry entry;
    if (!qidiCatalogAt(model, group, i, entry)) continue;
    const int d = tagColorDistance(hex, entry.name);
    if (d < 0 || d > distance) continue;
    tied = d == distance;
    if (tied) continue;
    distance = d;
    best = static_cast<uint8_t>(entry.id);
    bestExact = !strcasecmp(hex, entry.name + 1);
  }
  exact = fromHex && bestExact && !tied;
  return best;
}
}

bool qidiProfileValid(QidiModel model, QidiRecord record) {
  QidiCatalogEntry entry;
  const auto revision = qidiCatalogRevision(model);
  return record.material && record.color &&
         qidiCatalogLookup(model, QidiCatalogKind::Material, record.material, entry) &&
         qidiCatalogLookup(model, QidiCatalogKind::Color, record.color, entry) &&
         qidiCatalogLookup(model, QidiCatalogKind::Vendor, record.vendor, entry) &&
         revision == qidiCatalogRevision(model);
}

QidiProposal qidiSuggestProfile(QidiModel model, const char* material, const char* filamentName,
                                const char* colorHex, const char* colorName) {
  QidiProposal out = {};
  out.revision = qidiCatalogRevision(model);
  out.record.vendor = QIDI_VENDOR_ID;
  out.record.material = matchMaterial(model, material, filamentName, out.materialExact);
  out.record.color = matchColor(model, colorHex, colorName, out.colorExact);
  return out.revision == qidiCatalogRevision(model) ? out : QidiProposal{};
}
