// -*- coding: utf-8 -*-
// [INPUT]: LVGL 静置时长、板级背光回调、桌面入口与鱼缸场景。
// [OUTPUT]: 共用一个鱼缸覆盖层；首次松手只点亮，关闭后露出原页。
// [POS]: 6.2 寸桌面的静置与鱼缸入口控制器。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_idle.h"

#include "dusk_aquarium_scene.h"
#include "dusk_theme.h"
#include "esp_log.h"
#include "lvgl.h"

static const char *TAG = "dusk_idle";
#define IDLE_MAX_HIDDEN 16
static lv_obj_t *s_overlay;
static lv_obj_t *s_scene;
static lv_obj_t *s_wake_shield;
static lv_obj_t *s_hidden_objs[IDLE_MAX_HIDDEN];
static int s_hidden_count;
static dusk_idle_backlight_cb_t s_backlight_cb;
static int32_t s_timeout_sec = 60;

static void hide_visible_children(lv_obj_t *parent, lv_obj_t *skip_obj) {
    if (!parent) return;
    const uint32_t n = lv_obj_get_child_count(parent);
    for (uint32_t i = 0; i < n && s_hidden_count < IDLE_MAX_HIDDEN; ++i) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (!child || child == skip_obj || lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
        s_hidden_objs[s_hidden_count++] = child;
    }
}

static void restore_hidden_children(void) {
    for (int i = 0; i < s_hidden_count; ++i) {
        lv_obj_t *obj = s_hidden_objs[i];
        s_hidden_objs[i] = NULL;
        if (obj && lv_obj_is_valid(obj)) {
            lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
    s_hidden_count = 0;
}

void dusk_idle_close_aquarium(void) {
    if (!s_overlay) return;
    lv_obj_t *overlay = s_overlay;
    const bool dimmed = s_wake_shield != NULL;
    s_overlay = NULL;
    s_scene = NULL;
    s_wake_shield = NULL;
    restore_hidden_children();
    lv_obj_delete(overlay);
    if (dimmed && s_backlight_cb) s_backlight_cb(false);
    lv_display_trigger_activity(NULL);
}

static bool ensure_aquarium(void) {
    if (s_overlay) return true;
    s_overlay = dusk_box(lv_layer_top(), 0, 0, 1280, 452);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_CLICKABLE);
    s_scene = dusk_aquarium_scene_create(s_overlay, dusk_idle_close_aquarium);
    if (!s_scene) {
        dusk_idle_close_aquarium();
        ESP_LOGE(TAG, "创建淡水鱼缸失败");
        return false;
    }
    // 隐藏底层桌面屏与 top_layer 上被遮挡的可见子控件（避免 LVGL 重绘被覆盖页面）。
    // 注意：不能直接对 lv_screen_active() 自身加 HIDDEN，否则 LVGL 9.5 取消隐藏时
    // 会调用 lv_obj_mark_layout_as_dirty(parent==NULL) 触发空指针崩溃重启。
    s_hidden_count = 0;
    hide_visible_children(lv_screen_active(), NULL);
    hide_visible_children(lv_layer_top(), s_overlay);
    return true;
}

static void activate_aquarium(void) {
    if (s_wake_shield) {
        lv_obj_delete(s_wake_shield);
        s_wake_shield = NULL;
        dusk_aquarium_scene_set_immersive(s_scene, false);
        if (s_backlight_cb) s_backlight_cb(false);
    }
    lv_display_trigger_activity(NULL);
}

static void wake_touch_cb(lv_event_t *e) {
    (void)e;
    // 独立遮罩一直持有触点至松手。此次触摸无法命中鱼缸或底层页面。
    activate_aquarium();
}

void dusk_idle_open_aquarium(void) {
    if (ensure_aquarium()) activate_aquarium();
}

void dusk_idle_enter(void) {
    if (s_wake_shield || !ensure_aquarium()) return;
    dusk_aquarium_scene_set_immersive(s_scene, true);
    s_wake_shield = dusk_box(s_overlay, 0, 0, 1280, 452);
    lv_obj_add_flag(s_wake_shield, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_wake_shield, wake_touch_cb, LV_EVENT_RELEASED, NULL);
    if (s_backlight_cb) s_backlight_cb(true);
    ESP_LOGI(TAG, "进入静置鱼缸并调暗背光");
}

bool dusk_idle_is_active(void) {
    return s_overlay != NULL;
}

void dusk_idle_set_backlight_cb(dusk_idle_backlight_cb_t cb) {
    s_backlight_cb = cb;
}

void dusk_idle_set_timeout_sec(int32_t seconds) {
    s_timeout_sec = seconds;
}

int32_t dusk_idle_get_timeout_sec(void) {
    return s_timeout_sec;
}

void dusk_idle_check(uint32_t inactive_ms, bool allow_sleep) {
    if (s_wake_shield || !allow_sleep || s_timeout_sec <= 0) return;
    if (inactive_ms / 1000u >= (uint32_t)s_timeout_sec) dusk_idle_enter();
}
