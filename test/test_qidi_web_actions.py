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
assert 'tagFormatOptions(h, prefsGetUChar("tagui_fmt", g_tagwrite_fmt), true)' in page
assert "case 6:  return TAG_FMT_QIDI;" in page
assert "if(f==='6'){const qf=document.getElementById('qd-write-form');if(qf)qf.requestSubmit();return;}" in page
assert "qidi-format" in page and "qidi-spool-change" in page
assert "addEventListener('qidi-ready',tgSync)" in page
assert "id='qd-write-submit' type='submit' data-ic='wr' hidden disabled" in web_qidi
assert "STR_QIDI_OVERWRITE_WARN" in web_qidi and "if(recognized)lines.splice(1,0,messages.overwrite);" in web_qidi
assert "if(recognized&&!await ask(" in web_qidi
assert "function colorOptions(pairs,id)" in web_qidi and "className='qdcolor-item'" in web_qidi
assert "jsonEsc(T(qidiColorName(entry.id)))" in web_qidi
expected_color_names = {
    1: "WHITE", 2: "BLACK", 3: "SILVER", 4: "LIME_GREEN", 5: "SPRING_GREEN",
    6: "BLUE", 7: "PINK", 8: "YELLOW", 9: "DARK_GREEN", 10: "LIGHT_BLUE",
    11: "ROYAL_BLUE", 12: "LAVENDER", 13: "GOLD", 14: "NAVY", 15: "SKY_BLUE",
    16: "PURPLE", 17: "CORAL", 18: "RED", 19: "BEIGE", 20: "GREY",
    21: "BROWN", 22: "KHAKI", 23: "ORANGE", 24: "TAN",
}
for color_id, color_name in expected_color_names.items():
    assert f"case {color_id}: return STR_QIDI_COLOR_{color_name}" in web_qidi
second_tag = (root / "src/ui/second_tag_popup.cpp").read_text()
assert "tagQidiKnown(g_tag.uid_str) && !s_qidi_overwrite_confirmed" in second_tag
assert "showConfirmPopup(T(STR_QIDI_OVERWRITE_WARN), CONFIRM_QIDI_SECOND_TAG_OVERWRITE)" in second_tag
assert "Use the QIDI profile writer" in page
assert "if (includeQidi) selectOption(h, TAG_FMT_QIDI" in options
assert "if(tgQidiKnown)qidiEraseTag();else cfsErase();" in page
assert "srv.on(\"/api/qidi/erase\", HTTP_POST" in web_qidi
assert "tagQidiEraseRequest(uid.c_str(), &token)" in web_qidi
assert "mifareErase(job, uid, request.bytes, nullptr)" in write
assert "request.overwrite = tagQidiSelectionForUid(uid, existing) || blank;" in write
assert "selection.record.vendor != QIDI_VENDOR_ID" not in write
assert "qidiProfileValid(selection.model, selection.record)" in write
assert "if (request.link) {" in write and "tagLinkCheckOwner(request.spool_id, request.uid)" in write
assert "!spool_id && link" in write
assert "proposal.record.vendor = QIDI_VENDOR_ID" in web_qidi
assert "addOptions(json, \"vendors\", QidiCatalogKind::Vendor)" in web_qidi
assert "srv.arg(\"vendor\")" in web_qidi
assert "options(vendor,d.vendors,d.vendor==null?1:d.vendor,'',false)" in web_qidi
assert "col.replaceChildren(new Option(messages.pickColor,''))" in web_qidi
assert "reset.dataset.id=''" in web_qidi
assert "function sortedColors(pairs)" in web_qidi
assert "qdcolor-silver" in web_qidi
assert "if ((!spool && link)" in web_qidi
assert "function spoolChanged()" in page and "checked=parseInt(document.getElementById('tg-id').value)>0" in page
assert "qidiMifareSnapshot(uid, out)" in qidi
assert "job.factory_only = !protectedKey;" in qidi
assert "qidiMifareBlankSnapshot(uid, blankProtectedKey)" in write
assert "tagQidiSelectionForUid(uid, existing) || blank" in write
assert "const uint8_t* keys[] = {NFC_DATA_KEY, FACTORY_KEY};" in qidi
assert "nfcAuthMifareBlock(BLOCK, keys[attempt], uid, NFC_KEY_A)" in qidi
assert "readForumBlock(uid, uid_str, blocks[0], protectedRead)" in qidi
assert "qidiMifareRawBlockSnapshot" in inspect
assert "qidiMifareProbeSnapshot" in inspect
assert "auth_refused" in inspect and "auth_status" in inspect
assert "keys_tried" in inspect
assert "factory_key_sector1_data_blocks_hex" in inspect
assert "data_blocks" in inspect
assert "block_hex" in inspect
assert "block 4 auth failed for QIDI and factory keys" in qidi
qidi_write = write[write.index("TagWriteResult runQidiWrite("):write.index("TagWriteResult runQidiErase(")]
assert "if (request.link) {" in qidi_write and "backendGetSpoolJson" in qidi_write
assert "nfcAuthMifareBlock(uint8_t block" in (root / "src/hardware/nfc.h").read_text()
assert "id='tg-generic-hints'" in page and "id='tg-qidi-hint'" not in page
assert "tgQidiWritable?M.qready:M.qunknown" in page

print("QIDI read retry, raw block, overwrite, and erase paths are wired")
