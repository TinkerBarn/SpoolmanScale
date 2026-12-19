#include "qidi_spool_profile.h"

#include "hardware/sd_logger.h"
#include "services/backend_api.h"
#include "services/spool_color.h"

namespace {

bool hasSeveralColors(JsonObjectConst filament) {
  const char* multi = filament["multi_color_hexes"] | "";
  const auto listed = filament["color_hexes"].as<JsonArrayConst>();
  const auto mapped = filament["colors"].as<JsonArrayConst>();
  return multi[0] || listed.size() > 1 || mapped.size() > 1;
}

const char* colorName(JsonObjectConst filament, JsonObjectConst spool) {
  const char* name = filament["x_color_name"] | "";
  if (!name[0]) name = filament["color_name"] | "";
  if (!name[0]) name = filament["extra"]["color_name"] | "";
  if (!name[0]) name = spool["extra"]["color_name"] | "";
  return name;
}

}  // namespace

bool qidiSuggestForSpool(QidiModel model, int spool_id, QidiProposal& proposal) {
  if (spool_id <= 0) return false;
  JsonDocument data;
  const int result = backendGetSpoolJson(backendBaseUrl(), spool_id, data);
  const auto spool = data.as<JsonObjectConst>();
  const auto filament = spool["filament"].as<JsonObjectConst>();
  if (result != 200 || filament.isNull() || (spool["id"] | spool_id) != spool_id) {
    logSDf("QIDI profile: spool %d unavailable, result=%d", spool_id, result);
    return false;
  }
  const bool several = hasSeveralColors(filament);
  char hex[SPOOL_COLOR_HEX_MAX] = "";
  SpoolColor color{};
  if (!several && spoolColorParse(filament["color_hex"] | "", &color)) {
    spoolColorFormat(color, hex, sizeof(hex));
  }
  proposal = qidiSuggestProfile(model, filament["material"] | "", filament["name"] | "",
                                 hex, several ? "" : colorName(filament, spool));
  return true;
}
