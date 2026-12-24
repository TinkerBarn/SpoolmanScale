#pragma once

enum class UidMirrorAction { Add, Remove, ClearAll };

bool syncSpoolmanUidMirror(int spool_id, const char* key, const char* current,
                           const char* uid, UidMirrorAction action);
bool syncSpoolmanUidMirrors(int spool_id);
bool spoolmanUidMirrorFailedOnNetwork();
void spoolmanUidMirrorResetNetworkFailure();
