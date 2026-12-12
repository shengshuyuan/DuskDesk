// -*- coding: utf-8 -*-
// [INPUT]: 天气快照、dusk_weather_fx 实景动效、城市切换接口、dusk_theme 与页面跳转接口。
// [OUTPUT]: 渲染 1280x452 全屏动态气象风景页、当前气象指标卡、未来 12 小时预报与已保存城市。
// [POS]: 暮蓝远山全屏动态天气查看页实现。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_weather_page.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_task_manager.h"
#include "dusk_cities.h"
#include "dusk_idle.h"
#include "dusk_theme.h"
#include "dusk_weather.h"
#include "dusk_weather_fx.h"
#include "dusk_weather_port.h"
#include "material_symbols.h"
#include "xz_provision.h"

static lv_obj_t *s_root;
static dusk_wfx_t *s_fx;
static dusk_status_pill_t s_pill;

static lv_obj_t *s_city_pill_lbl;
static lv_obj_t *s_refresh_btn;
static lv_obj_t *s_temp_shadow;
static lv_obj_t *s_temp_lbl;
static lv_obj_t *s_weather_icon;
static lv_obj_t *s_phrase_lbl;
static lv_obj_t *s_apparent_lbl;
static lv_obj_t *s_metric_grid;
static lv_obj_t *s_high_lbl;
static lv_obj_t *s_low_lbl;
static lv_obj_t *s_humidity_lbl;
static lv_obj_t *s_wind_lbl;
static lv_obj_t *s_setup_btn;

static lv_obj_t *s_detail_badge_lbl;
static lv_obj_t *s_update_lbl;
static lv_obj_t *s_hour_btn[DUSK_WEATHER_HOURS];
static lv_obj_t *s_hour_time[DUSK_WEATHER_HOURS];
static lv_obj_t *s_hour_icon[DUSK_WEATHER_HOURS];
static lv_obj_t *s_hour_bar[DUSK_WEATHER_HOURS];
static lv_obj_t *s_hour_temp[DUSK_WEATHER_HOURS];

static lv_obj_t *s_city_sheet;
static lv_obj_t *s_city_btns[DUSK_CITY_COUNT];

static int s_selected_hour = 0;
static bool s_has_drawn = false;
static dusk_weather_snapshot_t s_last_snap;
static int s_last_hour = -1;
static bool s_last_today;
static bool s_last_daytime;

static void home_cb(lv_event_t *e) {
    (void)e;
    app_task_manager_request_switch(APP_PAGE_HOME);
}

static void settings_cb(lv_event_t *e) {
    (void)e;
    app_task_manager_request_switch(APP_PAGE_PROVISION);
}

static void refresh_cb(lv_event_t *e) {
    (void)e;
    dusk_weather_request_refresh(true);
    // 快速失败时，两次轮询读到的快照可能相同。
    s_has_drawn = false;
    lv_obj_add_state(s_refresh_btn, LV_STATE_DISABLED);
    lv_label_set_text(s_update_lbl, "正在获取最新预报…");
}

static void hour_cb(lv_event_t *e) {
    s_selected_hour = (int)(intptr_t)lv_event_get_user_data(e);
    dusk_weather_page_refresh();
}

static void open_city_sheet_cb(lv_event_t *e) {
    (void)e;
    if (!s_city_sheet) return;
    const int32_t cur = xz_provision_get_city();
    for (int i = 0; i < DUSK_CITY_COUNT; ++i) {
        if (s_city_btns[i]) dusk_set_selected(s_city_btns[i], i == cur);
    }
    lv_obj_remove_flag(s_city_sheet, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_city_sheet);
}

static void close_city_sheet_cb(lv_event_t *e) {
    (void)e;
    if (s_city_sheet) lv_obj_add_flag(s_city_sheet, LV_OBJ_FLAG_HIDDEN);
}

static void pick_city_cb(lv_event_t *e) {
    const int32_t city = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (s_city_sheet) lv_obj_add_flag(s_city_sheet, LV_OBJ_FLAG_HIDDEN);
    if (city >= 0 && city < DUSK_CITY_COUNT) {
        if (!xz_provision_request_city(city)) dusk_weather_page_city_saved(false);
    }
}

static void apply_airy_glass(lv_obj_t *obj, int radius) {
    // 比普通页面略通透的暮蓝玻璃材质，让后方动态云雨星光自然透出，同时维持 >= 4.5:1 对比度。
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x132642), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(0x0D1B32), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(obj, 152, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(DUSK_COL_RIM), 0);
    lv_obj_set_style_border_opa(obj, 82, 0);
}

static lv_obj_t *create_metric_tile(lv_obj_t *parent, int x, int y, const char *title, uint32_t val_col) {
    lv_obj_t *tile = dusk_box(parent, x, y, 152, 74);
    lv_obj_set_style_radius(tile, 16, 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(0xB6DCFF), 0);
    lv_obj_set_style_bg_opa(tile, 28, 0);
    lv_obj_set_style_border_width(tile, 1, 0);
    lv_obj_set_style_border_color(tile, lv_color_hex(DUSK_COL_RIM), 0);
    lv_obj_set_style_border_opa(tile, 58, 0);
    dusk_label(tile, title, 14, 10, 124, DUSK_COL_MUTED, dusk_font_18());
    return dusk_label(tile, "--", 14, 38, 128, val_col, dusk_font_24());
}

static void build_topbar(lv_obj_t *parent) {
    // 复用标准顶栏（左侧 < 主页，右侧 Wi-Fi/电量状态胶囊）
    dusk_create_topbar(parent, "", home_cb, NULL, &s_pill, settings_cb, NULL);

    // 交互式城市切换胶囊：橙色定位图标 + 城市名 + 下拉箭头
    lv_obj_t *city_btn = lv_button_create(parent);
    lv_obj_remove_style_all(city_btn);
    lv_obj_set_pos(city_btn, 174, 16);
    lv_obj_set_size(city_btn, 154, 48);
    dusk_apply_button_style(city_btn, false, 24);
    lv_obj_set_style_bg_color(city_btn, lv_color_hex(0x162C4B), 0);
    lv_obj_set_style_bg_opa(city_btn, 168, 0);
    lv_obj_add_event_cb(city_btn, open_city_sheet_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *pin = lv_label_create(city_btn);
    lv_obj_set_pos(pin, 14, 13);
    lv_obj_set_style_text_font(pin, dusk_font_icon_20(), 0);
    lv_obj_set_style_text_color(pin, lv_color_hex(DUSK_COL_ORANGE), 0);
    lv_label_set_text(pin, MATERIAL_SYMBOLS_LOCATION_ON);
    lv_obj_remove_flag(pin, LV_OBJ_FLAG_CLICKABLE);

    s_city_pill_lbl = dusk_label(city_btn, "上海", 40, 10, 78, DUSK_COL_TEXT, dusk_font_24());
    lv_obj_set_style_text_align(s_city_pill_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_remove_flag(s_city_pill_lbl, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *arrow = lv_label_create(city_btn);
    lv_obj_set_pos(arrow, 120, 14);
    lv_obj_set_style_text_font(arrow, dusk_font_icon_20(), 0);
    lv_obj_set_style_text_color(arrow, lv_color_hex(DUSK_COL_MUTED), 0);
    lv_label_set_text(arrow, MATERIAL_SYMBOLS_KEYBOARD_ARROW_DOWN);
    lv_obj_remove_flag(arrow, LV_OBJ_FLAG_CLICKABLE);

    // 刷新胶囊按钮，放在状态胶囊左侧，触控区 48 px 高
    s_refresh_btn = dusk_create_button(parent, "刷新", 928, 18, 108, 44, refresh_cb, NULL, false, dusk_font_18());
    lv_obj_set_style_radius(s_refresh_btn, 22, 0);
    lv_obj_set_style_bg_color(s_refresh_btn, lv_color_hex(0x162C4B), 0);
    lv_obj_set_style_bg_opa(s_refresh_btn, 168, 0);
}

static void build_city_sheet(lv_obj_t *parent) {
    s_city_sheet = dusk_box(parent, 0, 0, 1280, 452);
    lv_obj_set_style_bg_color(s_city_sheet, lv_color_hex(0x06101F), 0);
    lv_obj_set_style_bg_opa(s_city_sheet, 188, 0);
    lv_obj_add_flag(s_city_sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_city_sheet, close_city_sheet_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *card = dusk_box(s_city_sheet, 408, 86, 464, 276);
    dusk_apply_glass_panel(card, 26);
    lv_obj_set_style_bg_opa(card, 238, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    dusk_label(card, "切换城市", 28, 22, 220, DUSK_COL_TEXT, dusk_font_30());
    dusk_create_button(card, "关闭", 358, 18, 80, 44, close_city_sheet_cb, NULL, false, dusk_font_18());

    for (int i = 0; i < DUSK_CITY_COUNT; ++i) {
        const int col = i % 3;
        const int row = i / 3;
        lv_obj_t *btn = dusk_create_button(
            card, dusk_cities[i].name,
            28 + col * 140, 86 + row * 82, 128, 64,
            pick_city_cb, (void *)(intptr_t)i, false, dusk_font_24());
        s_city_btns[i] = btn;
    }
    lv_obj_add_flag(s_city_sheet, LV_OBJ_FLAG_HIDDEN);
}

void dusk_weather_page_open(lv_obj_t *parent) {
    if (!parent || s_root) return;
    dusk_theme_init();
    s_selected_hour = 0;
    s_has_drawn = false;
    s_last_hour = -1;
    memset(&s_last_snap, 0, sizeof(s_last_snap));

    s_root = dusk_box(parent, 0, 0, 1280, 452);
    lv_obj_add_flag(s_root, LV_OBJ_FLAG_CLICKABLE);

    // 1. 全屏动态气象风景 + 实时 1:1 粒子层
    s_fx = dusk_wfx_create(s_root, 1280, 452, false);

    // 2. 顶栏（含主页、交互式城市切换、刷新、状态胶囊）
    build_topbar(s_root);

    // 3. 左侧主视觉玻璃卡（40, 86, 366, 338）
    lv_obj_t *left = dusk_box(s_root, 40, 86, 366, 338);
    apply_airy_glass(left, 26);

    s_temp_shadow = dusk_label(left, "--°", 26, 17, 220, 0x061224u, dusk_font_digits_bold_84());
    lv_obj_set_style_text_opa(s_temp_shadow, 130, 0);
    s_temp_lbl = dusk_label(left, "--°", 24, 15, 220, DUSK_COL_TEXT, dusk_font_digits_bold_84());

    s_weather_icon = lv_image_create(left);
    lv_obj_set_pos(s_weather_icon, 286, 18);
    lv_obj_add_flag(s_weather_icon, LV_OBJ_FLAG_HIDDEN);

    s_phrase_lbl = dusk_label(left, "尚未获取天气", 196, 74, 146, DUSK_COL_WARM_TEXT, dusk_font_24());
    lv_obj_set_style_text_align(s_phrase_lbl, LV_TEXT_ALIGN_RIGHT, 0);

    s_apparent_lbl = dusk_label(left, "", 196, 108, 146, DUSK_COL_MUTED, dusk_font_18());
    lv_obj_set_style_text_align(s_apparent_lbl, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t *divider = dusk_box(left, 24, 144, 318, 1);
    lv_obj_set_style_bg_color(divider, lv_color_hex(0xD5E6FA), 0);
    lv_obj_set_style_bg_opa(divider, 64, 0);

    // 2x2 气象指标格：今日最高 / 今日最低 / 相对湿度 / 当前风速
    s_metric_grid = dusk_box(left, 24, 158, 318, 162);
    s_high_lbl     = create_metric_tile(s_metric_grid, 0,   0,  "今日最高", DUSK_COL_WARM_TEXT);
    s_low_lbl      = create_metric_tile(s_metric_grid, 166, 0,  "今日最低", DUSK_COL_TEXT);
    s_humidity_lbl = create_metric_tile(s_metric_grid, 0,   86, "相对湿度", DUSK_COL_TEXT);
    s_wind_lbl     = create_metric_tile(s_metric_grid, 166, 86, "当前风速", DUSK_COL_TEXT);

    s_setup_btn = dusk_create_button(left, "前往设置", 24, 186, 184, 52, settings_cb, NULL, true, dusk_font_24());
    lv_obj_add_flag(s_setup_btn, LV_OBJ_FLAG_HIDDEN);

    // 4. 右侧未来 12 小时预报卡（424, 86, 816, 338）
    lv_obj_t *right = dusk_box(s_root, 424, 86, 816, 338);
    apply_airy_glass(right, 26);

    dusk_label(right, "未来 12 小时", 24, 18, 180, DUSK_COL_TEXT, dusk_font_24());

    lv_obj_t *detail_pill = dusk_box(right, 444, 14, 348, 36);
    lv_obj_set_style_radius(detail_pill, 18, 0);
    lv_obj_set_style_bg_color(detail_pill, lv_color_hex(0x0D1D36), 0);
    lv_obj_set_style_bg_opa(detail_pill, 130, 0);
    lv_obj_set_style_border_width(detail_pill, 1, 0);
    lv_obj_set_style_border_color(detail_pill, lv_color_hex(DUSK_COL_ORANGE), 0);
    lv_obj_set_style_border_opa(detail_pill, 110, 0);
    s_detail_badge_lbl = dusk_label(detail_pill, "暂无逐小时数据", 14, 6, 320, DUSK_COL_WARM_TEXT, dusk_font_18());
    lv_obj_set_style_text_align(s_detail_badge_lbl, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *row = dusk_box(right, 16, 62, 784, 224);
    for (int i = 0; i < DUSK_WEATHER_HOURS; ++i) {
        lv_obj_t *col = lv_button_create(row);
        lv_obj_remove_style_all(col);
        lv_obj_set_pos(col, 2 + i * 65, 0);
        lv_obj_set_size(col, 61, 222);
        dusk_apply_button_style(col, false, 14);
        lv_obj_set_style_bg_color(col, lv_color_hex(0xCBE2FC), 0);
        lv_obj_set_style_bg_opa(col, 20, 0);
        lv_obj_set_style_border_opa(col, 0, 0);
        lv_obj_add_event_cb(col, hour_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        s_hour_time[i] = dusk_label(col, "--", 0, 10, 61, DUSK_COL_MUTED, dusk_font_18());
        lv_obj_set_style_text_align(s_hour_time[i], LV_TEXT_ALIGN_CENTER, 0);

        s_hour_icon[i] = lv_image_create(col);
        lv_obj_set_pos(s_hour_icon[i], 5, 36);
        lv_image_set_scale(s_hour_icon[i], 144);  // 50px -> 28px

        lv_obj_t *bar = dusk_box(col, 25, 96, 10, 82);
        lv_obj_set_style_radius(bar, 5, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0xFFD6A8), 0);
        lv_obj_set_style_bg_grad_color(bar, lv_color_hex(0x7EAEE0), 0);
        lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_opa(bar, 225, 0);
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
        s_hour_bar[i] = bar;

        s_hour_temp[i] = dusk_label(col, "--°", 0, 190, 61, DUSK_COL_TEXT, dusk_font_18());
        lv_obj_set_style_text_align(s_hour_temp[i], LV_TEXT_ALIGN_CENTER, 0);

        s_hour_btn[i] = col;
    }

    s_update_lbl = dusk_label(right, "", 24, 298, 768, DUSK_COL_MUTED, dusk_font_18());

    // 5. 页内切换城市弹层
    build_city_sheet(s_root);

    dusk_weather_request_refresh(false);
    dusk_weather_page_refresh();
}

void dusk_weather_page_close(void) {
    if (!s_root) return;
    if (s_fx) {
        dusk_wfx_destroy(s_fx);
        s_fx = NULL;
    }
    lv_obj_delete(s_root);
    s_root = NULL;
    s_city_sheet = NULL;
    s_has_drawn = false;
    s_last_hour = -1;
    memset(&s_pill, 0, sizeof(s_pill));
    memset(s_city_btns, 0, sizeof(s_city_btns));
}

bool dusk_weather_page_is_open(void) { return s_root != NULL; }

void dusk_weather_page_city_saved(bool saved) {
    if (!s_root) return;
    if (!saved) {
        lv_label_set_text(s_update_lbl, "保存失败，请重试");
        return;
    }
    s_selected_hour = 0;
    s_has_drawn = false;
    dusk_weather_page_refresh();
}

void dusk_weather_page_refresh(void) {
    if (!s_root) return;
    const bool covered = dusk_idle_is_active();
    if (s_fx) dusk_wfx_set_paused(s_fx, covered);
    if (covered) return;
    dusk_status_pill_refresh(&s_pill);

    dusk_weather_snapshot_t snap;
    dusk_weather_get_snapshot(&snap);
    const bool daytime = dusk_wfx_is_daytime_now();
    const bool today = snap.has_cache && snap.clock_valid &&
                       dusk_weather_same_day(snap.fetched_unix, time(NULL));
    if (s_has_drawn && s_last_today == today && s_last_daytime == daytime &&
        s_last_hour == s_selected_hour &&
        memcmp(&s_last_snap, &snap, sizeof(snap)) == 0) {
        return;
    }
    memcpy(&s_last_snap, &snap, sizeof(snap));
    s_last_hour = s_selected_hour;
    s_last_today = today;
    s_last_daytime = daytime;
    s_has_drawn = true;

    const int32_t city = (snap.city >= 0 && snap.city < DUSK_CITY_COUNT)
                             ? snap.city
                             : xz_provision_get_city();
    const int32_t safe_city = (city >= 0 && city < DUSK_CITY_COUNT) ? city : 0;
    lv_label_set_text(s_city_pill_lbl, dusk_cities[safe_city].name);

    if (snap.online && !snap.fetching) lv_obj_remove_state(s_refresh_btn, LV_STATE_DISABLED);
    else lv_obj_add_state(s_refresh_btn, LV_STATE_DISABLED);

    const dusk_weather_sky_t sky = snap.has_cache ? dusk_weather_sky(snap.reading.weather_code) : DUSK_SKY_UNKNOWN;
    if (s_fx) dusk_wfx_set_scene(s_fx, sky, daytime);

    if (!snap.has_cache) {
        lv_label_set_text(s_temp_shadow, "--°");
        lv_label_set_text(s_temp_lbl, "--°");
        lv_label_set_text(s_phrase_lbl, snap.fetching ? "正在获取天气" : "尚未获取天气");
        lv_obj_add_flag(s_weather_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_apparent_lbl, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_high_lbl, "--°");
        lv_label_set_text(s_low_lbl, "--°");
        lv_label_set_text(s_humidity_lbl, "--%");
        lv_label_set_text(s_wind_lbl, "-- km/h");
        if (!snap.online) {
            lv_obj_add_flag(s_metric_grid, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_setup_btn, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(s_metric_grid, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_setup_btn, LV_OBJ_FLAG_HIDDEN);
        }
        lv_label_set_text(s_update_lbl, snap.fetching ? "正在获取最新天气…" :
                          snap.online ? "轻点右上角刷新重试" : "请连接 Wi-Fi 或在设置中选择城市");
        lv_label_set_text(s_detail_badge_lbl, "暂无逐小时数据");
        for (int i = 0; i < DUSK_WEATHER_HOURS; ++i) {
            lv_obj_add_flag(s_hour_btn[i], LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    lv_obj_add_flag(s_setup_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_metric_grid, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_apparent_lbl, LV_OBJ_FLAG_HIDDEN);

    char buf[96];
    snprintf(buf, sizeof(buf), "%d°", snap.reading.current_c);
    lv_label_set_text(s_temp_shadow, buf);
    lv_label_set_text(s_temp_lbl, buf);
    lv_label_set_text(s_phrase_lbl, dusk_weather_phrase(snap.reading.weather_code));

    const lv_image_dsc_t *main_icon = dusk_wfx_weather_icon(snap.reading.weather_code);
    if (main_icon) {
        lv_image_set_src(s_weather_icon, main_icon);
        lv_obj_remove_flag(s_weather_icon, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_weather_icon, LV_OBJ_FLAG_HIDDEN);
    }

    snprintf(buf, sizeof(buf), "体感 %d°", snap.reading.apparent_c);
    lv_label_set_text(s_apparent_lbl, buf);

    if (today) {
        snprintf(buf, sizeof(buf), "%d°", snap.reading.today_max_c);
        lv_label_set_text(s_high_lbl, buf);
        snprintf(buf, sizeof(buf), "%d°", snap.reading.today_min_c);
        lv_label_set_text(s_low_lbl, buf);
    } else {
        lv_label_set_text(s_high_lbl, "--°");
        lv_label_set_text(s_low_lbl, "--°");
    }

    if (snap.reading.humidity_pct >= 0) {
        snprintf(buf, sizeof(buf), "%d%%", snap.reading.humidity_pct);
        lv_label_set_text(s_humidity_lbl, buf);
    } else {
        lv_label_set_text(s_humidity_lbl, "--%");
    }
    if (snap.reading.wind_kmh >= 0) {
        snprintf(buf, sizeof(buf), "%d km/h", snap.reading.wind_kmh);
        lv_label_set_text(s_wind_lbl, buf);
    } else {
        lv_label_set_text(s_wind_lbl, "-- km/h");
    }

    if (snap.fetching) {
        lv_label_set_text(s_update_lbl, "正在更新预报…");
    } else if (snap.clock_valid && snap.fetched_unix > 0) {
        struct tm tm_f;
        const time_t t = (time_t)snap.fetched_unix;
        if (localtime_r(&t, &tm_f) != NULL) {
            snprintf(buf, sizeof(buf), "%s · %02d-%02d %02d:%02d 更新 · 轻点时段查看详情",
                     snap.online && today && !snap.failed ? "在线预报" : "缓存预报",
                     tm_f.tm_mon + 1, tm_f.tm_mday, tm_f.tm_hour, tm_f.tm_min);
            lv_label_set_text(s_update_lbl, buf);
        }
    } else {
        lv_label_set_text(s_update_lbl, snap.online ? "缓存预报 · 等待校时" : "离线缓存 · 等待校时");
    }

    const int count = snap.reading.hour_count > DUSK_WEATHER_HOURS ? DUSK_WEATHER_HOURS : snap.reading.hour_count;
    if (s_selected_hour >= count) s_selected_hour = 0;

    int min_t = snap.reading.hour_temp_c[0];
    int max_t = snap.reading.hour_temp_c[0];
    for (int i = 1; i < count; ++i) {
        if (snap.reading.hour_temp_c[i] < min_t) min_t = snap.reading.hour_temp_c[i];
        if (snap.reading.hour_temp_c[i] > max_t) max_t = snap.reading.hour_temp_c[i];
    }
    const int span = (max_t - min_t) > 0 ? (max_t - min_t) : 1;

    for (int i = 0; i < DUSK_WEATHER_HOURS; ++i) {
        if (i >= count) {
            lv_obj_add_flag(s_hour_btn[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_hour_btn[i], LV_OBJ_FLAG_HIDDEN);
        const bool sel = (i == s_selected_hour);
        dusk_set_selected(s_hour_btn[i], sel);

        if (i == 0) snprintf(buf, sizeof(buf), "现在");
        else if (snap.reading.hour_clock[i] >= 0) snprintf(buf, sizeof(buf), "%02d:00", snap.reading.hour_clock[i]);
        else snprintf(buf, sizeof(buf), "+%dh", i);
        lv_label_set_text(s_hour_time[i], buf);

        const lv_image_dsc_t *h_ico = dusk_wfx_weather_icon(snap.reading.hour_code[i]);
        if (h_ico) {
            lv_image_set_src(s_hour_icon[i], h_ico);
            lv_obj_remove_flag(s_hour_icon[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_hour_icon[i], LV_OBJ_FLAG_HIDDEN);
        }

        const int bar_h = 30 + ((snap.reading.hour_temp_c[i] - min_t) * 58) / span;
        lv_obj_set_pos(s_hour_bar[i], 25, 180 - bar_h);
        lv_obj_set_size(s_hour_bar[i], 10, bar_h);
        lv_obj_set_style_bg_color(s_hour_bar[i], lv_color_hex(sel ? DUSK_COL_ORANGE : 0xFFD6A8u), 0);
        lv_obj_set_style_bg_grad_color(s_hour_bar[i], lv_color_hex(sel ? 0xFFB87Au : 0x7EAEE0u), 0);

        snprintf(buf, sizeof(buf), "%d°", snap.reading.hour_temp_c[i]);
        lv_label_set_text(s_hour_temp[i], buf);
    }

    if (count > 0) {
        char time_str[16];
        if (s_selected_hour == 0) snprintf(time_str, sizeof(time_str), "现在");
        else if (snap.reading.hour_clock[s_selected_hour] >= 0) {
            snprintf(time_str, sizeof(time_str), "%02d:00", snap.reading.hour_clock[s_selected_hour]);
        } else {
            snprintf(time_str, sizeof(time_str), "%d 小时后", s_selected_hour);
        }
        snprintf(buf, sizeof(buf), "%s · %s · %d℃",
                 time_str,
                 dusk_weather_phrase(snap.reading.hour_code[s_selected_hour]),
                 snap.reading.hour_temp_c[s_selected_hour]);
        lv_label_set_text(s_detail_badge_lbl, buf);
    }
}
