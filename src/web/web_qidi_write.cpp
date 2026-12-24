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

StringID qidiColorName(uint16_t id) {
  switch (id) {
    case 1: return STR_QIDI_COLOR_WHITE;
    case 2: return STR_QIDI_COLOR_BLACK;
    case 3: return STR_QIDI_COLOR_SILVER;
    case 4: return STR_QIDI_COLOR_LIME_GREEN;
    case 5: return STR_QIDI_COLOR_SPRING_GREEN;
    case 6: return STR_QIDI_COLOR_BLUE;
    case 7: return STR_QIDI_COLOR_PINK;
    case 8: return STR_QIDI_COLOR_YELLOW;
    case 9: return STR_QIDI_COLOR_DARK_GREEN;
    case 10: return STR_QIDI_COLOR_LIGHT_BLUE;
    case 11: return STR_QIDI_COLOR_ROYAL_BLUE;
    case 12: return STR_QIDI_COLOR_LAVENDER;
    case 13: return STR_QIDI_COLOR_GOLD;
    case 14: return STR_QIDI_COLOR_NAVY;
    case 15: return STR_QIDI_COLOR_SKY_BLUE;
    case 16: return STR_QIDI_COLOR_PURPLE;
    case 17: return STR_QIDI_COLOR_CORAL;
    case 18: return STR_QIDI_COLOR_RED;
    case 19: return STR_QIDI_COLOR_BEIGE;
    case 20: return STR_QIDI_COLOR_GREY;
    case 21: return STR_QIDI_COLOR_BROWN;
    case 22: return STR_QIDI_COLOR_KHAKI;
    case 23: return STR_QIDI_COLOR_ORANGE;
    case 24: return STR_QIDI_COLOR_TAN;
    default: return STR_QIDI_COLOR_ID;
  }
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
    if (kind == QidiCatalogKind::Color) {
      json += jsonEsc(T(qidiColorName(entry.id)));
      json += "\",\"";
      json += jsonEsc(entry.name);
      json += "\"]";
    } else {
      json += jsonEsc(entry.name);
      json += "\"]";
    }
  }
  json += ']';
  return true;
}

void sendProfile(WebServer& srv) {
  uint32_t id = 0;
  if (srv.arg("spool").length() && !readNumber(srv, "spool", INT_MAX, id)) {
    sendError(srv, 400, STR_W_QIDI_PICK_SPOOL);
    return;
  }
  QidiProposal proposal{};
  if (id && !qidiSuggestForSpool(MODEL, id, proposal)) {
    sendError(srv, 502, STR_TW_ERR_BACKEND);
    return;
  }
  if (!id) {
    proposal.revision = qidiCatalogRevision(MODEL);
    proposal.record.vendor = QIDI_VENDOR_ID;
  }
  char header[144];
  snprintf(header, sizeof(header), "{\"revision\":%u,\"material\":%u,\"color\":%u,\"vendor\":%u,\"review\":%s",
           (unsigned)proposal.revision, (unsigned)proposal.record.material, (unsigned)proposal.record.color,
           (unsigned)proposal.record.vendor,
           proposal.materialExact && proposal.colorExact ? "false" : "true");
  String json(header);
  json.reserve(3400);
  if (!addOptions(json, "materials", QidiCatalogKind::Material) ||
      !addOptions(json, "colors", QidiCatalogKind::Color) ||
      !addOptions(json, "vendors", QidiCatalogKind::Vendor) ||
      qidiCatalogRevision(MODEL) != proposal.revision) {
    sendError(srv, 409, STR_QIDI_CATALOG_CHANGED);
    return;
  }
  json += '}';
  srv.send(200, JSON, json);
}

void startWrite(WebServer& srv) {
  uint32_t spool = 0, revision, material, color, vendor = QIDI_VENDOR_ID;
  const String spoolArg = srv.arg("spool");
  if ((spoolArg.length() && !readNumber(srv, "spool", INT_MAX, spool)) ||
      !readNumber(srv, "revision", UINT32_MAX, revision) ||
      !readNumber(srv, "material", UINT8_MAX, material) ||
      !readNumber(srv, "color", UINT8_MAX, color) ||
      (srv.arg("vendor").length() && !readNumber(srv, "vendor", UINT8_MAX, vendor))) {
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
  const QidiWriteSelection selection{MODEL, {(uint8_t)material, (uint8_t)color, (uint8_t)vendor}, revision};
  uint32_t token;
  const bool link = srv.arg("link") == "1";
  if ((!spool && link) || !tagWriteRequestQidi(spool, selection, uid.c_str(), link, &token)) {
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
  auto message = report.code == TW_OK && !report.spool_id
               ? STR_TW_OK : tagWriteResultString(report.code);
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
         "pane=el('pane'),form=el('form'),vendor=el('vendor'),mat=el('material'),col=el('color'),"
         "state=el('state'),review=el('review'),submit=el('submit'),toggle=el('color-toggle'),"
         "menu=el('color-options'),colorName=el('color-name'),colorSwatch=el('color-swatch'),base='/api/qidi/write';"
         "const spool=()=>document.getElementById('tg-id').value,"
         "link=()=>document.getElementById('tg-link').checked;"
         "const messages={pick:");
  h += jsStr(T(STR_W_QIDI_PICK_SPOOL));
  h += F(",failed:"); h += jsStr(T(STR_TW_ERR_WRITE));
  h += F(",review:"); h += jsStr(T(STR_QIDI_SELECT_PROFILE));
  h += F(",busy:"); h += jsStr(T(STR_TW_BUSY_WRITE));
  h += F(",confirm:"); h += jsStr(T(STR_QIDI_WRITE));
  h += F(",overwrite:"); h += jsStr(T(STR_QIDI_OVERWRITE_WARN));
  h += F(",pickColor:"); h += jsStr(T(STR_QIDI_PICK_COLOR));
  h += F(",pickType:"); h += jsStr(T(STR_QIDI_PICK_TYPE));
  h += F("};const colorGroups=[[1,3,19,22,20],[8,13,23],[4,5,9],[10,15,6,14,11],[12,7,16],[17,18],[24,21,2]];"
         "let uid='',candidate=false,revision=0,profileSpool='',busy=false,request=0;"
         "let recognized=false;"
         "function sync(){"
         "const selected=col.selectedOptions[0],hex=selected?.dataset.hex||'';"
         "if(colorSwatch){colorSwatch.style.backgroundColor=hex;colorSwatch.classList.toggle('qdcolor-silver',selected?.value==='3');}"
         "if(colorName)colorName.textContent=selected?.textContent||messages.pickColor;"
         "const hasSpool=!!spool();if(!hasSpool)document.getElementById('tg-link').checked=false;"
         "submit.disabled=busy||!candidate||(hasSpool&&profileSpool!==spool())||!revision||!vendor.value||!mat.value||!col.value;"
         "document.dispatchEvent(new Event('qidi-ready'));}"
         "async function decode(r){const d=await r.json();if(!r.ok)throw Error(d.error||messages.failed);return d;}"
         "function options(field,pairs,id,prompt='',allowEmpty=true){field.replaceChildren();"
         "if(allowEmpty)field.add(new Option(prompt,''));"
         "pairs.forEach(([key,name])=>field.add(new Option(name,key)));field.value=id==null?'':String(id);}"
         "function colorLuminance(hex){const values=hex.match(/[0-9a-f]{2}/gi)?.map(v=>parseInt(v,16)/255);"
         "if(!values||values.length<3)return 0;const c=values.slice(0,3).map(v=>v<=.04045?v/12.92:Math.pow((v+.055)/1.055,2));"
         "return .2126*c[0]+.7152*c[1]+.0722*c[2];}"
         "function sortedColors(pairs){const groups=colorGroups.map(ids=>{const values=pairs.filter(p=>ids.includes(Number(p[0])));"
         "return{values,light:values.reduce((sum,p)=>sum+colorLuminance(p[2]),0)/(values.length||1)};})"
         ".filter(g=>g.values.length).sort((a,b)=>b.light-a.light);"
         "const known=groups.flatMap(g=>g.values.sort((a,b)=>colorLuminance(b[2])-colorLuminance(a[2])));"
         "const unknown=pairs.filter(p=>!colorGroups.some(g=>g.includes(Number(p[0]))))"
         ".sort((a,b)=>colorLuminance(b[2])-colorLuminance(a[2]));return known.concat(unknown);}"
         "function colorOptions(pairs,id){col.replaceChildren(new Option(messages.pickColor,''));menu.replaceChildren();"
         "const reset=document.createElement('button');reset.type='button';reset.className='qdcolor-item';"
         "reset.dataset.id='';reset.setAttribute('role','option');const emptyChip=document.createElement('span');"
         "emptyChip.className='qdcolor-chip';reset.append(emptyChip,document.createTextNode(messages.pickColor));menu.append(reset);"
         "sortedColors(pairs).forEach(([key,name,hex])=>{const option=new Option(name,key);option.dataset.hex=hex;col.add(option);"
         "const row=document.createElement('button');row.type='button';row.className='qdcolor-item';row.dataset.id=key;"
         "row.setAttribute('role','option');const chip=document.createElement('span');chip.className='qdcolor-chip';"
         "chip.style.backgroundColor=hex;if(key==='3')chip.classList.add('qdcolor-silver');"
         "row.append(chip,document.createTextNode(name));menu.append(row);});"
         "col.value=id||'';sync();}"
         "function refresh(){const current=spool(),generation=++request;revision=0;sync();"
         "const url=current?base+'/profile?spool='+encodeURIComponent(current):base+'/profile';"
         "fetch(url,{cache:'no-store'}).then(decode)"
         ".then(d=>{if(generation!==request||current!==spool())return;profileSpool=current;"
         "options(vendor,d.vendors,d.vendor==null?1:d.vendor,'',false);options(mat,d.materials,d.material,messages.pickType);colorOptions(d.colors,d.color);revision=d.revision;"
         "state.textContent='';sync();})"
         ".catch(e=>{if(generation===request)state.textContent=e.message||messages.failed;});}"
         "function poll(job,attempt){fetch(base+'?job='+job,{cache:'no-store'}).then(decode).then(d=>{"
         "if(d.pending){setTimeout(()=>poll(job,0),900);return;}"
         "state.textContent=d.message;busy=false;sync();})"
         ".catch(e=>{if(attempt<3){setTimeout(()=>poll(job,attempt+1),900);return;}"
         "state.textContent=e.message||messages.failed;busy=false;sync();});}"
         "document.addEventListener('qidi-format',e=>{pane.hidden=!e.detail.selected;if(e.detail.selected)refresh();});"
         "document.addEventListener('qidi-spool-change',()=>{if(!pane.hidden)refresh();});"
         "[vendor,mat,col].forEach(field=>field.addEventListener('change',sync));"
         "document.addEventListener('qidi-reader',e=>{uid=e.detail.uid;candidate=e.detail.writable;recognized=e.detail.known;sync();});"
         "document.addEventListener('qidi-catalog',e=>{if(!pane.hidden&&revision!==e.detail.revision)refresh();});"
         "form.addEventListener('submit',async e=>{e.preventDefault();if(submit.disabled)return;"
         "const lines=[messages.confirm,spool()?'#'+spool():vendor.selectedOptions[0].text,mat.selectedOptions[0].text,col.selectedOptions[0].text,uid];"
         "if(recognized)lines.splice(1,0,messages.overwrite);"
         "const data=new URLSearchParams({spool:spool()||'0',uid,revision,material:mat.value,color:col.value,vendor:vendor.value,link:spool()&&link()?'1':'0'});"
         "busy=true;sync();"
         "if(recognized&&!await ask(lines.join('\\n'),messages.confirm,false,'wr')){busy=false;sync();return;}"
         "state.textContent=messages.busy;"
         "fetch(base,{method:'POST',body:data}).then(decode).then(d=>poll(d.job,0))"
         ".catch(e=>{state.textContent=e.message||messages.failed;busy=false;sync();});});"
         "toggle.addEventListener('click',()=>{menu.hidden=!menu.hidden;toggle.setAttribute('aria-expanded',String(!menu.hidden));});"
         "menu.addEventListener('click',e=>{const row=e.target.closest('button[data-id]');if(!row)return;"
         "col.value=row.dataset.id;menu.hidden=true;toggle.setAttribute('aria-expanded','false');"
         "col.dispatchEvent(new Event('change',{bubbles:true}));sync();});"
         "document.addEventListener('click',e=>{if(!e.target.closest('.qdcolor-picker')){menu.hidden=true;toggle.setAttribute('aria-expanded','false');}});"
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
  h += F("<style>.qdcolor-picker{position:relative;width:100%}.qdcolor-toggle,.qdcolor-item{"
         "display:flex;align-items:center;gap:8px;width:100%;min-height:40px;padding:7px 10px;"
         "border:1px solid var(--line);border-radius:6px;background:var(--surface-2);color:var(--ink);"
         "font:inherit;text-align:left}.qdcolor-menu{position:absolute;z-index:30;top:calc(100% + 3px);"
         "left:0;right:0;max-height:240px;overflow:auto;padding:4px;border:1px solid var(--line);"
         "border-radius:8px;background:var(--surface);box-shadow:0 8px 20px rgba(0,0,0,.4)}.qdcolor-item{"
         "border:0;border-radius:4px;background:transparent}.qdcolor-item:hover,.qdcolor-item:focus{"
         "background:var(--surface-2)}.qdcolor-chip{display:inline-block;width:20px;height:20px;"
         "flex:0 0 20px;border:1px solid var(--line);border-radius:4px}"
         ".qdcolor-chip.qdcolor-silver{background-image:linear-gradient(135deg,rgba(255,255,255,.62),"
         "rgba(0,0,0,.18));border-color:var(--ink-2)}.qdcolor-arrow{margin-left:auto}</style>");
  h += F("<style>.qdidi-fields{margin:12px 0 0 24px;padding:0;border:0;min-width:0}"
         ".qdidi-title{margin:0 0 8px;color:var(--ink-2);font-weight:600}"
         ".qdidi-row{display:flex;align-items:flex-end;gap:12px;flex-wrap:wrap}"
         ".qdidi-row .field{flex:1 1 240px;min-width:min(100%,220px);margin:0}"
         ".qdidi-row .qdidi-vendor{flex:1 1 210px}.qdidi-row .qdidi-type{flex:1 1 280px}"
         ".qdidi-row .qdidi-color{flex:1 1 270px}.qdidi-row select{box-sizing:border-box;width:100%;min-width:0}"
         ".qdcolor-toggle{box-sizing:border-box;min-width:100%}.qdidi-fields{box-sizing:border-box;width:100%}</style>");
  h += F("<div id='qd-write-pane' hidden><form id='qd-write-form'>"
         "<fieldset class='qdidi-fields'><legend class='qdidi-title'>");
  h += T(STR_QIDI_DATA_SELECT);
  h += F("</legend><div class='qdidi-row'><div class='field qdidi-vendor'><label for='qd-write-vendor'>");
  h += T(STR_LBL_VENDOR);
  h += F("</label><select id='qd-write-vendor'></select></div><div class='field qdidi-type'><label for='qd-write-material'>");
  h += T(STR_QIDI_TYPE);
  h += F("</label><select id='qd-write-material'></select></div><div class='field qdidi-color'><label for='qd-write-color-toggle'>");
  h += T(STR_LBL_L_COLOR);
  h += F("</label><select id='qd-write-color' hidden></select>"
         "<div class='qdcolor-picker'><button id='qd-write-color-toggle' class='qdcolor-toggle' type='button'"
         " aria-haspopup='listbox' aria-expanded='false'><span id='qd-write-color-swatch' class='qdcolor-chip'></span>"
         "<span id='qd-write-color-name'></span><span class='qdcolor-arrow'>▾</span></button>"
         "<div id='qd-write-color-options' class='qdcolor-menu' role='listbox' hidden></div></div></div></div></fieldset>"
         "<button id='qd-write-submit' type='submit' data-ic='wr' hidden disabled>");
  h += T(STR_TW_BTN_WRITE);
  h += F("</button><p id='qd-write-state' role='status' class='msg'></p></form></div>");
  writeScript(h);
}
