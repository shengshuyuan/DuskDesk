// -*- coding: utf-8 -*-
// [INPUT]: dusk_theme.h、Noto 字库、Material Symbols 与 dusk_wallpaper.jpg（宿主测试沿用 dusk_wallpaper_art）。
// [OUTPUT]: 暮蓝远山样式实现、顶栏与动态更新的 Wi-Fi/电量状态胶囊。
// [POS]: UI 公共层实现，向主页与所有子应用提供一致材质、字阶和状态展示。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_theme.h"

#include <stdio.h>
#include <string.h>

#include "app_assets.h"
#include "material_symbols.h"

LV_FONT_DECLARE(dusk_noto_18);
LV_FONT_DECLARE(dusk_noto_24);
LV_FONT_DECLARE(dusk_noto_30);
LV_FONT_DECLARE(dusk_digits_72);
LV_FONT_DECLARE(dusk_digits_bold_84);
LV_FONT_DECLARE(dusk_digits_96);
LV_FONT_DECLARE(font_material_symbols_20_4);
LV_FONT_DECLARE(font_material_symbols_30_4);

#ifdef ESP_PLATFORM
#include "display/lvgl_display/jpg/jpeg_to_image.h"
#include "esp_log.h"
extern const uint8_t _binary_dusk_wallpaper_jpg_start[];
extern const uint8_t _binary_dusk_wallpaper_jpg_end[];
static const char *WALL_TAG = "dusk_theme";
static lv_image_dsc_t s_wallpaper;
static uint8_t *s_wallpaper_buf = NULL;
static bool s_wallpaper_ready = false;

static void ensure_wallpaper_decoded(void) {
    if (s_wallpaper_ready) return;
    s_wallpaper_ready = true;
    size_t out_len = 0, w = 0, h = 0, stride = 0;
    const size_t jpg_len = (size_t)(_binary_dusk_wallpaper_jpg_end - _binary_dusk_wallpaper_jpg_start);
    esp_err_t err = jpeg_to_image(_binary_dusk_wallpaper_jpg_start, jpg_len,
                                  &s_wallpaper_buf, &out_len, &w, &h, &stride);
    if (err == ESP_OK && s_wallpaper_buf) {
        s_wallpaper.header.magic = LV_IMAGE_HEADER_MAGIC;
        s_wallpaper.header.cf = LV_COLOR_FORMAT_RGB565;
        s_wallpaper.header.w = (w >= 1280u) ? 1280u : (uint32_t)w;
        s_wallpaper.header.h = (h >= 452u) ? 452u : (uint32_t)h;
        s_wallpaper.header.stride = (uint32_t)stride;
        s_wallpaper.data_size = (uint32_t)out_len;
        s_wallpaper.data = s_wallpaper_buf;
    } else {
        ESP_LOGW(WALL_TAG, "⚠️ 解码暮蓝壁纸失败: %s", esp_err_to_name(err));
    }
}
#else
extern const uint8_t dusk_wallpaper_art[];

static const lv_image_dsc_t s_wallpaper = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RGB565,
        .w = 1280,
        .h = 452,
        .stride = 1280 * 2,
    },
    .data_size = 1280 * 452 * 2,
    .data = dusk_wallpaper_art,
};
static void ensure_wallpaper_decoded(void) {}
#endif

static lv_font_t s_font_18;
static lv_font_t s_font_24;
static lv_font_t s_font_30;
static bool s_inited = false;
static dusk_system_status_t s_sys = {
    .wifi_online = false,
    .wifi_level = 0,
    .wifi_ssid = "",
    .bat_state = DUSK_BAT_UNKNOWN,
    .bat_percent = -1,
    .bat_charging = false,
};

void dusk_theme_init(void) {
    if (s_inited) return;
    s_font_24 = dusk_noto_24;
    s_font_24.fallback = app_assets_font_ui_25();

    s_font_18 = dusk_noto_18;
    s_font_18.fallback = &s_font_24;

    s_font_30 = dusk_noto_30;
    s_font_30.fallback = &s_font_24;
    s_inited = true;
}

const lv_font_t *dusk_font_18(void) {
    if (!s_inited) dusk_theme_init();
    return &s_font_18;
}

const lv_font_t *dusk_font_24(void) {
    if (!s_inited) dusk_theme_init();
    return &s_font_24;
}

const lv_font_t *dusk_font_30(void) {
    if (!s_inited) dusk_theme_init();
    return &s_font_30;
}

const lv_font_t *dusk_font_digits_72(void) { return &dusk_digits_72; }
const lv_font_t *dusk_font_digits_bold_84(void) { return &dusk_digits_bold_84; }
const lv_font_t *dusk_font_digits_96(void) { return &dusk_digits_96; }
const lv_font_t *dusk_font_icon_20(void) { return &font_material_symbols_20_4; }
const lv_font_t *dusk_font_icon_30(void) { return &font_material_symbols_30_4; }
const lv_image_dsc_t *dusk_wallpaper_dsc(void) {
    ensure_wallpaper_decoded();
    return s_wallpaper.data ? &s_wallpaper : NULL;
}

lv_obj_t *dusk_box(lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t *dusk_label(lv_obj_t *parent, const char *text, int x, int y, int w,
                     uint32_t color, const lv_font_t *font) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_pos(obj, x, y);
    if (w > 0) lv_obj_set_width(obj, w);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    if (font) lv_obj_set_style_text_font(obj, font, 0);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    lv_label_set_text(obj, text ? text : "");
    return obj;
}

lv_obj_t *dusk_create_wallpaper(lv_obj_t *parent, uint8_t scrim_opa) {
    ensure_wallpaper_decoded();
    lv_obj_t *img = lv_image_create(parent);
    if (s_wallpaper.data) {
        lv_image_set_src(img, &s_wallpaper);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_TOP_LEFT);
    } else {
        lv_obj_set_style_bg_color(img, lv_color_hex(DUSK_COL_DARK), 0);
        lv_obj_set_style_bg_opa(img, LV_OPA_COVER, 0);
    }
    lv_obj_set_pos(img, 0, 0);
    lv_obj_set_size(img, 1280, 452);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    if (scrim_opa > 0) {
        lv_obj_t *scrim = dusk_box(parent, 0, 0, 1280, 452);
        lv_obj_set_style_bg_color(scrim, lv_color_hex(0x061222), 0);
        lv_obj_set_style_bg_opa(scrim, scrim_opa, 0);
        lv_obj_remove_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    }
    return img;
}

void dusk_apply_glass_panel(lv_obj_t *obj, int radius) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(DUSK_COL_GLASS_TOP), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(DUSK_COL_GLASS_BOT), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(obj, 168, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(DUSK_COL_RIM), 0);
    lv_obj_set_style_border_opa(obj, 88, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

void dusk_apply_light_glass(lv_obj_t *obj, int radius) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(DUSK_COL_LIGHT_TOP), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(DUSK_COL_LIGHT_BOT), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(obj, 64, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xCFE6FF), 0);
    lv_obj_set_style_border_opa(obj, 112, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

void dusk_apply_button_style(lv_obj_t *btn, bool primary, int radius) {
    lv_obj_set_style_radius(btn, radius, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(primary ? DUSK_COL_ORANGE : 0x5B86BE), 0);
    lv_obj_set_style_bg_opa(btn, primary ? LV_OPA_COVER : 64, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(primary ? DUSK_COL_ORANGE : DUSK_COL_RIM), 0);
    lv_obj_set_style_border_opa(btn, primary ? LV_OPA_COVER : 96, 0);

    lv_obj_set_style_bg_color(btn, lv_color_hex(primary ? 0xFFB57A : 0x89B5EA), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, primary ? LV_OPA_COVER : 112, LV_STATE_PRESSED);

    if (!primary) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xD48349), LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(btn, 64, LV_STATE_CHECKED);
        lv_obj_set_style_border_width(btn, 2, LV_STATE_CHECKED);
        lv_obj_set_style_border_color(btn, lv_color_hex(DUSK_COL_ORANGE), LV_STATE_CHECKED);
        lv_obj_set_style_border_opa(btn, LV_OPA_COVER, LV_STATE_CHECKED);
    }
    lv_obj_set_style_opa(btn, LV_OPA_50, LV_STATE_DISABLED);
}

void dusk_set_selected(lv_obj_t *btn, bool selected) {
    if (!btn) return;
    if (lv_obj_has_state(btn, LV_STATE_CHECKED) == selected) return;
    if (selected) lv_obj_add_state(btn, LV_STATE_CHECKED);
    else lv_obj_remove_state(btn, LV_STATE_CHECKED);
}

lv_obj_t *dusk_create_button(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                             lv_event_cb_t cb, void *user_data, bool primary,
                             const lv_font_t *font) {
    lv_obj_t *obj = lv_button_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    dusk_apply_button_style(obj, primary, 16);
    if (cb) lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, user_data);

    lv_obj_t *lbl = dusk_label(obj, text, 0, 0, w - 16,
                               primary ? DUSK_COL_DARK : DUSK_COL_TEXT,
                               font ? font : dusk_font_24());
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(lbl);
    return obj;
}

lv_obj_t *dusk_create_topbar(lv_obj_t *parent, const char *title,
                             lv_event_cb_t back_cb, void *back_ctx,
                             dusk_status_pill_t *pill_out,
                             lv_event_cb_t status_cb, void *status_ctx) {
    lv_obj_t *bar = dusk_box(parent, 0, 0, 1280, 78);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *back = lv_button_create(bar);
    lv_obj_remove_style_all(back);
    lv_obj_set_pos(back, 40, 22);
    lv_obj_set_size(back, 118, 44);
    dusk_apply_button_style(back, false, 22);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x132744), 0);
    lv_obj_set_style_bg_opa(back, 175, 0);
    lv_obj_set_flex_flow(back, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(back, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(back, 8, 0);
    if (back_cb) lv_obj_add_event_cb(back, back_cb, LV_EVENT_CLICKED, back_ctx);

    lv_obj_t *home_ico = lv_label_create(back);
    lv_obj_set_style_text_font(home_ico, dusk_font_icon_20(), 0);
    lv_obj_set_style_text_color(home_ico, lv_color_hex(DUSK_COL_TEXT), 0);
    lv_label_set_text(home_ico, MATERIAL_SYMBOLS_HOME);

    lv_obj_t *home_txt = lv_label_create(back);
    lv_obj_set_style_text_font(home_txt, dusk_font_18(), 0);
    lv_obj_set_style_text_color(home_txt, lv_color_hex(DUSK_COL_TEXT), 0);
    lv_label_set_text(home_txt, "主页");

    dusk_label(bar, title, 176, 26, 460, DUSK_COL_TEXT, dusk_font_30());

    if (pill_out) {
        dusk_status_pill_create(bar, pill_out, status_cb, status_ctx);
    }
    return bar;
}

void dusk_status_set_wifi(bool online, int level, const char *ssid) {
    s_sys.wifi_online = online;
    if (level < 0) level = 0;
    if (level > 4) level = 4;
    s_sys.wifi_level = online ? level : 0;
    if (online && ssid && ssid[0] != '\0') {
        snprintf(s_sys.wifi_ssid, sizeof(s_sys.wifi_ssid), "%s", ssid);
    } else if (!online) {
        s_sys.wifi_ssid[0] = '\0';
    }
}

void dusk_status_set_battery(dusk_bat_state_t state, int percent, bool charging) {
    s_sys.bat_state = state;
    s_sys.bat_percent = (state == DUSK_BAT_BATTERY && percent >= 0 && percent <= 100) ? percent : -1;
    s_sys.bat_charging = (state == DUSK_BAT_BATTERY) && charging;
}

void dusk_status_get(dusk_system_status_t *out) {
    if (out) *out = s_sys;
}

void dusk_status_pill_create(lv_obj_t *parent, dusk_status_pill_t *pill,
                             lv_event_cb_t click_cb, void *user_data) {
    if (!parent || !pill) return;
    memset(pill, 0, sizeof(*pill));

    lv_obj_t *root = lv_button_create(parent);
    lv_obj_remove_style_all(root);
    lv_obj_set_size(root, LV_SIZE_CONTENT, 42);
    lv_obj_align(root, LV_ALIGN_TOP_RIGHT, -40, 22);
    lv_obj_set_style_radius(root, 21, 0);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x11233F), 0);
    lv_obj_set_style_bg_opa(root, 185, 0);
    lv_obj_set_style_border_width(root, 1, 0);
    lv_obj_set_style_border_color(root, lv_color_hex(DUSK_COL_RIM), 0);
    lv_obj_set_style_border_opa(root, 88, 0);
    lv_obj_set_style_bg_opa(root, 225, LV_STATE_PRESSED);
    lv_obj_set_style_pad_hor(root, 16, 0);
    lv_obj_set_style_pad_column(root, 10, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (click_cb) {
        lv_obj_add_event_cb(root, click_cb, LV_EVENT_CLICKED, user_data);
    } else {
        lv_obj_remove_flag(root, LV_OBJ_FLAG_CLICKABLE);
    }

    pill->wifi_icon = lv_label_create(root);
    lv_obj_set_style_text_font(pill->wifi_icon, dusk_font_icon_20(), 0);
    lv_obj_set_style_text_color(pill->wifi_icon, lv_color_hex(DUSK_COL_TEXT), 0);

    lv_obj_t *sep = lv_obj_create(root);
    lv_obj_remove_style_all(sep);
    lv_obj_set_size(sep, 1, 16);
    lv_obj_set_style_bg_color(sep, lv_color_hex(DUSK_COL_RIM), 0);
    lv_obj_set_style_bg_opa(sep, 92, 0);
    lv_obj_remove_flag(sep, LV_OBJ_FLAG_CLICKABLE);

    // 充电 / USB / 未知状态下使用矢量符号；有电池未充电时展示精绘水平电池槽
    pill->bat_bolt = lv_label_create(root);
    lv_obj_set_style_text_font(pill->bat_bolt, dusk_font_icon_20(), 0);
    lv_obj_set_style_text_color(pill->bat_bolt, lv_color_hex(DUSK_COL_BAT_OK), 0);
    lv_obj_remove_flag(pill->bat_bolt, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *bat_wrap = lv_obj_create(root);
    lv_obj_remove_style_all(bat_wrap);
    lv_obj_set_size(bat_wrap, 30, 16);
    lv_obj_remove_flag(bat_wrap, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    pill->bat_frame = lv_obj_create(bat_wrap);
    lv_obj_remove_style_all(pill->bat_frame);
    lv_obj_set_pos(pill->bat_frame, 0, 1);
    lv_obj_set_size(pill->bat_frame, 26, 14);
    lv_obj_set_style_radius(pill->bat_frame, 4, 0);
    lv_obj_set_style_border_width(pill->bat_frame, 2, 0);
    lv_obj_set_style_border_color(pill->bat_frame, lv_color_hex(DUSK_COL_TEXT), 0);
    lv_obj_set_style_bg_opa(pill->bat_frame, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(pill->bat_frame, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    pill->bat_fill = lv_obj_create(pill->bat_frame);
    lv_obj_remove_style_all(pill->bat_fill);
    lv_obj_set_pos(pill->bat_fill, 2, 2);
    lv_obj_set_size(pill->bat_fill, 18, 6);
    lv_obj_set_style_radius(pill->bat_fill, 2, 0);
    lv_obj_set_style_bg_color(pill->bat_fill, lv_color_hex(DUSK_COL_BAT_OK), 0);
    lv_obj_set_style_bg_opa(pill->bat_fill, LV_OPA_COVER, 0);
    lv_obj_remove_flag(pill->bat_fill, LV_OBJ_FLAG_CLICKABLE);

    pill->bat_tip = lv_obj_create(bat_wrap);
    lv_obj_remove_style_all(pill->bat_tip);
    lv_obj_set_pos(pill->bat_tip, 27, 5);
    lv_obj_set_size(pill->bat_tip, 2, 6);
    lv_obj_set_style_radius(pill->bat_tip, 1, 0);
    lv_obj_set_style_bg_color(pill->bat_tip, lv_color_hex(DUSK_COL_TEXT), 0);
    lv_obj_set_style_bg_opa(pill->bat_tip, LV_OPA_COVER, 0);
    lv_obj_remove_flag(pill->bat_tip, LV_OBJ_FLAG_CLICKABLE);

    pill->bat_text = lv_label_create(root);
    lv_obj_set_style_text_font(pill->bat_text, dusk_font_18(), 0);
    lv_obj_set_style_text_color(pill->bat_text, lv_color_hex(DUSK_COL_TEXT), 0);
    lv_obj_remove_flag(pill->bat_text, LV_OBJ_FLAG_CLICKABLE);

    pill->root = root;
    pill->has_drawn = false;
    dusk_status_pill_refresh(pill);
}

void dusk_status_pill_refresh(dusk_status_pill_t *pill) {
    if (!pill || !pill->root) return;
    if (pill->has_drawn &&
        pill->last_drawn.wifi_online == s_sys.wifi_online &&
        pill->last_drawn.wifi_level == s_sys.wifi_level &&
        pill->last_drawn.bat_state == s_sys.bat_state &&
        pill->last_drawn.bat_percent == s_sys.bat_percent &&
        pill->last_drawn.bat_charging == s_sys.bat_charging) {
        return;
    }

    const char *wifi_sym = MATERIAL_SYMBOLS_WIFI_OFF;
    uint32_t wifi_col = DUSK_COL_SUBTLE;
    if (s_sys.wifi_online) {
        wifi_col = DUSK_COL_TEXT;
        if (s_sys.wifi_level >= 3) wifi_sym = MATERIAL_SYMBOLS_WIFI;
        else if (s_sys.wifi_level == 2) wifi_sym = MATERIAL_SYMBOLS_WIFI_2_BAR;
        else wifi_sym = MATERIAL_SYMBOLS_WIFI_1_BAR;
    }
    lv_label_set_text(pill->wifi_icon, wifi_sym);
    lv_obj_set_style_text_color(pill->wifi_icon, lv_color_hex(wifi_col), 0);

    lv_obj_t *bat_wrap = lv_obj_get_parent(pill->bat_frame);
    char bat_buf[24];
    if (s_sys.bat_state == DUSK_BAT_BATTERY && s_sys.bat_percent >= 0) {
        lv_obj_remove_flag(bat_wrap, LV_OBJ_FLAG_HIDDEN);
        int fill_w = (18 * s_sys.bat_percent + 50) / 100;
        if (s_sys.bat_percent > 0 && fill_w < 2) fill_w = 2;
        if (fill_w > 18) fill_w = 18;
        lv_obj_set_width(pill->bat_fill, fill_w);
        const uint32_t fill_col = (!s_sys.bat_charging && s_sys.bat_percent <= 20)
                                      ? DUSK_COL_BAT_LOW
                                      : DUSK_COL_BAT_OK;
        lv_obj_set_style_bg_color(pill->bat_fill, lv_color_hex(fill_col), 0);

        if (s_sys.bat_charging) {
            lv_label_set_text(pill->bat_bolt, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_BOLT);
            lv_obj_set_style_text_color(pill->bat_bolt, lv_color_hex(DUSK_COL_ORANGE), 0);
            lv_obj_remove_flag(pill->bat_bolt, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(pill->bat_bolt, LV_OBJ_FLAG_HIDDEN);
        }
        snprintf(bat_buf, sizeof(bat_buf), "%d%%", s_sys.bat_percent);
        lv_obj_set_style_text_color(pill->bat_text, lv_color_hex(DUSK_COL_TEXT), 0);
    } else if (s_sys.bat_state == DUSK_BAT_USB_ONLY) {
        lv_obj_add_flag(bat_wrap, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(pill->bat_bolt, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_BOLT);
        lv_obj_set_style_text_color(pill->bat_bolt, lv_color_hex(DUSK_COL_WARM_TEXT), 0);
        lv_obj_remove_flag(pill->bat_bolt, LV_OBJ_FLAG_HIDDEN);
        snprintf(bat_buf, sizeof(bat_buf), "USB 供电");
        lv_obj_set_style_text_color(pill->bat_text, lv_color_hex(DUSK_COL_MUTED), 0);
    } else {
        lv_obj_add_flag(bat_wrap, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(pill->bat_bolt, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_ALERT);
        lv_obj_set_style_text_color(pill->bat_bolt, lv_color_hex(DUSK_COL_SUBTLE), 0);
        lv_obj_remove_flag(pill->bat_bolt, LV_OBJ_FLAG_HIDDEN);
        snprintf(bat_buf, sizeof(bat_buf), "电量未知");
        lv_obj_set_style_text_color(pill->bat_text, lv_color_hex(DUSK_COL_SUBTLE), 0);
    }
    lv_label_set_text(pill->bat_text, bat_buf);

    pill->last_drawn = s_sys;
    pill->has_drawn = true;
}
