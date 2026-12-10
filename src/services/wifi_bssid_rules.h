#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

constexpr size_t WIFI_BSSID_BYTES = 6;
constexpr size_t WIFI_BSSID_TEXT_LENGTH = 17;
constexpr size_t WIFI_BSSID_TEXT_BYTES = WIFI_BSSID_TEXT_LENGTH + 1;
constexpr size_t WIFI_BSSID_OCTET_TEXT_BYTES = 3;
constexpr uint32_t WIFI_BSSID_SCAN_TIMEOUT_MS = 15000UL;

inline bool wifiBssidSsidMatches(const char* access_point_ssid, const char* preferred_ssid) {
  return access_point_ssid && preferred_ssid && preferred_ssid[0] &&
         strcmp(access_point_ssid, preferred_ssid) == 0;
}

inline bool wifiBssidReconnectPreferred(const char* connected_ssid,
                                        const char* preferred_ssid) {
  return wifiBssidSsidMatches(connected_ssid, preferred_ssid);
}

inline bool wifiBssidScanExpired(uint32_t now_ms, uint32_t started_ms) {
  return now_ms - started_ms >= WIFI_BSSID_SCAN_TIMEOUT_MS;
}

enum WifiBssidScanAction : uint8_t {
  WIFI_BSSID_SCAN_FAILED,
  WIFI_BSSID_PIN_ACCESS_POINT,
  WIFI_BSSID_FALLBACK_TO_SSID
};

inline int wifiBssidHexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline bool wifiBssidParse(const char* text, uint8_t out[WIFI_BSSID_BYTES]) {
  if (!text || !out || strlen(text) != WIFI_BSSID_TEXT_LENGTH) return false;
  uint8_t parsed[WIFI_BSSID_BYTES];
  for (size_t i = 0; i < WIFI_BSSID_BYTES; i++) {
    const size_t at = i * WIFI_BSSID_OCTET_TEXT_BYTES;
    const int high = wifiBssidHexValue(text[at]);
    const int low = wifiBssidHexValue(text[at + 1]);
    if (high < 0 || low < 0 ||
        (i < WIFI_BSSID_BYTES - 1 && text[at + 2] != ':')) return false;
    parsed[i] = (uint8_t)((high << 4) | low);
  }
  memcpy(out, parsed, sizeof(parsed));
  return true;
}

inline WifiBssidScanAction wifiBssidScanAction(bool scan_succeeded, bool target_visible) {
  if (!scan_succeeded) return WIFI_BSSID_SCAN_FAILED;
  return target_visible ? WIFI_BSSID_PIN_ACCESS_POINT : WIFI_BSSID_FALLBACK_TO_SSID;
}
