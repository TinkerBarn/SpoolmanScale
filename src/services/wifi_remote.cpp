#include "services/wifi_remote.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "app/app_state.h"
#include "hardware/psram_new.h"
#include "hardware/sd_logger.h"
#include "services/app_settings.h"
#include "services/wifi_known.h"

// A try waits this long after the request, so the answer and the page's
// first look at the state leave over the old link before it goes.
#define WR_TRY_DELAY_MS     1500UL
#define WR_SCAN_TIMEOUT_MS 15000UL
// While a try runs, the network the station is on is asked at most this often.
#define WR_CHECK_EVERY_MS   500UL

static WifiRemoteScan s_scan       = WRS_NONE;
static uint32_t       s_scan_start = 0;
// The browser's scan result, in PSRAM from the first scan on: 0.9 kB that
// only the WiFi page ever reads.
struct WifiRemoteNets { WifiScanEntry e[WIFI_REMOTE_SCAN_MAX]; };
static WifiRemoteNets* s_nets = nullptr;
static int            s_net_n      = 0;
struct WifiRemoteAps { WifiRemoteAccessPoint e[WIFI_REMOTE_AP_MAX]; };
static WifiRemoteAps* s_aps = nullptr;
static int            s_ap_n = 0;
static uint32_t       s_scan_generation = 0;

static WifiRemoteTry s_try        = WRT_NONE;
static uint32_t      s_try_asked  = 0;
static uint32_t      s_try_start  = 0;
static uint32_t      s_try_ip     = 0;   // addresses handed out before the try
static char          s_ssid[WIFI_KNOWN_SSID_BYTES] = "";
static char          s_pass[WIFI_KNOWN_PASS_BYTES] = "";
static char          s_from[WIFI_KNOWN_SSID_BYTES] = "";
static bool          s_bssid_waiting = false;
static bool          s_bssid_done = false;
static bool          s_bssid_ok = false;
static uint32_t      s_bssid_asked = 0;
static char          s_bssid_request[WIFI_BSSID_TEXT_BYTES] = "";

bool wifiRemoteScanRequest() {
  if (s_scan == WRS_WAITING || s_scan == WRS_RUNNING || s_bssid_waiting ||
      wifiManagerSelectionPending()) return false;
  s_scan = WRS_WAITING;
  return true;
}

WifiRemoteScan wifiRemoteScanState() { return s_scan; }
uint32_t wifiRemoteScanGeneration() { return s_scan_generation; }

const WifiScanEntry* wifiRemoteScanResults(int* n) {
  *n = s_scan == WRS_DONE && s_nets ? s_net_n : 0;
  return s_nets ? s_nets->e : nullptr;
}

const WifiRemoteAccessPoint* wifiRemoteAccessPoints(int* n) {
  *n = s_scan == WRS_DONE && s_aps ? s_ap_n : 0;
  return s_aps ? s_aps->e : nullptr;
}

bool wifiRemoteFindAccessPoint(const char* ssid, const char* bssid, int* channel,
                               uint8_t bytes[WIFI_BSSID_BYTES]) {
  if (!ssid || !bssid) return false;
  uint8_t wanted[WIFI_BSSID_BYTES];
  if (!wifiManagerParseBssid(bssid, wanted)) return false;
  for (int i = 0; s_aps && s_scan == WRS_DONE && i < s_ap_n; i++) {
    uint8_t seen[WIFI_BSSID_BYTES];
    if (strcmp(s_aps->e[i].ssid, ssid) == 0 &&
        wifiManagerParseBssid(s_aps->e[i].bssid, seen) &&
        memcmp(wanted, seen, sizeof(wanted)) == 0) {
      if (channel) *channel = s_aps->e[i].channel;
      if (bytes) memcpy(bytes, seen, sizeof(seen));
      return true;
    }
  }
  if (wifiManagerIsConnected()) {
    char current_ssid[WIFI_KNOWN_SSID_BYTES];
    char current_bssid[WIFI_BSSID_TEXT_BYTES];
    uint8_t current_bytes[WIFI_BSSID_BYTES];
    wifiManagerCurrentSsid(current_ssid, sizeof(current_ssid));
    wifiManagerCurrentBssid(current_bssid, sizeof(current_bssid));
    if (strcmp(current_ssid, ssid) == 0 &&
        wifiManagerParseBssid(current_bssid, current_bytes) &&
        memcmp(wanted, current_bytes, sizeof(wanted)) == 0) {
      if (channel) *channel = wifiManagerCurrentChannel();
      if (bytes) memcpy(bytes, current_bytes, sizeof(current_bytes));
      return true;
    }
  }
  return false;
}

bool wifiRemoteTryRequest(const char* ssid, const char* typed_pass) {
  if (s_try == WRT_WAITING || s_try == WRT_TRYING || s_bssid_waiting ||
      wifiManagerSelectionPending()) return false;
  if (!ssid || !ssid[0] || strlen(ssid) >= sizeof(s_ssid)) return false;
  const WifiPreferred pref = { wifiPreferredSsid(), wifiPreferredPass() };
  const char* pass = wifiTryPass(wifiKnownList(), ssid, typed_pass, pref);
  if (strlen(pass) >= sizeof(s_pass)) return false;
  snprintf(s_ssid, sizeof(s_ssid), "%s", ssid);
  snprintf(s_pass, sizeof(s_pass), "%s", pass);
  snprintf(s_from, sizeof(s_from), "%s", cfg_wifi_ssid);
  s_try = WRT_WAITING;
  s_try_asked = millis();
  return true;
}

bool wifiRemoteBssidRequest(const char* bssid) {
  if (!bssid || s_bssid_waiting || s_scan == WRS_WAITING || s_scan == WRS_RUNNING ||
      s_try == WRT_WAITING || s_try == WRT_TRYING || wifiManagerSelectionPending()) return false;
  if (bssid[0]) {
    if (!wifiRemoteFindAccessPoint(wifiPreferredSsid(), bssid, nullptr, nullptr)) return false;
  }
  if (strlen(bssid) >= sizeof(s_bssid_request)) return false;
  snprintf(s_bssid_request, sizeof(s_bssid_request), "%s", bssid);
  s_bssid_waiting = true;
  s_bssid_done = false;
  s_bssid_asked = millis();
  return true;
}

bool wifiRemoteBssidPending() { return s_bssid_waiting; }
bool wifiRemoteBssidDone() { return s_bssid_done; }
bool wifiRemoteBssidOk() { return s_bssid_ok; }
const char* wifiRemotePendingBssid() { return s_bssid_request; }

WifiRemoteTry wifiRemoteTryState() { return s_try; }
const char* wifiRemoteTrySsid() { return s_ssid; }
const char* wifiRemoteTryFrom() { return s_from; }

bool wifiRemoteBusy() { return s_try == WRT_TRYING || s_scan == WRS_RUNNING || s_bssid_waiting || wifiManagerSelectionPending(); }

static void startScan(uint32_t now) {
  // Beside the link, the way the setup screen scans: the radio is reset only
  // for a station that is down, see doWifiScan().
  if (!wifiManagerIsConnected()) wifiManagerPrepareScan();
  if (!wifiManagerStartScanAsync()) {
    logSD("WiFi: browser scan could not start");
    s_scan = WRS_FAILED;
    return;
  }
  s_scan = WRS_RUNNING;
  s_scan_start = now;
}

static void pollScan(uint32_t now) {
  const int n = wifiManagerScanPoll();
  if (n == -1 && now - s_scan_start < WR_SCAN_TIMEOUT_MS) return;
  if (n > 0 && !s_nets) s_nets = psramNew<WifiRemoteNets>();
  if (n > 0 && !s_aps) s_aps = psramNew<WifiRemoteAps>();
  s_ap_n = 0;
  if (n > 0 && s_aps) {
    for (int i = 0; i < n && s_ap_n < WIFI_REMOTE_AP_MAX; i++) {
      const String ssid = wifiManagerScannedSSID(i);
      const uint8_t* bssid = wifiManagerScannedBSSID(i);
      if (!ssid.length() || ssid.length() >= sizeof(s_aps->e[0].ssid) || !bssid) continue;
      WifiRemoteAccessPoint& ap = s_aps->e[s_ap_n++];
      snprintf(ap.ssid, sizeof(ap.ssid), "%s", ssid.c_str());
      wifiManagerBssidStr(bssid, ap.bssid, sizeof(ap.bssid));
      ap.rssi = wifiManagerScannedRSSI(i);
      ap.channel = wifiManagerScannedChannel(i);
    }
  }
  if (n > 0 && s_nets) {
    s_net_n = wifiManagerReadSorted(n, s_nets->e, WIFI_REMOTE_SCAN_MAX);
    s_scan = WRS_DONE;
    s_scan_generation++;
    return;
  }
  wifiManagerClearScan();
  s_net_n = 0;
  // None in range is an answer as well; a scan that failed or hung is not.
  s_scan = n == 0 ? WRS_DONE : WRS_FAILED;
  s_scan_generation++;
  if (n > 0) logSD("WiFi: no memory for the browser scan result");
  else if (n != 0) logSD("WiFi: browser scan failed or did not finish");
}

static void applyBssid() {
  if (!s_bssid_waiting) return;
  s_bssid_waiting = false;
  if (s_bssid_request[0] &&
      !wifiRemoteFindAccessPoint(wifiPreferredSsid(), s_bssid_request, nullptr, nullptr)) {
    logSD("WiFi BSSID: selected access point disappeared before the setting was applied");
    s_bssid_done = true;
    s_bssid_ok = false;
    return;
  }
  if (!saveWifiBssid(s_bssid_request)) {
    logSD("WiFi BSSID: failed to save the access point preference");
    s_bssid_done = true;
    s_bssid_ok = false;
    return;
  }
  char connected_ssid[WIFI_KNOWN_SSID_BYTES];
  wifiManagerCurrentSsid(connected_ssid, sizeof(connected_ssid));
  const bool on_preferred = wifiBssidReconnectPreferred(connected_ssid, wifiPreferredSsid());
  if (on_preferred) wifiManagerBegin(wifiPreferredSsid(), wifiPreferredPass());
  s_bssid_done = true;
  s_bssid_ok = true;
  logSDf("WiFi BSSID: saved %s for preferred network %s%s",
         s_bssid_request[0] ? s_bssid_request : "automatic AP selection", wifiPreferredSsid(),
         on_preferred ? "; reconnecting" : "; will use it when the preferred network returns");
}

static void startTry(uint32_t now) {
  logSDf("WiFi: browser asked for %s, trying it, %s stays until it is up",
         s_ssid, s_from[0] ? s_from : "-");
  // After a failed begin() the radio needs its reset, as in Improv.
  if (!wifiManagerIsConnected()) wifiManagerPrepareScan();
  s_try_ip = wifiManagerGotIpCount();
  wifiManagerBegin(s_ssid, s_pass);
  s_try = WRT_TRYING;
  s_try_start = now;
}

static void pollTry(uint32_t now) {
  static uint32_t last_check = 0;
  if (now - last_check < WR_CHECK_EVERY_MS) return;
  last_check = now;
  char on[WIFI_KNOWN_SSID_BYTES];
  wifiManagerCurrentSsid(on, sizeof(on));
  const WifiTryVerdict v =
      wifiTryVerdict(wifiManagerLinkUpSince(s_try_ip), on, s_ssid, now - s_try_start);
  if (v == WIFI_TRY_WAIT) return;
  if (v == WIFI_TRY_UP) {
    // Now the choice is stored, and becomes the preferred network.
    saveWifiCredentials(s_ssid, s_pass);
    logSDf("WiFi: on %s as the browser asked, IP %s", s_ssid,
           wifiManagerLocalIP().toString().c_str());
    s_try = WRT_UP;
  } else {
    logSDf("WiFi: %s did not come up in %lu s, back to %s", s_ssid,
           (unsigned long)(WIFI_TRY_GIVE_UP_MS / 1000UL), cfg_wifi_ssid);
    // Still on the old link when begin() gave up. Otherwise the attempt is
    // stopped and the reconnect watchdog takes the old network back up, as
    // after Improv. A begin() of the old one straight into the driver's
    // search for the new one left the station down for good (14.11.2026:
    // reason 36, no link in three minutes).
    if (strcmp(on, cfg_wifi_ssid) != 0) wifiManagerStopConnect();
    s_try = WRT_FAILED;
  }
  memset(s_pass, 0, sizeof(s_pass));
}

void wifiRemoteTick(bool radio_free) {
  const uint32_t now = millis();
  if (s_scan == WRS_RUNNING) pollScan(now);
  if (s_try == WRT_TRYING) pollTry(now);
  if (!radio_free) return;
  if (s_bssid_waiting) {
    if (now - s_bssid_asked >= WR_TRY_DELAY_MS) applyBssid();
    return;
  }
  if (wifiRemoteBusy()) return;
  // A try first: a scan the page asked for before it is moot once it begins.
  if (s_try == WRT_WAITING && now - s_try_asked >= WR_TRY_DELAY_MS) {
    if (s_scan == WRS_WAITING) s_scan = WRS_NONE;
    startTry(now);
    return;
  }
  if (s_scan == WRS_WAITING && s_try != WRT_WAITING) startScan(now);
}
