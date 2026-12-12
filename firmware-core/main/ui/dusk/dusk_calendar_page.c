// -*- coding: utf-8 -*-
// [INPUT]: dusk_lunar、系统时间、dusk_theme 与 app_task_manager。
// [OUTPUT]: 左侧所选日期详情与右侧七列六行月历，支持点选日期、翻月与回到今天。
// [POS]: 暮蓝远山农历日历页实现。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_calendar_page.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_task_manager.h"
#include "dusk_lunar.h"
#include "dusk_theme.h"
#include "material_symbols.h"

enum { CAL_CELLS = 42 };

typedef struct {
    int year;
    int month;
    int day;
} cal_ymd_t;

static lv_obj_t *s_root;
static dusk_status_pill_t s_pill;
static lv_obj_t *s_day_big, *s_solar_lbl, *s_lunar_lbl, *s_month_lbl;
static lv_obj_t *s_cells[CAL_CELLS], *s_cell_day[CAL_CELLS], *s_cell_lunar[CAL_CELLS];

static cal_ymd_t s_cell_dates[CAL_CELLS];
static cal_ymd_t s_chosen = {2026, 12, 10};
static int s_view_year = 2026;
static int s_view_month = 12;
static bool s_synced_valid_today = false;

static cal_ymd_t current_today(bool *clock_valid) {
    const time_t now = time(NULL);
    struct tm tm_now;
    if (localtime_r(&now, &tm_now) != NULL && tm_now.tm_year >= 125) {
        if (clock_valid) *clock_valid = true;
        return (cal_ymd_t){tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday};
    }
    if (clock_valid) *clock_valid = false;
    return (cal_ymd_t){2026, 12, 10};
}

static bool same_ymd(cal_ymd_t a, cal_ymd_t b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

static void render_calendar(void);

static void home_cb(lv_event_t *e) {
    (void)e;
    app_task_manager_request_switch(APP_PAGE_HOME);
}

static void settings_cb(lv_event_t *e) {
    (void)e;
    app_task_manager_request_switch(APP_PAGE_PROVISION);
}

static void today_cb(lv_event_t *e) {
    (void)e;
    s_chosen = current_today(NULL);
    s_view_year = s_chosen.year;
    s_view_month = s_chosen.month;
    render_calendar();
}

static void month_step_cb(lv_event_t *e) {
    const int delta = (int)(intptr_t)lv_event_get_user_data(e);
    s_view_month += delta;
    if (s_view_month < 1) {
        if (s_view_year > 1901) {
            --s_view_year;
            s_view_month = 12;
        } else {
            s_view_month = 1;
        }
    } else if (s_view_month > 12) {
        if (s_view_year < 2100) {
            ++s_view_year;
            s_view_month = 1;
        } else {
            s_view_month = 12;
        }
    }
    render_calendar();
}

static void cell_cb(lv_event_t *e) {
    const int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= CAL_CELLS) return;
    s_chosen = s_cell_dates[idx];
    s_view_year = s_chosen.year;
    s_view_month = s_chosen.month;
    render_calendar();
}

static void render_calendar(void) {
    if (!s_root) return;
    static const char *const weekday[] = {
        "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"
    };
    const cal_ymd_t today = current_today(NULL);
    char buf[48];

    snprintf(buf, sizeof(buf), "%d", s_chosen.day);
    lv_label_set_text(s_day_big, buf);

    const int wday = dusk_solar_weekday(s_chosen.year, s_chosen.month, s_chosen.day);
    snprintf(buf, sizeof(buf), "%d月%d日 · %s", s_chosen.month, s_chosen.day, weekday[wday]);
    lv_label_set_text(s_solar_lbl, buf);

    dusk_lunar_date_t lunar;
    if (dusk_lunar_from_solar(s_chosen.year, s_chosen.month, s_chosen.day, &lunar)) {
        snprintf(buf, sizeof(buf), "农历%s", lunar.full_text);
        lv_label_set_text(s_lunar_lbl, buf);
    }

    snprintf(buf, sizeof(buf), "%d年 %d月", s_view_year, s_view_month);
    lv_label_set_text(s_month_lbl, buf);

    const int first_wday = dusk_solar_weekday(s_view_year, s_view_month, 1);
    const int leading = (first_wday + 6) % 7;  // 周一=0 .. 周日=6

    int prev_y = s_view_year;
    int prev_m = s_view_month - 1;
    if (prev_m < 1) {
        prev_m = 12;
        --prev_y;
    }
    const int prev_days = dusk_solar_days_in_month(prev_y, prev_m);
    const int cur_days = dusk_solar_days_in_month(s_view_year, s_view_month);

    int next_y = s_view_year;
    int next_m = s_view_month + 1;
    if (next_m > 12) {
        next_m = 1;
        ++next_y;
    }

    for (int i = 0; i < CAL_CELLS; ++i) {
        cal_ymd_t cell;
        if (i < leading) {
            cell = (cal_ymd_t){prev_y, prev_m, prev_days - leading + 1 + i};
        } else if (i < leading + cur_days) {
            cell = (cal_ymd_t){s_view_year, s_view_month, i - leading + 1};
        } else {
            cell = (cal_ymd_t){next_y, next_m, i - leading - cur_days + 1};
        }
        s_cell_dates[i] = cell;

        const bool in_month = (cell.year == s_view_year && cell.month == s_view_month);
        const bool is_today = same_ymd(cell, today);
        const bool is_chosen = same_ymd(cell, s_chosen);

        dusk_set_selected(s_cells[i], is_chosen);
        lv_obj_set_style_bg_opa(s_cells[i], in_month ? 22 : 0, 0);

        snprintf(buf, sizeof(buf), "%d", cell.day);
        lv_label_set_text(s_cell_day[i], buf);
        lv_obj_set_style_text_color(
            s_cell_day[i],
            lv_color_hex(is_today ? DUSK_COL_ORANGE : (in_month ? DUSK_COL_TEXT : DUSK_COL_SUBTLE)),
            0);

        if (dusk_lunar_from_solar(cell.year, cell.month, cell.day, &lunar)) {
            lv_label_set_text(s_cell_lunar[i], lunar.short_text);
        } else {
            lv_label_set_text(s_cell_lunar[i], "");
        }
        lv_obj_set_style_text_color(
            s_cell_lunar[i],
            lv_color_hex(in_month ? DUSK_COL_MUTED : DUSK_COL_SUBTLE),
            0);
    }
}

void dusk_calendar_page_open(lv_obj_t *parent) {
    if (!parent || s_root) return;
    dusk_theme_init();

    bool valid = false;
    s_chosen = current_today(&valid);
    s_synced_valid_today = valid;
    s_view_year = s_chosen.year;
    s_view_month = s_chosen.month;

    s_root = dusk_box(parent, 0, 0, 1280, 452);
    lv_obj_add_flag(s_root, LV_OBJ_FLAG_CLICKABLE);
    dusk_create_wallpaper(s_root, 46);
    dusk_create_topbar(s_root, "农历日历", home_cb, NULL, &s_pill, settings_cb, NULL);

    lv_obj_t *left = dusk_box(s_root, 40, 86, 294, 338);
    dusk_apply_glass_panel(left, 26);

    dusk_label(left, "所选日期", 24, 22, 240, DUSK_COL_MUTED, dusk_font_24());
    s_day_big = dusk_label(left, "10", 24, 62, 240, DUSK_COL_TEXT, dusk_font_digits_96());
    s_solar_lbl = dusk_label(left, "", 24, 174, 246, DUSK_COL_TEXT, dusk_font_24());
    s_lunar_lbl = dusk_label(left, "", 24, 212, 246, DUSK_COL_WARM_TEXT, dusk_font_24());
    dusk_create_button(left, "回到今天", 24, 268, 152, 46, today_cb, NULL, false, dusk_font_18());

    lv_obj_t *right = dusk_box(s_root, 352, 86, 888, 338);
    dusk_apply_glass_panel(right, 26);

    s_month_lbl = dusk_label(right, "", 22, 16, 320, DUSK_COL_TEXT, dusk_font_24());
    dusk_create_button(right, MATERIAL_SYMBOLS_KEYBOARD_ARROW_LEFT, 756, 12, 48, 38,
                       month_step_cb, (void *)(intptr_t)-1, false, dusk_font_icon_20());
    dusk_create_button(right, MATERIAL_SYMBOLS_KEYBOARD_ARROW_RIGHT, 814, 12, 48, 38,
                       month_step_cb, (void *)(intptr_t)1, false, dusk_font_icon_20());

    static const char *const k_weeks[7] = {"一", "二", "三", "四", "五", "六", "日"};
    for (int col = 0; col < 7; ++col) {
        lv_obj_t *w = dusk_label(right, k_weeks[col], 18 + col * 122, 54, 118, DUSK_COL_MUTED, dusk_font_18());
        lv_obj_set_style_text_align(w, LV_TEXT_ALIGN_CENTER, 0);
    }

    for (int i = 0; i < CAL_CELLS; ++i) {
        const int r = i / 7;
        const int c = i % 7;
        lv_obj_t *btn = lv_button_create(right);
        lv_obj_remove_style_all(btn);
        lv_obj_set_pos(btn, 18 + c * 122, 80 + r * 42);
        lv_obj_set_size(btn, 118, 39);
        dusk_apply_button_style(btn, false, 10);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xCBE2FC), 0);
        lv_obj_set_style_bg_opa(btn, 22, 0);
        lv_obj_set_style_border_opa(btn, 0, 0);
        lv_obj_add_event_cb(btn, cell_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        s_cell_day[i] = dusk_label(btn, "", 4, 1, 110, DUSK_COL_TEXT, dusk_font_18());
        lv_obj_set_style_text_align(s_cell_day[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_remove_flag(s_cell_day[i], LV_OBJ_FLAG_CLICKABLE);

        s_cell_lunar[i] = dusk_label(btn, "", 4, 19, 110, DUSK_COL_MUTED, dusk_font_18());
        lv_obj_set_style_text_align(s_cell_lunar[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_remove_flag(s_cell_lunar[i], LV_OBJ_FLAG_CLICKABLE);

        s_cells[i] = btn;
    }

    render_calendar();
}

void dusk_calendar_page_close(void) {
    if (!s_root) return;
    lv_obj_delete(s_root);
    s_root = NULL;
    memset(&s_pill, 0, sizeof(s_pill));
}

bool dusk_calendar_page_is_open(void) { return s_root != NULL; }

void dusk_calendar_page_refresh(void) {
    if (!s_root) return;
    dusk_status_pill_refresh(&s_pill);
    if (!s_synced_valid_today) {
        bool valid = false;
        const cal_ymd_t t = current_today(&valid);
        if (valid) {
            s_synced_valid_today = true;
            s_chosen = t;
            s_view_year = t.year;
            s_view_month = t.month;
            render_calendar();
        }
    }
}
