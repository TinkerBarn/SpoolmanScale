#include "web/web_pages.h"

#include <ArduinoJson.h>
#include <WebServer.h>

#include "lang.h"
#include "services/backend.h"
#include "services/backend_job.h"
#include "services/backend_profiles.h"
#include "services/u1_moonraker.h"
#include "web/pages/page_u1_script.h"
#include "web/pages/page_u1_style.h"
#include "web/web_access.h"
#include "web/web_jobs.h"

static const char* label() { return T(STR_W_U1_TAB); }
static bool applies() { return backendMode() == BACKEND_SPOOLMAN && !backendProfileIsOnline(); }

static void toolheadPanel(String& h) {
  h += F("<section class='card deck'><header class='mast'><div><span class='kicker'>");
  h += T(STR_W_U1_STATUS);
  h += F("</span><h2>");
  h += T(STR_W_U1_TITLE);
  h += F("</h2></div><span class='badge' id='u1-status' role='status'>");
  h += T(STR_W_U1_WAITING);
  h += F("</span></header><div class='heads' id='u1-heads'></div></section>");
}

static void inventoryPanel(String& h) {
  h += F("<section class='card library'><header><h2 class='section-title'>");
  h += T(STR_W_U1_SPOOL);
  h += F("</h2><span class='count' id='u1-count'></span></header><div class='filters'><label>");
  h += T(STR_W_U1_SEARCH);
  h += F("<input id='u1-search' type='search' autocomplete='off'></label><label>");
  h += T(STR_LBL_VENDOR);
  h += F("<select id='u1-vendor'></select></label><label>");
  h += T(STR_LBL_MATERIAL);
  h += F("<select id='u1-material'></select></label></div>"
         "<div class='inventory' id='u1-list'></div><div class='notice' id='u1-list-msg' role='status'></div>"
         "<button type='button' id='u1-retry' hidden>");
  h += T(STR_W_RELOAD);
  h += F("</button><div class='pages' id='u1-pages' hidden><button id='u1-prev' aria-label='");
  h += T(STR_BACK);
  h += F("'>&lsaquo;</button><span id='u1-page'></span><button id='u1-next' aria-label='");
  h += T(STR_BTN_NEXT);
  h += F("'>&rsaquo;</button></div><div class='commit'><span class='chosen' id='u1-chosen'></span>"
         "<button id='u1-assign' disabled>");
  h += T(STR_W_U1_ASSIGN);
  h += F("</button></div><div class='notice' id='u1-lock'></div>"
         "<div class='notice' id='u1-result' role='status'></div></section>");
}

static void settingsPanel(String& h) {
  h += F("<details class='card' id='u1-settings'><summary>");
  h += T(STR_W_NAV_SETTINGS);
  h += F("</summary><p class='help'>");
  h += T(STR_W_U1_HELP);
  h += F("</p><form id='u1-form'><label class='check'><span class='switch'>"
         "<input type='checkbox' role='switch' id='u1-on'><i></i></span>");
  h += T(STR_W_U1_ENABLE);
  h += F("</label><div class='network'><label>");
  h += T(STR_W_U1_HOST);
  h += F("<input type='text' id='u1-host' maxlength='63' placeholder='192.168.1.120' autocapitalize='none'></label><label>");
  h += T(STR_W_U1_PORT);
  h += F("<input type='number' id='u1-port' value='7125' min='1' max='65535' required></label></div>"
         "<div class='settingsbar'><button type='submit' id='u1-save' disabled>");
  h += T(STR_W_U1_SAVE);
  h += F("</button><span id='u1-msg' role='status'></span></div></form></details>");
}

struct U1WebLabel { const char* key; StringID id; };
static void appendLabels(String& h) {
  static const U1WebLabel labels[] = {
    {"inventoryMismatch", STR_U1_INVENTORY_MISMATCH},
    {"overwrite", STR_U1_OVERWRITE}, {"resent", STR_U1_RESENT},
    {"sensor", STR_U1_SENSOR_UNKNOWN}, {"rejected", STR_U1_REJECTED},
    {"remaining", STR_AMSD_REMAINING}, {"unknown", STR_W_U1_UNKNOWN}, {"offline", STR_W_U1_OFFLINE}, {"channel", STR_W_U1_CHANNEL},
    {"off", STR_OFF}, {"ready", STR_AMSV_STATE_IDLE}, {"printing", STR_AMSD_PRINTING},
    {"busy", STR_W_U1_BUSY}, {"done", STR_W_U1_DONE}, {"fail", STR_W_U1_FAIL},
    {"spoolUnavailable", STR_U1_SPOOL_UNAVAILABLE}, {"locked", STR_U1_NOT_STANDBY}, {"readback", STR_U1_READBACK},
    {"loaded", STR_W_U1_LOADED}, {"empty", STR_W_U1_EMPTY}, {"confirm", STR_W_U1_CONFIRM},
    {"all", STR_W_LOG_SRC_ALL}, {"count", STR_SPICK_SPOOLS}, {"emptyList", STR_COPY_NO_SPOOLS},
    {"loading", STR_LOADING_SPOOLS}, {"inventoryError", STR_W_LOAD_FAIL}, {"settingsRead", STR_W_LOAD_FAIL},
    {"settingsWrite", STR_AMSD_WRITE_FAIL}, {"saved", STR_W_SAVED}, {"pick", STR_W_U1_PICK},
  };
  JsonDocument dict;
  for (const U1WebLabel& item : labels) dict[item.key] = T(item.id);
  h += F("<script type='application/json' id='u1-labels'>");
  // ArduinoJson's String output replaces its contents. Serialize separately
  // so the already-built page body stays intact around this data block.
  String json;
  json.reserve(measureJson(dict));
  serializeJson(dict, json);
  h += json;
  h += F("</script>");
}

static String body() {
  String h;
  h.reserve(4600);
  h += F("<link rel='stylesheet' href='/u1.css'><div class='u1'>");
  toolheadPanel(h);
  inventoryPanel(h);
  settingsPanel(h);
  appendLabels(h);
  h += F("</div><script src='/u1.js' defer></script>");
  return h;
}


static void spoolRoute(WebServer& srv) {
  srv.on("/api/u1/spools", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    if (webJobState() == WJS_DONE && webJobKind() == WJ_U1_SPOOLS) {
      const WebJobResult& result = webJobResult();
      srv.send(result.ok ? 200 : 502, "application/json", result.body);
      webJobTake();
      return;
    }
    if (webJobState() == WJS_RUNNING || backendJobState() == BJS_RUNNING ||
        webJobInventoryResultFresh(WJ_SPOOLS)) {
      srv.send(202, "application/json", "{\"pending\":true}");
      return;
    }
    if (webJobState() == WJS_DONE) webJobTake();
    if (!webJobStart(WJ_U1_SPOOLS, nullptr, false)) {
      srv.send(503, "application/json", "{\"error\":\"busy\"}");
      return;
    }
    srv.send(202, "application/json", "{\"pending\":true}");
  });
}

static void settingsRoutes(WebServer& srv) {
  srv.on("/api/u1/settings", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    JsonDocument d;
    d["enabled"] = u1Enabled();
    d["host"] = u1Host();
    d["port"] = u1Port();
    String out;
    serializeJson(d, out);
    srv.send(200, "application/json", out);
  });
  srv.on("/api/u1/settings", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    JsonDocument d;
    if (deserializeJson(d, srv.arg("plain"))) { srv.send(400, "text/plain", "invalid settings"); return; }
    const bool enabled = d["enabled"] | false;
    const char* host = d["host"] | "";
    const unsigned long port = d["port"] | 7125UL;
    if (port == 0 || port > 65535) { srv.send(400, "text/plain", "invalid port"); return; }
    if (!u1SetSettings(enabled, host, (uint16_t)port)) { srv.send(500, "text/plain", "settings could not be saved"); return; }
    srv.send(200, "application/json", "{\"ok\":true}");
  });
}

static void stateRoute(WebServer& srv) {
  srv.on("/api/u1/state", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    u1RequestWebRefresh();
    srv.send(200, "application/json", u1WebStateJson());
  });
}

static void assignRoute(WebServer& srv) {
  srv.on("/api/u1/assign", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    JsonDocument d;
    if (deserializeJson(d, srv.arg("plain"))) { srv.send(400, "text/plain", "invalid assignment"); return; }
    const int spool = d["spool_id"] | 0;
    const int channel = d["channel"] | -1;
    if (spool <= 0 || channel < 0 || channel >= 4) { srv.send(400, "text/plain", "invalid assignment"); return; }
    if (!u1QueueWebAssignment(spool, (uint8_t)channel, d["confirmation"] | uint32_t(0))) { srv.send(409, "text/plain", "assignment busy or U1 disabled"); return; }
    srv.send(202, "application/json", "{\"queued\":true}");
  });
}

static void routes(WebServer& srv) {
  srv.on("/u1.css", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    srv.send_P(200, "text/css", U1_CSS);
  });
  srv.on("/u1.js", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_CONFIG, T(STR_W_U1_TITLE))) return;
    srv.send_P(200, "application/javascript", U1_JS);
  });
  spoolRoute(srv);
  settingsRoutes(srv);
  stateRoute(srv);
  assignRoute(srv);
}

extern const WebPage PAGE_U1;
const WebPage PAGE_U1 = {"/u1", label, GATE_CONFIG, applies, body, routes};
