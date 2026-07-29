#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16
// LVGL renders directly in the panel's big-endian byte order so the flush can
// hand the buffer to Arduino_GFX untouched (draw16bitBeRGBBitmap) instead of
// byte-swapping every pixel in software. Must stay in sync with the flush call.
#define LV_COLOR_16_SWAP 1
#define LV_MEM_CUSTOM 0
#define LV_MEM_SIZE (96U * 1024U)
#define LV_TICK_CUSTOM 0
#define LV_DPI_DEF 130

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 1

#define LV_USE_TABVIEW 1
#define LV_USE_TEXTAREA 1
#define LV_USE_KEYBOARD 1
#define LV_USE_DROPDOWN 1
#define LV_USE_SPINBOX 1
#define LV_USE_SWITCH 1
#define LV_USE_MSGBOX 1
#define LV_USE_BAR 1

#endif
