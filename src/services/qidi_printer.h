#pragma once

#include <stdint.h>

enum class QidiPrinterResult : uint8_t { Ok, NetworkError, TooLarge, Invalid, StorageError };

// One transfer in the shared web job slot. Only the worker touches its
// buffer until WJS_DONE. The loop then validates or imports it and frees it.
bool qidiPrinterFetch(const char* url);
void qidiPrinterFinish(bool install);
QidiPrinterResult qidiPrinterResult();
