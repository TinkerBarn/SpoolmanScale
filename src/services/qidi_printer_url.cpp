#include "qidi_printer_url.h"

#include <cstdio>
#include <cstdint>
#include <strings.h>

namespace {
using View = std::string_view;
constexpr size_t DNS_LABEL_MAX = 63;
constexpr size_t IPV4_OCTETS = 4;

bool decimal(View value, unsigned limit, bool allowZero) {
  if (value.empty() || (value.size() > 1 && value.front() == '0')) return false;
  unsigned n = 0;
  for (char c : value) {
    if (c < '0' || c > '9') return false;
    n = n * 10 + c - '0';
    if (n > limit) return false;
  }
  return n || allowZero;
}

bool validHost(View host) {
  const bool numeric = host.find_first_not_of("0123456789.") == View::npos;
  size_t labels = 0;
  while (!host.empty()) {
    const size_t dot = host.find('.');
    const View part = host.substr(0, dot);
    if (part.empty() || part.size() > DNS_LABEL_MAX ||
        part.front() == '-' || part.back() == '-') return false;
    if (numeric && !decimal(part, UINT8_MAX, true)) return false;
    for (char c : part) {
      if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') &&
          !(c >= '0' && c <= '9') && c != '-') return false;
    }
    ++labels;
    if (dot == View::npos) return !numeric || labels == IPV4_OCTETS;
    host.remove_prefix(dot + 1);
  }
  return false;
}

bool stripScheme(View& text, View scheme) {
  if (text.size() < scheme.size() || strncasecmp(text.data(), scheme.data(), scheme.size())) return false;
  text.remove_prefix(scheme.size());
  return true;
}
}  // namespace

bool qidiPrinterUrl(View input, char (&url)[QIDI_PRINTER_URL_BYTES]) {
  constexpr View spaces = " \t\r\n";
  const size_t start = input.find_first_not_of(spaces);
  if (start == View::npos) return false;
  input = input.substr(start, input.find_last_not_of(spaces) - start + 1);
  if (input.size() > QIDI_PRINTER_ADDRESS_MAX) return false;
  const bool tls = stripScheme(input, "https://");
  if (!tls) stripScheme(input, "http://");
  const size_t slash = input.find('/');
  if (slash != View::npos && input.substr(slash) != "/" &&
      input.substr(slash) != QIDI_PRINTER_PATH) return false;
  const View authority = input.substr(0, slash);
  const size_t colon = authority.find(':');
  if (colon != View::npos && !decimal(authority.substr(colon + 1), UINT16_MAX, false)) return false;
  if (!validHost(authority.substr(0, colon))) return false;
  const int size = snprintf(url, sizeof(url), "%s%.*s%s", tls ? "https://" : "http://",
                            static_cast<int>(authority.size()), authority.data(), QIDI_PRINTER_PATH);
  return size > 0 && static_cast<size_t>(size) < sizeof(url);
}
