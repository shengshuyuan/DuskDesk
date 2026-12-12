// -*- coding: utf-8 -*-
// [INPUT]: LVGL、Noto Sans SC 生成字库、Material Symbols 图标字库与暮蓝壁纸。
// [OUTPUT]: 暮蓝远山配色、玻璃样式、顶栏构建器与 Wi-Fi/电量状态胶囊。
// [POS]: 6.2 寸桌面主页与全功能页共用的设计系统底座。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// 设计规范色板：暮蓝远山 / 黄昏橙
#define DUSK_COL_ORANGE       0xFF9D52u
#define DUSK_COL_WARM_TEXT    0xFFD0A9u
#define DUSK_COL_TEXT         0xFFF7EDu
#define DUSK_COL_MUTED        0xD1DFF1u
#define DUSK_COL_SUBTLE       0x9BB2CFu
#define DUSK_COL_DARK         0x162A47u
#define DUSK_COL_INPUT_BG     0x0E1E36u
#define DUSK_COL_SHEET_BG     0x0A172Cu
#define DUSK_COL_GLASS_TOP    0x27456Du
#define DUSK_COL_GLASS_BOT    0x152946u
#define DUSK_COL_LIGHT_TOP    0x9BC7F2u
#define DUSK_COL_LIGHT_BOT    0x4F78ACu
#define DUSK_COL_RIM          0xBEDFFFu
#define DUSK_COL_KEY_BG       0x1E365Cu
#define DUSK_COL_KEY_CTRL     0x2B4B7Cu
#define DUSK_COL_BAT_OK       0x8CE3B4u
#define DUSK_COL_BAT_LOW      0xFF9D52u

typedef enum {
    DUSK_BAT_UNKNOWN = 0,
    DUSK_BAT_USB_ONLY,
    DUSK_BAT_BATTERY,
} dusk_bat_state_t;

typedef struct {
    bool wifi_online;
    int wifi_level;  // 0..4
    char wifi_ssid[33];
    dusk_bat_state_t bat_state;
    int bat_percent; // 0..100 or -1
    bool bat_charging;
} dusk_system_status_t;

typedef struct {
    lv_obj_t *root;
    lv_obj_t *wifi_icon;
    lv_obj_t *bat_frame;
    lv_obj_t *bat_fill;
    lv_obj_t *bat_tip;
    lv_obj_t *bat_bolt;
    lv_obj_t *bat_text;
    bool has_drawn;
    dusk_system_status_t last_drawn;
} dusk_status_pill_t;

void dusk_theme_init(void);

const lv_font_t *dusk_font_18(void);
const lv_font_t *dusk_font_24(void);
const lv_font_t *dusk_font_30(void);
const lv_font_t *dusk_font_digits_72(void);
const lv_font_t *dusk_font_digits_bold_84(void);
const lv_font_t *dusk_font_digits_96(void);
const lv_font_t *dusk_font_icon_20(void);
const lv_font_t *dusk_font_icon_30(void);
const lv_image_dsc_t *dusk_wallpaper_dsc(void);

lv_obj_t *dusk_box(lv_obj_t *parent, int x, int y, int w, int h);
lv_obj_t *dusk_label(lv_obj_t *parent, const char *text, int x, int y, int w,
                     uint32_t color, const lv_font_t *font);
lv_obj_t *dusk_create_wallpaper(lv_obj_t *parent, uint8_t scrim_opa);
void dusk_apply_glass_panel(lv_obj_t *obj, int radius);
void dusk_apply_light_glass(lv_obj_t *obj, int radius);
void dusk_apply_button_style(lv_obj_t *btn, bool primary, int radius);
void dusk_set_selected(lv_obj_t *btn, bool selected);
lv_obj_t *dusk_create_button(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                             lv_event_cb_t cb, void *user_data, bool primary,
                             const lv_font_t *font);

lv_obj_t *dusk_create_topbar(lv_obj_t *parent, const char *title,
                             lv_event_cb_t back_cb, void *back_ctx,
                             dusk_status_pill_t *pill_out,
                             lv_event_cb_t status_cb, void *status_ctx);

void dusk_status_set_wifi(bool online, int level, const char *ssid);
void dusk_status_set_battery(dusk_bat_state_t state, int percent, bool charging);
void dusk_status_get(dusk_system_status_t *out);

void dusk_status_pill_create(lv_obj_t *parent, dusk_status_pill_t *pill,
                             lv_event_cb_t click_cb, void *user_data);
void dusk_status_pill_refresh(dusk_status_pill_t *pill);

#ifdef __cplusplus
}
#endif
