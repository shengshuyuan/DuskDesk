// -*- coding: utf-8 -*-
// [INPUT]: dusk_pomodoro 状态机、esp_timer、dusk_theme、Material Symbols 与 app_task_manager。
// [OUTPUT]: 模式卡、进度环、状态操作按钮、结束确认和跨页到点提醒。
// [POS]: 暮蓝远山番茄钟页实现，切页或息屏期间计时不中断。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_pomodoro_page.h"

#include <string.h>

#include "app_task_manager.h"
#include "dusk_pomodoro.h"
#include "dusk_theme.h"
#include "esp_timer.h"
#include "material_symbols.h"

static lv_obj_t *s_root;
static dusk_status_pill_t s_pill;
static lv_obj_t *s_focus_btn, *s_rest_btn, *s_mode_hint;
static lv_obj_t *s_arc, *s_timer_lbl, *s_state_lbl;
static lv_obj_t *s_cmd_title, *s_cmd_hint, *s_main_btn, *s_end_btn;
static lv_obj_t *s_main_lbl, *s_main_icon, *s_end_lbl, *s_end_icon;
static bool s_confirm_end;

static lv_obj_t *s_completion;

static void completion_cb(lv_event_t *e) {
    const bool start_next = lv_event_get_user_data(e) != NULL;
    lv_obj_delete(s_completion);
    s_completion = NULL;
    if (start_next) dusk_pomodoro_toggle(esp_timer_get_time() / 1000);
    else dusk_pomodoro_end();
    dusk_pomodoro_page_refresh();
}

void dusk_pomodoro_show_completion(void) {
    if (s_completion || s_root) return;
    dusk_pomodoro_snapshot_t snap;
    dusk_pomodoro_snapshot(esp_timer_get_time() / 1000, &snap);
    if (snap.state != DUSK_POMO_DONE) return;

    // 保留底层页面和键盘。遮罩接住面板外的触摸。
    s_completion = dusk_box(lv_layer_top(), 0, 0, 1280, 452);
    lv_obj_add_flag(s_completion, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_completion, lv_color_hex(DUSK_COL_SHEET_BG), 0);
    lv_obj_set_style_bg_opa(s_completion, 150, 0);
    lv_obj_t *panel = dusk_box(s_completion, 380, 111, 520, 230);
    dusk_apply_glass_panel(panel, 26);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_t *title = dusk_label(panel, snap.state_text, 30, 32, 460, DUSK_COL_TEXT, dusk_font_30());
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t *detail = dusk_label(panel, snap.phase_title, 30, 80, 460, DUSK_COL_MUTED, dusk_font_24());
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    dusk_create_button(panel, "结束", 30, 136, 180, 64, completion_cb, NULL, false, dusk_font_24());
    dusk_create_button(panel, snap.main_action, 226, 136, 264, 64,
                       completion_cb, panel, true, dusk_font_24());
}

static void home_cb(lv_event_t *e) {
    (void)e;
    app_task_manager_request_switch(APP_PAGE_HOME);
}

static void settings_cb(lv_event_t *e) {
    (void)e;
    app_task_manager_request_switch(APP_PAGE_PROVISION);
}

static void phase_cb(lv_event_t *e) {
    const dusk_pomodoro_phase_t p = (dusk_pomodoro_phase_t)(intptr_t)lv_event_get_user_data(e);
    dusk_pomodoro_set_phase(p);
    dusk_pomodoro_page_refresh();
}

static void main_cb(lv_event_t *e) {
    (void)e;
    if (s_confirm_end) {
        dusk_pomodoro_end();
        s_confirm_end = false;
    } else {
        dusk_pomodoro_toggle(esp_timer_get_time() / 1000);
    }
    dusk_pomodoro_page_refresh();
}

static void end_cb(lv_event_t *e) {
    (void)e;
    dusk_pomodoro_snapshot_t snap;
    dusk_pomodoro_snapshot(esp_timer_get_time() / 1000, &snap);
    if (s_confirm_end) {
        s_confirm_end = false;
    } else if (snap.state == DUSK_POMO_DONE) {
        dusk_pomodoro_end();
    } else if (snap.state == DUSK_POMO_RUNNING || snap.state == DUSK_POMO_PAUSED) {
        s_confirm_end = true;
    }
    dusk_pomodoro_page_refresh();
}

static void update_label(lv_obj_t *label, const char *text) {
    if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

static lv_obj_t *create_mode_btn(lv_obj_t *parent, int y, const char *title,
                                 const char *duration, dusk_pomodoro_phase_t phase) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_pos(btn, 24, y);
    lv_obj_set_size(btn, 246, 68);
    dusk_apply_button_style(btn, false, 18);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xCBE2FC), 0);
    lv_obj_set_style_bg_opa(btn, 20, 0);
    lv_obj_set_style_opa(btn, LV_OPA_COVER, LV_STATE_DISABLED | LV_STATE_CHECKED);
    lv_obj_add_event_cb(btn, phase_cb, LV_EVENT_CLICKED, (void *)(intptr_t)phase);

    lv_obj_t *selected = dusk_label(btn, MATERIAL_SYMBOLS_CHECK, 15, 0, 24,
                                    DUSK_COL_WARM_TEXT, dusk_font_icon_20());
    lv_obj_align(selected, LV_ALIGN_LEFT_MID, 15, 0);
    lv_obj_set_style_opa(selected, LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(selected, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_remove_flag(selected, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *name = dusk_label(btn, title, 43, 0, 92, DUSK_COL_TEXT, dusk_font_24());
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 43, 0);
    lv_obj_remove_flag(name, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *badge = dusk_box(btn, 144, 18, 88, 32);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(DUSK_COL_INPUT_BG), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_80, 0);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *minutes = dusk_label(badge, duration, 0, 0, 80, DUSK_COL_MUTED, dusk_font_18());
    lv_obj_set_style_text_align(minutes, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(minutes);
    lv_obj_remove_flag(minutes, LV_OBJ_FLAG_CLICKABLE);
    return btn;
}

static lv_obj_t *create_action(lv_obj_t *parent, int y, lv_event_cb_t cb, bool primary,
                               lv_obj_t **label, lv_obj_t **icon) {
    lv_obj_t *btn = dusk_create_button(parent, "", 24, y, 246, 62, cb, NULL, primary, dusk_font_24());
    lv_obj_set_style_radius(btn, 18, 0);
    *label = lv_obj_get_child(btn, 0);
    lv_obj_set_width(*label, 168);
    lv_obj_set_style_text_align(*label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(*label, LV_ALIGN_LEFT_MID, 65, 0);
    lv_obj_remove_flag(*label, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *well = dusk_box(btn, 14, 13, 36, 36);
    lv_obj_set_style_radius(well, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(well, lv_color_hex(primary ? DUSK_COL_DARK : DUSK_COL_RIM), 0);
    lv_obj_set_style_bg_opa(well, primary ? LV_OPA_20 : LV_OPA_10, 0);
    lv_obj_remove_flag(well, LV_OBJ_FLAG_CLICKABLE);
    *icon = dusk_label(well, "", 0, 0, 22, primary ? DUSK_COL_DARK : DUSK_COL_TEXT, dusk_font_icon_20());
    lv_obj_set_style_text_align(*icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(*icon);
    lv_obj_remove_flag(*icon, LV_OBJ_FLAG_CLICKABLE);

    if (primary) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xFFB378), 0);
        lv_obj_set_style_bg_grad_color(btn, lv_color_hex(DUSK_COL_ORANGE), 0);
        lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_NONE, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x643E39), LV_STATE_USER_1);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x79504A), LV_STATE_USER_1 | LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_NONE, LV_STATE_USER_1);
        lv_obj_set_style_text_color(*label, lv_color_hex(DUSK_COL_TEXT), LV_STATE_USER_1);
        lv_obj_set_style_text_color(*icon, lv_color_hex(DUSK_COL_TEXT), LV_STATE_USER_1);
    }
    return btn;
}

void dusk_pomodoro_page_open(lv_obj_t *parent) {
    if (!parent || s_root) return;
    dusk_theme_init();

    s_root = dusk_box(parent, 0, 0, 1280, 452);
    lv_obj_add_flag(s_root, LV_OBJ_FLAG_CLICKABLE);
    dusk_create_wallpaper(s_root, 46);
    dusk_create_topbar(s_root, "番茄钟", home_cb, NULL, &s_pill, settings_cb, NULL);

    lv_obj_t *left = dusk_box(s_root, 40, 86, 294, 338);
    dusk_apply_glass_panel(left, 26);
    dusk_label(left, "计时模式", 24, 22, 240, DUSK_COL_TEXT, dusk_font_30());
    s_focus_btn = create_mode_btn(left, 78, "专注", "25 分钟", DUSK_POMO_FOCUS);
    s_rest_btn = create_mode_btn(left, 158, "休息", "5 分钟", DUSK_POMO_REST);
    s_mode_hint = dusk_label(left, "", 24, 248, 246, DUSK_COL_MUTED, dusk_font_18());
    dusk_label(left, "切页和息屏时继续计时", 24, 280, 246, DUSK_COL_MUTED, dusk_font_18());

    // 中央表盘
    lv_obj_t *dial = dusk_box(s_root, 481, 96, 318, 318);
    lv_obj_remove_flag(dial, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *face = dusk_box(dial, 24, 24, 270, 270);
    lv_obj_set_style_radius(face, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(face, lv_color_hex(0x0E1F3A), 0);
    lv_obj_set_style_bg_opa(face, 175, 0);
    lv_obj_set_style_border_width(face, 1, 0);
    lv_obj_set_style_border_color(face, lv_color_hex(DUSK_COL_RIM), 0);
    lv_obj_set_style_border_opa(face, 72, 0);
    lv_obj_remove_flag(face, LV_OBJ_FLAG_CLICKABLE);

    s_arc = lv_arc_create(dial);
    lv_obj_set_size(s_arc, 318, 318);
    lv_obj_center(s_arc);
    lv_arc_set_range(s_arc, 0, 1000);
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_rotation(s_arc, 270);
    lv_arc_set_value(s_arc, 1000);
    lv_obj_remove_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(0xC9DEFA), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_arc, 58, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(DUSK_COL_ORANGE), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(DUSK_COL_MUTED), LV_PART_INDICATOR | LV_STATE_USER_1);
    lv_obj_set_style_arc_rounded(s_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_opa(s_arc, LV_OPA_TRANSP, LV_PART_KNOB);

    s_timer_lbl = dusk_label(dial, "25:00", 0, 0, 266, DUSK_COL_TEXT, dusk_font_digits_96());
    lv_obj_set_style_text_align(s_timer_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_timer_lbl, LV_ALIGN_CENTER, 0, -20);

    lv_obj_t *state = dusk_box(dial, 0, 0, 190, 38);
    lv_obj_align(state, LV_ALIGN_CENTER, 0, 60);
    lv_obj_remove_flag(state, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(state, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(state, lv_color_hex(DUSK_COL_INPUT_BG), 0);
    lv_obj_set_style_bg_opa(state, LV_OPA_80, 0);
    s_state_lbl = dusk_label(state, "准备开始", 0, 0, 182, DUSK_COL_WARM_TEXT, dusk_font_18());
    lv_obj_set_style_text_align(s_state_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(s_state_lbl, lv_color_hex(DUSK_COL_MUTED), LV_STATE_USER_1);
    lv_obj_center(s_state_lbl);

    lv_obj_t *right = dusk_box(s_root, 946, 86, 294, 338);
    dusk_apply_glass_panel(right, 26);
    s_cmd_title = dusk_label(right, "专注 25 分钟", 24, 40, 246, DUSK_COL_TEXT, dusk_font_30());
    lv_obj_set_style_text_font(s_cmd_title, dusk_font_24(), LV_STATE_USER_1);
    s_cmd_hint = dusk_label(right, "", 24, 82, 246, DUSK_COL_WARM_TEXT, dusk_font_18());
    s_main_btn = create_action(right, 124, main_cb, true, &s_main_lbl, &s_main_icon);
    s_end_btn = create_action(right, 202, end_cb, false, &s_end_lbl, &s_end_icon);

    dusk_pomodoro_page_refresh();
}

void dusk_pomodoro_page_close(void) {
    if (!s_root) return;
    lv_obj_delete(s_root);
    s_root = NULL;
    s_confirm_end = false;
    memset(&s_pill, 0, sizeof(s_pill));
}

bool dusk_pomodoro_page_is_open(void) { return s_root != NULL; }

void dusk_pomodoro_page_refresh(void) {
    if (!s_root) return;
    dusk_status_pill_refresh(&s_pill);

    dusk_pomodoro_snapshot_t snap;
    dusk_pomodoro_snapshot(esp_timer_get_time() / 1000, &snap);

    const bool focus = snap.phase == DUSK_POMO_FOCUS;
    dusk_set_selected(s_focus_btn, focus);
    dusk_set_selected(lv_obj_get_child(s_focus_btn, 0), focus);
    dusk_set_selected(s_rest_btn, !focus);
    dusk_set_selected(lv_obj_get_child(s_rest_btn, 0), !focus);

    const bool running = snap.state == DUSK_POMO_RUNNING;
    const bool paused = snap.state == DUSK_POMO_PAUSED;
    const bool done = snap.state == DUSK_POMO_DONE;
    const bool locked = running || paused;
    if (!locked) s_confirm_end = false;
    lv_obj_set_state(s_focus_btn, LV_STATE_DISABLED, locked);
    lv_obj_set_state(s_rest_btn, LV_STATE_DISABLED, locked);
    lv_obj_set_state(s_end_btn, LV_STATE_DISABLED, snap.state == DUSK_POMO_READY);
    lv_obj_set_state(s_arc, LV_STATE_USER_1, paused);
    lv_obj_set_state(s_state_lbl, LV_STATE_USER_1, paused);
    lv_obj_set_state(s_main_btn, LV_STATE_USER_1, s_confirm_end);
    lv_obj_set_state(s_main_lbl, LV_STATE_USER_1, s_confirm_end);
    lv_obj_set_state(s_main_icon, LV_STATE_USER_1, s_confirm_end);
    lv_obj_set_state(s_cmd_title, LV_STATE_USER_1, s_confirm_end);

    update_label(s_timer_lbl, snap.mmss);
    const char *state_text = snap.state_text;
    if (running) state_text = focus ? "专注中" : "休息中";
    if (paused) state_text = focus ? "专注已暂停" : "休息已暂停";
    update_label(s_state_lbl, state_text);
    update_label(s_mode_hint, locked ? "结束计时后可切换" : "");
    update_label(s_cmd_title, s_confirm_end ? "结束计时？" : snap.phase_title);
    update_label(s_cmd_hint, s_confirm_end ? "结束后重置计时" : "");
    const char *main_action = snap.main_action;
    if (running) main_action = "暂停计时";
    if (paused) main_action = "继续计时";
    update_label(s_main_lbl, s_confirm_end ? "确认结束" : main_action);
    update_label(s_main_icon, s_confirm_end ? MATERIAL_SYMBOLS_CHECK
                                          : running ? MATERIAL_SYMBOLS_PAUSE : MATERIAL_SYMBOLS_PLAY_ARROW);
    update_label(s_end_lbl, s_confirm_end ? "回到计时" : done ? "重置计时" : "提前结束");
    update_label(s_end_icon, s_confirm_end ? MATERIAL_SYMBOLS_ARROW_BACK
                                         : done ? MATERIAL_SYMBOLS_REFRESH : MATERIAL_SYMBOLS_STOP);
    if (lv_arc_get_value(s_arc) != snap.progress_permille) {
        lv_arc_set_value(s_arc, snap.progress_permille);
    }
}
