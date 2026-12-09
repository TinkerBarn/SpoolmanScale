#pragma once

#include <lvgl.h>
#include "services/ams_slots.h"

// A U1 reports one fixed bank of four toolheads. Each card is one LVGL object.
bool uiU1Toolheads(lv_obj_t* parent, const AmsSlotState& state,
                   lv_event_cb_t clicked, bool picking);


constexpr int U1_SPOOL_CARD_H_PX = 46;
void uiU1SpoolCard(lv_obj_t* card, int spool_id, const char* fallback);
void uiU1Status(lv_obj_t* label, const char* text, bool ready);
void uiU1StatusInit(lv_obj_t* label);
