#pragma once

#include "qidi_record.h"

// Reads inventory filament data. Call on the loop or from a web route,
// never from a display event callback.
bool qidiSuggestForSpool(QidiModel model, int spool_id, QidiProposal& proposal);
