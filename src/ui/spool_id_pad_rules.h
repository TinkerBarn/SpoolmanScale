#pragma once

#include <cstring>

inline bool spoolIdPadAcceptsReader(bool tag_present, const char* current_uid,
                                    const char* expected_uid) {
  return !tag_present ||
         (expected_uid && expected_uid[0] && current_uid && strcmp(current_uid, expected_uid) == 0);
}
