#include "services/u1_moonraker.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <string.h>
#include <math.h>
#include <strings.h>

#include "hardware/sd_logger.h"
#include "services/backend.h"
#include "services/backend_profiles.h"
#include "services/backend_api.h"
#include "services/backend_http.h"
#include "services/mdns_service.h"
#include "services/prefs_store.h"
#include "services/spool_color.h"
#include "services/text_util.h"

#define NVS_U1_ENABLED "u1_enabled"
#define NVS_U1_HOST    "u1_host"
#define NVS_U1_PORT    "u1_port"

#define U1_CHANNELS 4
#define U1_HOST_MAX 64
#define U1_PORT_DEFAULT 7125
#define U1_HTTP_TIMEOUT_MS 5000
static constexpr uint32_t U1_WEIGHT_LOOKUP_TIMEOUT_MS = 1200;

static char s_host[U1_HOST_MAX] = "";
static uint16_t s_port = U1_PORT_DEFAULT;
static bool s_enabled = false;
static AmsSlotState s_web_state = {};
static bool s_web_refresh_pending = false;
static constexpr uint32_t U1_WEIGHT_REFRESH_MS = 15000;
static uint32_t s_web_weights_ms = 0;

static bool s_web_assign_pending = false;
static int s_web_assign_spool = 0;
static uint8_t s_web_assign_channel = 0;
static int s_web_assign_result = 0;
static uint32_t s_web_confirmation = 0;
static unsigned long s_web_assign_done_ms = 0;

static bool hostValid(const char* host) {
  if (!host || !host[0] || strlen(host) >= U1_HOST_MAX) return false;
  for (const char* p = host; *p; p++) {
    const unsigned char c = (unsigned char)*p;
    if (c <= 0x20 || c == 0x7f || c == '/' || c == '\\' || c == '@' || c == '#') return false;
  }
  return true;
}

void u1LoadSettings() {
  String host = prefsGetString(NVS_U1_HOST, "");
  snprintf(s_host, sizeof(s_host), "%s", host.c_str());
  const unsigned port = prefsGetUInt(NVS_U1_PORT, U1_PORT_DEFAULT);
  s_port = (port >= 1 && port <= 65535) ? (uint16_t)port : U1_PORT_DEFAULT;
  s_enabled = prefsGetBool(NVS_U1_ENABLED, false);
}

bool u1Enabled() { return s_enabled; }
bool u1Configured() { return s_enabled && s_host[0] != '\0'; }
const char* u1Host() { return s_host; }
uint16_t u1Port() { return s_port; }

bool u1SetSettings(bool enabled, const char* host, uint16_t port) {
  if ((enabled && !hostValid(host)) || port == 0) return false;
  char clean[sizeof(s_host)] = "";
  if (host && host[0]) snprintf(clean, sizeof(clean), "%s", host);
  const bool host_changed = strcmp(clean, s_host) != 0;
  if (host_changed || port != s_port || enabled != s_enabled) {
    s_web_weights_ms = 0;
    s_web_state.valid = false;
  }
  s_enabled = enabled;
  snprintf(s_host, sizeof(s_host), "%s", clean);
  s_port = port;
  const bool a = prefsPutBool(NVS_U1_ENABLED, s_enabled);
  const bool b = prefsPutString(NVS_U1_HOST, s_host);
  const bool c = prefsPutUInt(NVS_U1_PORT, s_port);
  if (!a || !b || !c) return false;
  logSDf("U1: %s, host %s%s", enabled ? "enabled" : "disabled",
         s_host[0] ? s_host : "unset", host_changed ? " (changed)" : "");
  return true;
}

static bool makeBase(char* out, size_t n) {
  char host[U1_HOST_MAX];
  snprintf(host, sizeof(host), "%s", s_host);
  const size_t len = strlen(host);
  if (len > 6 && strcasecmp(host + len - 6, ".local") == 0) {
    if (!mdnsRunning()) return false;
    host[len - 6] = '\0';
    const IPAddress address = MDNS.queryHost(host, 2000);
    if (address == IPAddress()) return false;
    snprintf(out, n, "http://%s:%u", address.toString().c_str(), (unsigned)s_port);
    return true;
  }
  snprintf(out, n, "http://%s:%u", host, (unsigned)s_port);
  return true;
}

static bool resolveBase(char* base, size_t size) {
  if (!u1AmsActive()) return false;
  if (makeBase(base, size)) return true;
  logSD("U1: .local host could not be resolved; check device mDNS and network");
  return false;
}

static int queryState(const char* base, JsonDocument& doc, uint32_t timeout_ms) {
  char url[288];
  snprintf(url, sizeof(url),
           "%s/printer/objects/query?print_stats&filament_detect&print_task_config="
           "filament_exist,filament_spool_id,filament_type,filament_sub_type,filament_color_rgba,filament_vendor", base);
  BackendHttp http;
  if (!http.begin(url)) return -1;
  http.setTimeout(timeout_ms);
  const int code = http.GET();
  if (code != 200) {
    http.end();
    logSDf("U1: status GET failed, HTTP %d", code);
    return code;
  }
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    logSDf("U1: status JSON invalid: %s", err.c_str());
    return -2;
  }
  JsonObjectConst status = doc["result"]["status"];
  if (status["print_stats"]["state"].isNull() ||
      !status["filament_detect"]["info"].is<JsonArrayConst>() ||
      status["filament_detect"]["info"].as<JsonArrayConst>().size() < U1_CHANNELS) {
    logSD("U1: required paxx12 status objects are missing");
    return -3;
  }
  return 200;
}

static bool hasMaterial(const char* type) {
  return type[0] && strcasecmp(type, "NONE") != 0;
}

static void copyChannel(JsonObjectConst config, JsonObjectConst rfid, AmsSlotTray& tray, uint8_t head) {
  const char* type = config["filament_type"][head] | (rfid["MAIN_TYPE"] | "");
  const char* sub = config["filament_sub_type"][head] | (rfid["SUB_TYPE"] | "");
  tray.tray_id = head;
  tray.exists = config["filament_exist"][head] | hasMaterial(type);
  tray.remain_g = AMS_REMAIN_NA;
  tray.nozzle_min = AMS_REMAIN_NA;
  tray.nozzle_max = AMS_REMAIN_NA;
  tray.remain = AMS_REMAIN_NA;
  if (!tray.exists) return;
  const int id = config["filament_spool_id"][head] | 0;
  tray.spool_id = id > 0 ? id : 0;
  if (hasMaterial(type)) snprintf(tray.type, sizeof(tray.type), "%s", type);
  if (hasMaterial(sub)) snprintf(tray.name, sizeof(tray.name), "%s", sub);
  // Active printer settings can differ from the raw RFID observation.
  spoolColorParse(config["filament_color_rgba"][head] | "", &tray.color);
}

static int readRemainingGrams(int spool_id) {
  JsonDocument doc;
  const int code = backendGetSpoolJson(backendBaseUrl(), spool_id, doc, U1_WEIGHT_LOOKUP_TIMEOUT_MS);
  if (code != 200) {
    logSDf("U1: cannot read remaining weight for spool %d, HTTP %d", spool_id, code);
    return AMS_REMAIN_NA;
  }
  const auto weight = doc["remaining_weight"];
  if (weight.isNull()) return AMS_REMAIN_NA;
  const float grams = weight.as<float>();
  if (grams >= 0 && grams <= INT16_MAX) return lroundf(grams);
  return AMS_REMAIN_NA;
}

int u1GetState(AmsSlotState& out, uint32_t timeout_ms) {
  const bool web = &out == &s_web_state;
  const bool reuse = web && out.valid && s_web_weights_ms &&
      millis() - s_web_weights_ms < U1_WEIGHT_REFRESH_MS;
  int old_ids[U1_CHANNELS] = {};
  int old_weights[U1_CHANNELS] = {};
  if (reuse) for (uint8_t i = 0; i < U1_CHANNELS; ++i) {
    old_ids[i] = out.unit[0].tray[i].spool_id;
    old_weights[i] = out.unit[0].tray[i].remain_g;
  }
  amsSlotStateClear(out);
  JsonDocument doc;
  char base[96];
  if (!resolveBase(base, sizeof(base))) return -1;
  const int code = queryState(base, doc, timeout_ms);
  if (code != 200) return code;
  JsonObjectConst status = doc["result"]["status"];
  const char* state = status["print_stats"]["state"] | "unknown";
  snprintf(out.state, sizeof(out.state), "%s", state);
  snprintf(out.printer, sizeof(out.printer), "Snapmaker U1");
  out.job_percent = AMS_JOB_NA;
  out.printer_id = 1;
  out.unit_count = 1;
  out.ams_exists = true;
  out.connected = true;
  out.conn_known = true;
  out.valid = true;
  AmsSlotUnit& unit = out.unit[0];
  unit.model = AMS_MODEL_UNKNOWN;
  unit.ams_id = 0;
  unit.tray_count = U1_CHANNELS;
  snprintf(unit.label, sizeof(unit.label), "Toolheads");
  const JsonObjectConst config = status["print_task_config"];
  const JsonArrayConst channels = status["filament_detect"]["info"];
  for (uint8_t i = 0; i < U1_CHANNELS; i++) {
    auto& tray = unit.tray[i];
    copyChannel(config, channels[i], tray, i);
    const char* vendor = config["filament_vendor"][i] | (channels[i]["VENDOR"] | "");
    if (tray.exists && hasMaterial(vendor)) {
      auto& name = out.u1_vendor[i];
      utf8Cut(vendor, sizeof(name) - 1, name, sizeof(name));
    }
    if (tray.spool_id <= 0) continue;
    tray.remain_g = reuse && tray.spool_id == old_ids[i]
        ? old_weights[i] : readRemainingGrams(tray.spool_id);
  }
  if (web && !reuse) s_web_weights_ms = millis();
  return 200;
}

static bool spoolAvailable(int spool_id, uint32_t timeout_ms) {
  JsonDocument doc;
  const int code = backendGetSpoolJson(backendBaseUrl(), spool_id, doc, timeout_ms);
  if (code != 200) logSDf("U1: selected spool %d lookup failed, HTTP %d", spool_id, code);
  return code == 200 && (doc["id"] | 0) == spool_id && !(doc["archived"] | false);
}

static uint32_t confirmationKey(const char* base, uint8_t channel, int spool_id,
                                JsonObjectConst current, int active_spool) {
  // Tie the confirmation to the printer, head, requested spool and current record.
  String record;
  serializeJson(current, record);
  uint32_t key = 2166136261U ^ channel ^ uint32_t(active_spool);
  key = (key ^ uint32_t(spool_id)) * 16777619U;
  const char* parts[] = {base, record.c_str()};
  for (const char* part : parts) {
    for (; *part; ++part) key = (key ^ uint8_t(*part)) * 16777619U;
  }
  return key ? key : 1;
}

struct U1Target {
  int spool_id;
  uint8_t channel;
};

static int checkAssignment(const char* base, U1Target target, uint32_t timeout_ms,
                           uint32_t& confirmation) {
  const uint8_t channel = target.channel;
  JsonDocument doc;
  if (queryState(base, doc, timeout_ms) != 200) return -1;
  const JsonObjectConst state = doc["result"]["status"];
  const char* printer_state = state["print_stats"]["state"] | "";
  if (!printer_state[0] || !strcmp(printer_state, "unknown")) return -5;
  if (!strcmp(printer_state, "printing")) return -5;
  const JsonVariantConst present = state["print_task_config"]["filament_exist"][channel];
  if (!present.is<bool>() && !(present.is<int>() &&
      (present.as<int>() == 0 || present.as<int>() == 1))) return U1_ASSIGN_SENSOR_UNKNOWN;
  if (!present.as<bool>()) return 200;
  const JsonObjectConst current = state["filament_detect"]["info"][channel];
  const int active_spool = state["print_task_config"]["filament_spool_id"][channel] | 0;
  if (active_spool == target.spool_id) return U1_ASSIGN_RESENT;
  const uint32_t wanted = confirmationKey(base, channel, target.spool_id, current, active_spool);
  if (confirmation == wanted) return 200;
  confirmation = wanted;
  return U1_ASSIGN_CONFIRM;
}

static int postAssignment(const char* base, U1Target target, uint32_t timeout_ms) {
  // Same RPC as the paxx12 Filament Manager. SpoolLink applies the spool by
  // ID and manages any tag already read by the U1.
  char payload[80];
  snprintf(payload, sizeof(payload), "{\"script\":\"SET_SPOOL_ID LANE=E%u SPOOL_ID=%d\"}",
           unsigned(target.channel), target.spool_id);
  char url[160];
  snprintf(url, sizeof(url), "%s/printer/gcode/script", base);
  BackendHttp http;
  if (!http.begin(url)) return -1;
  http.setTimeout(timeout_ms);
  http.addHeader("Content-Type", "application/json");
  const int code = http.POST(payload);
  JsonDocument reply;
  const auto err = code > 0 ? deserializeJson(reply, http.getString())
                            : DeserializationError(DeserializationError::EmptyInput);
  http.end();
  if (code <= 0) { logSDf("U1: assignment transport failed, HTTP %d", code); return -1; }
  const char* state = reply["result"] | "";
  if (code != 200 || err || strcmp(state, "ok") != 0) {
    const char* message = reply["error"]["message"] |
        (reply["result"]["message"] | (reply["message"] | err.c_str()));
    logSDf("U1: assignment response HTTP %d, state '%s': %s", code, state, message);
    return U1_ASSIGN_REJECTED;
  }
  return 200;
}

static bool verifyAssignment(const char* base, U1Target target) {
  constexpr unsigned attempts = 10;
  constexpr uint32_t interval_ms = 500;
  constexpr uint32_t query_timeout_ms = 900;
  // SET_SPOOL_ID dispatches work asynchronously to SpoolLink.
  for (unsigned attempt = 0; attempt < attempts; ++attempt) {
    if (attempt) delay(interval_ms);
    JsonDocument doc;
    if (queryState(base, doc, query_timeout_ms) != 200) return false;
    const auto config = doc["result"]["status"]["print_task_config"];
    const int active_id = config["filament_spool_id"][target.channel] | 0;
    const char* material = config["filament_type"][target.channel] | "";
    if (active_id == target.spool_id && hasMaterial(material)) return true;
  }
  return false;
}

static bool sameSpoolmanServer(const char* base, uint32_t timeout_ms) {
  BackendHttp http;
  if (!http.begin(String(base) + "/server/config")) return false;
  http.setTimeout(timeout_ms);
  JsonDocument filter, doc;
  filter["result"]["config"]["spoolman"]["server"] = true;
  const int code = http.GET();
  const bool parsed = code == 200 && !deserializeJson(doc, http.getStream(),
                                                     DeserializationOption::Filter(filter));
  http.end();
  String printer_url = doc["result"]["config"]["spoolman"]["server"] | "";
  String scale_url = backendBaseUrl();
  while (printer_url.endsWith("/")) printer_url.remove(printer_url.length() - 1);
  while (scale_url.endsWith("/")) scale_url.remove(scale_url.length() - 1);
  if (parsed && printer_url.length() && printer_url == scale_url) return true;
  logSDf("U1: cannot confirm matching Spoolman server, HTTP %d", code);
  return false;
}

int u1AssignSpool(int spool_id, uint8_t channel, uint32_t timeout_ms,
                  uint32_t& confirmation) {
  if (!u1Configured() || backendMode() != BACKEND_SPOOLMAN || backendProfileIsOnline() ||
      spool_id <= 0 || channel >= U1_CHANNELS) return -1;
  if (!spoolAvailable(spool_id, timeout_ms)) return -4;
  char base[96];
  if (!resolveBase(base, sizeof(base))) return -1;
  if (!sameSpoolmanServer(base, timeout_ms)) return U1_ASSIGN_INVENTORY_MISMATCH;
  const U1Target target{spool_id, channel};
  const int check = checkAssignment(base, target, timeout_ms, confirmation);
  if (check != 200 && check != U1_ASSIGN_RESENT) {
    logSDf("U1: preflight spool %d, channel %u: %d", spool_id, (unsigned)channel + 1, check);
    return check;
  }
  const int code = postAssignment(base, target, timeout_ms);
  if (code != 200) return code;
  if (!verifyAssignment(base, target)) {
    logSDf("U1: active spool %d not confirmed on channel %u", spool_id, (unsigned)channel + 1);
    return -8;
  }
  logSDf("U1: spool %d assigned to channel %u and verified", spool_id, (unsigned)channel + 1);
  return check;
}

void u1RequestWebRefresh() { s_web_refresh_pending = true; }

bool u1QueueWebAssignment(int spool_id, uint8_t channel, uint32_t confirmation) {
  if (!u1AmsActive() || spool_id <= 0 || channel >= U1_CHANNELS || s_web_assign_pending) return false;
  s_web_assign_spool = spool_id;
  s_web_assign_channel = channel;
  s_web_confirmation = confirmation;
  s_web_assign_pending = true;
  s_web_assign_result = 1;
  return true;
}

void u1Tick() {
  if (s_web_assign_pending) {
    s_web_assign_pending = false;
    s_web_assign_result = u1AssignSpool(s_web_assign_spool, s_web_assign_channel,
                                        U1_HTTP_TIMEOUT_MS, s_web_confirmation);
    s_web_assign_done_ms = millis();
    s_web_weights_ms = 0;
    s_web_refresh_pending = true;
    return;
  }
  if (!s_web_refresh_pending) return;
  s_web_refresh_pending = false;
  if (!u1AmsActive()) {
    s_web_state.valid = false;
    s_web_weights_ms = 0;
    return;
  }
  (void)u1GetState(s_web_state, U1_HTTP_TIMEOUT_MS);
}

bool u1AmsActive() {
  return backendMode() == BACKEND_SPOOLMAN && !backendProfileIsOnline() && u1Configured();
}

int u1AmsListPrinters(AmsPrinterList& out, uint32_t timeout_ms) {
  out = AmsPrinterList{};
  char base[96];
  if (!resolveBase(base, sizeof(base))) return -1;
  JsonDocument doc;
  const int code = queryState(base, doc, timeout_ms);
  if (code != 200) return code;
  out.count = 1;
  out.p[0].id = 1;
  snprintf(out.p[0].name, sizeof(out.p[0].name), "Snapmaker U1");
  const char* phase = doc["result"]["status"]["print_stats"]["state"] | "";
  out.p[0].active = strcmp(phase, "printing") == 0;
  out.p[0].online = true;
  return 200;
}

int u1AmsGetState(int printer_id, AmsSlotState& out, uint32_t timeout_ms) {
  if (printer_id != 1) { amsSlotStateClear(out); return -1; }
  return u1GetState(out, timeout_ms);
}

int u1AmsAssign(int spool_id, int printer_id, int ams_id, int tray_id,
                uint32_t timeout_ms) {
  if (printer_id != 1 || ams_id != 0 || tray_id < 0 || tray_id >= U1_CHANNELS)
    return BACKEND_NOT_SUPPORTED;
  uint32_t confirmation = 0;
  return u1AssignSpool(spool_id, (uint8_t)tray_id, timeout_ms, confirmation);
}

String u1WebStateJson() {
  JsonDocument doc;
  doc["configured"] = u1Configured();
  doc["valid"] = s_web_state.valid;
  doc["state"] = s_web_state.valid ? s_web_state.state : "unknown";
  JsonArray channels = doc["channels"].to<JsonArray>();
  for (uint8_t i = 0; i < U1_CHANNELS; i++) {
    const AmsSlotTray& tray = s_web_state.unit[0].tray[i];
    JsonObject channel = channels.add<JsonObject>();
    channel["channel"] = i;
    channel["loaded"] = tray.exists;
    if (tray.spool_id > 0) channel["spool_id"] = tray.spool_id;
    if (tray.remain_g >= 0 && tray.spool_id > 0) channel["remaining_weight"] = tray.remain_g;
    channel["material"] = tray.type;
    channel["variant"] = tray.name;
    channel["vendor"] = s_web_state.u1_vendor[i];
    char color[SPOOL_COLOR_HEX_MAX];
    spoolColorFormat(tray.color, color, sizeof(color));
    channel["color"] = color;
  }
  if (s_web_assign_done_ms && millis() - s_web_assign_done_ms > 60000UL) {
    s_web_assign_result = 0;
    s_web_assign_done_ms = 0;
  }
  doc["assignment"] = s_web_assign_result;
  if (s_web_assign_result == U1_ASSIGN_CONFIRM) {
    doc["confirmation"] = s_web_confirmation;
    doc["assignment_spool"] = s_web_assign_spool;
    doc["assignment_channel"] = s_web_assign_channel;
  }
  String json;
  serializeJson(doc, json);
  return json;
}
