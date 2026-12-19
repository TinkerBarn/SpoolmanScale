#!/usr/bin/env python3
"""Guard QIDI's factory-key-only write policy against accidental fallback."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
job = (root / "src/services/qidi_mifare.cpp").read_text()
writer = (root / "src/services/mifare_write.cpp").read_text()
header = (root / "src/services/mifare_write.h").read_text()

assert "job.factory_only = !protectedKey;" in job
assert "job.own_key = protectedKey ? dataKey : factoryKey;" in job
assert "bool        factory_only;" in header
start = writer.index("static bool openFactory(")
end = writer.index("\nMifareWriteResult mifareWrite(", start)
path = writer[start:end]
factory_auth = path.index("nfcAuthMifareSector(job.sector, FACTORY_KEY")
guard = path.index("if (job.factory_only)")
fallback = path.index("if (tryOwnKey(run, silent, out))")
assert factory_auth < guard < fallback
assert "*out = MIFARE_WRITE_NOT_BLANK;" in path[guard:fallback]
verify_start = writer.index("static MifareWriteResult verifyWritten(")
verify_end = writer.index("\nbool mifareTakeReread(", verify_start)
verify = writer[verify_start:verify_end]
assert "job.factory_only" in verify and "job.is_own_record(record)" in verify
print("QIDI write cannot fall back to own-key overwrite after factory auth failure")
