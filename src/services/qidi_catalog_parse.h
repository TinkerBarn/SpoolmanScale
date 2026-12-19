#pragma once

#include "qidi_catalog.h"

constexpr size_t QIDI_CATALOG_MAX_ENTRIES = 160;
constexpr size_t QIDI_CATALOG_KIND_COUNT = 3;

struct QidiCatalogData {
  QidiCatalogEntry entries[QIDI_CATALOG_MAX_ENTRIES];
  uint16_t counts[QIDI_CATALOG_KIND_COUNT];
};

bool qidiCatalogParse(const char* cfg, size_t size, QidiCatalogData& out);
