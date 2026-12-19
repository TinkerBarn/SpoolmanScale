#!/usr/bin/env python3
"""Keep the browser QIDI actions bound to the authenticated QIDI path."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
page = (root / "src/web/pages/page_tags.cpp").read_text()
web_qidi = (root / "src/web/web_qidi_write.cpp").read_text()
write = (root / "src/services/tag_write.cpp").read_text()
inspect = (root / "src/services/tag_inspect.cpp").read_text()
qidi = (root / "src/services/qidi_mifare.cpp").read_text()
options = (root / "src/web/pages/page_tags_opts.cpp").read_text()

assert "onclick=" not in page
assert "addEventListener('click',writeTag)" in page
assert "addEventListener('click',eraseTag)" in page
assert "tagFormatOptions(h, g_tagwrite_fmt, true)" in page
assert "case 6:  return TAG_FMT_QIDI;" in page
assert "if(f==='6'){const qf=document.getElementById('qd-write-form');if(qf)qf.requestSubmit();return;}" in page
assert "qidi-format" in page and "qidi-spool-change" in page
assert "addEventListener('qidi-ready',tgSync)" in page
assert "id='qd-write-submit' type='submit' data-ic='wr' hidden disabled" in web_qidi
assert "STR_QIDI_OVERWRITE_WARN" in web_qidi and "if(recognized)lines.splice(1,0,messages.overwrite);" in web_qidi
assert "Use the QIDI profile writer" in page
assert "if (includeQidi) selectOption(h, TAG_FMT_QIDI" in options
assert "if(tgQidiKnown)qidiEraseTag();else cfsErase();" in page
assert "srv.on(\"/api/qidi/erase\", HTTP_POST" in web_qidi
assert "tagQidiEraseRequest(uid.c_str(), &token)" in web_qidi
assert "mifareErase(job, uid, request.bytes, nullptr)" in write
assert "request.overwrite = tagQidiSelectionForUid(uid, existing);" in write
assert "request.selection.record.vendor != QIDI_VENDOR_ID" in write
assert "qidiProfileValid(out.model, out.record)" not in qidi
assert "job.factory_only = !protectedKey;" in qidi
assert "factory == MIFARE_FACTORY_BLANK" in qidi
assert "factory != MIFARE_FACTORY_OPENS" in qidi
assert "qidiMifareRawBlockSnapshot" in inspect
assert "qidiMifareProbeSnapshot" in inspect
assert "auth_refused" in inspect and "auth_status" in inspect
assert "factory_key_sector1_data_blocks_hex" in inspect
assert "data_blocks" in inspect
assert "block_hex" in inspect
assert "data-key auth failed" in qidi

print("QIDI read retry, raw block, overwrite, and erase paths are wired")
