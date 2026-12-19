#include "web_qidi_write.h"

#include <limits.h>

#include "services/backend_api.h"
#include "services/qidi_record.h"
#include "services/qidi_spool_profile.h"
#include "services/tag_write.h"
#include "web/web_access.h"
#include "web/web_shell.h"
#include "lang.h"

namespace {

constexpr QidiModel MODEL = QidiModel::Plus4;
constexpr auto JSON = "application/json";

bool readNumber(WebServer& srv, const char* key, uint32_t limit, uint32_t& number) {
  const String value = srv.arg(key);
  if (!value.length() || value.length() > 10) return false;
  uint64_t current = 0;
  for (unsigned i = 0; i < value.length(); ++i) {
    const char digit = value[i];
    if (digit < '0' || digit > '9') return false;
    current = 10 * current + (digit - '0');
    if (current > limit) return false;
  }
  number = current;
  return true;
}

void sendError(WebServer& srv, int status, StringID message) {
  srv.send(status, JSON, "{\"error\":\"" + jsonEsc(T(message)) + "\"}");
}

bool addOptions(String& json, const char* name, QidiCatalogKind kind) {
  json += ",\"";
  json += name;
  json += "\":[";
  const uint16_t count = qidiCatalogCount(MODEL, kind);
  for (uint16_t i = 0; i < count; ++i) {
    QidiCatalogEntry entry{};
    if (!qidiCatalogAt(MODEL, kind, i, entry)) return false;
    if (i) json += ',';
    json += '[';
    json += String(entry.id);
    json += ",\"";
    json += jsonEsc(entry.name);
    json += "\"]";
  }
  json += ']';
  return true;
}

void sendProfile(WebServer& srv) {
  uint32_t id;
  if (!readNumber(srv, "spool", INT_MAX, id) || !id) {
    sendError(srv, 400, STR_W_QIDI_PICK_SPOOL);
    return;
  }
  QidiProposal proposal{};
  if (!qidiSuggestForSpool(MODEL, id, proposal)) {
    sendError(srv, 502, STR_TW_ERR_BACKEND);
    return;
  }
  char header[144];
  snprintf(header, sizeof(header), "{\"revision\":%u,\"material\":%u,\"color\":%u,\"review\":%s",
           (unsigned)proposal.revision, (unsigned)proposal.record.material, (unsigned)proposal.record.color,
           proposal.materialExact && proposal.colorExact ? "false" : "true");
  String json(header);
  json.reserve(3400);
  if (!addOptions(json, "materials", QidiCatalogKind::Material) ||
      !addOptions(json, "colors", QidiCatalogKind::Color) ||
      qidiCatalogRevision(MODEL) != proposal.revision) {
    sendError(srv, 409, STR_QIDI_CATALOG_CHANGED);
    return;
  }
  json += '}';
  srv.send(200, JSON, json);
}

void startWrite(WebServer& srv) {
  uint32_t spool, revision, material, color;
  if (!readNumber(srv, "spool", INT_MAX, spool) || !spool ||
      !readNumber(srv, "revision", UINT32_MAX, revision) ||
      !readNumber(srv, "material", UINT8_MAX, material) ||
      !readNumber(srv, "color", UINT8_MAX, color)) {
    sendError(srv, 400, STR_QIDI_SELECT_PROFILE);
    return;
  }
  if (qidiCatalogRevision(MODEL) != revision) {
    sendError(srv, 409, STR_QIDI_CATALOG_CHANGED);
    return;
  }
  const String uid = srv.arg("uid");
  if (!tagQidiWritable(uid.c_str())) {
    sendError(srv, 409, STR_TW_ERR_OTHER_TAG);
    return;
  }
  const QidiWriteSelection selection{MODEL, {(uint8_t)material, (uint8_t)color, QIDI_VENDOR_ID}, revision};
  uint32_t token;
  if (!tagWriteRequestQidi(spool, selection, uid.c_str(), srv.arg("link") == "1", &token)) {
    sendError(srv, 409, STR_TW_BUSY_WRITE);
    return;
  }
  srv.send(202, JSON, "{\"job\":" + String(token) + "}");
}

void sendWriteState(WebServer& srv) {
  uint32_t token;
  TagWriteReport report{};
  if (!readNumber(srv, "job", UINT32_MAX, token) || !tagQidiWriteResult(token, report)) {
    sendError(srv, 404, STR_TW_ERR_WRITE);
    return;
  }
  if (report.code == TW_BUSY) {
    srv.send(200, JSON, "{\"pending\":true}");
    return;
  }
  const bool linkFailed = report.code == TW_OK && report.link == TAG_LINK_FAIL;
  auto message = tagWriteResultString(report.code);
  if (linkFailed) message = STR_QIDI_LINK_FAILED;
  else if (report.link_http == BACKEND_NOT_SUPPORTED) message = STR_QIDI_LINK_UNSUPPORTED;
  else if (report.erase && report.code == TW_OK) message = STR_TW_ERASED;
  srv.send(200, JSON, String("{\"pending\":false,\"ok\":") +
           (report.code == TW_OK ? "true" : "false") +
           ",\"message\":\"" + jsonEsc(T(message)) + "\"}");
}

void addSelect(String& h, const char* id, StringID caption) {
  h += F("<div class='field'><label for='");
  h += id;
  h += F("'>");
  h += T(caption);
  h += F("</label><select id='");
  h += id;
  h += F("'></select></div>");
}

void writeScript(String& h) {
  h += F("<script>(()=>{const el=k=>document.getElementById('qd-write-'+k),"
         "pane=el('pane'),form=el('form'),mat=el('material'),col=el('color'),"
         "state=el('state'),review=el('review'),swatch=el('swatch'),submit=el('submit'),base='/api/qidi/write';"
         "const spool=()=>document.getElementById('tg-id').value,"
         "link=()=>document.getElementById('tg-link').checked;"
         "const messages={pick:");
  h += jsStr(T(STR_W_QIDI_PICK_SPOOL));
  h += F(",failed:"); h += jsStr(T(STR_TW_ERR_WRITE));
  h += F(",review:"); h += jsStr(T(STR_QIDI_SELECT_PROFILE));
  h += F(",busy:"); h += jsStr(T(STR_TW_BUSY_WRITE));
  h += F(",confirm:"); h += jsStr(T(STR_QIDI_WRITE));
  h += F(",overwrite:"); h += jsStr(T(STR_QIDI_OVERWRITE_WARN));
  h += F("};let uid='',candidate=false,revision=0,profileSpool='',busy=false,request=0;"
         "let recognized=false;"
         "function sync(){"
         "const hex=col.selectedOptions[0]?.text||'';"
         "swatch.style.backgroundColor=/^#[0-9a-f]{6}$/i.test(hex)?hex:'';"
         "submit.disabled=busy||!candidate||!spool()||profileSpool!==spool()||!revision||!mat.value||!col.value;"
         "document.dispatchEvent(new Event('qidi-ready'));}"
         "async function decode(r){const d=await r.json();if(!r.ok)throw Error(d.error||messages.failed);return d;}"
         "function options(field,pairs,id){field.replaceChildren(new Option('',''));"
         "pairs.forEach(([key,name])=>field.add(new Option(name,key)));field.value=id||'';}"
         "function refresh(){const current=spool(),generation=++request;revision=0;sync();"
         "if(!current){state.textContent=messages.pick;return;}"
         "fetch(base+'/profile?spool='+encodeURIComponent(current),{cache:'no-store'}).then(decode)"
         ".then(d=>{if(generation!==request||current!==spool())return;profileSpool=current;"
         "options(mat,d.materials,d.material);options(col,d.colors,d.color);revision=d.revision;"
         "review.textContent=d.review?messages.review:'';state.textContent='';sync();})"
         ".catch(e=>{if(generation===request)state.textContent=e.message||messages.failed;});}"
         "function poll(job,attempt){fetch(base+'?job='+job,{cache:'no-store'}).then(decode).then(d=>{"
         "if(d.pending){setTimeout(()=>poll(job,0),900);return;}"
         "state.textContent=d.message;busy=false;sync();})"
         ".catch(e=>{if(attempt<3){setTimeout(()=>poll(job,attempt+1),900);return;}"
         "state.textContent=e.message||messages.failed;busy=false;sync();});}"
         "document.addEventListener('qidi-format',e=>{pane.hidden=!e.detail.selected;if(e.detail.selected)refresh();});"
         "document.addEventListener('qidi-spool-change',()=>{if(!pane.hidden)refresh();});"
         "[mat,col].forEach(field=>field.addEventListener('change',sync));"
         "document.addEventListener('qidi-reader',e=>{uid=e.detail.uid;candidate=e.detail.writable;recognized=e.detail.known;sync();});"
         "document.addEventListener('qidi-catalog',e=>{if(!pane.hidden&&revision!==e.detail.revision)refresh();});"
         "form.addEventListener('submit',async e=>{e.preventDefault();if(submit.disabled)return;"
         "const lines=[messages.confirm,'#'+spool(),mat.selectedOptions[0].text,col.selectedOptions[0].text,uid];"
         "if(recognized)lines.splice(1,0,messages.overwrite);"
         "const data=new URLSearchParams({spool:spool(),uid,revision,material:mat.value,color:col.value,link:link()?'1':'0'});"
         "busy=true;sync();"
         "if(!await ask(lines.join('\\n'),messages.confirm,false,'wr')){busy=false;sync();return;}"
         "state.textContent=messages.busy;"
         "fetch(base,{method:'POST',body:data}).then(decode).then(d=>poll(d.job,0))"
         ".catch(e=>{state.textContent=e.message||messages.failed;busy=false;sync();});});"
         "sync();})();</script>");
}

}  // namespace

void qidiWriteRoutes(WebServer& srv) {
  srv.on("/api/qidi/erase", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_W_TAG_ERASE))) return;
    uint32_t token;
    const String uid = srv.arg("plain");
    if (!tagQidiEraseRequest(uid.c_str(), &token)) {
      sendError(srv, 409, STR_TW_ERR_WRITE);
      return;
    }
    srv.send(202, JSON, "{\"job\":" + String(token) + "}");
  });
  srv.on("/api/qidi/write/profile", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_QIDI_WRITE))) return;
    sendProfile(srv);
  });
  srv.on("/api/qidi/write", HTTP_GET, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_QIDI_WRITE))) return;
    sendWriteState(srv);
  });
  srv.on("/api/qidi/write", HTTP_POST, [&srv]() {
    if (!webRequire(srv, GATE_MAINT, T(STR_QIDI_WRITE))) return;
    startWrite(srv);
  });
}

void qidiWriteControls(String& h) {
  h += F("<div id='qd-write-pane' hidden>"
         "<form id='qd-write-form'><div class='inrow'>");
  addSelect(h, "qd-write-material", STR_LBL_MATERIAL);
  addSelect(h, "qd-write-color", STR_LBL_L_COLOR);
  h += F("<span id='qd-write-swatch' class='chip' aria-hidden='true'></span>"
         "</div><p id='qd-write-review' class='note'></p>"
         "<button id='qd-write-submit' type='submit' data-ic='wr' hidden disabled>");
  h += T(STR_TW_BTN_WRITE);
  h += F("</button><p id='qd-write-state' role='status' class='msg'></p></form></div>");
  writeScript(h);
}
