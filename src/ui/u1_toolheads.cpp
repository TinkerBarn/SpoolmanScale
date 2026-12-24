#include "ui/u1_toolheads.h"

#include <ArduinoJson.h>

#include "services/backend_api.h"
#include "services/backend.h"
#include "hardware/sd_logger.h"
#include "lang.h"
#include "services/text_util.h"
#include "ui/theme.h"
#include "ui/ui_common.h"

namespace {
constexpr int kColumns = 2, kHeads = 4;
constexpr int kGapPx = 8, kInsetPx = 8, kCardMaxHeightPx = 108;
constexpr int kIconWidthPx = 26, kFinHeightPx = 3;
constexpr int kIconX = 12, kTextX = 50, kRightPadPx = 10;
constexpr int kContentHeightPx = 60;
constexpr int kActionPadPx = 5;

// The full tile remains a native focusable button. Drawing its contents in
// one pass leaves the LVGL pool free for the overlays shown after a tap.
void bar(lv_draw_ctx_t* ctx, const lv_area_t& rect, uint32_t color, lv_coord_t radius) {
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_color = lv_color_hex(color);
  d.bg_opa = LV_OPA_COVER;
  d.radius = radius;
  lv_draw_rect(ctx, &d, &rect);
}

void nozzle(lv_draw_ctx_t* ctx, int x, int y, const AmsSlotTray& tray) {
  const uint32_t ink = tray.exists ? UI_COL_INK_2 : UI_COL_INK_SOFT;
  lv_area_t stem; lv_area_set(&stem, x+9, y, x+16, y+5);
  bar(ctx, stem, ink, UI_RADIUS_GAUGE_INNER);
  for (int fin = 0; fin < 3; fin++) {
    lv_area_t rib;
    const int top = y+7+fin*5;
    lv_area_set(&rib, x+2, top, x+kIconWidthPx-3, top+kFinHeightPx-1);
    bar(ctx, rib, ink, UI_RADIUS_GAUGE_INNER);
  }
  lv_draw_rect_dsc_t tip;
  lv_draw_rect_dsc_init(&tip);
  tip.bg_color = lv_color_hex(ink);
  tip.bg_opa = LV_OPA_COVER;
  const lv_point_t points[] = {{(lv_coord_t)(x+5),(lv_coord_t)(y+22)},
    {(lv_coord_t)(x+20),(lv_coord_t)(y+22)}, {(lv_coord_t)(x+13),(lv_coord_t)(y+31)}};
  lv_draw_polygon(ctx, &tip, points, 3);

  lv_area_t strip; lv_area_set(&strip, x, y+38, x+kIconWidthPx-1, y+44);
  bar(ctx, strip, UI_COL_INK_SOFT, UI_RADIUS_SWATCH);
  lv_area_increase(&strip, -1, -1);
  bar(ctx, strip, UI_COL_SURFACE, UI_RADIUS_SWATCH);
  if (!tray.exists || !tray.color.valid) return;
  tip.bg_color = lv_color_hex(tray.color.rgb);
  tip.bg_opa = tray.color.alpha;
  tip.radius = UI_RADIUS_SWATCH;
  lv_draw_rect(ctx, &tip, &strip);
}

struct Line {
  const lv_font_t* font;
  uint32_t color;
  int top;
};

void textLine(lv_draw_ctx_t* ctx, const lv_area_t& bounds, Line spec, const char* text) {
  char line[64];
  utf8Cut(text, sizeof(line)-1, line, sizeof(line));
  const int left = bounds.x1 + kTextX, right = bounds.x2 - kRightPadPx;
  uiFitLine(line, sizeof(line), spec.font, right-left+1);
  lv_draw_label_dsc_t d;
  lv_draw_label_dsc_init(&d);
  d.font = spec.font;
  d.color = lv_color_hex(spec.color);
  const int cy = (bounds.y1+bounds.y2-kContentHeightPx)/2 + spec.top;
  lv_area_t area; lv_area_set(&area, left, cy, right, cy+lv_font_get_line_height(spec.font));
  lv_draw_label(ctx, &d, &area, line, nullptr);
}

void drawAction(lv_draw_ctx_t* ctx, const lv_area_t& box) {
  const char* text = T(STR_W_U1_ASSIGN);
  const int width = uiTextWidth(text, UI_FONT_CAPTION);
  const int right = box.x2-kRightPadPx, top = (box.y1+box.y2-kContentHeightPx)/2;
  lv_area_t chip;
  lv_area_set(&chip, right-width-2*kActionPadPx, top-1, right, top+lv_font_get_line_height(UI_FONT_CAPTION));
  lv_draw_rect_dsc_t button;
  lv_draw_rect_dsc_init(&button);
  button.bg_color = lv_color_hex(UI_COL_ACCENT);
  button.bg_opa = LV_OPA_COVER;
  button.border_color = lv_color_hex(UI_COL_ACCENT);
  button.border_width = 1;
  button.border_opa = LV_OPA_COVER;
  button.radius = UI_RADIUS_BTN;
  lv_draw_rect(ctx, &button, &chip);
  chip.x1 += kActionPadPx;
  chip.y1++;
  lv_draw_label_dsc_t d;
  lv_draw_label_dsc_init(&d);
  d.font = UI_FONT_CAPTION;
  d.color = lv_color_hex(UI_COL_ON_ACCENT);
  lv_draw_label(ctx, &d, &chip, text, nullptr);
}

void drawCard(lv_event_t* e) {
  lv_obj_t* card = lv_event_get_target(e);
  const auto* state = static_cast<const AmsSlotState*>(lv_event_get_user_data(e));
  const auto index = reinterpret_cast<intptr_t>(lv_obj_get_user_data(card));
  const auto* tray = &state->unit[0].tray[index];
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_area_t box; lv_obj_get_coords(card, &box);
  char head[32];
  snprintf(head, sizeof(head), "%s %u", T(STR_W_U1_CHANNEL), unsigned(tray->tray_id)+1);
  nozzle(ctx, box.x1+kIconX, (box.y1+box.y2-44)/2, *tray);
  const bool pick = lv_obj_has_flag(card, LV_OBJ_FLAG_USER_1);
  lv_area_t heading = box;
  if (pick) {
    drawAction(ctx, box);
    heading.x2 -= uiTextWidth(T(STR_W_U1_ASSIGN), UI_FONT_CAPTION) + 3*kActionPadPx;
  }
  textLine(ctx, heading, {UI_FONT_CAPTION, UI_COL_INK_2, 0}, head);
  const char* material = tray->exists ? (tray->type[0] ? tray->type : T(STR_W_U1_LOADED)) : T(STR_W_U1_EMPTY);
  char title[48];
  const char* variant = tray->name;
  snprintf(title, sizeof(title), "%s%s%s", material, variant[0] ? " " : "", variant);
  textLine(ctx, box, {UI_FONT_BODY, UI_COL_INK, 18}, title);
  const char* vendor = state->u1_vendor[index];
  char amount[16] = {};
  if (tray->spool_id > 0) {
    if (tray->remain_g >= 0) snprintf(amount, sizeof(amount), "%d g", tray->remain_g);
    else copyT(amount, sizeof(amount), STR_W_U1_UNKNOWN);
  }
  char stock[64];
  snprintf(stock, sizeof(stock), "%s%s%s", amount, amount[0] && vendor[0] ? " / " : "", vendor);
  if (stock[0]) textLine(ctx, box, {UI_FONT_SMALL, UI_COL_INK_2, 42}, stock);
}

void styleCard(lv_obj_t* card) {
  lv_obj_set_style_bg_color(card, lv_color_hex(UI_COL_CHIP), 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(UI_COL_ROW_PRESSED), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(card, UI_RADIUS_BOX, 0);
  lv_obj_set_style_border_width(card, UI_LEAVE_BORDER_W, 0);
  lv_obj_set_style_border_color(card, lv_color_hex(UI_COL_RULE), 0);
  lv_obj_set_style_border_color(card, lv_color_hex(UI_COL_ACCENT), LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(card, 0, 0);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
}
}

bool uiU1Toolheads(lv_obj_t* parent, const AmsSlotState& state, lv_event_cb_t clicked, bool picking) {
  lv_obj_update_layout(parent);
  const int width = (lv_obj_get_width(parent) - 2*kInsetPx - kGapPx)/kColumns;
  const int room = (lv_obj_get_height(parent) - 2*kInsetPx - kGapPx)/2;
  const int height = room < kCardMaxHeightPx ? room : kCardMaxHeightPx;
  const bool can_assign = strcmp(state.state, "printing") != 0;
  for (int i = 0; i < kHeads; ++i) {
    const auto& tray = state.unit[0].tray[i];
    lv_obj_t* card = lv_btn_create(parent);
    if (!card) return false;
    lv_obj_set_pos(card, kInsetPx+(i%kColumns)*(width+kGapPx), kInsetPx+(i/kColumns)*(height+kGapPx));
    lv_obj_set_size(card, width, height);
    styleCard(card);
    // The existing picker encodes (unit << 8) | tray; the U1's only unit is zero.
    lv_obj_set_user_data(card, reinterpret_cast<void*>(static_cast<intptr_t>(tray.tray_id)));
    lv_obj_add_event_cb(card, drawCard, LV_EVENT_DRAW_MAIN_END, const_cast<AmsSlotState*>(&state));
    if (picking && can_assign) lv_obj_add_flag(card, LV_OBJ_FLAG_USER_1);
    if (picking || tray.exists) lv_obj_add_event_cb(card, clicked, LV_EVENT_CLICKED, nullptr);
    else lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);
  }
  return true;
}


namespace {
constexpr int kSpoolSwatchPx = 27;
constexpr int kSpoolLineX = 47;
constexpr int kSpoolLineWidthPx = 398;
constexpr uint32_t kSpoolReadTimeoutMs = 1800;

void spoolLine(lv_obj_t* card, const char* text, bool headline) {
  lv_obj_t* label = lv_label_create(card);
  if (!label) return;
  lv_obj_set_width(label, kSpoolLineWidthPx);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, headline ? UI_FONT_BODY : UI_FONT_CAPTION, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(headline ? UI_COL_INK : UI_COL_INK_2), 0);
  lv_obj_set_pos(label, kSpoolLineX, headline ? 4 : 25);
}

void spoolSwatch(lv_obj_t* card, const SpoolColor& color) {
  lv_obj_t* swatch = lv_obj_create(card);
  if (!swatch) return;
  lv_obj_set_size(swatch, kSpoolSwatchPx, kSpoolSwatchPx);
  lv_obj_align(swatch, LV_ALIGN_LEFT_MID, kInsetPx, 0);
  lv_obj_set_style_radius(swatch, UI_RADIUS_SWATCH, 0);
  lv_obj_set_style_border_width(swatch, UI_LEAVE_BORDER_W, 0);
  lv_obj_set_style_border_color(swatch, lv_color_hex(UI_COL_RULE), 0);
  lv_obj_set_style_bg_color(swatch, lv_color_hex(color.valid ? color.rgb : UI_COL_SURFACE), 0);
  lv_obj_set_style_bg_opa(swatch, color.valid ? color.alpha : LV_OPA_COVER, 0);
  lv_obj_clear_flag(swatch, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
}
}

void uiU1SpoolCard(lv_obj_t* card, int spool_id, const char* fallback) {
  if (!card || spool_id <= 0) return;
  JsonDocument doc;
  const int code = backendGetSpoolJson(backendBaseUrl(), spool_id, doc, kSpoolReadTimeoutMs);
  if (code != 200) logSDf("U1: selected spool %d details unavailable, HTTP %d", spool_id, code);
  lv_obj_clean(card);
  const JsonObjectConst fil = doc["filament"];
  SpoolColor color = {};
  spoolColorParse(fil["color_hex"] | "", &color);
  spoolSwatch(card, color);
  char title[110];
  const char* name = fil["name"] | "";
  if (name[0]) snprintf(title, sizeof(title), "#%d  %s", spool_id, name);
  else utf8Cut(fallback, sizeof(title)-1, title, sizeof(title));
  spoolLine(card, title, true);
  char stock[32];
  const auto weight = doc["remaining_weight"];
  if (!weight.isNull() && weight.as<float>() >= 0) snprintf(stock, sizeof(stock), "%.0f g", weight.as<float>());
  else copyT(stock, sizeof(stock), STR_W_U1_UNKNOWN);
  const char* vendor = fil["vendor"]["name"] | "";
  const char* material = fil["material"] | "";
  const char* subtype = fil["material_subgroup"] | "";
  char detail[144];
  snprintf(detail, sizeof(detail), "%s%s%s%s%s%s%s", stock, vendor[0] ? "  |  " : "", vendor,
           material[0] ? "  |  " : "", material, subtype[0] ? " / " : "", subtype);
  spoolLine(card, detail, false);
}

static void drawPrinterIcon(lv_event_t* e) {
  lv_area_t box;
  lv_obj_get_coords(lv_event_get_target(e), &box);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  const int x = box.x1 + 1;
  const int y = box.y1 + 2;
  const uint32_t ink = UI_COL_INK_2;
  // Open printer frame, gantry, nozzle and bed.
  lv_area_t bar_area;
  const int rails[][4] = {{0,0,14,1}, {0,0,1,13}, {13,0,14,13},
                          {2,4,12,5}, {6,5,8,8}, {3,11,11,12}};
  for (const auto& rail : rails) {
    lv_area_set(&bar_area, x+rail[0], y+rail[1], x+rail[2], y+rail[3]);
    bar(ctx, bar_area, ink, UI_RADIUS_GAUGE_INNER);
  }
}

void uiU1Status(lv_obj_t* label, const char* text, bool ready) {
  if (!label) return;
  lv_label_set_text(label, text);
  lv_obj_set_style_text_color(label, lv_color_hex(ready ? UI_COL_ACCENT : UI_COL_INK_2), 0);
}

void uiU1StatusInit(lv_obj_t* label) {
  constexpr int kStatusIconGutterPx = 23;
  lv_obj_set_style_pad_left(label, kStatusIconGutterPx, 0);
  lv_obj_add_event_cb(label, drawPrinterIcon, LV_EVENT_DRAW_MAIN_END, nullptr);
}
