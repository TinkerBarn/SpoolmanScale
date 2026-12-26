#include "qidi_color_names.h"

StringID qidiColorName(uint16_t id) {
  switch (id) {
    case 1: return STR_QIDI_COLOR_WHITE;
    case 2: return STR_QIDI_COLOR_BLACK;
    case 3: return STR_QIDI_COLOR_LIGHT_BLUE_GRAY;
    case 4: return STR_QIDI_COLOR_NEON_GREEN;
    case 5: return STR_QIDI_COLOR_MINT_GREEN;
    case 6: return STR_QIDI_COLOR_ROYAL_BLUE;
    case 7: return STR_QIDI_COLOR_LIGHT_MAGENTA;
    case 8: return STR_QIDI_COLOR_LEMON_YELLOW;
    case 9: return STR_QIDI_COLOR_FOREST_GREEN;
    case 10: return STR_QIDI_COLOR_LIGHT_SKY_BLUE;
    case 11: return STR_QIDI_COLOR_ULTRAMARINE_BLUE;
    case 12: return STR_QIDI_COLOR_LAVENDER;
    case 13: return STR_QIDI_COLOR_LIME_YELLOW;
    case 14: return STR_QIDI_COLOR_COBALT_BLUE;
    case 15: return STR_QIDI_COLOR_SKY_BLUE;
    case 16: return STR_QIDI_COLOR_VIOLET;
    case 17: return STR_QIDI_COLOR_CORAL_PINK;
    case 18: return STR_QIDI_COLOR_BRIGHT_RED;
    case 19: return STR_QIDI_COLOR_CREAM_WHITE;
    case 20: return STR_QIDI_COLOR_BLUE_GRAY;
    case 21: return STR_QIDI_COLOR_DARK_BROWN;
    case 22: return STR_QIDI_COLOR_KHAKI_BEIGE;
    case 23: return STR_QIDI_COLOR_ORANGE;
    case 24: return STR_QIDI_COLOR_OCHRE;
    default: return STR_QIDI_COLOR_ID;
  }
}
