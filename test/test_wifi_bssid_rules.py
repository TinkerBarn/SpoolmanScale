"""Compile and check BSSID parsing and the selected AP fallback policy."""
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).parents[1]
source = r"""
#include "services/wifi_bssid_rules.h"
#include <cassert>
#include <cstring>

int main() {
  uint8_t bytes[6] = {0};
  assert(wifiBssidParse("aa:BB:01:fe:00:9c", bytes));
  const uint8_t expected[] = {0xaa, 0xbb, 0x01, 0xfe, 0x00, 0x9c};
  assert(memcmp(bytes, expected, sizeof(expected)) == 0);
  assert(!wifiBssidParse(nullptr, bytes));
  assert(!wifiBssidParse("aa:BB:01:fe:00", bytes));
  assert(!wifiBssidParse("aa:BB:01:fe:00:9c:01", bytes));
  assert(!wifiBssidParse("ag:BB:01:fe:00:9c", bytes));
  assert(!wifiBssidParse("aa-BB-01-fe-00-9c", bytes));
  assert(!wifiBssidParse("aa:BB:01:fe:00:9c", nullptr));

  assert(wifiBssidScanAction(false, false) == WIFI_BSSID_SCAN_FAILED);
  assert(wifiBssidScanAction(false, true) == WIFI_BSSID_SCAN_FAILED);
  assert(wifiBssidScanAction(true, true) == WIFI_BSSID_PIN_ACCESS_POINT);
  assert(wifiBssidScanAction(true, false) == WIFI_BSSID_FALLBACK_TO_SSID);
  assert(wifiBssidSsidMatches("home", "home"));
  assert(!wifiBssidSsidMatches("guest", "home"));
  assert(wifiBssidReconnectPreferred("home", "home"));
  assert(!wifiBssidReconnectPreferred("guest", "home"));
  assert(!wifiBssidScanExpired(14999, 0));
  assert(wifiBssidScanExpired(15000, 0));
  assert(!wifiBssidScanExpired(14898, UINT32_MAX - 100));
  assert(wifiBssidScanExpired(14899, UINT32_MAX - 100));
  return 0;
}
"""

with tempfile.TemporaryDirectory() as tmp:
    cpp = Path(tmp) / "t.cpp"
    binary = Path(tmp) / "t"
    cpp.write_text(source, encoding="utf-8")
    subprocess.run(["c++", "-std=c++17", "-Wall", f"-I{root / 'src'}", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("wifi BSSID rules: ok")
