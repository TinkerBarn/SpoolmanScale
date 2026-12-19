#!/usr/bin/env python3
"""Keep a failed first QIDI probe eligible for later MIFARE scan retries."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = (root / "src/app/tag_scan_mifare.cpp").read_text()
helper_start = source.index("static void retryQidiAfterBambuMiss(")
helper_end = source.index("\n}\n", helper_start) + 2
helper = source[helper_start:helper_end]
assert "qidiReadMifare(uid, uid_str, factory)" in helper
assert "nfc_retry_count = NFC_MAX_RETRIES" in helper
assert "countBambuDataBlocksRead(g_tag) > 0" in helper
assert "exhaustedBambuWithoutData" in helper
assert "nfc_retry_count >= NFC_MAX_RETRIES" in helper
scan_start = source.index("scanTag(uid, uidLen);", source.index("else if ((uuid_missing || contents_incomplete)"))
assert source.index("retryQidiAfterBambuMiss(uid, uid_str);", scan_start) > scan_start
print("QIDI decoding retries after a failed MIFARE pass")
