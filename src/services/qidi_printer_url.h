#pragma once

#include <string_view>

constexpr size_t QIDI_PRINTER_ADDRESS_MAX = 200;
constexpr char QIDI_PRINTER_PATH[] = "/server/files/config/officiall_filas_list.cfg";
constexpr size_t QIDI_PRINTER_URL_BYTES =
    QIDI_PRINTER_ADDRESS_MAX + sizeof("https://") - 1 + sizeof(QIDI_PRINTER_PATH);

// Accept the printer origin or the exact Moonraker file URL.
bool qidiPrinterUrl(std::string_view input, char (&url)[QIDI_PRINTER_URL_BYTES]);
