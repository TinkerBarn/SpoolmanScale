#pragma once

// Open from the loop after leaving the previous tag dialog.
void showQidiWritePopup(int spoolId, const char* uid, bool link);
void handleQidiWritePopupDeferredActions();
bool isQidiWritePopupOpen();
