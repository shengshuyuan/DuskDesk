// -*- coding: utf-8 -*-
// [INPUT]: dusk_weather_fx.h、SD 卡 /sdcard/weather/*.jpg、jpeg_to_image 与 LVGL 9.5。
// [OUTPUT]: 按场景复用底图。仅在粒子透明度变化时更新样式。
// [POS]: 桌面动态天气卡与全屏天气详情页的底层动效实现。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_weather_fx.h"
#include "flip_clock_weather_icons.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef ESP_PLATFORM
#include "display/lvgl_display/jpg/jpeg_to_image.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sd_scanner.h"
#endif

#define WFX_MAX_PARTICLES 16
#define WFX_TAU 6.2831853f

typedef struct {
    lv_image_dsc_t dsc;
    uint8_t *buf;
} wfx_sprite_t;

typedef struct {
    bool ready;
    wfx_sprite_t halo_warm;    // 120x120 晴天柔光晕
    wfx_sprite_t halo_moon;    // 84x84  夜月柔和光晕
    wfx_sprite_t cloud_lg;     // 180x60 宽屏蓬松轻云
    wfx_sprite_t cloud_sm;     // 104x38 紧凑微云
    wfx_sprite_t fog_band;     // 200x40 柔雾带
    wfx_sprite_t rain_drop;    // 14x40  斜落雨丝
    wfx_sprite_t rain_sm;      // 10x26  首页细雨丝
    wfx_sprite_t snow_lg;      // 12x12  大雪花
    wfx_sprite_t snow_sm;      // 8x8    小雪花
    wfx_sprite_t star_dot;     // 10x10  星芒点
} wfx_atlas_t;

typedef struct {
    lv_obj_t *img;
    float x, y;
    float vx, vy;
    float phase;
    float amp;
    uint8_t base_opa;
    bool active;
} wfx_particle_t;

struct dusk_wfx_s {
    lv_obj_t *root;
    lv_obj_t *bg_img;
    lv_obj_t *scrim;
    lv_obj_t *flash;
    lv_timer_t *timer;
    int32_t w, h;
    bool compact;
    bool paused;
    bool scene_set;
    dusk_wfx_scene_t scene;
    uint32_t rng;
    float age;
    float flash_cooldown;
    float flash_timer;
    uint8_t *bg_pixels;
    lv_image_dsc_t bg_dsc;
    int active_count;
    wfx_particle_t p[WFX_MAX_PARTICLES];
};

static wfx_atlas_t s_atlas;

#ifdef ESP_PLATFORM
static const char *TAG = "dusk_wfx";
static void *wfx_alloc_psram(size_t sz) {
    void *p = heap_caps_calloc(1, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : calloc(1, sz);
}
#else
static char s_host_rgb565_dir[256] = "";
static void *wfx_alloc_psram(size_t sz) { return calloc(1, sz); }
void dusk_wfx_set_host_rgb565_dir(const char *dir) {
    snprintf(s_host_rgb565_dir, sizeof(s_host_rgb565_dir), "%s", dir ? dir : "");
}
#endif

static inline float wfx_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float wfx_rand01(dusk_wfx_t *fx) {
    fx->rng = fx->rng * 1664525u + 1013904223u;
    return (float)((fx->rng >> 8) & 0xFFFFu) / 65535.0f;
}

static bool wfx_alloc_sprite(wfx_sprite_t *sp, uint32_t w, uint32_t h) {
    sp->buf = (uint8_t *)wfx_alloc_psram((size_t)w * (size_t)h * 4u);
    if (!sp->buf) return false;
    sp->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    sp->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    sp->dsc.header.w = w;
    sp->dsc.header.h = h;
    sp->dsc.header.stride = w * 4u;
    sp->dsc.data_size = w * h * 4u;
    sp->dsc.data = sp->buf;
    return true;
}

static inline void wfx_put_px(uint8_t *buf, uint32_t w, uint32_t x, uint32_t y,
                              uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint8_t *dst = buf + ((size_t)y * w + x) * 4u;
    // LVGL ARGB8888 小端内存序为 B, G, R, A；重叠绘制时保留更亮 Alpha。
    if (a > dst[3]) {
        dst[0] = b;
        dst[1] = g;
        dst[2] = r;
        dst[3] = a;
    }
}

static void bake_radial_glow(wfx_sprite_t *sp, uint32_t sz, uint8_t r, uint8_t g, uint8_t b,
                             float max_a, float power) {
    if (!wfx_alloc_sprite(sp, sz, sz)) return;
    const float c = ((float)sz - 1.0f) * 0.5f;
    const float inv = 1.0f / (c > 1.0f ? c : 1.0f);
    for (uint32_t y = 0; y < sz; ++y) {
        for (uint32_t x = 0; x < sz; ++x) {
            const float d = hypotf((float)x - c, (float)y - c) * inv;
            if (d >= 1.0f) continue;
            const float a = powf(1.0f - d, power) * max_a;
            wfx_put_px(sp->buf, sz, x, y, r, g, b, (uint8_t)wfx_clampf(a, 0.0f, 255.0f));
        }
    }
}

static void bake_cloud_sprite(wfx_sprite_t *sp, uint32_t w, uint32_t h, uint8_t r, uint8_t g, uint8_t b, float max_a) {
    if (!wfx_alloc_sprite(sp, w, h)) return;
    // 用 5 团柔边高斯椭球叠出自然蓬松云絮，底部略微收敛，无硬圆角感。
    static const float puffs[5][4] = {
        {0.24f, 0.62f, 0.22f, 0.34f},
        {0.42f, 0.44f, 0.26f, 0.44f},
        {0.58f, 0.48f, 0.25f, 0.40f},
        {0.76f, 0.62f, 0.22f, 0.32f},
        {0.50f, 0.66f, 0.40f, 0.28f},
    };
    for (uint32_t y = 0; y < h; ++y) {
        const float ny = (float)y / (float)h;
        for (uint32_t x = 0; x < w; ++x) {
            const float nx = (float)x / (float)w;
            float acc = 0.0f;
            for (int k = 0; k < 5; ++k) {
                const float dx = (nx - puffs[k][0]) / puffs[k][2];
                const float dy = (ny - puffs[k][1]) / puffs[k][3];
                const float d2 = dx * dx + dy * dy;
                if (d2 < 1.0f) {
                    const float t = 1.0f - d2;
                    acc += t * t * 0.72f;
                }
            }
            if (acc <= 0.005f) continue;
            const float a = wfx_clampf(acc, 0.0f, 1.0f) * max_a;
            // 云顶略亮、云底微暗，增加柔和立体感
            const float shade = 1.0f - ny * 0.16f;
            wfx_put_px(sp->buf, w, x, y,
                       (uint8_t)wfx_clampf((float)r * shade, 0.0f, 255.0f),
                       (uint8_t)wfx_clampf((float)g * shade, 0.0f, 255.0f),
                       (uint8_t)wfx_clampf((float)b * shade, 0.0f, 255.0f),
                       (uint8_t)wfx_clampf(a, 0.0f, 255.0f));
        }
    }
}

static void bake_fog_sprite(wfx_sprite_t *sp, uint32_t w, uint32_t h) {
    if (!wfx_alloc_sprite(sp, w, h)) return;
    for (uint32_t y = 0; y < h; ++y) {
        const float dy = ((float)y / (float)(h - 1) - 0.5f) * 2.0f;
        const float wy = 1.0f - dy * dy;
        if (wy <= 0.0f) continue;
        for (uint32_t x = 0; x < w; ++x) {
            const float dx = ((float)x / (float)(w - 1) - 0.5f) * 2.0f;
            const float wx = 1.0f - dx * dx;
            if (wx <= 0.0f) continue;
            const float a = wx * wx * wy * wy * 96.0f;
            wfx_put_px(sp->buf, w, x, y, 206, 224, 238, (uint8_t)wfx_clampf(a, 0.0f, 255.0f));
        }
    }
}

static void bake_rain_sprite(wfx_sprite_t *sp, uint32_t w, uint32_t h) {
    if (!wfx_alloc_sprite(sp, w, h)) return;
    // 斜 16° 渐变雨丝：头亮尾淡，避免硬锯齿线条。
    for (uint32_t y = 0; y < h; ++y) {
        const float t = (float)y / (float)(h - 1);
        const float cx = (float)(w - 2) - t * (float)(w - 4);
        const float taper = sinf(t * 3.1415926f);
        const float head = 0.35f + 0.65f * t;
        for (uint32_t x = 0; x < w; ++x) {
            const float dx = fabsf((float)x - cx);
            if (dx > 1.8f) continue;
            const float w_line = (1.0f - dx / 1.8f);
            const float a = w_line * taper * head * 185.0f;
            wfx_put_px(sp->buf, w, x, y, 208, 228, 250, (uint8_t)wfx_clampf(a, 0.0f, 255.0f));
        }
    }
}

static void bake_star_sprite(wfx_sprite_t *sp, uint32_t sz) {
    if (!wfx_alloc_sprite(sp, sz, sz)) return;
    const float c = ((float)sz - 1.0f) * 0.5f;
    for (uint32_t y = 0; y < sz; ++y) {
        for (uint32_t x = 0; x < sz; ++x) {
            const float dx = fabsf((float)x - c);
            const float dy = fabsf((float)y - c);
            const float d = hypotf(dx, dy) / c;
            float a = (d < 1.0f) ? powf(1.0f - d, 2.2f) * 230.0f : 0.0f;
            // 细微十字星芒
            if (dx < 0.8f && dy < c) a = fmaxf(a, (1.0f - dy / c) * 180.0f);
            if (dy < 0.8f && dx < c) a = fmaxf(a, (1.0f - dx / c) * 180.0f);
            if (a > 2.0f) wfx_put_px(sp->buf, sz, x, y, 238, 246, 255, (uint8_t)wfx_clampf(a, 0.0f, 255.0f));
        }
    }
}

static void ensure_atlas(void) {
    if (s_atlas.ready) return;
    s_atlas.ready = true;
    bake_radial_glow(&s_atlas.halo_warm, 120, 255, 212, 152, 138.0f, 2.1f);
    bake_radial_glow(&s_atlas.halo_moon, 84, 214, 232, 255, 110.0f, 2.2f);
    bake_cloud_sprite(&s_atlas.cloud_lg, 180, 60, 204, 220, 238, 92.0f);
    bake_cloud_sprite(&s_atlas.cloud_sm, 104, 38, 204, 220, 238, 88.0f);
    bake_fog_sprite(&s_atlas.fog_band, 200, 40);
    bake_rain_sprite(&s_atlas.rain_drop, 14, 40);
    bake_rain_sprite(&s_atlas.rain_sm, 10, 26);
    bake_radial_glow(&s_atlas.snow_lg, 12, 240, 248, 255, 228.0f, 1.4f);
    bake_radial_glow(&s_atlas.snow_sm, 8, 232, 244, 255, 205.0f, 1.4f);
    bake_star_sprite(&s_atlas.star_dot, 10);
}

bool dusk_wfx_is_daytime_now(void) {
    const time_t now = time(NULL);
    struct tm lt;
    if (localtime_r(&now, &lt) == NULL || lt.tm_year < 125) return true;
    return lt.tm_hour >= 6 && lt.tm_hour < 19;
}

dusk_wfx_scene_t dusk_wfx_scene_for(dusk_weather_sky_t sky, bool daytime) {
    switch (sky) {
    case DUSK_SKY_CLEAR:
        return daytime ? DUSK_WFX_CLEAR_DAY : DUSK_WFX_CLEAR_NIGHT;
    case DUSK_SKY_PARTLY_CLOUDY:
    case DUSK_SKY_OVERCAST:
        return DUSK_WFX_CLOUDY;
    case DUSK_SKY_FOG:
        return DUSK_WFX_FOG;
    case DUSK_SKY_RAIN:
        return DUSK_WFX_RAIN;
    case DUSK_SKY_SNOW:
        return DUSK_WFX_SNOW;
    case DUSK_SKY_THUNDERSTORM:
        return DUSK_WFX_THUNDER;
    case DUSK_SKY_UNKNOWN:
    default:
        return daytime ? DUSK_WFX_CLEAR_DAY : DUSK_WFX_CLEAR_NIGHT;
    }
}

const char *dusk_wfx_scene_key(dusk_wfx_scene_t scene) {
    static const char *const k_keys[DUSK_WFX_COUNT] = {
        [DUSK_WFX_CLEAR_DAY]   = "clear_day",
        [DUSK_WFX_CLEAR_NIGHT] = "clear_night",
        [DUSK_WFX_CLOUDY]      = "cloudy",
        [DUSK_WFX_FOG]         = "fog",
        [DUSK_WFX_RAIN]        = "rain",
        [DUSK_WFX_SNOW]        = "snow",
        [DUSK_WFX_THUNDER]     = "thunder",
    };
    return (scene >= 0 && scene < DUSK_WFX_COUNT) ? k_keys[scene] : "clear_night";
}

const lv_image_dsc_t *dusk_wfx_weather_icon(int weather_code) {
    static const lv_image_dsc_t *const k_icons[] = {
        [DUSK_SKY_UNKNOWN]       = NULL,
        [DUSK_SKY_CLEAR]         = &flip_weather_img_sunny,
        [DUSK_SKY_PARTLY_CLOUDY] = &flip_weather_img_partly_cloudy,
        [DUSK_SKY_OVERCAST]      = &flip_weather_img_cloudy,
        [DUSK_SKY_FOG]           = &flip_weather_img_cloudy,
        [DUSK_SKY_RAIN]          = &flip_weather_img_rain,
        [DUSK_SKY_SNOW]          = &flip_weather_img_snow,
        [DUSK_SKY_THUNDERSTORM]  = &flip_weather_img_thunderstorm,
    };
    return k_icons[dusk_weather_sky(weather_code)];
}

static void apply_fallback_gradient(dusk_wfx_t *fx) {
    static const uint32_t k_top[DUSK_WFX_COUNT] = {
        [DUSK_WFX_CLEAR_DAY]   = 0x1A4989u,
        [DUSK_WFX_CLEAR_NIGHT] = 0x0A1830u,
        [DUSK_WFX_CLOUDY]      = 0x223651u,
        [DUSK_WFX_FOG]         = 0x1E3546u,
        [DUSK_WFX_RAIN]        = 0x182A42u,
        [DUSK_WFX_SNOW]        = 0x162C4Eu,
        [DUSK_WFX_THUNDER]     = 0x101A2Du,
    };
    static const uint32_t k_bot[DUSK_WFX_COUNT] = {
        [DUSK_WFX_CLEAR_DAY]   = 0x5B8EC4u,
        [DUSK_WFX_CLEAR_NIGHT] = 0x1E3A63u,
        [DUSK_WFX_CLOUDY]      = 0x4E6888u,
        [DUSK_WFX_FOG]         = 0x5A7383u,
        [DUSK_WFX_RAIN]        = 0x3D5573u,
        [DUSK_WFX_SNOW]        = 0x55769Cu,
        [DUSK_WFX_THUNDER]     = 0x2A3B58u,
    };
    lv_obj_set_style_bg_color(fx->root, lv_color_hex(k_top[fx->scene]), 0);
    lv_obj_set_style_bg_grad_color(fx->root, lv_color_hex(k_bot[fx->scene]), 0);
    lv_obj_set_style_bg_grad_dir(fx->root, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(fx->root, LV_OPA_COVER, 0);
}

static void free_bg_buffer(dusk_wfx_t *fx) {
    if (fx->bg_img) lv_obj_add_flag(fx->bg_img, LV_OBJ_FLAG_HIDDEN);
    if (fx->bg_pixels) {
        free(fx->bg_pixels);
        fx->bg_pixels = NULL;
    }
    memset(&fx->bg_dsc, 0, sizeof(fx->bg_dsc));
}

static bool load_sd_sky(dusk_wfx_t *fx) {
    free_bg_buffer(fx);
    const char *key = dusk_wfx_scene_key(fx->scene);
    char path[192];

#ifdef ESP_PLATFORM
    if (!sd_scanner_is_mounted()) return false;
    snprintf(path, sizeof(path), "/sdcard/weather/%s%s.jpg", fx->compact ? "card_" : "", key);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    const long fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsz <= 0 || fsz > 256 * 1024) {
        fclose(fp);
        return false;
    }
    uint8_t *jpg = (uint8_t *)wfx_alloc_psram((size_t)fsz);
    if (!jpg) {
        fclose(fp);
        return false;
    }
    const size_t nread = fread(jpg, 1, (size_t)fsz, fp);
    fclose(fp);
    if (nread != (size_t)fsz) {
        free(jpg);
        return false;
    }
    uint8_t *rgb = NULL;
    size_t out_len = 0, dw = 0, dh = 0, stride = 0;
    const esp_err_t err = jpeg_to_image(jpg, (size_t)fsz, &rgb, &out_len, &dw, &dh, &stride);
    free(jpg);
    if (err != ESP_OK || !rgb) {
        ESP_LOGW(TAG, "⚠️ 解码气象图失败: %s (%s)", path, esp_err_to_name(err));
        return false;
    }
    fx->bg_pixels = rgb;
    fx->bg_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    fx->bg_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    fx->bg_dsc.header.w = (dw >= (size_t)fx->w) ? (uint32_t)fx->w : (uint32_t)dw;
    fx->bg_dsc.header.h = (dh >= (size_t)fx->h) ? (uint32_t)fx->h : (uint32_t)dh;
    fx->bg_dsc.header.stride = (uint32_t)stride;
    fx->bg_dsc.data_size = (uint32_t)out_len;
    fx->bg_dsc.data = rgb;
    lv_image_set_src(fx->bg_img, &fx->bg_dsc);
    lv_image_set_inner_align(fx->bg_img, LV_IMAGE_ALIGN_TOP_LEFT);
    lv_obj_remove_flag(fx->bg_img, LV_OBJ_FLAG_HIDDEN);
    return true;
#else
    if (s_host_rgb565_dir[0] == '\0') return false;
    snprintf(path, sizeof(path), "%s/%s%s.rgb565", s_host_rgb565_dir, fx->compact ? "card_" : "", key);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    const size_t expect = (size_t)fx->w * (size_t)fx->h * 2u;
    uint8_t *rgb = (uint8_t *)malloc(expect);
    if (!rgb) {
        fclose(fp);
        return false;
    }
    const size_t nread = fread(rgb, 1, expect, fp);
    fclose(fp);
    if (nread != expect) {
        free(rgb);
        return false;
    }
    fx->bg_pixels = rgb;
    fx->bg_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    fx->bg_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    fx->bg_dsc.header.w = (uint32_t)fx->w;
    fx->bg_dsc.header.h = (uint32_t)fx->h;
    fx->bg_dsc.header.stride = (uint32_t)fx->w * 2u;
    fx->bg_dsc.data_size = (uint32_t)expect;
    fx->bg_dsc.data = rgb;
    lv_image_set_src(fx->bg_img, &fx->bg_dsc);
    lv_image_set_inner_align(fx->bg_img, LV_IMAGE_ALIGN_TOP_LEFT);
    lv_obj_remove_flag(fx->bg_img, LV_OBJ_FLAG_HIDDEN);
    return true;
#endif
}

static void setup_particles(dusk_wfx_t *fx) {
    for (int i = 0; i < WFX_MAX_PARTICLES; ++i) {
        fx->p[i].active = false;
        lv_obj_add_flag(fx->p[i].img, LV_OBJ_FLAG_HIDDEN);
    }
    fx->active_count = 0;
    fx->flash_timer = 0.0f;
    fx->flash_cooldown = 4.2f;
    if (fx->flash) lv_obj_add_flag(fx->flash, LV_OBJ_FLAG_HIDDEN);

    // 轻柔暗角叠层：确保亮天象下白色排版依旧达到高可读对比度。
    uint8_t scrim_opa = 34;
    if (fx->scene == DUSK_WFX_CLEAR_DAY) scrim_opa = fx->compact ? 54 : 44;
    else if (fx->scene == DUSK_WFX_FOG) scrim_opa = 38;
    else if (fx->scene == DUSK_WFX_CLEAR_NIGHT || fx->scene == DUSK_WFX_THUNDER) scrim_opa = 20;
    lv_obj_set_style_bg_opa(fx->scrim, scrim_opa, 0);

    const int max_n = fx->compact ? 7 : WFX_MAX_PARTICLES;
    int idx = 0;
    auto_assign:
    switch (fx->scene) {
    case DUSK_WFX_CLEAR_DAY: {
        // 1 团柔和日光晕呼吸 + 轻盈高空薄云
        wfx_particle_t *h = &fx->p[idx++];
        h->active = true;
        h->x = fx->compact ? (float)(fx->w - 92) : (float)(fx->w - 230);
        h->y = fx->compact ? -22.0f : 30.0f;
        h->vx = 0.0f; h->vy = 0.0f; h->phase = 0.0f; h->amp = 32.0f; h->base_opa = 165;
        lv_image_set_src(h->img, &s_atlas.halo_warm.dsc);
        lv_obj_set_pos(h->img, (int32_t)h->x, (int32_t)h->y);
        lv_obj_set_style_image_opa(h->img, h->base_opa, 0);
        lv_obj_remove_flag(h->img, LV_OBJ_FLAG_HIDDEN);

        const int clouds = fx->compact ? 2 : 3;
        for (int c = 0; c < clouds && idx < max_n; ++c) {
            wfx_particle_t *p = &fx->p[idx++];
            p->active = true;
            p->x = wfx_rand01(fx) * (float)fx->w;
            p->y = (fx->compact ? 14.0f : 38.0f) + (float)c * (fx->compact ? 28.0f : 56.0f);
            p->vx = (fx->compact ? 4.5f : 8.0f) + (float)c * 2.5f;
            p->vy = 0.0f; p->phase = wfx_rand01(fx) * WFX_TAU; p->amp = 0.0f; p->base_opa = 105;
            lv_image_set_src(p->img, fx->compact ? &s_atlas.cloud_sm.dsc : &s_atlas.cloud_lg.dsc);
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            lv_obj_set_style_image_opa(p->img, p->base_opa, 0);
            lv_obj_remove_flag(p->img, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    case DUSK_WFX_CLEAR_NIGHT: {
        // 柔和月晕 + 闪烁星芒
        wfx_particle_t *m = &fx->p[idx++];
        m->active = true;
        m->x = fx->compact ? (float)(fx->w - 132) : 978.0f;
        m->y = fx->compact ? 4.0f : 70.0f;
        m->vx = 0.0f; m->vy = 0.0f; m->phase = 0.0f; m->amp = 28.0f; m->base_opa = 135;
        lv_image_set_src(m->img, &s_atlas.halo_moon.dsc);
        lv_obj_set_pos(m->img, (int32_t)m->x, (int32_t)m->y);
        lv_obj_set_style_image_opa(m->img, m->base_opa, 0);
        lv_obj_remove_flag(m->img, LV_OBJ_FLAG_HIDDEN);

        const int stars = fx->compact ? 5 : 11;
        for (int s = 0; s < stars && idx < max_n; ++s) {
            wfx_particle_t *p = &fx->p[idx++];
            p->active = true;
            p->x = 12.0f + wfx_rand01(fx) * (float)(fx->w - 28);
            p->y = 10.0f + wfx_rand01(fx) * (float)(fx->h * 48 / 100);
            p->vx = 0.0f; p->vy = 0.0f;
            p->phase = wfx_rand01(fx) * WFX_TAU;
            p->amp = 95.0f;
            p->base_opa = 135;
            lv_image_set_src(p->img, &s_atlas.star_dot.dsc);
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            lv_obj_set_style_image_opa(p->img, p->base_opa, 0);
            lv_obj_remove_flag(p->img, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    case DUSK_WFX_CLOUDY: {
        const int clouds = fx->compact ? 3 : 6;
        for (int c = 0; c < clouds && idx < max_n; ++c) {
            wfx_particle_t *p = &fx->p[idx++];
            p->active = true;
            p->x = wfx_rand01(fx) * (float)fx->w;
            p->y = (fx->compact ? 8.0f : 26.0f) + (float)(c % 3) * (fx->compact ? 32.0f : 68.0f);
            p->vx = (fx->compact ? 6.0f : 11.0f) + (float)(c % 3) * 4.5f;
            p->vy = 0.0f; p->phase = wfx_rand01(fx) * WFX_TAU; p->amp = 16.0f;
            p->base_opa = (uint8_t)(128 + (c % 3) * 24);
            lv_image_set_src(p->img, (fx->compact || (c & 1)) ? &s_atlas.cloud_sm.dsc : &s_atlas.cloud_lg.dsc);
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            lv_obj_set_style_image_opa(p->img, p->base_opa, 0);
            lv_obj_remove_flag(p->img, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    case DUSK_WFX_FOG: {
        const int bands = fx->compact ? 3 : 6;
        for (int f = 0; f < bands && idx < max_n; ++f) {
            wfx_particle_t *p = &fx->p[idx++];
            p->active = true;
            p->x = wfx_rand01(fx) * (float)fx->w;
            p->y = (float)(fx->h * 34 / 100) + (float)(f % 3) * (fx->compact ? 26.0f : 58.0f);
            p->vx = (fx->compact ? 5.0f : 9.0f) + (float)(f % 3) * 3.0f;
            p->vy = 0.0f; p->phase = wfx_rand01(fx) * WFX_TAU; p->amp = 32.0f;
            p->base_opa = 148;
            lv_image_set_src(p->img, fx->compact ? &s_atlas.cloud_sm.dsc : &s_atlas.fog_band.dsc);
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            lv_obj_set_style_image_opa(p->img, p->base_opa, 0);
            lv_obj_remove_flag(p->img, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    case DUSK_WFX_RAIN:
    case DUSK_WFX_THUNDER: {
        const int drops = fx->compact ? 6 : 14;
        for (int r = 0; r < drops && idx < max_n; ++r) {
            wfx_particle_t *p = &fx->p[idx++];
            p->active = true;
            p->x = wfx_rand01(fx) * (float)(fx->w + 60);
            p->y = wfx_rand01(fx) * (float)fx->h;
            const float spd = (fx->scene == DUSK_WFX_THUNDER ? 1.25f : 1.0f) *
                              (fx->compact ? 145.0f : 230.0f) * (0.82f + 0.36f * wfx_rand01(fx));
            p->vx = -spd * 0.28f;
            p->vy = spd;
            p->phase = 0.0f; p->amp = 0.0f;
            p->base_opa = (uint8_t)(120 + (r % 3) * 38);
            lv_image_set_src(p->img, fx->compact ? &s_atlas.rain_sm.dsc : &s_atlas.rain_drop.dsc);
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            lv_obj_set_style_image_opa(p->img, p->base_opa, 0);
            lv_obj_remove_flag(p->img, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    case DUSK_WFX_SNOW: {
        const int flakes = fx->compact ? 7 : 15;
        for (int s = 0; s < flakes && idx < max_n; ++s) {
            wfx_particle_t *p = &fx->p[idx++];
            p->active = true;
            p->x = wfx_rand01(fx) * (float)fx->w;
            p->y = wfx_rand01(fx) * (float)fx->h;
            p->vx = (fx->compact ? 8.0f : 14.0f) * (0.6f + 0.8f * wfx_rand01(fx));
            p->vy = (fx->compact ? 22.0f : 34.0f) * (0.75f + 0.55f * wfx_rand01(fx));
            p->phase = wfx_rand01(fx) * WFX_TAU;
            p->amp = fx->compact ? 10.0f : 18.0f;
            p->base_opa = (uint8_t)(145 + (s % 3) * 35);
            lv_image_set_src(p->img, (s & 1) ? &s_atlas.snow_sm.dsc : &s_atlas.snow_lg.dsc);
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            lv_obj_set_style_image_opa(p->img, p->base_opa, 0);
            lv_obj_remove_flag(p->img, LV_OBJ_FLAG_HIDDEN);
        }
        break;
    }
    default:
        fx->scene = DUSK_WFX_CLEAR_NIGHT;
        goto auto_assign;
    }
    fx->active_count = idx;
}

void dusk_wfx_step(dusk_wfx_t *fx, float dt) {
    if (!fx || fx->paused || !fx->scene_set) return;
    fx->age += dt;

    for (int i = 0; i < fx->active_count; ++i) {
        wfx_particle_t *p = &fx->p[i];
        if (!p->active) continue;

        if (fx->scene == DUSK_WFX_CLEAR_DAY || fx->scene == DUSK_WFX_CLEAR_NIGHT) {
            if (p->vx != 0.0f) {
                p->x += p->vx * dt;
                if (p->x > (float)fx->w + 20.0f) p->x = -180.0f;
                lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            } else {
                const float wave = sinf(fx->age * 1.45f + p->phase);
                const int opa = (int)wfx_clampf((float)p->base_opa + wave * p->amp, 28.0f, 245.0f);
                if (lv_obj_get_style_image_opa(p->img, LV_PART_MAIN) != opa)
                    lv_obj_set_style_image_opa(p->img, (lv_opa_t)opa, 0);
            }
        } else if (fx->scene == DUSK_WFX_CLOUDY || fx->scene == DUSK_WFX_FOG) {
            p->x += p->vx * dt;
            if (p->x > (float)fx->w + 18.0f) p->x = -200.0f;
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
            if (p->amp > 0.0f) {
                const int opa = (int)wfx_clampf((float)p->base_opa + sinf(fx->age * 0.7f + p->phase) * p->amp, 60.0f, 210.0f);
                if (lv_obj_get_style_image_opa(p->img, LV_PART_MAIN) != opa)
                    lv_obj_set_style_image_opa(p->img, (lv_opa_t)opa, 0);
            }
        } else if (fx->scene == DUSK_WFX_RAIN || fx->scene == DUSK_WFX_THUNDER) {
            p->x += p->vx * dt;
            p->y += p->vy * dt;
            if (p->y > (float)fx->h + 6.0f || p->x < -28.0f) {
                p->y = -42.0f - wfx_rand01(fx) * 28.0f;
                p->x = wfx_rand01(fx) * (float)(fx->w + 90);
            }
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
        } else if (fx->scene == DUSK_WFX_SNOW) {
            p->y += p->vy * dt;
            p->x += sinf(fx->age * 1.2f + p->phase) * p->amp * dt;
            if (p->y > (float)fx->h + 4.0f) {
                p->y = -14.0f;
                p->x = wfx_rand01(fx) * (float)fx->w;
            }
            if (p->x < -12.0f) p->x = (float)fx->w + 4.0f;
            if (p->x > (float)fx->w + 12.0f) p->x = -8.0f;
            lv_obj_set_pos(p->img, (int32_t)p->x, (int32_t)p->y);
        }
    }

    if (fx->scene == DUSK_WFX_THUNDER && fx->flash) {
        if (fx->flash_timer > 0.0f) {
            fx->flash_timer -= dt;
            if (fx->flash_timer <= 0.0f) {
                lv_obj_add_flag(fx->flash, LV_OBJ_FLAG_HIDDEN);
            } else {
                // 双脉冲柔和电光（总长 0.34s，不刺眼）
                const float t = fx->flash_timer;
                const bool pulse = (t > 0.24f) || (t > 0.06f && t < 0.16f);
                lv_obj_set_style_bg_opa(fx->flash, pulse ? (fx->compact ? 64 : 78) : 14, 0);
            }
        } else {
            fx->flash_cooldown -= dt;
            if (fx->flash_cooldown <= 0.0f) {
                fx->flash_timer = 0.34f;
                fx->flash_cooldown = 4.5f + wfx_rand01(fx) * 3.8f;
                lv_obj_remove_flag(fx->flash, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_style_bg_opa(fx->flash, fx->compact ? 64 : 78, 0);
            }
        }
    }
}

static void wfx_timer_cb(lv_timer_t *t) {
    dusk_wfx_t *fx = (dusk_wfx_t *)lv_timer_get_user_data(t);
    if (!fx || !lv_obj_is_visible(fx->root)) return;
    dusk_wfx_step(fx, fx->compact ? 0.066f : 0.040f);
}

dusk_wfx_t *dusk_wfx_create(lv_obj_t *parent, int32_t w, int32_t h, bool compact) {
    if (!parent || w <= 0 || h <= 0) return NULL;
    ensure_atlas();

    dusk_wfx_t *fx = (dusk_wfx_t *)calloc(1, sizeof(*fx));
    if (!fx) return NULL;
    fx->w = w;
    fx->h = h;
    fx->compact = compact;
    fx->rng = compact ? 0x62A149E3u : 0x3D91C57Bu;

    fx->root = lv_obj_create(parent);
    lv_obj_remove_style_all(fx->root);
    lv_obj_set_pos(fx->root, 0, 0);
    lv_obj_set_size(fx->root, w, h);
    lv_obj_set_scrollbar_mode(fx->root, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(fx->root, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    fx->bg_img = lv_image_create(fx->root);
    lv_obj_set_pos(fx->bg_img, 0, 0);
    lv_obj_set_size(fx->bg_img, w, h);
    lv_obj_clear_flag(fx->bg_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(fx->bg_img, LV_OBJ_FLAG_HIDDEN);

    // 轻柔和暗层放在粒子下、底图上，保证前景玻璃与白色字阶的高对比。
    fx->scrim = lv_obj_create(fx->root);
    lv_obj_remove_style_all(fx->scrim);
    lv_obj_set_pos(fx->scrim, 0, 0);
    lv_obj_set_size(fx->scrim, w, h);
    lv_obj_set_style_bg_color(fx->scrim, lv_color_hex(0x0B182Du), 0);
    lv_obj_set_style_bg_opa(fx->scrim, 32, 0);
    lv_obj_clear_flag(fx->scrim, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < WFX_MAX_PARTICLES; ++i) {
        fx->p[i].img = lv_image_create(fx->root);
        lv_obj_clear_flag(fx->p[i].img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(fx->p[i].img, LV_OBJ_FLAG_HIDDEN);
    }

    fx->flash = lv_obj_create(fx->root);
    lv_obj_remove_style_all(fx->flash);
    lv_obj_set_pos(fx->flash, 0, 0);
    lv_obj_set_size(fx->flash, w, h);
    lv_obj_set_style_bg_color(fx->flash, lv_color_hex(0xDCEBFFu), 0);
    lv_obj_set_style_bg_opa(fx->flash, 0, 0);
    lv_obj_clear_flag(fx->flash, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(fx->flash, LV_OBJ_FLAG_HIDDEN);

    fx->timer = lv_timer_create(wfx_timer_cb, compact ? 66 : 40, fx);
    return fx;
}

void dusk_wfx_set_scene(dusk_wfx_t *fx, dusk_weather_sky_t sky, bool daytime) {
    if (!fx) return;
    const dusk_wfx_scene_t next = dusk_wfx_scene_for(sky, daytime);
    if (fx->scene_set && fx->scene == next) return;
    fx->scene_set = true;
    fx->scene = next;

    apply_fallback_gradient(fx);
    (void)load_sd_sky(fx);
    setup_particles(fx);
}

void dusk_wfx_set_paused(dusk_wfx_t *fx, bool paused) {
    if (!fx || fx->paused == paused) return;
    fx->paused = paused;
    if (fx->timer) {
        if (paused) lv_timer_pause(fx->timer);
        else lv_timer_resume(fx->timer);
    }
}

void dusk_wfx_destroy(dusk_wfx_t *fx) {
    if (!fx) return;
    if (fx->timer) {
        lv_timer_delete(fx->timer);
        fx->timer = NULL;
    }
    free_bg_buffer(fx);
    if (fx->root && lv_obj_is_valid(fx->root)) {
        lv_obj_delete(fx->root);
    }
    free(fx);
}
