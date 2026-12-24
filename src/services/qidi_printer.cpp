#include "qidi_printer.h"

#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>

#include "hardware/sd_logger.h"
#include "qidi_catalog_parse.h"

namespace {
using Result = QidiPrinterResult;
constexpr int NETWORK_TIMEOUT_MS = 5000;
constexpr uint32_t BODY_TIMEOUT_MS = 12000;
constexpr size_t READ_CHUNK_BYTES = 1024;
constexpr int HTTP_OK = 200;

struct Transfer {
  char* data = nullptr;
  size_t size = 0;
  Result status = Result::NetworkError;
};

Transfer transfer;
Result lastResult = Result::NetworkError;

Result readBody(esp_http_client_handle_t client, Transfer& file) {
  const int64_t length = esp_http_client_fetch_headers(client);
  const int status = esp_http_client_get_status_code(client);
  if (length < 0 || status != HTTP_OK) {
    logSDf("QIDI printer: CFG response failed, HTTP=%d headers=%ld", status, (long)length);
    return Result::NetworkError;
  }
  if (length > (int64_t)QIDI_CFG_MAX_BYTES) return Result::TooLarge;
  // One extra byte detects an oversized chunked response at the exact limit.
  file.data = static_cast<char*>(heap_caps_malloc(QIDI_CFG_MAX_BYTES + 1, MALLOC_CAP_SPIRAM));
  if (!file.data) return Result::StorageError;
  const uint32_t started = millis();
  while (millis() - started < BODY_TIMEOUT_MS) {
    const size_t left = QIDI_CFG_MAX_BYTES + 1 - file.size;
    const int count = esp_http_client_read(client, file.data + file.size,
                                           left < READ_CHUNK_BYTES ? left : READ_CHUNK_BYTES);
    if (count < 0) break;
    file.size += count;
    if (file.size > QIDI_CFG_MAX_BYTES) return Result::TooLarge;
    if (length > 0 && file.size == (size_t)length) return Result::Ok;
    if (!count) {
      if (!length && esp_http_client_is_complete_data_received(client)) return Result::Ok;
      break;
    }
  }
  logSDf("QIDI printer: incomplete CFG, received=%u expected=%ld", (unsigned)file.size, (long)length);
  return Result::NetworkError;
}

Result download(const char* url, Transfer& file) {
  esp_http_client_config_t config{};
  config.url = url;
  config.timeout_ms = NETWORK_TIMEOUT_MS;
  config.disable_auto_redirect = true;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  const auto client = esp_http_client_init(&config);
  if (!client) {
    logSD("QIDI printer: HTTP client initialization failed");
    return Result::NetworkError;
  }
  const esp_err_t error = esp_http_client_open(client, 0);
  Result result = Result::NetworkError;
  if (error == ESP_OK) result = readBody(client, file);
  else logSDf("QIDI printer: connection failed, error=%s", esp_err_to_name(error));
  esp_http_client_cleanup(client);
  return result;
}

Result apply(const Transfer& file, bool install) {
  if (file.status != Result::Ok) return file.status;
  if (install) {
    const auto status = qidiCatalogImport(QidiModel::Plus4, file.data, file.size);
    if (status == QidiCatalogImport::StorageError) return Result::StorageError;
    return status == QidiCatalogImport::Ok ? Result::Ok : Result::Invalid;
  }
  // The parsed table alone is 14,406 bytes on a 16 KiB loop stack.
  auto* table = static_cast<QidiCatalogData*>(heap_caps_malloc(sizeof(QidiCatalogData), MALLOC_CAP_SPIRAM));
  if (!table) return Result::StorageError;
  const bool valid = qidiCatalogParse(file.data, file.size, *table);
  heap_caps_free(table);
  return valid ? Result::Ok : Result::Invalid;
}
}  // namespace

bool qidiPrinterFetch(const char* url) {
  transfer.status = download(url, transfer);
  return transfer.status == Result::Ok;
}

void qidiPrinterFinish(bool install) {
  lastResult = apply(transfer, install);
  logSDf("QIDI printer: %s bytes=%u result=%u", install ? "import" : "test",
         (unsigned)transfer.size, (unsigned)lastResult);
  heap_caps_free(transfer.data);
  transfer = {};
}

QidiPrinterResult qidiPrinterResult() { return lastResult; }
