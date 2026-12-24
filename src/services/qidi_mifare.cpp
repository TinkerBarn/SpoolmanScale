#include "qidi_mifare.h"

#include <ctype.h>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/app_state.h"
#include "hardware/nfc.h"
#include "hardware/sd_logger.h"

namespace {
constexpr uint8_t BLOCK = 4;
constexpr size_t UID_BYTES = 4;
constexpr size_t UID_HEX_STRIDE = 3;
constexpr size_t UID_STRING_LENGTH = UID_BYTES * UID_HEX_STRIDE - 1;
constexpr QidiModel MODEL = QidiModel::Plus4;
constexpr uint8_t FACTORY_KEY[MIFARE_KEY_BYTES] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
// The NFC Forum data key used by the BoxRFID reader. Read only.
std::mutex observedMutex;
char observedUid[UID_STRING_LENGTH + 1];
QidiWriteSelection observedSelection;
uint8_t observedBlock[MIFARE_BLOCK_BYTES];
bool observedProtectedKey = false;
char probeUid[UID_STRING_LENGTH + 1];
uint8_t probeBlock[MIFARE_BLOCK_BYTES];
bool probeBlockValid = false;
bool probeAuthenticated = false;
bool probeAttempted = false;
bool probeRefused = false;
uint8_t probeAuthStatus = NFC_AUTH_STATUS_NONE;
char blankUid[UID_STRING_LENGTH + 1];
bool blankProtectedKey = false;
char lastAuthFailureUid[UID_STRING_LENGTH + 1];
uint8_t lastAuthFailureStatus = NFC_AUTH_STATUS_NONE;
bool lastAuthFailureRefused = false;

bool shouldLogAuthFailure(const char* uid, bool refused, uint8_t status) {
  if (strcmp(lastAuthFailureUid, uid) == 0 && lastAuthFailureRefused == refused &&
      lastAuthFailureStatus == status) return false;
  snprintf(lastAuthFailureUid, sizeof(lastAuthFailureUid), "%s", uid);
  lastAuthFailureRefused = refused;
  lastAuthFailureStatus = status;
  return true;
}

void clearTagData(const uint8_t uid[4], const char* uidStr) {
  memset(&g_tag, 0, sizeof(g_tag));
  memcpy(g_tag.uid, uid, 4);
  snprintf(g_tag.uid_str, sizeof(g_tag.uid_str), "%s", uidStr);
  snprintf(g_tag.tray_uuid, sizeof(g_tag.tray_uuid), "%s", uidStr);
  g_tag_ready = false;
}

void forgetObservationLocked(const char* uid) {
  if (!uid || !*uid) return;
  if (!strcmp(observedUid, uid)) observedUid[0] = '\0';
  if (!strcmp(blankUid, uid)) blankUid[0] = '\0';
}

void rememberProbe(const char* uid, const uint8_t* block, bool authenticated,
                   bool refused, uint8_t authStatus) {
  std::lock_guard<std::mutex> guard(observedMutex);
  snprintf(probeUid, sizeof(probeUid), "%s", uid ? uid : "");
  probeAttempted = true;
  probeAuthenticated = authenticated;
  probeRefused = refused;
  probeAuthStatus = authStatus;
  probeBlockValid = block != nullptr;
  if (block) memcpy(probeBlock, block, sizeof(probeBlock));
  else memset(probeBlock, 0, sizeof(probeBlock));
}

constexpr uint8_t NFC_DATA_KEY[MIFARE_KEY_BYTES] = {0xd3, 0xf7, 0xd3, 0xf7, 0xd3, 0xf7};

bool factoryKey(const uint8_t[4], uint8_t key[MIFARE_KEY_BYTES]) {
  memcpy(key, FACTORY_KEY, sizeof(FACTORY_KEY));
  return true;
}

bool dataKey(const uint8_t[4], uint8_t key[MIFARE_KEY_BYTES]) {
  memcpy(key, NFC_DATA_KEY, sizeof(NFC_DATA_KEY));
  return true;
}

bool ownRecord(const uint8_t blocks[MIFARE_DATA_BLOCKS_MAX][MIFARE_BLOCK_BYTES]) {
  QidiRecord record;
  const auto status = qidiDecodeRecord(blocks[0], record);
  return status == QidiRecordStatus::Blank ||
         (status == QidiRecordStatus::Decoded && qidiProfileValid(MODEL, record));
}

bool readForumBlock(const uint8_t uid[4], const char* uid_str,
                    uint8_t (&block)[MIFARE_BLOCK_BYTES], bool& protectedKey) {
  const uint8_t* keys[] = {NFC_DATA_KEY, FACTORY_KEY};
  const char* keyNames[] = {"QIDI", "factory"};
  uint8_t authStatus = NFC_AUTH_STATUS_NONE;
  bool refused = false;
  for (size_t attempt = 0; attempt < 2; ++attempt) {
    if (attempt > 0) {
      bool silent = false;
      if (!mifareWakeCard(uid, uid_str, &silent) || silent) break;
    }
    const bool opened = nfcAuthMifareBlock(BLOCK, keys[attempt], uid, NFC_KEY_A);
    authStatus = nfcLastAuthStatus();
    refused = !opened && nfcLastSectorRefusedByCard();
    if (!opened) continue;

    const bool read = nfcReadMifareBlock(BLOCK, block);
    protectedKey = attempt == 0;
    rememberProbe(uid_str, read ? block : nullptr, true, false, NFC_AUTH_STATUS_NONE);
    bool silent = false;
    mifareWakeCard(uid, uid_str, &silent);
    if (!read) logSDf("QIDI: %s authenticated with %s key but block 4 was unreadable",
                      uid_str, keyNames[attempt]);
    lastAuthFailureUid[0] = '\0';
    return read;
  }

  rememberProbe(uid_str, nullptr, false, refused, authStatus);
  if (shouldLogAuthFailure(uid_str, refused, authStatus))
    logSDf("QIDI: %s block 4 auth failed for QIDI and factory keys (%s, status=0x%02X)",
           uid_str, refused ? "refused" : "no answer", authStatus);
  return false;
}

void fillTag(const uint8_t uid[4], const char* uid_str, QidiRecord record) {
  memset(&g_tag, 0, sizeof(g_tag));
  memcpy(g_tag.uid, uid, 4);
  snprintf(g_tag.uid_str, sizeof(g_tag.uid_str), "%s", uid_str);
  snprintf(g_tag.tray_uuid, sizeof(g_tag.tray_uuid), "%s", uid_str);
  snprintf(g_tag.decoder, sizeof(g_tag.decoder), "%s", QIDI_DECODER);
  snprintf(g_tag.material_id, sizeof(g_tag.material_id), "%u", (unsigned)record.material);

  QidiCatalogEntry entry;
  if (qidiCatalogLookup(MODEL, QidiCatalogKind::Material, record.material, entry)) {
    snprintf(g_tag.detailed_filament, sizeof(g_tag.detailed_filament), "%s", entry.name);
    snprintf(g_tag.material, sizeof(g_tag.material), "%s", entry.name);
    snprintf(g_tag.filament_type, sizeof(g_tag.filament_type), "%s", entry.type);
    g_tag.temp_min = entry.minTempC;
    g_tag.temp_max = entry.maxTempC;
  }
  if (qidiCatalogLookup(MODEL, QidiCatalogKind::Color, record.color, entry)) {
    snprintf(g_tag.color_hex, sizeof(g_tag.color_hex), "%s", entry.name);
    if (spoolColorParse(g_tag.color_hex, &g_tag.color)) g_tag.color_count = 1;
  }
  if (qidiCatalogLookup(MODEL, QidiCatalogKind::Vendor, record.vendor, entry))
    snprintf(g_tag.vendor, sizeof(g_tag.vendor), "%s", entry.name);
  logSDf("QIDI: %s material=%u color=%u vendor=%u", uid_str, (unsigned)record.material,
         (unsigned)record.color, (unsigned)record.vendor);
}
}

MifareWriteJob qidiMifareJob(QidiRecord record, bool protectedKey) {
  MifareWriteJob job = {};
  job.label = "QIDI";
  job.sector = QIDI_RECORD_SECTOR;
  job.data_blocks = 1;
  job.own_key = protectedKey ? dataKey : factoryKey;
  job.is_own_record = ownRecord;
  job.factory_only = !protectedKey;
  job.family = TAG_FAMILY_UNKNOWN;
  qidiEncodeRecord(record, job.data[0]);
  return job;
}

bool qidiMifareUidBytes(const char* uid, uint8_t (&bytes)[4]) {
  if (!uid || strlen(uid) != UID_STRING_LENGTH) return false;
  for (size_t i = 0; i < sizeof(bytes); ++i) {
    const char* pair = uid + UID_HEX_STRIDE * i;
    if (!isxdigit(static_cast<unsigned char>(pair[0])) ||
        !isxdigit(static_cast<unsigned char>(pair[1])) ||
        (i + 1 < sizeof(bytes) && pair[2] != ':')) return false;
    const char hex[] = {pair[0], pair[1], '\0'};
    bytes[i] = static_cast<uint8_t>(strtoul(hex, nullptr, 16));
  }
  return true;
}

bool qidiReadMifare(const uint8_t uid[4], const char* uid_str, int& factory) {
  (void)factory;  // BoxRFID tries both QIDI keys directly against block 4.
  qidiMifareForget(uid_str);
  clearTagData(uid, uid_str);
  uint8_t blocks[MIFARE_DATA_BLOCKS_MAX][MIFARE_BLOCK_BYTES];
  bool protectedRead = false;
  if (!readForumBlock(uid, uid_str, blocks[0], protectedRead)) return false;
  QidiRecord record;
  const auto plainStatus = qidiDecodeRecord(blocks[0], record);
  if (plainStatus == QidiRecordStatus::Blank) {
    qidiMifareMarkBlank(uid_str, protectedRead);
    logSDf("QIDI: %s block 4 is blank and writable", uid_str);
    return false;
  }
  const auto decoded = protectedRead ? qidiDecodeAuthenticatedRecord(blocks[0], record)
                                     : plainStatus;
  if (decoded != QidiRecordStatus::Decoded) {
    logSDf("QIDI: %s block 4 is not a record (status=%u)", uid_str, (unsigned)decoded);
    clearTagData(uid, uid_str);
    return false;
  }
  // A factory key is used by many plain MIFARE applications. Require a known
  // profile before interpreting its data as QIDI.
  if (!qidiProfileValid(MODEL, record) && (!protectedRead || record.vendor != QIDI_VENDOR_ID)) {
    logSDf("QIDI: %s profile IDs are not in the active Plus 4 catalog (material=%u color=%u vendor=%u)",
           uid_str, (unsigned)record.material, (unsigned)record.color, (unsigned)record.vendor);
    clearTagData(uid, uid_str);
    return false;
  }
  const uint32_t revision = qidiCatalogRevision(MODEL);
  fillTag(uid, uid_str, record);
  if (revision != qidiCatalogRevision(MODEL)) {
    memset(&g_tag, 0, sizeof(g_tag));
    memcpy(g_tag.uid, uid, 4);
    snprintf(g_tag.uid_str, sizeof(g_tag.uid_str), "%s", uid_str);
    return false;
  }
  std::lock_guard<std::mutex> guard(observedMutex);
  snprintf(observedUid, sizeof(observedUid), "%s", uid_str);
  observedSelection = {MODEL, record, revision};
  memcpy(observedBlock, blocks[0], sizeof(observedBlock));
  observedProtectedKey = protectedRead;
  g_tag_ready = true;
  return true;
}

bool qidiMifareSnapshot(const char* uid, QidiWriteSelection& out) {
  std::lock_guard<std::mutex> guard(observedMutex);
  if (!uid || !*uid || strcmp(observedUid, uid)) return false;
  out = observedSelection;
  return true;
}

bool qidiMifareRawBlockSnapshot(const char* uid, uint8_t (&block)[MIFARE_BLOCK_BYTES],
                                bool& protectedKey) {
  std::lock_guard<std::mutex> guard(observedMutex);
  if (!uid || !*uid || strcmp(observedUid, uid)) return false;
  memcpy(block, observedBlock, sizeof(observedBlock));
  protectedKey = observedProtectedKey;
  return true;
}

bool qidiMifareProbeSnapshot(const char* uid, QidiMifareProbe& probe) {
  std::lock_guard<std::mutex> guard(observedMutex);
  if (!uid || !*uid || strcmp(probeUid, uid) || !probeAttempted) return false;
  if (probeBlockValid) memcpy(probe.block, probeBlock, sizeof(probeBlock));
  else memset(probe.block, 0, sizeof(probe.block));
  probe.authenticated = probeAuthenticated;
  probe.blockRead = probeBlockValid;
  probe.refused = probeRefused;
  probe.authStatus = probeAuthStatus;
  return true;
}

bool qidiMifareUsesProtectedKey(const char* uid) {
  std::lock_guard<std::mutex> guard(observedMutex);
  return uid && *uid && !strcmp(observedUid, uid) && observedProtectedKey;
}

bool qidiMifareSelection(const char* uid, QidiWriteSelection& out) {
  return qidiMifareSnapshot(uid, out);
}

bool qidiMifareBlankSnapshot(const char* uid, bool& protectedKey) {
  std::lock_guard<std::mutex> guard(observedMutex);
  if (!uid || !*uid || strcmp(blankUid, uid)) return false;
  protectedKey = blankProtectedKey;
  return true;
}

void qidiMifareForget(const char* uid) {
  uint8_t bytes[4];
  if (qidiMifareUidBytes(uid, bytes)) clearTagData(bytes, uid);
  std::lock_guard<std::mutex> guard(observedMutex);
  forgetObservationLocked(uid);
}

void qidiMifareMarkBlank(const char* uid, bool protectedKey) {
  uint8_t bytes[4];
  if (!qidiMifareUidBytes(uid, bytes)) return;
  clearTagData(bytes, uid);
  std::lock_guard<std::mutex> guard(observedMutex);
  forgetObservationLocked(uid);
  snprintf(blankUid, sizeof(blankUid), "%s", uid);
  blankProtectedKey = protectedKey;
  memset(observedBlock, 0, sizeof(observedBlock));
}
