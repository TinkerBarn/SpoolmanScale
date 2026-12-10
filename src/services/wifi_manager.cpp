#include "wifi_manager.h"

#include <WiFi.h>
#include <esp_wifi.h>

#include "services/device_name.h"
#include "services/mdns_service.h"
#include "services/app_settings.h"
#include "services/wifi_known.h"
#include "hardware/sd_logger.h"

// The name the DHCP client sends, so the router lists the scale by name
// instead of as "esp32s3-XXXXXX". Core 3 only stores it here and hands it to
// the station's netif when mode() switches the station on
// (WiFiGenericClass::mode()); a mode() that finds the station on already
// leaves the netif alone. Set after mode() on a cold start, the first DHCP
// request still carried the default. So it goes in before every mode() below
// that can switch the station on.
static void stageHostname() {
  WiFi.setHostname(deviceLabel());
}

void wifiManagerPrepareScan() {
  mdnsStop();
  WiFi.disconnect(true);
  delay(100);
  stageHostname();
  WiFi.mode(WIFI_STA);
  delay(100);
}

int wifiManagerScanNetworks() {
  return WiFi.scanNetworks();
}

bool wifiManagerStartScanAsync() {
  return WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

int wifiManagerScanPoll() {
  return WiFi.scanComplete();
}

String wifiManagerScannedSSID(int index) {
  return WiFi.SSID(index);
}

int wifiManagerScannedRSSI(int index) {
  return WiFi.RSSI(index);
}

// Entries the RSSI sort covers. Networks beyond this stay in scan order, which
// only matters in places dense enough to see more than this many at once.
#define WIFI_MANAGER_SORT_MAX 64

int wifiManagerScanSorted(WifiScanEntry *out, int max) {
  const int n = WiFi.scanNetworks();
  if (n <= 0) {
    WiFi.scanDelete();
    return n;
  }
  return wifiManagerReadSorted(n, out, max);
}

int wifiManagerReadSorted(int n, WifiScanEntry *out, int max) {
  // Sorting an index array leaves the scan results where the accessors
  // expect them.
  const int sort_n = n < WIFI_MANAGER_SORT_MAX ? n : WIFI_MANAGER_SORT_MAX;
  int idx[WIFI_MANAGER_SORT_MAX];
  for (int i = 0; i < sort_n; i++) idx[i] = i;
  for (int i = 0; i < sort_n - 1; i++) {
    for (int j = 0; j < sort_n - i - 1; j++) {
      if (WiFi.RSSI(idx[j]) < WiFi.RSSI(idx[j + 1])) {
        const int tmp = idx[j]; idx[j] = idx[j + 1]; idx[j + 1] = tmp;
      }
    }
  }

  int count = 0;
  for (int k = 0; k < sort_n && count < max; k++) {
    const String ssid = WiFi.SSID(idx[k]);
    if (ssid.length() == 0 || ssid.length() >= sizeof(out[0].ssid)) continue;
    bool seen = false;
    for (int s = 0; s < count && !seen; s++) seen = (strcmp(out[s].ssid, ssid.c_str()) == 0);
    if (seen) continue;
    strcpy(out[count].ssid, ssid.c_str());
    out[count].rssi = WiFi.RSSI(idx[k]);
    out[count].open = (WiFi.encryptionType(idx[k]) == WIFI_AUTH_OPEN);
    count++;
  }
  WiFi.scanDelete();
  return count;
}

void wifiManagerClearScan() {
  WiFi.scanDelete();
}

bool wifiManagerStartAp(const char* ssid, const char* password, IPAddress ip, IPAddress netmask) {
  mdnsStop();
  if (!WiFi.mode(WIFI_AP)) return false;
  if (!WiFi.softAP(ssid, password)) return false;
  // The scale is its own gateway: a phone only looks for a captive portal on
  // a network that claims a route out.
  return WiFi.softAPConfig(ip, ip, netmask);
}

void wifiManagerStopAp() {
  WiFi.softAPdisconnect(true);
  stageHostname();
  WiFi.mode(WIFI_STA);
}

// Written from the WiFi event task, read from the loop. One byte, so no lock.
static volatile uint8_t s_last_disconnect_reason = 0;

static void onStaDisconnected(arduino_event_id_t event, arduino_event_info_t info) {
  (void)event;
  s_last_disconnect_reason = info.wifi_sta_disconnected.reason;
}

// Addresses handed out so far, written from the same task. One writer and a
// single word, so no lock either.
static volatile uint32_t s_got_ip_count = 0;
static bool s_selection_scan = false;
static uint32_t s_selection_scan_started_ms = 0;
static char s_selection_ssid[WIFI_KNOWN_SSID_BYTES] = "";
static char s_selection_pass[WIFI_KNOWN_PASS_BYTES] = "";
static uint8_t s_selection_bssid[WIFI_BSSID_BYTES] = {0};

bool wifiManagerParseBssid(const char* text, uint8_t out[WIFI_BSSID_BYTES]) {
  return wifiBssidParse(text, out);
}

static bool s_auto_reconnect_known = false;
static bool s_auto_reconnect_enabled = true;

static bool preferredBssidFor(const char* ssid) {
  const char* preferred_bssid = wifiBssidPreference();
  return ssid && preferred_bssid[0] && strcmp(ssid, wifiPreferredSsid()) == 0;
}

static void configureStation(bool auto_reconnect) {
  stageHostname();
  WiFi.mode(WIFI_STA);
  if (!WiFi.setAutoReconnect(auto_reconnect)) {
    logSD("WiFi: could not configure automatic reconnect");
  }
  if (!s_auto_reconnect_known || s_auto_reconnect_enabled != auto_reconnect) {
    logSD(auto_reconnect ? "WiFi: automatic reconnect enabled" :
                           "WiFi: automatic reconnect disabled for preferred BSSID");
    s_auto_reconnect_enabled = auto_reconnect;
    s_auto_reconnect_known = true;
  }
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  // Modem sleep off. The loop serves every web request itself, and on core 3
  // a sleeping radio made each one crawl. Bluetooth needs modem sleep back on
  // while it runs beside WiFi (ESP-IDF coexistence).
  WiFi.setSleep(false);
#endif
}

static void beginPinnedSelection(const char* reason) {
  logSDf("WiFi BSSID: %s; trying the stored AP without a scan", reason);
  const wl_status_t status = WiFi.begin(s_selection_ssid, s_selection_pass, 0,
                                        s_selection_bssid);
  if (status == WL_CONNECT_FAILED)
    logSD("WiFi BSSID: direct association request failed to start");
  memset(s_selection_pass, 0, sizeof(s_selection_pass));
}

static void onStaGotIp(arduino_event_id_t event, arduino_event_info_t info) {
  (void)event;
  (void)info;
  s_got_ip_count = s_got_ip_count + 1;
}

void wifiManagerBegin(const char* ssid, const char* password,
                      int32_t channel, const uint8_t* bssid) {
  static bool event_registered = false;
  if (!event_registered) {
    WiFi.onEvent(onStaDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent(onStaGotIp, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    event_registered = true;
  }
  configureStation(!preferredBssidFor(ssid));
  // The core's default is a fast scan, which joins the first access point it
  // hears on the SSID and never sorts by signal. With several access points
  // on one SSID that could be the weakest in the house, every time: a report
  // on 28.09.2026 had a scale retry the same dying one for 40 minutes. The
  // full scan costs a second or two per connect, in the background. The core
  // keeps the setting for its own reconnects, so boot, the watchdog and a
  // dropped link all get it from here.
  if (s_selection_scan) return;
  const char* preferred_bssid = wifiBssidPreference();
  if (!bssid && preferredBssidFor(ssid) &&
      wifiManagerParseBssid(preferred_bssid, s_selection_bssid)) {
    snprintf(s_selection_ssid, sizeof(s_selection_ssid), "%s", ssid);
    snprintf(s_selection_pass, sizeof(s_selection_pass), "%s", password ? password : "");
    if (!wifiManagerIsConnected()) wifiManagerPrepareScan();
    if (WiFi.scanNetworks(true, true) == WIFI_SCAN_RUNNING) {
      s_selection_scan = true;
      s_selection_scan_started_ms = millis();
      return;
    }
    logSD("WiFi BSSID: scan did not start");
    s_selection_scan_started_ms = 0;
    beginPinnedSelection("scan did not start");
    return;
  }
  WiFi.begin(ssid, password, channel, bssid);
}

void wifiManagerTick() {
  if (!s_selection_scan) return;
  const int count = WiFi.scanComplete();
  if (count == -1) {
    if (!wifiBssidScanExpired(millis(), s_selection_scan_started_ms)) return;
    logSD("WiFi BSSID: selection scan timed out");
    const esp_err_t stop_result = esp_wifi_scan_stop();
    if (stop_result != ESP_OK)
      logSDf("WiFi BSSID: could not stop timed-out scan (%d)", (int)stop_result);
    wifiManagerClearScan();
    s_selection_scan = false;
    s_selection_scan_started_ms = 0;
    beginPinnedSelection("scan timed out");
    return;
  }
  s_selection_scan = false;
  s_selection_scan_started_ms = 0;
  int found = -1;
  for (int i = 0; count >= 0 && i < count; i++) {
    const uint8_t* seen = WiFi.BSSID(i);
    const String seen_ssid = WiFi.SSID(i);
    if (seen && seen_ssid == s_selection_ssid &&
        memcmp(seen, s_selection_bssid, sizeof(s_selection_bssid)) == 0) {
      found = i;
      break;
    }
  }
  const WifiBssidScanAction action = wifiBssidScanAction(count >= 0, found >= 0);
  if (action == WIFI_BSSID_SCAN_FAILED) {
    logSDf("WiFi BSSID: scan failed (%d); fallback suppressed", count);
    WiFi.scanDelete();
    beginPinnedSelection("scan failed");
    return;
  }
  if (action == WIFI_BSSID_PIN_ACCESS_POINT) {
    const int channel = WiFi.channel(found);
    logSDf("WiFi BSSID: selected AP visible on channel %d", channel);
    WiFi.scanDelete();
    WiFi.begin(s_selection_ssid, s_selection_pass, channel, s_selection_bssid);
  } else {
    logSD("WiFi BSSID: selected AP not visible; falling back to another AP on the same SSID");
    WiFi.scanDelete();
    WiFi.begin(s_selection_ssid, s_selection_pass);
  }
  memset(s_selection_pass, 0, sizeof(s_selection_pass));
}

bool wifiManagerSelectionPending() { return s_selection_scan; }

uint8_t wifiManagerLastDisconnectReason() {
  return s_last_disconnect_reason;
}

const char* wifiManagerReasonName(uint8_t reason) {
  if (!reason) return "none";
  return WiFi.STA.disconnectReasonName((wifi_err_reason_t)reason);
}

void wifiManagerBssidStr(const uint8_t* bssid, char* out, size_t len) {
  if (!bssid) {
    snprintf(out, len, "?");
    return;
  }
  snprintf(out, len, "%02x:%02x:%02x:%02x:%02x:%02x",
           bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
}

void wifiManagerLinkLine(char* out, size_t len) {
  char b[18];
  wifiManagerBssidStr(WiFi.BSSID(), b, sizeof(b));
  snprintf(out, len, "%s ch %d, %d dBm", b, (int)WiFi.channel(), (int)WiFi.RSSI());
}

bool wifiManagerStartSsidScan(const char* ssid, uint32_t ms_per_chan) {
  return WiFi.scanNetworks(true, false, false, ms_per_chan, 0, ssid) == WIFI_SCAN_RUNNING;
}

const uint8_t* wifiManagerScannedBSSID(int index) {
  return WiFi.BSSID(index);
}

int wifiManagerScannedChannel(int index) {
  return WiFi.channel(index);
}

bool wifiManagerConnect(const char* ssid, const char* password, int attempts, uint32_t interval_ms) {
  const uint32_t ip_before = wifiManagerGotIpCount();
  wifiManagerBegin(ssid, password);
  for (int i = 0; i < attempts; i++) {
    delay(interval_ms);
    wifiManagerTick();
    if (wifiManagerLinkUpSince(ip_before)) return true;
  }
  return false;
}

void wifiManagerStopConnect() {
  WiFi.disconnect();
}

uint32_t wifiManagerGotIpCount() {
  return s_got_ip_count;
}

bool wifiManagerLinkUpSince(uint32_t got_ip_count) {
  return WiFi.status() == WL_CONNECTED && s_got_ip_count != got_ip_count;
}

bool wifiManagerIsConnected() {
  return WiFi.status() == WL_CONNECTED;
}

IPAddress wifiManagerLocalIP() {
  return WiFi.localIP();
}

IPAddress wifiManagerGatewayIP() {
  return WiFi.gatewayIP();
}

IPAddress wifiManagerDNSIP() {
  return WiFi.dnsIP();
}

int wifiManagerRSSI() {
  return WiFi.RSSI();
}

void wifiManagerCurrentBssid(char* out, size_t len) {
  if (!out || len == 0) return;
  if (!wifiManagerIsConnected()) {
    out[0] = '\0';
    return;
  }
  wifiManagerBssidStr(WiFi.BSSID(), out, len);
}

int wifiManagerCurrentChannel() {
  return wifiManagerIsConnected() ? WiFi.channel() : 0;
}

void wifiManagerCurrentSsid(char* out, size_t len) {
  if (!out || len == 0) return;
  if (WiFi.status() != WL_CONNECTED) { out[0] = '\0'; return; }
  snprintf(out, len, "%s", WiFi.SSID().c_str());
}

String wifiManagerMacAddress() {
  return WiFi.macAddress();
}

const char* wifiManagerDeviceId() {
  static char id[20] = "";
  if (!id[0]) {
    // Mirrors the "sb-<mac>" of BamBuddy's own daemon so the two are
    // recognisable side by side in a device list.
    uint64_t mac = ESP.getEfuseMac();
    uint8_t b[6];
    for (int i = 0; i < 6; i++) b[i] = (uint8_t)(mac >> (8 * i));
    snprintf(id, sizeof(id), "ssc-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5]);
  }
  return id;
}
