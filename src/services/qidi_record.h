#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "qidi_catalog.h"

constexpr uint8_t QIDI_RECORD_SECTOR = 1;
constexpr size_t QIDI_RECORD_BYTES = 16;
constexpr uint8_t QIDI_VENDOR_ID = 1;
constexpr uint8_t QIDI_MATERIAL_ID_MAX = 50;
constexpr uint8_t QIDI_COLOR_ID_MAX = 24;
constexpr char QIDI_DECODER[] = "QIDI";

// Tag profile fields describe the printer setup, separate from the spool.
inline bool qidiUsesInventoryMetadata(const char* decoder) {
  return decoder && !strcmp(decoder, QIDI_DECODER);
}

struct QidiRecord {
  uint8_t material;
  uint8_t color;
  uint8_t vendor;
};

enum class QidiRecordStatus : uint8_t { Blank, OtherData, Invalid, Decoded };

static_assert(sizeof(QidiRecord) == 3, "the QIDI payload has three ID bytes");

struct QidiWriteSelection {
  QidiModel model;
  QidiRecord record;
  uint32_t revision;
};

inline void qidiEncodeRecord(QidiRecord record, uint8_t (&block)[QIDI_RECORD_BYTES]) {
  for (auto& byte : block) byte = 0;
  block[0] = record.material;
  block[1] = record.color;
  block[2] = record.vendor;
}

inline QidiRecordStatus qidiDecodeRecord(const uint8_t (&block)[QIDI_RECORD_BYTES],
                                        QidiRecord& record) {
  record = {};
  for (size_t i = sizeof(QidiRecord); i < QIDI_RECORD_BYTES; ++i) {
    if (block[i]) return QidiRecordStatus::OtherData;
  }
  if (!(block[0] || block[1] || block[2])) return QidiRecordStatus::Blank;
  if (!block[0] || block[0] > QIDI_MATERIAL_ID_MAX ||
      !block[1] || block[1] > QIDI_COLOR_ID_MAX) return QidiRecordStatus::Invalid;
  record = {block[0], block[1], block[2]};
  return QidiRecordStatus::Decoded;
}

// Some original tags may carry private bytes after the three documented ID
// bytes. Read those as a QIDI candidate only after authenticating with the
// observed QIDI data key. The writer and factory-key recognition retain the
// strict zero-padding check above.
inline QidiRecordStatus qidiDecodeAuthenticatedRecord(
    const uint8_t (&block)[QIDI_RECORD_BYTES], QidiRecord& record) {
  record = {};
  if (!block[0] || !block[1] || block[0] > 50 || block[1] > 24) {
    return QidiRecordStatus::Invalid;
  }
  record = {block[0], block[1], block[2]};
  return QidiRecordStatus::Decoded;
}

struct QidiProposal {
  QidiRecord record;
  uint32_t revision;
  bool materialExact;
  bool colorExact;
};

bool qidiProfileValid(QidiModel model, QidiRecord record);
QidiProposal qidiSuggestProfile(QidiModel model, const char* material, const char* filamentName,
                                const char* colorHex, const char* colorName);
