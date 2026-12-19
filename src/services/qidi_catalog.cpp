#include "qidi_catalog.h"

#include <ctime>
#include <mutex>

#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>

#include "hardware/sd_logger.h"
#include "data_layout.h"
#include "qidi_catalog_parse.h"


namespace {
constexpr size_t MODEL_COUNT = 3;
constexpr size_t SLOTS_PER_MODEL = 2;
constexpr size_t STORE_OFFSET = DATA_QIDI_CATALOG_OFFSET;
constexpr size_t STORE_END = STORE_OFFSET + DATA_QIDI_CATALOG_BYTES;
constexpr size_t SLOT_BYTES = DATA_QIDI_CATALOG_BYTES / (MODEL_COUNT * SLOTS_PER_MODEL);
constexpr time_t FIRST_VALID_IMPORT_TIME = 1704067200;  // 2024-01-01 UTC
constexpr uint32_t MAGIC = 0x49444951;
constexpr uint16_t VERSION = 1;
constexpr uint16_t FLAG_FACTORY = 1;
constexpr size_t VERIFY_CHUNK_BYTES = 512;

struct Header {
  uint32_t magic;
  uint32_t generation;
  uint32_t importedAt;
  uint16_t version;
  uint16_t flags;
  uint16_t counts[QIDI_CATALOG_KIND_COUNT];
  uint32_t crc;
};

struct ModelStore {
  const esp_partition_t* partition = nullptr;
  Header header = {};
  uint8_t slot = 0;
  bool scanned = false;
  bool loaded = false;
};

static_assert(sizeof(Header) == 28, "QIDI catalog flash header layout");
static_assert(sizeof(QidiCatalogEntry) == 90, "QIDI catalog flash record layout");
static_assert(sizeof(Header) + sizeof(QidiCatalogData::entries) <= SLOT_BYTES,
              "QIDI catalog must fit a flash slot");
static_assert(DATA_ON_SECTOR(SLOT_BYTES), "QIDI catalog starts on an erase boundary");

#include "qidi_plus4_catalog.inc"

static_assert(sizeof(factoryCounts) / sizeof(*factoryCounts) == QIDI_CATALOG_KIND_COUNT,
              "the factory catalog includes all groups");

ModelStore stores[MODEL_COUNT];
std::mutex storeMutex;

size_t slotOffset(size_t model, uint8_t slot) {
  return STORE_OFFSET + (model * SLOTS_PER_MODEL + slot) * SLOT_BYTES;
}

size_t entryCount(const Header& h) {
  return h.counts[0] + h.counts[1] + h.counts[2];
}

uint32_t headerCrc(const Header& h) {
  return esp_rom_crc32_le(0, reinterpret_cast<const uint8_t*>(&h), offsetof(Header, crc));
}

enum class SlotResult { Valid, Invalid, ReadError };

SlotResult verifyBody(const esp_partition_t* part, size_t offset, const Header& h) {
  uint8_t chunk[VERIFY_CHUNK_BYTES];
  size_t left = entryCount(h) * sizeof(QidiCatalogEntry);
  offset += sizeof(h);
  uint32_t crc = headerCrc(h);
  while (left) {
    const size_t size = left < sizeof(chunk) ? left : sizeof(chunk);
    if (esp_partition_read(part, offset, chunk, size) != ESP_OK) return SlotResult::ReadError;
    crc = esp_rom_crc32_le(crc, chunk, size);
    left -= size;
    offset += size;
  }
  return crc == h.crc ? SlotResult::Valid : SlotResult::Invalid;
}

SlotResult loadSlot(const esp_partition_t* part, size_t offset, Header& h) {
  if (esp_partition_read(part, offset, &h, sizeof(h)) != ESP_OK) return SlotResult::ReadError;
  if (h.magic != MAGIC || h.version != VERSION || !h.generation ||
      entryCount(h) > QIDI_CATALOG_MAX_ENTRIES) return SlotResult::Invalid;
  if (h.flags == FLAG_FACTORY) {
    if (entryCount(h) || h.importedAt) return SlotResult::Invalid;
  } else if (h.flags || !h.counts[0] || !h.counts[1] || !h.counts[2]) {
    return SlotResult::Invalid;
  }
  return verifyBody(part, offset, h);
}

ModelStore* modelStore(QidiModel model) {
  const size_t index = static_cast<size_t>(model);
  if (index >= MODEL_COUNT) return nullptr;
  auto& store = stores[index];
  if (store.scanned) return &store;

  ModelStore next;
  next.partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                            ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (next.partition && next.partition->size < STORE_END) next.partition = nullptr;
  for (uint8_t slot = 0; next.partition && slot < SLOTS_PER_MODEL; ++slot) {
    Header h;
    const auto status = loadSlot(next.partition, slotOffset(index, slot), h);
    if (status == SlotResult::ReadError) {
      logSDf("QIDI catalog: model %u slot %u read failed", (unsigned)index, (unsigned)slot);
      return &store;
    }
    if (status != SlotResult::Valid) continue;
    if (next.loaded && static_cast<int32_t>(h.generation - next.header.generation) <= 0) continue;
    next.header = h;
    next.slot = slot;
    next.loaded = true;
  }
  next.scanned = true;
  store = next;
  return &store;
}

bool saveCatalog(QidiModel model, ModelStore& store, const QidiCatalogData* data) {
  Header h = {};
  h.magic = MAGIC;
  h.generation = store.loaded ? store.header.generation + 1 : 2;
  h.version = VERSION;
  h.flags = data ? 0 : FLAG_FACTORY;
  if (!h.generation) ++h.generation;
  if (data) {
    const time_t now = time(nullptr);
    if (now >= FIRST_VALID_IMPORT_TIME && static_cast<uint64_t>(now) <= UINT32_MAX)
      h.importedAt = static_cast<uint32_t>(now);
    for (size_t i = 0; i < QIDI_CATALOG_KIND_COUNT; ++i) h.counts[i] = data->counts[i];
  }
  const auto* body = data ? reinterpret_cast<const uint8_t*>(data->entries) : nullptr;
  const size_t bodyBytes = entryCount(h) * sizeof(QidiCatalogEntry);
  h.crc = bodyBytes ? esp_rom_crc32_le(headerCrc(h), body, bodyBytes) : headerCrc(h);

  const uint8_t next = store.loaded ? 1 - store.slot : 0;
  const size_t offset = slotOffset(static_cast<size_t>(model), next);
  const auto* part = store.partition;
  if (esp_partition_erase_range(part, offset, SLOT_BYTES) != ESP_OK ||
      (bodyBytes && esp_partition_write(part, offset + sizeof(h), body, bodyBytes) != ESP_OK) ||
      verifyBody(part, offset, h) != SlotResult::Valid) return false;

  Header verified = {};
  if (esp_partition_write(part, offset, &h, sizeof(h)) != ESP_OK ||
      esp_partition_read(part, offset, &verified, sizeof(verified)) != ESP_OK ||
      verified.crc != h.crc || headerCrc(verified) != headerCrc(h)) {
    if (esp_partition_erase_range(part, offset, SLOT_BYTES) != ESP_OK)
      logSD("QIDI catalog: could not erase unverified upload");
    return false;
  }
  store.header = h;
  store.slot = next;
  store.loaded = true;
  return true;
}

bool usesUpload(const ModelStore& store) {
  return store.loaded && store.header.flags != FLAG_FACTORY;
}

uint16_t activeCount(QidiModel model, const ModelStore& store, size_t group) {
  if (!store.scanned || group >= QIDI_CATALOG_KIND_COUNT) return 0;
  if (usesUpload(store)) return store.header.counts[group];
  return model == QidiModel::Plus4 ? factoryCounts[group] : 0;
}

bool readEntry(QidiModel model, QidiCatalogKind kind, uint16_t index, QidiCatalogEntry& out) {
  const auto* store = modelStore(model);
  const size_t group = static_cast<size_t>(kind);
  if (!store || index >= activeCount(model, *store, group)) return false;
  for (size_t i = 0; i < group; ++i) index += activeCount(model, *store, i);
  if (!usesUpload(*store)) {
    out = factoryEntries[index];
    return true;
  }
  size_t offset = slotOffset(static_cast<size_t>(model), store->slot) + sizeof(Header);
  offset += index * sizeof(out);
  if (esp_partition_read(store->partition, offset, &out, sizeof(out)) == ESP_OK) return true;
  logSD("QIDI catalog: failed to read entry from flash");
  return false;
}
}  // namespace

QidiCatalogImport qidiCatalogImport(QidiModel model, const char* cfg, size_t size) {
  if (static_cast<size_t>(model) >= MODEL_COUNT || !cfg || !size ||
      size > QIDI_CFG_MAX_BYTES) return QidiCatalogImport::Invalid;
  auto* data = static_cast<QidiCatalogData*>(heap_caps_malloc(sizeof(QidiCatalogData), MALLOC_CAP_SPIRAM));
  if (!data) {
    logSD("QIDI catalog: could not allocate parser output");
    return QidiCatalogImport::StorageError;
  }

  const bool valid = qidiCatalogParse(cfg, size, *data);
  bool saved = false;
  if (valid) {
    std::lock_guard<std::mutex> guard(storeMutex);
    auto& store = *modelStore(model);
    saved = store.scanned && store.partition && saveCatalog(model, store, data);
  }
  heap_caps_free(data);
  if (!valid) {
    logSD("QIDI catalog: rejected invalid configuration");
    return QidiCatalogImport::Invalid;
  }
  logSDf("QIDI catalog: model %u, %s", static_cast<unsigned>(model),
         saved ? "saved to flash" : "flash write failed");
  return saved ? QidiCatalogImport::Ok : QidiCatalogImport::StorageError;
}

QidiCatalogImport qidiCatalogReset(QidiModel model) {
  if (model != QidiModel::Plus4) return QidiCatalogImport::Invalid;
  std::lock_guard<std::mutex> guard(storeMutex);
  auto& store = *modelStore(model);
  if (!store.scanned) return QidiCatalogImport::StorageError;
  if (!usesUpload(store)) return QidiCatalogImport::Ok;
  if (saveCatalog(model, store, nullptr)) return QidiCatalogImport::Ok;
  logSD("QIDI catalog: could not restore initial catalog");
  return QidiCatalogImport::StorageError;
}

uint32_t qidiCatalogRevision(QidiModel model) {
  std::lock_guard<std::mutex> guard(storeMutex);
  const auto* store = modelStore(model);
  if (!store || !store->scanned) return 0;
  return store->loaded ? store->header.generation : (model == QidiModel::Plus4 ? 1 : 0);
}

uint32_t qidiCatalogImportedAt(QidiModel model) {
  std::lock_guard<std::mutex> guard(storeMutex);
  const auto* store = modelStore(model);
  return store && usesUpload(*store) ? store->header.importedAt : 0;
}

bool qidiCatalogUsingFactory(QidiModel model) {
  std::lock_guard<std::mutex> guard(storeMutex);
  const auto* store = modelStore(model);
  return model == QidiModel::Plus4 && store && store->scanned && !usesUpload(*store);
}

uint16_t qidiCatalogCount(QidiModel model, QidiCatalogKind kind) {
  std::lock_guard<std::mutex> guard(storeMutex);
  const auto* store = modelStore(model);
  return store ? activeCount(model, *store, static_cast<size_t>(kind)) : 0;
}

bool qidiCatalogAt(QidiModel model, QidiCatalogKind kind, uint16_t index, QidiCatalogEntry& out) {
  std::lock_guard<std::mutex> guard(storeMutex);
  return readEntry(model, kind, index, out);
}

bool qidiCatalogLookup(QidiModel model, QidiCatalogKind kind, uint16_t id, QidiCatalogEntry& out) {
  std::lock_guard<std::mutex> guard(storeMutex);
  const auto* store = modelStore(model);
  if (!store) return false;
  uint16_t start = 0;
  uint16_t end = activeCount(model, *store, static_cast<size_t>(kind));
  while (start < end) {
    const uint16_t middle = start + (end - start) / 2;
    if (!readEntry(model, kind, middle, out)) return false;
    if (id == out.id) return true;
    if (id < out.id) end = middle;
    else start = middle + 1;
  }
  return false;
}
