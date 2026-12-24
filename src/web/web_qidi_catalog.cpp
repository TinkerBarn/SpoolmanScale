#include "web_qidi_catalog.h"

#include <esp_heap_caps.h>
#include <nvs.h>

#include "hardware/sd_logger.h"
#include "services/qidi_catalog.h"
#include "services/qidi_printer.h"
#include "services/qidi_printer_url.h"
#include "services/prefs_store.h"
#include "web/web_access.h"
#include "web/web_jobs.h"
#include "web/web_shell.h"
#include "lang.h"

namespace {

constexpr QidiModel MODEL = QidiModel::Plus4;
constexpr size_t MULTIPART_ALLOWANCE_BYTES = 1024;
constexpr auto JSON = "application/json";

enum class UploadState { Idle, Receiving, Ready, Denied, Invalid, TooLarge, NoMemory };

struct Upload {
  char* data = nullptr;
  size_t size = 0;
  UploadState state = UploadState::Idle;

  void clear(UploadState next = UploadState::Idle) {
    heap_caps_free(data);
    data = nullptr;
    size = 0;
    state = next;
  }
};

Upload upload;

void sendError(WebServer& srv, int status, StringID message, bool saved = false) {
  const char* prefix = saved ? "{\"saved\":true,\"error\":\"" : "{\"error\":\"";
  srv.send(status, JSON, prefix + jsonEsc(T(message)) + "\"}");
}

void sendCatalog(WebServer& srv) {
  const unsigned revision = qidiCatalogRevision(MODEL);
  const unsigned imported = qidiCatalogImportedAt(MODEL);
  const bool factory = qidiCatalogUsingFactory(MODEL);
  const unsigned materials = qidiCatalogCount(MODEL, QidiCatalogKind::Material);
  const unsigned colors = qidiCatalogCount(MODEL, QidiCatalogKind::Color);
  const unsigned vendors = qidiCatalogCount(MODEL, QidiCatalogKind::Vendor);
  if (revision != qidiCatalogRevision(MODEL)) {
    sendError(srv, 409, STR_W_QIDI_SAVE_FAILED);
    return;
  }
  char json[160];
  snprintf(json, sizeof(json),
           "{\"revision\":%u,\"imported\":%u,\"factory\":%s,\"materials\":%u,\"colors\":%u,\"vendors\":%u}",
           revision, imported, factory ? "true" : "false", materials, colors, vendors);
  srv.send(200, JSON, json);
}

void beginUpload(WebServer& srv, const HTTPUpload& part) {
  if (upload.state != UploadState::Idle || part.name != "cfg") {
    upload.clear(UploadState::Invalid);
    return;
  }
  if (srv.clientContentLength() > QIDI_CFG_MAX_BYTES + MULTIPART_ALLOWANCE_BYTES) {
    upload.clear(UploadState::TooLarge);
    return;
  }
  upload.data = static_cast<char*>(heap_caps_malloc(QIDI_CFG_MAX_BYTES, MALLOC_CAP_SPIRAM));
  if (!upload.data) {
    logSD("QIDI catalog: upload buffer allocation failed");
    upload.clear(UploadState::NoMemory);
    return;
  }
  upload.state = UploadState::Receiving;
}

void appendUpload(const HTTPUpload& part) {
  if (upload.state != UploadState::Receiving) return;
  if (part.currentSize > QIDI_CFG_MAX_BYTES - upload.size) {
    upload.clear(UploadState::TooLarge);
    return;
  }
  memcpy(upload.data + upload.size, part.buf, part.currentSize);
  upload.size += part.currentSize;
}

void receiveUpload(WebServer& srv) {
  if (!srv.hasUpload()) return;
  const HTTPUpload& part = srv.upload();
  switch (part.status) {
    case UPLOAD_FILE_START: beginUpload(srv, part); break;
    case UPLOAD_FILE_WRITE: appendUpload(part); break;
    case UPLOAD_FILE_END:
      if (upload.state == UploadState::Receiving) upload.state = UploadState::Ready;
      break;
    case UPLOAD_FILE_ABORTED: upload.clear(); break;
  }
}

void finishUpload(WebServer& srv) {
  if (upload.state == UploadState::TooLarge) {
    sendError(srv, 413, STR_W_QIDI_TOO_LARGE);
  } else if (upload.state == UploadState::NoMemory) {
    sendError(srv, 503, STR_W_QIDI_SAVE_FAILED);
  } else if (upload.state != UploadState::Ready || !srv.hasUpload() ||
             srv.upload().status != UPLOAD_FILE_END) {
    sendError(srv, 400, STR_W_QIDI_INVALID_FILE);
  } else {
    switch (qidiCatalogImport(MODEL, upload.data, upload.size)) {
      case QidiCatalogImport::Ok: sendCatalog(srv); break;
      case QidiCatalogImport::Invalid: sendError(srv, 400, STR_W_QIDI_INVALID_FILE); break;
      case QidiCatalogImport::StorageError: sendError(srv, 500, STR_W_QIDI_SAVE_FAILED); break;
    }
  }
  upload.clear();
}

constexpr char PRINTER_KEY[] = "qidi_printer";
static_assert(sizeof(PRINTER_KEY) <= NVS_KEY_NAME_MAX_SIZE, "NVS key must include the terminator");

enum class PrinterAction { Save, Test, Download };

struct PrinterJob {
  uint32_t sequence = 0;
  uint32_t active = 0;
  bool install = false;
  bool verified = false;
};

PrinterJob printerJob;

String qidiPrinterAddress() { return prefsGetString(PRINTER_KEY); }

bool storeAddress(const String& address) {
  if (address.length() && address == qidiPrinterAddress()) return true;
  const bool ok = address.length() ? prefsPutString(PRINTER_KEY, address.c_str())
                                   : prefsRemoveKey(PRINTER_KEY);
  if (ok && qidiPrinterAddress() == address) return true;
  logSD("QIDI printer: address storage or readback failed");
  return false;
}

bool printerBusy() {
  return webJobKind() == WJ_QIDI_CATALOG && webJobState() != WJS_IDLE;
}

void sendPending(WebServer& srv) {
  srv.send(202, JSON, String("{\"job\":") + printerJob.active + "}");
}

void printerRequest(WebServer& srv, PrinterAction action) {
  if (printerBusy()) return sendError(srv, 409, STR_W_QIDI_PRINTER_BUSY);
  String address = srv.arg("url");
  address.trim();
  const bool remove = action == PrinterAction::Save && address.isEmpty();
  char url[QIDI_PRINTER_URL_BYTES];
  if (!srv.hasArg("url") || (!remove && !qidiPrinterUrl({address.c_str(), address.length()}, url)))
    return sendError(srv, 400, STR_W_QIDI_PRINTER_INVALID);

  const bool install = action == PrinterAction::Download;
  if (install) {
    if (!printerJob.verified || address != qidiPrinterAddress())
      return sendError(srv, 409, STR_W_QIDI_PRINTER_TEST_REQUIRED);
  } else {
    printerJob.verified = false;
    printerJob.active = 0;
    if (!storeAddress(address)) return sendError(srv, 500, STR_W_QIDI_PRINTER_SAVE_FAILED);
    if (action == PrinterAction::Save) {
      srv.send(200, JSON, "{\"ok\":true}");
      return;
    }
  }

  if (!webJobStart(WJ_QIDI_CATALOG, url, install))
    return sendError(srv, 503, STR_W_QIDI_PRINTER_BUSY, !install);
  if (!++printerJob.sequence) ++printerJob.sequence;
  printerJob.active = printerJob.sequence;
  printerJob.install = install;
  sendPending(srv);
}

void printerStatus(WebServer& srv) {
  if (!printerJob.active || srv.arg("job") != String(printerJob.active))
    return sendError(srv, 409, STR_W_QIDI_PRINTER_TEST_REQUIRED);
  if (printerBusy()) return sendPending(srv);
  const auto status = qidiPrinterResult();
  printerJob.verified = status == QidiPrinterResult::Ok;
  switch (status) {
    case QidiPrinterResult::Ok:
      if (printerJob.install) sendCatalog(srv);
      else srv.send(200, JSON, "{\"ok\":true}");
      break;
    case QidiPrinterResult::NetworkError: sendError(srv, 502, STR_W_QIDI_PRINTER_FAILED); break;
    case QidiPrinterResult::TooLarge: sendError(srv, 413, STR_W_QIDI_TOO_LARGE); break;
    case QidiPrinterResult::Invalid: sendError(srv, 400, STR_W_QIDI_INVALID_FILE); break;
    case QidiPrinterResult::StorageError: sendError(srv, 500, STR_W_QIDI_SAVE_FAILED); break;
  }
}

void catalogMessages(String& h) {
  h += F("const m={builtin:"); h += jsStr(T(STR_W_QIDI_BUILTIN));
  h += F(",external:"); h += jsStr(T(STR_W_QIDI_IMPORTED));
  h += F(",failed:"); h += jsStr(T(STR_W_QIDI_SAVE_FAILED));
  h += F(",saved:"); h += jsStr(T(STR_W_QIDI_SAVED));
  h += F(",restored:"); h += jsStr(T(STR_W_QIDI_RESTORED));
  h += F(",confirm:"); h += jsStr(T(STR_W_QIDI_RESET_CONFIRM));
  h += F(",loading:"); h += jsStr(T(STR_W_LOADING));
  h += F(",testing:"); h += jsStr(T(STR_W_HOST_TESTING));
  h += F(",ready:"); h += jsStr(T(STR_W_QIDI_PRINTER_READY));
  h += F(",stored:"); h += jsStr(T(STR_W_QIDI_PRINTER_SAVED));
  h += F(",removed:"); h += jsStr(T(STR_W_QIDI_PRINTER_REMOVED));
  h += F(",remove:"); h += jsStr(T(STR_W_SPOOLS_REMOVE));
  h += F(",save:"); h += jsStr(T(STR_W_SAVE));
  h += F("};");
}

void catalogActions(String& h) {
  h += F("async function request(path,options){"
         "const r=await fetch(path,options).catch(()=>null);if(!r)throw {};"
         "const d=await r.json().catch(()=>null);if(!d||!r.ok)throw d||{};return d;}"
         "async function run(action){if(busy)return;"
         "const addr=address(),probe=action==='test',load=action==='download',store=action==='save',"
         "remote=probe||load||store,path=load?catalog+'/printer/download':"
         "remote?base+'/'+action:catalog+(action?'/'+action:''),"
         "msg=remote?printMsg:fileMsg;"
         "const body=remote?new URLSearchParams({url:addr}):action?null:new FormData(form);"
         "if(probe)verified='';busy=true;sync();fileMsg.hidden=printMsg.hidden=true;"
         "say(msg,probe?m.testing:m.loading);"
         "try{let d=await request(path,{method:'POST',body});"
         "if(store||probe){printer.value=saved=addr;sync();}"
         "if(store){say(msg,addr?m.stored:m.removed);return;}"
         "while(d.job){await new Promise(resolve=>setTimeout(resolve,500));"
         "d=await request(base+'/status?job='+d.job,{cache:'no-store'});}"
         "if(probe&&d.ok){verified=addr;say(msg,m.ready);return;}"
         "show(d);if(!action)file.value='';say(msg,action==='reset'?m.restored:m.saved);"
         "}catch(err){if(load)verified='';if(probe&&err.saved)printer.value=saved=addr;"
         "say(msg,err.error||m.failed,true);}"
         "finally{busy=false;sync();}}");
}

void catalogScript(String& h) {
  h += F("<script>(()=>{const el=k=>document.getElementById('qd-'+k),"
         "form=el('catalog-form'),file=el('cfg'),pick=el('pick'),name=el('name'),none=name.textContent,"
         "reset=el('reset'),printer=el('printer'),save=el('save'),test=el('test'),download=el('download'),"
         "send=el('upload'),fileMsg=el('catalog-result'),printMsg=el('printer-result'),info=el('catalog-info'),"
         "catalog='/api/qidi/catalog',base='/api/qidi/printer',address=()=>printer.value.trim();"
         "let verified='',saved=printer.defaultValue,busy=false;");
  catalogMessages(h);
  h += F("function say(e,text,bad){e.hidden=false;flash(e.id,text,bad);}"
         "function show(d){const date=d.imported?new Date(d.imported*1000).toLocaleDateString():'-';"
         "info.textContent=(d.factory?m.builtin:m.external)"
         ".replace('%s',date).replace('%u',d.materials).replace('%u',d.colors).replace('%u',d.vendors);"
         "reset.hidden=d.factory;document.dispatchEvent(new CustomEvent('qidi-catalog',{detail:d}));}"
         "function sync(){const a=address();"
         "name.textContent=file.files.length?file.files[0].name:none;"
         "send.disabled=busy||!file.files.length;file.disabled=pick.disabled=reset.disabled=printer.disabled=busy;"
         "save.hidden=a===saved;save.disabled=busy||save.hidden;save.textContent=a?m.save:m.remove;"
         "save.dataset.ic=a?'ok':'rm';el('stored').hidden=!a||a!==saved;"
         "test.hidden=!a;test.disabled=busy;download.hidden=!a||a!==verified;download.disabled=busy;"
         "test.classList.toggle('quiet',!save.hidden||!download.hidden);}");
  catalogActions(h);
  h += F("pick.addEventListener('click',()=>file.click());"
         "file.addEventListener('change',()=>{fileMsg.hidden=true;sync();});"
         "form.addEventListener('submit',e=>{e.preventDefault();if(file.files.length)run('');});"
         "reset.addEventListener('click',async()=>{if(await ask(m.confirm,reset.textContent,true,'re'))run('reset');});"
         "printer.addEventListener('input',()=>{verified='';printMsg.hidden=true;sync();});"
         "el('printer-form').addEventListener('submit',e=>{e.preventDefault();if(!save.disabled)run('save');});"
         "test.addEventListener('click',()=>run('test'));"
         "download.addEventListener('click',()=>run('download'));"
         "sync();getJson(catalog).then(d=>{if(d)show(d);else say(fileMsg,m.failed,true);});})();</script>");
}

}  // namespace

void qidiCatalogRoutes(WebServer& srv) {
  srv.on("/api/qidi/catalog", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) return;
    sendCatalog(srv);
  });
  srv.on("/api/qidi/catalog", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) {
      upload.clear();
      return;
    }
    if (printerBusy() && printerJob.install) {
      upload.clear();
      return sendError(srv, 409, STR_W_QIDI_PRINTER_BUSY);
    }
    finishUpload(srv);
  }, [&srv]() {
    if (!webAllowed(srv, GATE_MAINT)) {
      upload.clear(UploadState::Denied);
      return;
    }
    receiveUpload(srv);
  });
  srv.on("/api/qidi/catalog/reset", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) return;
    if (printerBusy() && printerJob.install) return sendError(srv, 409, STR_W_QIDI_PRINTER_BUSY);
    if (qidiCatalogReset(MODEL) == QidiCatalogImport::Ok) sendCatalog(srv);
    else sendError(srv, 500, STR_W_QIDI_SAVE_FAILED);
  });
  srv.on("/api/qidi/printer/save", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) return;
    printerRequest(srv, PrinterAction::Save);
  });
  srv.on("/api/qidi/printer/test", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) return;
    printerRequest(srv, PrinterAction::Test);
  });
  srv.on("/api/qidi/catalog/printer/download", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) return;
    printerRequest(srv, PrinterAction::Download);
  });
  srv.on("/api/qidi/printer/status", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_QIDI_CATALOG))) return;
    printerStatus(srv);
  });
}

void qidiCatalogCard(String& h) {
  h += F("<div class='card wide' style='min-width:0'><h2>");
  h += T(STR_W_QIDI_CATALOG);
  h += F("</h2><div class='inrow' style='justify-content:space-between'>"
         "<p id='qd-catalog-info' class='note' style='margin:0' role='status'></p>"
         "<button id='qd-reset' type='button' class='quiet' data-ic='re' hidden>");
  h += T(STR_W_QIDI_RESET);
  h += F("</button></div><form class='field' id='qd-catalog-form'><label for='qd-cfg'>");
  h += T(STR_W_QIDI_FILE);
  h += F("</label><div class='inrow'><div class='inrow' style='flex:1 1 270px;min-width:0'>"
         "<input id='qd-cfg' name='cfg' type='file' accept='.cfg' hidden>"
         "<button id='qd-pick' type='button' class='quiet' data-ic='fo' aria-describedby='qd-name'>");
  h += T(STR_W_FW_CHOOSE);
  h += F("</button><span class='fname' id='qd-name' role='status'>");
  h += T(STR_W_FW_NOFILE);
  h += F("</span></div><button id='qd-upload' type='submit' data-ic='up' disabled>");
  h += T(STR_W_QIDI_UPLOAD);
  h += F("</button></div><span id='qd-catalog-result' class='msg' role='status' hidden></span></form>"
         "<form class='field' id='qd-printer-form' style='border-top:1px solid var(--line-soft);padding-top:16px'>"
         "<div class='inrow'><label for='qd-printer'>");
  h += T(STR_W_QIDI_PRINTER_URL);
  h += F("</label><span id='qd-stored' hidden><span class='pill ok'>");
  h += T(STR_W_SAVED);
  h += F("</span></span></div><div class='inrow'>"
         "<input id='qd-printer' type='text' style='flex:1 1 240px' maxlength='");
  h += String(QIDI_PRINTER_ADDRESS_MAX);
  h += F("' inputmode='url'"
         " autocapitalize='none' spellcheck='false' autocomplete='off' aria-describedby='qd-printer-hint'"
         " placeholder='plus4.fritz.box' value='");
  h += htmlEsc(qidiPrinterAddress().c_str());
  h += F("'><button id='qd-save' type='submit' data-ic='ok' hidden></button>"
         "<button id='qd-test' class='quiet' type='button' hidden>");
  h += T(STR_W_QIDI_PRINTER_TEST);
  h += F("</button><button id='qd-download' type='button' data-ic='dl' hidden>");
  h += T(STR_W_QIDI_PRINTER_DOWNLOAD);
  h += F("</button></div><span class='hint' id='qd-printer-hint'>");
  h += T(STR_W_QIDI_PRINTER_HINT);
  h += F("</span><span id='qd-printer-result' class='msg' role='status' hidden></span></form></div>");
  catalogScript(h);
}
