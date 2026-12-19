#include "web_qidi_catalog.h"

#include <esp_heap_caps.h>

#include "hardware/sd_logger.h"
#include "services/qidi_catalog.h"
#include "web/web_access.h"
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

void sendError(WebServer& srv, int status, StringID message) {
  srv.send(status, JSON, "{\"error\":\"" + jsonEsc(T(message)) + "\"}");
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

void catalogScript(String& h) {
  h += F("<script>(()=>{const el=k=>document.getElementById('qd-'+k),"
         "form=el('catalog-form'),file=el('cfg'),reset=el('reset'),"
         "send=el('upload'),msg=el('catalog-result'),info=el('catalog-info');"
         "const messages={builtin:");
  h += jsStr(T(STR_W_QIDI_BUILTIN));
  h += F(",external:"); h += jsStr(T(STR_W_QIDI_IMPORTED));
  h += F(",failed:"); h += jsStr(T(STR_W_QIDI_SAVE_FAILED));
  h += F(",saved:"); h += jsStr(T(STR_W_QIDI_SAVED));
  h += F(",restored:"); h += jsStr(T(STR_W_QIDI_RESTORED));
  h += F(",confirm:"); h += jsStr(T(STR_W_QIDI_RESET_CONFIRM));
  h += F("};const url='/api/qidi/catalog';"
         "async function decode(r){const d=await r.json();"
         "if(!r.ok)throw Error(d.error||messages.failed);return d;}"
         "function show(d){const date=d.imported?new Date(d.imported*1000).toLocaleDateString():'-';"
         "info.textContent=(d.factory?messages.builtin:messages.external)"
         ".replace('%s',date).replace('%u',d.materials).replace('%u',d.colors).replace('%u',d.vendors);"
         "document.dispatchEvent(new CustomEvent('qidi-catalog',{detail:d}));}"
         "function busy(on){[file,send,reset].forEach(e=>e.disabled=on);}"
         "function save(path,options,done){busy(true);msg.textContent='';"
         "fetch(url+path,options).then(decode).then(d=>{show(d);file.value='';msg.textContent=done;})"
         ".catch(e=>{msg.textContent=e.message||messages.failed;}).finally(()=>busy(false));}"
         "form.addEventListener('submit',e=>{e.preventDefault();if(!file.files.length)return;"
         "const data=new FormData();data.append('cfg',file.files[0]);"
         "save('',{method:'POST',body:data},messages.saved);});"
         "reset.addEventListener('click',async()=>{if(await ask(messages.confirm,reset.textContent,true,'x'))"
         "save('/reset',{method:'POST'},messages.restored);});"
         "fetch(url,{cache:'no-store'}).then(decode).then(show)"
         ".catch(()=>{msg.textContent=messages.failed;});})();</script>");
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
    if (qidiCatalogReset(MODEL) == QidiCatalogImport::Ok) sendCatalog(srv);
    else sendError(srv, 500, STR_W_QIDI_SAVE_FAILED);
  });
}

void qidiCatalogCard(String& h) {
  h += F("<div class='card wide'><h2>");
  h += T(STR_W_QIDI_CATALOG);
  h += F("</h2><p id='qd-catalog-info' class='note' role='status'></p>"
         "<form id='qd-catalog-form'><div class='field'><label for='qd-cfg'>");
  h += T(STR_W_QIDI_FILE);
  h += F("</label><input id='qd-cfg' type='file' accept='.cfg' required>"
         "</div><div class='inrow'><button id='qd-upload' type='submit'>");
  h += T(STR_W_QIDI_UPLOAD);
  h += F("</button><button id='qd-reset' type='button' class='quiet'>");
  h += T(STR_W_QIDI_RESET);
  h += F("</button></div><p id='qd-catalog-result' class='msg' role='status'></p>"
         "</form></div>");
  catalogScript(h);
}
