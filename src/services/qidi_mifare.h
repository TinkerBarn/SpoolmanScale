#pragma once

#include "mifare_write.h"
#include "qidi_record.h"

MifareWriteJob qidiMifareJob(QidiRecord record, bool protectedKey = false);
bool qidiMifareUidBytes(const char* uid, uint8_t (&bytes)[4]);
// Loop task only, after probes for known families have had their chance.
bool qidiReadMifare(const uint8_t uid[4], const char* uid_str, int& factory);
bool qidiMifareSnapshot(const char* uid, QidiWriteSelection& out);
bool qidiMifareRawBlockSnapshot(const char* uid, uint8_t (&block)[MIFARE_BLOCK_BYTES],
                                bool& protectedKey);
struct QidiMifareProbe {
  uint8_t block[MIFARE_BLOCK_BYTES];
  uint8_t authStatus;
  bool authenticated;
  bool blockRead;
  bool refused;
};
bool qidiMifareProbeSnapshot(const char* uid, QidiMifareProbe& probe);
bool qidiMifareUsesProtectedKey(const char* uid);
bool qidiMifareSelection(const char* uid, QidiWriteSelection& out);
bool qidiMifareBlankSnapshot(const char* uid, bool& protectedKey);
void qidiMifareForget(const char* uid);
void qidiMifareMarkBlank(const char* uid, bool protectedKey);
