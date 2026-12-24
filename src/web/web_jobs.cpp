#include "web_jobs.h"

#include <ArduinoJson.h>
#include <atomic>
#include <string.h>

#include "app/app_state.h"
#include "services/backend.h"
#include "services/backend_api.h"
#include "services/backend_job.h"
#include "bambu/bambu_catalog.h"
#include "services/github_release.h"
#include "services/qidi_printer.h"
#include "services/qidi_printer_url.h"
#include "services/server_refusal.h"
#include "services/worker_heap.h"
#include "web/web_net_probe.h"
#include "web/web_shell.h"

// The same numbers the update check task runs with, for the same reasons: a
// TLS handshake with the certificate bundle wants the stack, the task sits
// below the loop so the display keeps its share, and it lives on the other
// core. The heap floor (services/worker_heap.h) is checked before the stack
// is taken from it.
#define WEB_JOB_STACK_BYTES   16384
#define WEB_JOB_PRIORITY      1
#define WEB_JOB_CORE          0
// A result nobody collects is dropped after this, so the slot is free again
// for the next visitor.
#define WEB_JOB_KEEP_MS       60000UL

// The same allocator the lookup path uses: the inventory goes into PSRAM,
// not into the 320 kB the rest of the firmware shares.
struct SpiRamAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    if (!p) p = malloc(n);
    return p;
  }
  void  deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override {
    void* q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM);
    if (!q) q = realloc(p, n);
    return q;
  }
};

static std::atomic<WebJobState> s_state{WJS_IDLE};
static WebJobResult         s_res;
static char                 s_arg[QIDI_PRINTER_URL_BYTES] = "";
static bool                 s_flag    = false;
static unsigned long        s_done_ms = 0;

static void runHostTest() {
  s_res.code = backendGetHealthCode(backendBaseUrl(), 4000);
  s_res.ok   = (s_res.code == 200);
  s_res.refused = 0;
  // A server may leave /health open, so its answer says nothing about the key.
  // FilaMan and BamBuddy have their own steps for it during setup.
  if (!s_res.ok || backendMode() != BACKEND_SPOOLMAN) return;
  serverRefusalClearSeen();
  (void)backendCountActiveSpools(backendBaseUrl(), 4000);
  s_res.refused = serverRefusalSeen();
}

static void runSpools(bool u1) {
  // Keep the list projection small. Without the filter a
  // large inventory is parsed in full and none of it is used here.
  JsonDocument filter;
  JsonObject f = filter.to<JsonArray>().add<JsonObject>();
  f["id"] = true;
  if (u1) f["remaining_weight"] = true;
  JsonObject ff = f["filament"].to<JsonObject>();
  ff["name"] = true;
  ff["material"] = true;
  ff["color_hex"] = true;
  ff["vendor"]["name"] = true;

  SpiRamAllocator psram_alloc;
  JsonDocument doc(&psram_alloc);
  s_res.code = backendGetSpoolListJson(backendBaseUrl(), false, doc, 8000, &filter);
  if (s_res.code != 200) { s_res.ok = false; return; }

  // Deliberately not clipped to spool_list_limit: that limit exists because
  // an LVGL picker with hundreds of rows runs the device out of memory, and
  // a browser has no such problem.
  String& out = s_res.body;
  out.reserve(4096);
  out = "[";
  bool first = true;
  for (JsonObjectConst sp : doc.as<JsonArrayConst>()) {
    int id = sp["id"] | 0;
    if (!id) continue;
    const String vendor = String(sp["filament"]["vendor"]["name"] | "");
    const String name  = String(sp["filament"]["name"] | "");
    const String material = String(sp["filament"]["material"] | "");
    const String color = String(sp["filament"]["color_hex"] | "");
    String label = vendor;
    if (label.length() && name.length()) label += " ";
    label += name;
    if (material.length()) label += " (" + material + ")";
    if (!first) out += ",";
    first = false;
    out += "{\"id\":" + String(id) + ",\"label\":\"" + jsonEsc(label.c_str()) +
           "\",\"vendor\":\"" + jsonEsc(vendor.c_str()) +
           "\",\"name\":\"" + jsonEsc(name.c_str()) + "\",\"material\":\"" +
           jsonEsc(material.c_str()) + "\",\"color\":\"" + jsonEsc(color.c_str()) + "\"";
    const auto weight = sp["remaining_weight"];
    if (!weight.isNull() && weight.as<float>() >= 0) {
      out += ",\"remaining_weight\":";
      out += String(weight.as<float>(), 1);
    }
    out += "}";
  }
  out += "]";
  s_res.ok = true;
}

static void runGhCheck() {
  s_res.image_size = 0;
  s_res.image_sha[0] = '\0';
  s_res.ok = githubLatestTag(s_flag, s_res.tag, sizeof(s_res.tag),
                             s_res.pub, sizeof(s_res.pub),
                             s_res.err, sizeof(s_res.err), &s_res.image_size,
                             s_res.image_sha, sizeof(s_res.image_sha));
}

static void runGhNotes() {
  GithubRelease rel;
  if (!githubReleaseByTag(s_arg, rel, s_res.err, sizeof(s_res.err))) {
    s_res.ok = false;
    return;
  }
  s_res.body = "{\"ok\":true,\"tag\":\"" + jsonEsc(rel.tag) +
               "\",\"name\":\"" + jsonEsc(rel.name) +
               "\",\"published\":\"" + jsonEsc(rel.published) +
               "\",\"prerelease\":" + (rel.prerelease ? "true" : "false") +
               ",\"notes\":\"" + jsonEsc(rel.notes.c_str()) + "\"}";
  strncpy(s_res.tag, rel.tag, sizeof(s_res.tag) - 1);
  s_res.tag[sizeof(s_res.tag) - 1] = '\0';
  s_res.ok = true;
}

// "check" and "auto" ask with the stored ETag, the button without it.
static void runBambuCatalog() {
  int count = 0;
  const bool conditional = s_arg[0] != '\0';
  const BambuCatalogOutcome o = bambuCatalogDownload(conditional, s_res.err,
                                                     sizeof(s_res.err), &count);
  s_res.ok   = (o != BCO_FAILED);
  s_res.code = count;
  snprintf(s_res.tag, sizeof(s_res.tag), "%s",
           o == BCO_UNCHANGED ? "unchanged" : o == BCO_UPDATED ? "updated" : "");
  snprintf(s_res.pub, sizeof(s_res.pub), "%s", s_arg);
}

static void webJobTask(void* arg) {
  (void)arg;
  switch (s_res.kind) {
    case WJ_HOST_TEST: runHostTest(); break;
    case WJ_SPOOLS:    runSpools(false); break;
    case WJ_U1_SPOOLS: runSpools(true);  break;
    case WJ_GH_CHECK:  runGhCheck();  break;
    case WJ_GH_NOTES:  runGhNotes();  break;
    case WJ_BAMBU_CATALOG: runBambuCatalog(); break;
    case WJ_QIDI_CATALOG: s_res.ok = qidiPrinterFetch(s_arg); break;
    case WJ_NET_PROBE: netProbeRun(s_arg, s_res.body); s_res.ok = true; break;
    default: break;
  }
  Serial.printf("[webjob] kind %d done, ok=%d code=%d, stack left %u\n",
                (int)s_res.kind, (int)s_res.ok, s_res.code,
                (unsigned)uxTaskGetStackHighWaterMark(NULL));
  s_done_ms = millis() ? millis() : 1;
  // Publish the result, including any PSRAM buffer, to the loop on core 1.
  s_state = WJS_DONE;
  vTaskDelete(NULL);
}

// A page polls while it waits, so a refused start repeats on every request.
static LogGate s_refusal_gate{};

// The printer can use HTTP even when the inventory uses HTTPS or vice versa.
static uint32_t webJobFloor(WebJobKind kind, const char* arg) {
  switch (kind) {
    case WJ_QIDI_CATALOG: return backendJobMinHeap(arg);
    case WJ_GH_CHECK:
    case WJ_GH_NOTES:
    case WJ_BAMBU_CATALOG: return workerFloorTls();
    default:               return workerFloorBackend();
  }
}

bool webJobStart(WebJobKind kind, const char* arg, bool flag) {
  if (s_state != WJS_IDLE || kind == WJ_NONE) return false;
  // One inventory at a time, device wide, see backend_job.h.
  if ((kind == WJ_SPOOLS || kind == WJ_U1_SPOOLS) && backendJobState() == BJS_RUNNING) return false;
  // Checked here rather than inside the task: the stack comes out of the
  // heap the moment the task is created, so testing afterwards would be
  // testing the wrong number.
  if (!workerHeapReady("[webjob]", webJobFloor(kind, arg), WEB_JOB_STACK_BYTES, &s_refusal_gate)) {
    return false;
  }
  s_res.kind   = kind;
  s_res.ok     = false;
  s_res.code   = 0;
  s_res.err[0] = '\0';
  s_res.tag[0] = '\0';
  s_res.pub[0] = '\0';
  s_res.image_sha[0] = '\0';
  s_res.body   = "";
  s_arg[0] = '\0';
  if (arg) { strncpy(s_arg, arg, sizeof(s_arg) - 1); s_arg[sizeof(s_arg) - 1] = '\0'; }
  s_flag = flag;

  // Set before the task exists: if creation fails it is cleared again below,
  // and if it succeeds the task may finish before this line would run.
  s_state = WJS_RUNNING;
  BaseType_t ok = xTaskCreatePinnedToCore(webJobTask, "webjob", WEB_JOB_STACK_BYTES,
                                          nullptr, WEB_JOB_PRIORITY, nullptr, WEB_JOB_CORE);
  if (ok != pdPASS) {
    s_res.kind = WJ_NONE;
    s_state = WJS_IDLE;
    Serial.println("[webjob] task creation failed");
    return false;
  }
  return true;
}

WebJobState webJobState() { return s_state; }
WebJobKind  webJobKind()  { return s_res.kind; }

bool webJobInventoryResultFresh(WebJobKind kind) {
  constexpr uint32_t collect_grace_ms = 3000;
  return s_state == WJS_DONE && s_res.kind == kind && millis() - s_done_ms < collect_grace_ms;
}

const WebJobResult& webJobResult() { return s_res; }

void webJobTake() {
  if (s_state != WJS_DONE) return;
  // Another page may claim the slot before the next tick. Always hand the
  // transfer back to the loop here, including when the browser went away.
  if (s_res.kind == WJ_QIDI_CATALOG) qidiPrinterFinish(s_flag);
  s_res.body = "";
  s_res.kind = WJ_NONE;
  s_state = WJS_IDLE;
}

void webJobsTick() {
  if (s_state == WJS_DONE && s_res.kind == WJ_QIDI_CATALOG) webJobTake();
  if (s_state == WJS_DONE && millis() - s_done_ms > WEB_JOB_KEEP_MS) {
    Serial.printf("[webjob] result of kind %d dropped, nobody asked\n", (int)s_res.kind);
    webJobTake();
  }
}
