#include "spoolman_uid_mirror.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>

#include "app/app_state.h"
#include "backend_api.h"
#include "hardware/sd_logger.h"
#include "services/server_reach.h"
#include "services/tag_uid.h"
#include "services/user_options.h"

namespace {
bool s_net_failed = false;

int noteMirrorCode(int code) {
  if (serverReachIsNetworkFailure(code)) s_net_failed = true;
  return serverReachNote(code, true);
}
}

bool syncSpoolmanUidMirror(int spool_id, const char* key, const char* current,
                           const char* uid, UidMirrorAction action) {
  if (!backendHasExtraField(key)) return true;
  char next[CARD_UIDS_MAX] = "";
  if (action != UidMirrorAction::ClearAll && current && current[0]) {
    if (action == UidMirrorAction::Remove) cardUidsRemove(current, uid, next, sizeof(next));
    else {
      CardUidsResult result = cardUidsAppend(current, uid, next, sizeof(next));
      if (result == CARD_UIDS_FULL) return false;
      if (result == CARD_UIDS_ALREADY_PRESENT) return true;
    }
  } else if (action == UidMirrorAction::Add) {
    CardUidsResult result = cardUidsAppend("", uid, next, sizeof(next));
    if (result == CARD_UIDS_FULL) return false;
  }
  if (!strcmp(current ? current : "", next)) return true;
  int code = noteMirrorCode(backendPatchExtraField(cfg_spoolman_base, spool_id, key, next));
  logSDf("UID mirror ID=%d %s='%s' HTTP %d", spool_id, key, next, code);
  return code >= 200 && code < 300;
}

bool syncSpoolmanUidMirrors(int spool_id) {
  JsonDocument doc;
  int code = backendGetSpoolJson(cfg_spoolman_base, spool_id, doc, 5000);
  if (code != 200) {
    logSDf("UID mirror ID=%d fresh read failed, HTTP %d", spool_id, code);
    if (serverReachIsNetworkFailure(code)) s_net_failed = true;
    return false;
  }
  char list[CARD_UIDS_MAX] = "";
  size_t used = 0;
  for (JsonObjectConst tag : doc["tags"].as<JsonArrayConst>()) {
    const char* raw = tag["uid"] | "";
    char uid[24];
    tagUidNormalize(raw, uid, sizeof(uid));
    if (!uid[0] || cardUidsContain(list, uid)) continue;
    size_t n = strlen(uid);
    if (used + n + (used ? 1 : 0) >= sizeof(list)) return false;
    if (used) list[used++] = ',';
    memcpy(list + used, uid, n + 1);
    used += n;
  }
  bool ok = true;
  const char* keys[] = { "card_uids", RFID_TAG_FIELD };
  for (const char* key : keys) {
    if (!backendHasExtraField(key)) continue;
    char current[CARD_UIDS_MAX] = "";
    JsonVariantConst value = doc["extra"][key];
    const char* raw = value | "";
    size_t n = strlen(raw);
    if (n >= 2 && raw[0] == '"' && raw[n - 1] == '"') {
      memcpy(current, raw + 1, n - 2);
      current[n - 2] = '\0';
    } else snprintf(current, sizeof(current), "%s", raw);
    if (strcmp(current, list) == 0) continue;
    int status = noteMirrorCode(backendPatchExtraField(cfg_spoolman_base, spool_id, key, list));
    logSDf("UID mirror ID=%d %s='%s' HTTP %d", spool_id, key, list, status);
    ok = ok && status >= 200 && status < 300;
  }
  return ok;
}

bool spoolmanUidMirrorFailedOnNetwork() { return s_net_failed; }
void spoolmanUidMirrorResetNetworkFailure() { s_net_failed = false; }
