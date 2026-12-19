#pragma once

#include <stddef.h>
#include <stdint.h>

enum class QidiModel : uint8_t { Plus4, Q2, Max4 };
enum class QidiCatalogKind : uint8_t { Material, Color, Vendor };

struct QidiCatalogEntry {
  uint16_t id;
  uint16_t minTempC, maxTempC, boxMinTempC, boxMaxTempC;
  char name[48], type[32];
};

constexpr size_t QIDI_CFG_MAX_BYTES = 24 * 1024;

enum class QidiCatalogImport : uint8_t { Ok, Invalid, StorageError };

QidiCatalogImport qidiCatalogImport(QidiModel model, const char* cfg, size_t size);
QidiCatalogImport qidiCatalogReset(QidiModel model);
uint32_t qidiCatalogImportedAt(QidiModel model);
bool qidiCatalogUsingFactory(QidiModel model);
bool qidiCatalogLookup(QidiModel model, QidiCatalogKind kind, uint16_t id, QidiCatalogEntry& out);
uint32_t qidiCatalogRevision(QidiModel model);
uint16_t qidiCatalogCount(QidiModel model, QidiCatalogKind kind);
bool qidiCatalogAt(QidiModel model, QidiCatalogKind kind, uint16_t index, QidiCatalogEntry& out);
