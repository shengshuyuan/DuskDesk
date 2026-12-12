// -*- coding: utf-8 -*-
// [INPUT]: dusk_aquarium 状态服务、dusk_aquarium_sound 水声、dusk_lunar 农历、原版 JPEG、圣诞 BGR888 与精灵表、独立计时的美人鱼转头和鱼群景深。
// [OUTPUT]: 1280x452 互动淡水鱼缸场景，含换肤、昼夜切换、按分钟更新的悬浮时钟与分层投喂。
// [POS]: 桌面与静置共用的鱼缸主场景，由 dusk_idle.c 挂载到 lv_layer_top()。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_aquarium_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dusk_aquarium.h"
#include "dusk_aquarium_sound.h"
#include "dusk_lunar.h"
#include "dusk_theme.h"
#include "esp_log.h"

#ifdef ESP_PLATFORM
#include "display/lvgl_display/jpg/jpeg_to_image.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
extern const uint8_t _binary_tank_jpg_start[];
extern const uint8_t _binary_tank_jpg_end[];
extern const uint8_t _binary_christmas_bgr_start[];
extern const uint8_t _binary_christmas_bgr_end[];
#else
extern const uint8_t *dusk_aquarium_host_christmas(void) __attribute__((weak));
extern const lv_image_dsc_t *dusk_aquarium_host_bg(void) __attribute__((weak));
extern bool dusk_aquarium_host_now(struct tm *out) __attribute__((weak));
#endif

#include "aquarium_assets/dusk_aquarium_sprites.inc"

static const char *TAG = "dusk_aquarium_scene";

enum {
    AQ_W = 1280,
    AQ_H = 452,
    AQ_FRAME_MS = 16,           // 与 57.7 Hz 双缓冲节拍对齐，消除 33ms 节拍抖动
    AQ_BUBBLES = 10,
    AQ_MATES = 6,
    AQ_BOTTOM_MATE_FIRST = 3,
    AQ_PELLETS_PER_BOTTOM_MATE = 2,
    AQ_PELLETS = 32,
    AQ_SHARED_PELLETS = AQ_PELLETS - (AQ_MATES - AQ_BOTTOM_MATE_FIRST) * AQ_PELLETS_PER_BOTTOM_MATE,
    MATE_CRAB = 0,
    MATE_SHRIMP = 1,
    MATE_SNAIL = 2,
    MATE_TURTLE = 3,
    TURTLE_CRAWL = 0,
    TURTLE_ASCEND = 1,
    TURTLE_BREATHE = 2,
    TURTLE_DIVE = 3,
    SHRIMP_GRAZE = 0,
    SHRIMP_SWIM = 1,
    SHRIMP_DART = 2,
};

#define AQ_TAU              6.2831853f
#define AQ_FISH_TURN_SEC    0.22f
#define AQ_COL_PILL_BG      0x0C3434u
#define AQ_COL_DRAWER_BG    0x092B2Cu
#define AQ_COL_CARD_BG      0x173E3Eu
#define AQ_COL_CARD_SEL     0x245E58u
#define AQ_COL_SIZE_SEL     0x3E7163u
#define AQ_COL_RIM          0xDEFFF6u
#define AQ_COL_RIM_SEL      0xA8E8CEu
#define AQ_COL_TEXT         0xF4FFFAu
#define AQ_COL_SUBTEXT      0xA8D6C8u
#define AQ_COL_CLOCK_SHADOW 0x062026u
#define AQ_COL_PRIMARY_BG   0xB7ECD0u
#define AQ_COL_PRIMARY_TEXT 0x173E36u
#define AQ_COL_PELLET_FILL  0xAB5831u
#define AQ_COL_PELLET_RIM   0xF9C771u

typedef struct {
    float cruise;
    float burst_amp;
    float tail_hz;
    float y_min;
    float y_max;
} fish_profile_t;

typedef struct {
    lv_obj_t *img;
    uint8_t kind;
    uint8_t growth;
    bool adult;
    float x, y, vx, vy;
    float tx, ty;
    int8_t dir;
    int8_t heading;
    float turn;
    float last_turn;
    float phase;
    float burst_phase;
    float depth_phase;
    float next_turn;
    float pause_until;
    int32_t last_x, last_y;
    const lv_image_dsc_t *last_src;
} fish_actor_t;

typedef struct {
    lv_obj_t *img;
    uint8_t kind;
    float x, y, vx, vy;
    float tx, ty;
    float min_x, max_x, min_y, max_y;
    int8_t dir;
    int8_t heading;
    float phase;
    float stride;
    float next_turn;
    float pause_until;
    float state_timer;
    float dart_cooldown;
    uint8_t mode;
    int32_t last_x, last_y;
    const lv_image_dsc_t *last_src;
} mate_actor_t;

typedef struct {
    lv_obj_t *dot;
    float base_x, x, y, vy, phase;
    uint8_t size_idx;
    bool ephemeral;
    bool active;
} bubble_t;

typedef struct {
    lv_obj_t *dot;
    float x, y, vy, drift, delay, bottom_until;
    bool active;
} pellet_t;

typedef struct {
    lv_obj_t *body, *heart[2];
    lv_image_dsc_t image;
    float x, lane, phase, turn, wait;
    float bx[2], by[2], life[2];
    int frame, head;
    unsigned pass;
    bool left, greet;
} mermaid_t;

typedef struct {
    mermaid_t mermaid;
    lv_obj_t *root;
    lv_obj_t *bg_img;
    dusk_aquarium_close_cb_t close_cb;
    lv_timer_t *timer;

    lv_obj_t *clock_box;
    lv_obj_t *lbl_time_shadow;
    lv_obj_t *lbl_time;
    lv_obj_t *lbl_date_shadow;
    lv_obj_t *lbl_date;
    lv_obj_t *btn_back;
    lv_obj_t *btn_skin;
    lv_obj_t *btn_select;
    lv_obj_t *btn_sound;
    lv_obj_t *lbl_sound;
    lv_obj_t *pill_status;
    lv_obj_t *lbl_status;

    lv_obj_t *drawer;
    lv_obj_t *lbl_drawer_meta;
    lv_obj_t *btn_drawer_close;
    lv_obj_t *cards[DUSK_AQUARIUM_KINDS];
    lv_obj_t *btn_size_juv;
    lv_obj_t *btn_size_adult;
    lv_obj_t *btn_add;
    lv_obj_t *lbl_add;

    fish_actor_t fish[DUSK_AQUARIUM_CAPACITY];
    int fish_count;
    mate_actor_t mates[AQ_MATES];
    bubble_t bubbles[AQ_BUBBLES];
    pellet_t pellets[AQ_PELLETS];

    uint32_t rng;
    uint32_t last_tick_ms;
    uint32_t fps_window_start_ms;
    int clock_minute;
    bool pellets_active;
    int64_t render_start_us;
    int64_t render_sum_us;
    uint32_t render_cnt;
    float age;
    float active_until;
    float next_clock_check;
    float notice_until;
    char notice_text[64];
    char last_time_str[16];
    char last_date_str[64];
    uint8_t selected_kind;
    bool selected_adult;
    bool immersive;
    bool drawer_open;
    bool daytime;
} aq_scene_t;

static float aq_rand01(aq_scene_t *s) {
    s->rng = s->rng * 1664525u + 1013904223u;
    return (float)((s->rng >> 8) & 0xFFFFFFu) / 16777216.0f;
}

static float aq_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static bool aq_is_daytime_hour(int hour) {
    return hour >= 6 && hour < 19;
}

static bool aq_get_local_time(struct tm *out) {
#ifndef ESP_PLATFORM
    if (dusk_aquarium_host_now) return dusk_aquarium_host_now(out);
#endif
    time_t now = time(NULL);
    return localtime_r(&now, out) != NULL && out->tm_year >= 120;
}

static void style_pill(lv_obj_t *obj, int radius, uint32_t bg, lv_opa_t bg_opa,
                       uint32_t rim, lv_opa_t rim_opa, int border_w) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(obj, bg_opa, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(rim), 0);
    lv_obj_set_style_border_opa(obj, rim_opa, 0);
    lv_obj_set_style_border_width(obj, border_w, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

static void emit_breath_bubble(aq_scene_t *s, float x, float y) {
    for (int i = AQ_BUBBLES - 2; i < AQ_BUBBLES; ++i) {
        bubble_t *b = &s->bubbles[i];
        if (!b->active) {
            b->base_x = x;
            b->x = x;
            b->y = y;
            b->vy = 26.0f + aq_rand01(s) * 10.0f;
            b->phase = aq_rand01(s) * AQ_TAU;
            b->active = true;
            lv_obj_set_pos(b->dot, (int32_t)lroundf(x - 4.0f), (int32_t)lroundf(y - 4.0f));
            lv_obj_clear_flag(b->dot, LV_OBJ_FLAG_HIDDEN);
            break;
        }
    }
}

#include "dusk_aquarium_baker.inc"
#include "dusk_aquarium_motion.inc"
#include "dusk_mermaid.inc"

static void apply_lighting_theme(aq_scene_t *s, bool daytime) {
    s->daytime = daytime;
    const lv_image_dsc_t *bg_dsc = aq_bg_for_lighting(daytime);
    if (s->bg_img && bg_dsc) {
        lv_image_set_src(s->bg_img, bg_dsc);
        lv_image_set_inner_align(s->bg_img, LV_IMAGE_ALIGN_TOP_LEFT);
    } else if (s->bg_img) {
        lv_obj_set_style_bg_color(s->bg_img, lv_color_hex(daytime ? 0x2D9EA0u : 0x0A1D36u), 0);
        lv_obj_set_style_bg_opa(s->bg_img, LV_OPA_COVER, 0);
    }

    apply_creature_night_tint(s->mermaid.body, !daytime);
    for (int i = 0; i < s->fish_count; ++i) apply_creature_night_tint(s->fish[i].img, !daytime);
    for (int i = 0; i < AQ_MATES; ++i) apply_creature_night_tint(s->mates[i].img, !daytime);
    const int night = daytime ? 0 : 1;
    for (int i = 0; i < AQ_BUBBLES; ++i) {
        if (!s->bubbles[i].dot) continue;
        lv_image_set_src(s->bubbles[i].dot, &s_atlas.bubble[night][s->bubbles[i].size_idx].dsc);
    }
}

static void refresh_clock_and_lighting(aq_scene_t *s, bool force_lighting) {
    static const char *const k_weekdays[7] = {
        "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"
    };
    struct tm lt;
    char tbuf[16];
    char dbuf[64];
    bool next_daytime = true;

    if (aq_get_local_time(&lt)) {
        const int minute = ((lt.tm_year * 366 + lt.tm_yday) * 24 + lt.tm_hour) * 60 + lt.tm_min;
        if (!force_lighting && s->clock_minute == minute) return;
        s->clock_minute = minute;
        next_daytime = aq_is_daytime_hour(lt.tm_hour);
        snprintf(tbuf, sizeof(tbuf), "%02d:%02d", lt.tm_hour, lt.tm_min);
        const int year = lt.tm_year + 1900;
        const int month = lt.tm_mon + 1;
        const int day = lt.tm_mday;
        const int wday = (lt.tm_wday >= 0 && lt.tm_wday < 7) ? lt.tm_wday : dusk_solar_weekday(year, month, day);
        dusk_lunar_date_t lunar;
        if (dusk_lunar_from_solar(year, month, day, &lunar)) {
            snprintf(dbuf, sizeof(dbuf), "%d月%d日 %s · %s", month, day, k_weekdays[wday], lunar.full_text);
        } else {
            snprintf(dbuf, sizeof(dbuf), "%d年%d月%d日 %s", year, month, day, k_weekdays[wday]);
        }
    } else {
        if (!force_lighting && s->clock_minute == -1) return;
        s->clock_minute = -1;
        snprintf(tbuf, sizeof(tbuf), "--:--");
        snprintf(dbuf, sizeof(dbuf), "等待校时");
    }

    if (strcmp(tbuf, s->last_time_str) != 0) {
        snprintf(s->last_time_str, sizeof(s->last_time_str), "%s", tbuf);
        if (s->lbl_time_shadow) lv_label_set_text(s->lbl_time_shadow, s->last_time_str);
        if (s->lbl_time) lv_label_set_text(s->lbl_time, s->last_time_str);
    }
    if (strcmp(dbuf, s->last_date_str) != 0) {
        snprintf(s->last_date_str, sizeof(s->last_date_str), "%s", dbuf);
        if (s->lbl_date_shadow) lv_label_set_text(s->lbl_date_shadow, s->last_date_str);
        if (s->lbl_date) lv_label_set_text(s->lbl_date, s->last_date_str);
    }
    if (force_lighting || next_daytime != s->daytime) {
        apply_lighting_theme(s, next_daytime);
    }
}

static void refresh_status_text(aq_scene_t *s) {
    const dusk_aquarium_state_t *st = dusk_aquarium_state();
    if (s->age < s->notice_until && s->notice_text[0] != '\0') {
        lv_label_set_text(s->lbl_status, s->notice_text);
        return;
    }
    char buf[64];
    if (st->remaining > 0) {
        snprintf(buf, sizeof(buf), "轻点水面投喂  ·  今日剩 %u 份", (unsigned)st->remaining);
    } else {
        snprintf(buf, sizeof(buf), "今日已喂完  ·  明天再来");
    }
    lv_label_set_text(s->lbl_status, buf);
}

static void show_notice(aq_scene_t *s, const char *text, float duration_sec) {
    snprintf(s->notice_text, sizeof(s->notice_text), "%s", text);
    s->notice_until = s->age + duration_sec;
    refresh_status_text(s);
}

static void refresh_sound_ui(aq_scene_t *s) {
    const bool on = dusk_aquarium_state()->sound != 0;
    lv_label_set_text(s->lbl_sound, on ? "水声 · 开" : "水声 · 关");
    if (on) {
        style_pill(s->btn_sound, 22, AQ_COL_CARD_SEL, 226, AQ_COL_RIM_SEL, 220, 1);
    } else {
        style_pill(s->btn_sound, 22, AQ_COL_PILL_BG, 210, AQ_COL_RIM, 110, 1);
    }
}

static void refresh_drawer_ui(aq_scene_t *s) {
    const dusk_aquarium_state_t *st = dusk_aquarium_state();
    char meta[64];
    snprintf(meta, sizeof(meta), "鱼群 %u / %u 条  ·  常驻缸友 %u 只",
             (unsigned)st->count, (unsigned)DUSK_AQUARIUM_CAPACITY, (unsigned)AQ_MATES);
    lv_label_set_text(s->lbl_drawer_meta, meta);

    for (int i = 0; i < DUSK_AQUARIUM_KINDS; ++i) {
        const bool sel = (i == s->selected_kind);
        style_pill(s->cards[i], 14,
                   sel ? AQ_COL_CARD_SEL : AQ_COL_CARD_BG, LV_OPA_COVER,
                   sel ? AQ_COL_RIM_SEL : AQ_COL_RIM, sel ? LV_OPA_COVER : 90,
                   sel ? 2 : 1);
    }

    style_pill(s->btn_size_juv, 22,
               !s->selected_adult ? AQ_COL_SIZE_SEL : AQ_COL_CARD_BG, LV_OPA_COVER,
               !s->selected_adult ? AQ_COL_RIM_SEL : AQ_COL_RIM, !s->selected_adult ? 220 : 90, 1);
    style_pill(s->btn_size_adult, 22,
               s->selected_adult ? AQ_COL_SIZE_SEL : AQ_COL_CARD_BG, LV_OPA_COVER,
               s->selected_adult ? AQ_COL_RIM_SEL : AQ_COL_RIM, s->selected_adult ? 220 : 90, 1);

    const bool full = st->count >= DUSK_AQUARIUM_CAPACITY;
    lv_label_set_text(s->lbl_add, full ? "鱼缸已满" : "加入鱼缸");
    if (full) {
        style_pill(s->btn_add, 24, AQ_COL_CARD_BG, 220, AQ_COL_RIM, 90, 1);
        lv_obj_set_style_text_color(s->lbl_add, lv_color_hex(AQ_COL_SUBTEXT), 0);
    } else {
        style_pill(s->btn_add, 24, AQ_COL_PRIMARY_BG, LV_OPA_COVER, AQ_COL_PRIMARY_BG, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(s->lbl_add, lv_color_hex(AQ_COL_PRIMARY_TEXT), 0);
    }
}

static void sync_hud_visibility(aq_scene_t *s) {
    const bool show_hud = !s->immersive;
    const bool show_drawer = show_hud && s->drawer_open;
    const bool show_bar = show_hud && !show_drawer;

    if (show_bar) {
        lv_obj_clear_flag(s->clock_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->btn_back, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->btn_skin, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->btn_select, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->btn_sound, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s->pill_status, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s->clock_box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->btn_back, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->btn_skin, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->btn_select, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->btn_sound, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s->pill_status, LV_OBJ_FLAG_HIDDEN);
    }

    if (show_drawer) {
        refresh_drawer_ui(s);
        lv_obj_clear_flag(s->drawer, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s->drawer);
    } else {
        lv_obj_add_flag(s->drawer, LV_OBJ_FLAG_HIDDEN);
    }
}

#ifdef ESP_PLATFORM
static void on_disp_render_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_RENDER_START) {
        s->render_start_us = esp_timer_get_time();
    } else if (code == LV_EVENT_RENDER_READY && s->render_start_us > 0) {
        s->render_sum_us += esp_timer_get_time() - s->render_start_us;
        s->render_cnt++;
    }
}
#endif

static void tick_cb(lv_timer_t *timer) {
    aq_scene_t *s = (aq_scene_t *)lv_timer_get_user_data(timer);
    if (!s) return;

    float dt = 0.033f;
#ifdef ESP_PLATFORM
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - s->last_tick_ms;
    s->last_tick_ms = now;
    if (elapsed > 0 && elapsed < 250) {
        dt = aq_clampf((float)elapsed / 1000.0f, 0.012f, 0.080f);
    }
    const uint32_t win = now - s->fps_window_start_ms;
    if (win >= 30000u) {
        const float fps = (float)s->render_cnt * 1000.0f / (float)win;
        const float r_ms = s->render_cnt ? ((float)s->render_sum_us / (float)s->render_cnt / 1000.0f) : 0.0f;
        ESP_LOGI(TAG, "📊 鱼缸渲染 %.1f fps（%u 次 / %u ms），平均渲染 %.1f ms",
                 fps, (unsigned)s->render_cnt, (unsigned)win, r_ms);
        s->fps_window_start_ms = now;
        s->render_sum_us = 0;
        s->render_cnt = 0;
    }
#endif

    s->age += dt;
    if (s->age >= s->next_clock_check) {
        s->next_clock_check = s->age + 1.0f;
        refresh_clock_and_lighting(s, false);
    }
    step_bubbles(s, dt);
    mer_step(s, dt);
    if (s->pellets_active) step_pellets(s, dt);
    const bool feeding = s->pellets_active && has_active_food(s);
    step_mates(s, dt, feeding);
    step_fish(s, dt, feeding);
    if (s->notice_text[0] != '\0' && s->age >= s->notice_until) {
        s->notice_text[0] = '\0';
        refresh_status_text(s);
    }
}

static void on_back_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (s && s->close_cb) s->close_cb();
}

static void on_select_open_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    s->drawer_open = true;
    sync_hud_visibility(s);
}

static void on_drawer_close_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    s->drawer_open = false;
    sync_hud_visibility(s);
}

static void on_skin_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s || s->immersive || s->drawer_open) return;
    if (!aq_load_background(!s_atlas.christmas, true)) {
        show_notice(s, "换肤失败，请重试", 2.4f);
        return;
    }
    apply_lighting_theme(s, s->daytime);
    lv_obj_invalidate(s->bg_img);
    show_notice(s, s_atlas.christmas ? "圣诞水景" : "清溪水景", 2.0f);
}

static void on_sound_toggle_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    const bool next = dusk_aquarium_state()->sound == 0;
    if (dusk_aquarium_set_sound(next)) {
        dusk_aquarium_sound_set_active(next);
        refresh_sound_ui(s);
        show_notice(s, next ? "水声已开启" : "水声已关闭", 2.4f);
    }
}

static void on_water_tap_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s || s->immersive) return;
    if (lv_event_get_target_obj(e) != s->root) return;
    if (s->drawer_open) {
        s->drawer_open = false;
        sync_hud_visibility(s);
        return;
    }
    s->active_until = s->age + 10.0f;

    lv_point_t pt = {AQ_W / 2, 160};
    lv_indev_t *indev = lv_indev_active();
    if (indev) lv_indev_get_point(indev, &pt);

    if (dusk_aquarium_feed()) {
        spawn_pellets(s, (float)pt.x);
        dusk_aquarium_sound_feed();
        sync_fish_from_state(s, false);
        char msg[64];
        const unsigned rem = dusk_aquarium_state()->remaining;
        if (rem > 0) {
            snprintf(msg, sizeof(msg), "今日剩 %u 份  ·  鱼食已投下", rem);
        } else {
            snprintf(msg, sizeof(msg), "今日已喂完  ·  鱼食已投下");
        }
        show_notice(s, msg, 4.0f);
    } else {
        show_notice(s, "今日已喂完  ·  明天再来", 2.8f);
    }
}

static void on_card_click_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    lv_obj_t *target = lv_event_get_target_obj(e);
    if (!s) return;
    for (int i = 0; i < DUSK_AQUARIUM_KINDS; ++i) {
        if (s->cards[i] == target) {
            s->selected_kind = (uint8_t)i;
            refresh_drawer_ui(s);
            break;
        }
    }
}

static void on_size_juv_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    s->selected_adult = false;
    refresh_drawer_ui(s);
}

static void on_size_adult_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    s->selected_adult = true;
    refresh_drawer_ui(s);
}

static void on_add_fish_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    if (dusk_aquarium_add(s->selected_kind, s->selected_adult)) {
        sync_fish_from_state(s, true);
        s->drawer_open = false;
        sync_hud_visibility(s);
        char msg[64];
        snprintf(msg, sizeof(msg), "新鱼入缸  ·  %s", dusk_aquarium_kind_name(s->selected_kind));
        show_notice(s, msg, 3.0f);
    } else {
        refresh_drawer_ui(s);
    }
}

static void on_scene_delete_cb(lv_event_t *e) {
    aq_scene_t *s = (aq_scene_t *)lv_event_get_user_data(e);
    if (!s) return;
    dusk_aquarium_sound_set_active(false);
#ifdef ESP_PLATFORM
    lv_display_t *disp = lv_display_get_default();
    if (disp) lv_display_remove_event_cb_with_user_data(disp, on_disp_render_cb, s);
#endif
    if (s->timer) lv_timer_delete(s->timer);
    free((void *)s->mermaid.image.data);
    free(s);
}

static lv_obj_t *make_pill_btn(lv_obj_t *parent, int x, int y, int w, int h, int radius,
                               const char *text, lv_event_cb_t cb, void *ctx, lv_obj_t **out_lbl) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    style_pill(btn, radius, AQ_COL_PILL_BG, 210, AQ_COL_RIM, 110, 1);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, ctx);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, dusk_font_18(), 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(AQ_COL_TEXT), 0);
    lv_obj_center(lbl);
    if (out_lbl) *out_lbl = lbl;
    return btn;
}

// 无背景遮罩粗体悬浮时钟：置于水景之上、鱼群与巴西龟之下。
static void build_clock_hud(aq_scene_t *s) {
    s->clock_box = dusk_box(s->root, 390, 26, 500, 114);
    lv_obj_clear_flag(s->clock_box, LV_OBJ_FLAG_CLICKABLE);

    s->lbl_time_shadow = lv_label_create(s->clock_box);
    lv_obj_set_style_text_font(s->lbl_time_shadow, dusk_font_digits_bold_84(), 0);
    lv_obj_set_style_text_color(s->lbl_time_shadow, lv_color_hex(AQ_COL_CLOCK_SHADOW), 0);
    lv_obj_set_style_text_opa(s->lbl_time_shadow, 155, 0);
    lv_obj_align(s->lbl_time_shadow, LV_ALIGN_TOP_MID, 2, 3);

    s->lbl_time = lv_label_create(s->clock_box);
    lv_obj_set_style_text_font(s->lbl_time, dusk_font_digits_bold_84(), 0);
    lv_obj_set_style_text_color(s->lbl_time, lv_color_hex(0xF7FFFDu), 0);
    lv_obj_set_style_text_opa(s->lbl_time, 245, 0);
    lv_obj_align(s->lbl_time, LV_ALIGN_TOP_MID, 0, 0);

    s->lbl_date_shadow = lv_label_create(s->clock_box);
    lv_obj_set_style_text_font(s->lbl_date_shadow, dusk_font_24(), 0);
    lv_obj_set_style_text_color(s->lbl_date_shadow, lv_color_hex(AQ_COL_CLOCK_SHADOW), 0);
    lv_obj_set_style_text_opa(s->lbl_date_shadow, 175, 0);
    lv_obj_align(s->lbl_date_shadow, LV_ALIGN_BOTTOM_MID, 1, 0);

    s->lbl_date = lv_label_create(s->clock_box);
    lv_obj_set_style_text_font(s->lbl_date, dusk_font_24(), 0);
    lv_obj_set_style_text_color(s->lbl_date, lv_color_hex(0xF2FFFBu), 0);
    lv_obj_set_style_text_opa(s->lbl_date, 238, 0);
    lv_obj_align(s->lbl_date, LV_ALIGN_BOTTOM_MID, 0, -2);
}

static void build_drawer(aq_scene_t *s) {
    s->drawer = lv_obj_create(s->root);
    lv_obj_set_pos(s->drawer, 20, 142);
    lv_obj_set_size(s->drawer, 1240, 298);
    style_pill(s->drawer, 24, AQ_COL_DRAWER_BG, 242, AQ_COL_RIM, 110, 1);

    lv_obj_t *title = lv_label_create(s->drawer);
    lv_label_set_text(title, "选鱼入缸");
    lv_obj_set_style_text_font(title, dusk_font_24(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(AQ_COL_TEXT), 0);
    lv_obj_set_pos(title, 26, 22);

    s->lbl_drawer_meta = lv_label_create(s->drawer);
    lv_obj_set_style_text_font(s->lbl_drawer_meta, dusk_font_18(), 0);
    lv_obj_set_style_text_color(s->lbl_drawer_meta, lv_color_hex(AQ_COL_SUBTEXT), 0);
    lv_obj_set_pos(s->lbl_drawer_meta, 154, 27);

    s->btn_drawer_close = lv_button_create(s->drawer);
    lv_obj_set_pos(s->btn_drawer_close, 1140, 12);
    lv_obj_set_size(s->btn_drawer_close, 84, 46);
    style_pill(s->btn_drawer_close, 18, AQ_COL_DRAWER_BG, LV_OPA_TRANSP, AQ_COL_RIM, 0, 0);
    lv_obj_add_event_cb(s->btn_drawer_close, on_drawer_close_cb, LV_EVENT_CLICKED, s);
    lv_obj_t *lbl_close = lv_label_create(s->btn_drawer_close);
    lv_label_set_text(lbl_close, "关闭");
    lv_obj_set_style_text_font(lbl_close, dusk_font_18(), 0);
    lv_obj_set_style_text_color(lbl_close, lv_color_hex(AQ_COL_TEXT), 0);
    lv_obj_center(lbl_close);

    for (int i = 0; i < DUSK_AQUARIUM_KINDS; ++i) {
        lv_obj_t *card = lv_button_create(s->drawer);
        lv_obj_set_pos(card, 26 + i * 171, 69);
        lv_obj_set_size(card, 160, 118);
        lv_obj_add_event_cb(card, on_card_click_cb, LV_EVENT_CLICKED, s);

        lv_obj_t *thumb = lv_image_create(card);
        const lv_image_dsc_t *dsc = &s_aqua_fish_dsc[i];
        lv_image_set_src(thumb, dsc);
        lv_image_set_inner_align(thumb, LV_IMAGE_ALIGN_CENTER);
        const uint16_t sw = (uint16_t)((68u * 256u) / (dsc->header.w > 0 ? dsc->header.w : 68u));
        const uint16_t sh = (uint16_t)((54u * 256u) / (dsc->header.h > 0 ? dsc->header.h : 54u));
        uint16_t thumb_scale = sw < sh ? sw : sh;
        lv_image_set_scale(thumb, thumb_scale > 256 ? 256 : thumb_scale);
        lv_obj_align(thumb, LV_ALIGN_TOP_MID, 0, 6);
        lv_obj_clear_flag(thumb, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *name = lv_label_create(card);
        lv_label_set_text(name, dusk_aquarium_kind_name((uint8_t)i));
        lv_obj_set_style_text_font(name, dusk_font_18(), 0);
        lv_obj_set_style_text_color(name, lv_color_hex(AQ_COL_TEXT), 0);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -14);
        s->cards[i] = card;
    }

    lv_obj_t *lbl_sz = lv_label_create(s->drawer);
    lv_label_set_text(lbl_sz, "入缸大小");
    lv_obj_set_style_text_font(lbl_sz, dusk_font_18(), 0);
    lv_obj_set_style_text_color(lbl_sz, lv_color_hex(AQ_COL_TEXT), 0);
    lv_obj_set_pos(lbl_sz, 26, 232);

    s->btn_size_juv = make_pill_btn(s->drawer, 138, 219, 94, 49, 22, "幼鱼", on_size_juv_cb, s, NULL);
    s->btn_size_adult = make_pill_btn(s->drawer, 240, 219, 94, 49, 22, "成鱼", on_size_adult_cb, s, NULL);
    s->btn_add = make_pill_btn(s->drawer, 1014, 218, 202, 52, 24, "加入鱼缸", on_add_fish_cb, s, &s->lbl_add);

    lv_obj_add_flag(s->drawer, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *dusk_aquarium_scene_create(lv_obj_t *parent, dusk_aquarium_close_cb_t close_cb) {
    if (!parent) return NULL;
    dusk_theme_init();

    aq_scene_t *s = (aq_scene_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->close_cb = close_cb;
    s->rng = 0x51A7E29Du;
    s->daytime = true;
    s->last_tick_ms = lv_tick_get();
    s->fps_window_start_ms = s->last_tick_ms;

    s->root = dusk_box(parent, 0, 0, AQ_W, AQ_H);
    lv_obj_add_flag(s->root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(s->root, s);
    lv_obj_add_event_cb(s->root, on_scene_delete_cb, LV_EVENT_DELETE, s);
    lv_obj_add_event_cb(s->root, on_water_tap_cb, LV_EVENT_CLICKED, s);

    // 层级顺序（底 → 顶）：水景底图 → 无遮罩时钟 → 气泡 → 常驻缸友（含巴西龟）→ 鱼食 → 鱼群 → 美人鱼 → 按钮与抽屉。
    s->bg_img = lv_image_create(s->root);
    lv_obj_set_pos(s->bg_img, 0, 0);
    lv_obj_set_size(s->bg_img, AQ_W, AQ_H);
    lv_obj_clear_flag(s->bg_img, LV_OBJ_FLAG_CLICKABLE);

    build_clock_hud(s);
    init_bubbles(s);
    init_mates(s);
    init_pellets(s);
    mer_init(s);

    s->btn_back = make_pill_btn(s->root, 22, 18, 114, 49, 22, "< 返回", on_back_cb, s, NULL);
    s->btn_skin = make_pill_btn(s->root, 895, 18, 100, 49, 22, "换肤", on_skin_cb, s, NULL);
    s->btn_select = make_pill_btn(s->root, 1004, 18, 100, 49, 22, "选鱼", on_select_open_cb, s, NULL);
    s->btn_sound = make_pill_btn(s->root, 1113, 18, 145, 49, 22, "水声 · 关", on_sound_toggle_cb, s, &s->lbl_sound);

    s->pill_status = lv_obj_create(s->root);
    lv_obj_set_pos(s->pill_status, 451, 379);
    lv_obj_set_size(s->pill_status, 378, 52);
    style_pill(s->pill_status, 26, AQ_COL_PILL_BG, 210, AQ_COL_RIM, 110, 1);
    lv_obj_clear_flag(s->pill_status, LV_OBJ_FLAG_CLICKABLE);
    s->lbl_status = lv_label_create(s->pill_status);
    lv_obj_set_style_text_font(s->lbl_status, dusk_font_18(), 0);
    lv_obj_set_style_text_color(s->lbl_status, lv_color_hex(AQ_COL_TEXT), 0);
    lv_obj_center(s->lbl_status);

    sync_fish_from_state(s, false);
    build_drawer(s);
    refresh_clock_and_lighting(s, true);
    refresh_sound_ui(s);
    refresh_status_text(s);
    sync_hud_visibility(s);

#ifdef ESP_PLATFORM
    lv_display_t *disp = lv_display_get_default();
    if (disp) {
        lv_display_add_event_cb(disp, on_disp_render_cb, LV_EVENT_RENDER_START, s);
        lv_display_add_event_cb(disp, on_disp_render_cb, LV_EVENT_RENDER_READY, s);
    }
#endif

    dusk_aquarium_sound_set_active(dusk_aquarium_state()->sound != 0);
    s->timer = lv_timer_create(tick_cb, AQ_FRAME_MS, s);
    return s->root;
}

void dusk_aquarium_scene_set_immersive(lv_obj_t *scene, bool immersive) {
    if (!scene) return;
    aq_scene_t *s = (aq_scene_t *)lv_obj_get_user_data(scene);
    if (!s) return;
    s->immersive = immersive;
    if (immersive) s->drawer_open = false;
    else refresh_clock_and_lighting(s, false);
    sync_hud_visibility(s);
}
