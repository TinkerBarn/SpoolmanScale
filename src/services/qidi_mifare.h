#pragma once

#include "mifare_write.h"
#include "qidi_record.h"

MifareWriteJob qidiMifareJob(QidiRecord record);
bool qidiMifareUidBytes(const char* uid, uint8_t (&bytes)[4]);
// Loop task only, after probes for known families have had their chance.
bool qidiReadMifare(const uint8_t uid[4], const char* uid_str, int& factory);
bool qidiMifareSnapshot(const char* uid, QidiWriteSelection& out);
bool qidiMifareSelection(const char* uid, QidiWriteSelection& out);
