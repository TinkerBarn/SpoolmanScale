#include "qidi_write_popup.h"

#include "app/deferred_actions.h"
#include "hardware/sd_logger.h"
#include "info_popup.h"
#include "second_tag_popup.h"
#include "services/backend_api.h"
#include "services/qidi_color_names.h"
#include "services/qidi_record.h"
#include "services/qidi_spool_profile.h"
#include "services/tag_link.h"
#include "services/tag_write.h"
#include "services/user_options.h"
#include "tag_busy_popup.h"
#include "theme.h"
#include "ui_common.h"
#include "lang.h"

namespace {

constexpr QidiModel MODEL = QidiModel::Plus4;
constexpr int SIDE_INSET_PX = 12;
constexpr int TITLE_TOP_PX = 12;
constexpr int SWATCH_SIZE_PX = 20;
constexpr int SWATCH_INSET_PX = 14;
constexpr int ROW_TOP_PX = 53;
constexpr int ROW_GAP_PX = 47;
constexpr int FOOTER_TOP_PX = 246;
constexpr int CONTENT_WIDTH_PX = UI_POPUP_LARGE_W - 2 * SIDE_INSET_PX;
constexpr uint16_t PAGE_ROWS = 4;

enum class Screen { Confirm, Material, Color };
enum Action : int { Idle = -1, Cancel = -2, Back = -3, Previous = -4, Next = -5,
                    Write = -6, PickMaterial = -7, PickColor = -8 };

struct Dialog {
  lv_obj_t* overlay = nullptr;
  Screen screen = Screen::Confirm;
  QidiWriteSelection selection{};
  uint16_t offset = 0;
  uint16_t rows = 0;
  int action = Idle;
  int spool = 0;
  uint32_t job = 0;
  char uid[26] = "";
  bool link = false;
  bool hasMaterial = false;
  bool hasColor = false;
  bool review = false;
};

Dialog dialog;

void onClick(lv_event_t* e) {
  dialog.action = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
}

void bind(lv_obj_t* button, int action) {
  if (!button) return;
  lv_obj_add_event_cb(button, onClick, LV_EVENT_CLICKED,
                     reinterpret_cast<void*>(static_cast<intptr_t>(action)));
}

void addRow(lv_obj_t* box, const char* text, int row, int action, const char* color = nullptr) {
  auto* button = makeListBtn(box, "", text, nullptr);
  if (!button) return;
  lv_obj_set_size(button, CONTENT_WIDTH_PX, UI_TOUCH_MIN);
  lv_obj_set_pos(button, SIDE_INSET_PX, ROW_TOP_PX + row * ROW_GAP_PX);
  bind(button, action);
  if (!color) return;
  auto* swatch = lv_obj_create(button);
  if (!swatch) return;
  lv_obj_set_size(swatch, SWATCH_SIZE_PX, SWATCH_SIZE_PX);
  lv_obj_set_style_radius(swatch, UI_RADIUS_SWATCH, 0);
  lv_obj_align(swatch, LV_ALIGN_LEFT_MID, SWATCH_INSET_PX, 0);
  lv_obj_clear_flag(swatch, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  swatchPaintHex(swatch, color);
}

void addButton(lv_obj_t* box, int column, const char* text, int action) {
  auto* button = lv_btn_create(box);
  if (!button) return;
  constexpr int WIDTH_PX = (UI_POPUP_LARGE_W - 4 * SIDE_INSET_PX) / 3;
  lv_obj_set_size(button, WIDTH_PX, UI_TOUCH_MIN);
  lv_obj_set_pos(button, SIDE_INSET_PX + column * (WIDTH_PX + SIDE_INSET_PX), FOOTER_TOP_PX);
  padLabel(button, text, UI_COL_INK, UI_FONT_BODY);
  if (action == Write) uiBtnRole(button, BTN_CONFIRM);
  else styleLeaveButton(button, nullptr);
  bind(button, action);
}

void title(lv_obj_t* box, const char* text, int y) {
  auto* label = labelOneLine(box, text, UI_FONT_TITLE, CONTENT_WIDTH_PX);
  if (label) lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
}

void addChoice(lv_obj_t* box, QidiCatalogKind kind, bool available, uint8_t id) {
  const bool material = kind == QidiCatalogKind::Material;
  QidiCatalogEntry entry{};
  char label[80];
  const char* caption = T(material ? STR_LBL_MATERIAL : STR_LBL_L_COLOR);
  const bool known = available && qidiCatalogLookup(MODEL, kind, id, entry);
  const char* value = known ? (material ? entry.name : T(qidiColorName(entry.id)))
                            : T(STR_W_U1_UNKNOWN);
  snprintf(label, sizeof(label), "%s: %s", caption, value);
  addRow(box, label, material ? 1 : 2, material ? PickMaterial : PickColor,
         known && !material ? entry.name : nullptr);
}

void confirm(lv_obj_t* box) {
  char target[60];
  snprintf(target, sizeof(target), "#%d  %s", dialog.spool, dialog.uid);
  title(box, target, ROW_TOP_PX);
  addChoice(box, QidiCatalogKind::Material, dialog.hasMaterial, dialog.selection.record.material);
  addChoice(box, QidiCatalogKind::Color, dialog.hasColor, dialog.selection.record.color);
  if (dialog.review || !dialog.hasMaterial || !dialog.hasColor) {
    title(box, T(STR_QIDI_SELECT_PROFILE), ROW_TOP_PX + 3 * ROW_GAP_PX);
  }
  if (dialog.hasMaterial && dialog.hasColor && qidiProfileValid(MODEL, dialog.selection.record)) {
    addButton(box, 2, T(STR_TW_BTN_WRITE), Write);
  }
}

void choices(lv_obj_t* box, QidiCatalogKind kind) {
  const uint16_t count = qidiCatalogCount(MODEL, kind);
  LvListRows rows;
  lvListRowsBegin(&rows, "QIDI profile");
  dialog.rows = 0;
  for (; dialog.rows < PAGE_ROWS && dialog.offset + dialog.rows < count; ++dialog.rows) {
    QidiCatalogEntry entry;
    if (!lvListRowFits(&rows, dialog.rows) || !qidiCatalogAt(MODEL, kind, dialog.offset + dialog.rows, entry)) break;
    const bool color = kind == QidiCatalogKind::Color;
    addRow(box, color ? T(qidiColorName(entry.id)) : entry.name, dialog.rows,
           entry.id, color ? entry.name : nullptr);
  }
  if (dialog.offset) addButton(box, 1, T(STR_QIDI_PREVIOUS), Previous);
  if (dialog.rows && dialog.offset + dialog.rows < count) addButton(box, 2, T(STR_QIDI_NEXT), Next);
}

void draw() {
  releaseScreen(&dialog.overlay);
  auto* box = uiPopupBox(&dialog.overlay, UI_POPUP_LARGE_W, UI_POPUP_LARGE_H);
  if (!box) return;
  uiPopupCloseX(box, onClick, reinterpret_cast<void*>(static_cast<intptr_t>(Cancel)));
  if (dialog.screen == Screen::Confirm) {
    title(box, T(STR_QIDI_WRITE), TITLE_TOP_PX);
    addButton(box, 0, T(STR_CANCEL), Cancel);
    confirm(box);
  } else {
    const bool material = dialog.screen == Screen::Material;
    title(box, T(material ? STR_LBL_MATERIAL : STR_LBL_L_COLOR), TITLE_TOP_PX);
    addButton(box, 0, T(STR_BACK), Back);
    choices(box, material ? QidiCatalogKind::Material : QidiCatalogKind::Color);
  }
}

void selectChoice(uint8_t value) {
  if (dialog.screen == Screen::Material) {
    dialog.selection.record.material = value;
    dialog.hasMaterial = true;
  } else if (dialog.screen == Screen::Color) {
    dialog.selection.record.color = value;
    dialog.hasColor = true;
  }
  dialog.screen = Screen::Confirm;
}

void navigate(int action) {
  if (action == PickMaterial || action == PickColor) {
    dialog.offset = 0;
    dialog.screen = action == PickMaterial ? Screen::Material : Screen::Color;
  } else if (action == Next) dialog.offset += dialog.rows;
  else if (action == Previous) dialog.offset = dialog.offset > PAGE_ROWS ? dialog.offset - PAGE_ROWS : 0;
  else if (action == Back) dialog.screen = Screen::Confirm;
  else if (action >= 0) selectChoice(static_cast<uint8_t>(action));
  draw();
}

void startWrite() {
  if (qidiCatalogRevision(MODEL) != dialog.selection.revision) {
    releaseScreen(&dialog.overlay);
    showInfoPopup(STR_TW_FAILED, STR_QIDI_CATALOG_CHANGED, INFO_WARN);
    return;
  }
  if (!dialog.link && tagLinkCheckOwner(dialog.spool, dialog.uid, true) != 200) {
    releaseScreen(&dialog.overlay);
    showInfoPopup(STR_TW_FAILED, STR_W_TL_FAILED, INFO_WARN);
    return;
  }
  if (!tagWriteRequestQidi(dialog.spool, dialog.selection, dialog.uid, dialog.link, &dialog.job)) {
    releaseScreen(&dialog.overlay);
    showInfoPopup(STR_TW_FAILED, STR_TW_BUSY_WRITE, INFO_WARN);
    return;
  }
  releaseScreen(&dialog.overlay);
  tagBusyShow(false, true);
}

void finishWrite() {
  TagWriteReport report{};
  const bool known = tagQidiWriteResult(dialog.job, report);
  if (known && report.code == TW_BUSY) return;
  dialog.job = 0;
  tagBusyHide();
  if (!known) showInfoPopup(STR_TW_FAILED, STR_TW_ERR_WRITE, INFO_WARN);
  else if (report.code == TW_OK && report.link == TAG_LINK_FAIL) {
    showInfoPopup(STR_TW_OK, STR_QIDI_LINK_FAILED, INFO_WARN);
  } else if (report.code == TW_OK) {
    if (g_tag2_ask && tagQidiLinkSupported()) {
      showSecondQidiTagPopup(dialog.spool, dialog.uid, dialog.selection);
    } else showInfoPopupArg(STR_TW_OK, STR_TW_OK_INFO, T(STR_QIDI_FORMAT), INFO_DONE);
  } else {
    const auto message = report.link_http == BACKEND_NOT_SUPPORTED ?
                         STR_QIDI_LINK_UNSUPPORTED : tagWriteResultString(report.code);
    showInfoPopup(STR_TW_FAILED, message, INFO_WARN);
  }
}

}  // namespace

bool isQidiWritePopupOpen() {
  return dialog.overlay || dialog.job;
}

void showQidiWritePopup(int spoolId, const char* uid, bool link) {
  if (isQidiWritePopupOpen() || spoolId <= 0 || !uid) return;
  if (!tagQidiWritable(uid)) {
    showInfoPopup(STR_TW_FAILED, STR_TW_ERR_OTHER_TAG_W, INFO_WARN);
    return;
  }
  if (link && !tagQidiLinkSupported()) {
    showInfoPopup(STR_TW_FAILED, STR_QIDI_LINK_UNSUPPORTED, INFO_WARN);
    return;
  }
  QidiProposal proposal{};
  if (!qidiSuggestForSpool(MODEL, spoolId, proposal)) {
    showInfoPopup(STR_TW_FAILED, STR_TW_ERR_BACKEND, INFO_WARN);
    return;
  }
  dialog = {};
  dialog.spool = spoolId;
  dialog.link = link;
  dialog.selection = {MODEL, proposal.record, proposal.revision};
  dialog.selection.record.vendor = QIDI_VENDOR_ID;
  dialog.hasMaterial = proposal.record.material != 0;
  dialog.hasColor = proposal.record.color != 0;
  dialog.review = !proposal.materialExact || !proposal.colorExact;
  snprintf(dialog.uid, sizeof(dialog.uid), "%s", uid);
  draw();
}

void handleQidiWritePopupDeferredActions() {
  if (dialog.job) finishWrite();
  if (!dialog.overlay || dialog.action == Idle) return;
  const int action = dialog.action;
  dialog.action = Idle;
  if (action == Write) startWrite();
  else if (action == Cancel) {
    releaseScreen(&dialog.overlay);
    show_tag_view_pending = true;
  } else navigate(action);
}
