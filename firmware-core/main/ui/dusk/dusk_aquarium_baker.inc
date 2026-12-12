// -*- coding: utf-8 -*-
// [INPUT]: s_aqua_fish_dsc[7]、s_aqua_mate_dsc[4] 原始 32 位精灵与原版 JPEG、圣诞 BGR888 和水景偏好。
// [OUTPUT]: PSRAM 1:1 动物与气泡图集，以及两套水景共用的昼夜 RGB888 缓冲。
// [POS]: 消除运行时旋转/缩放/圆角遮罩开销，实现高帧率原生 1:1 渲染。
// [PROTOCOL]: Update this header on change, then check AGENTS.md

enum {
    AQ_FISH_SWIM_FRAMES = 6,
    AQ_FISH_TURN_FRAME = 6,     // 饱满微侧身摆尾转身帧 (0.78x + 尾鳍内弯，不变薄片)
    AQ_FISH_TOTAL_FRAMES = 7,
    AQ_TURTLE_FRAMES = 6,
    AQ_TURTLE_MODES = 3,        // 0: 缸底平爬 0°；1: 斜向上浮/换气 -26°；2: 斜向下潜 +24°
    AQ_CRAB_FRAMES = 4,         // AquaDays 同款四帧交替抬腿步态
    AQ_SHRIMP_FRAMES = 6,
    AQ_SNAIL_FRAMES = 4,
};

typedef struct {
    lv_image_dsc_t dsc;
    uint8_t *buf;
} aq_baked_frame_t;

typedef struct {
    bool baked;
    aq_baked_frame_t frames[2][AQ_FISH_TOTAL_FRAMES];  // [0]=朝右, [1]=朝左
} aq_fish_bank_t;

typedef struct {
    bool mates_ready;
    aq_fish_bank_t fish[DUSK_AQUARIUM_KINDS][2];       // [kind][0=幼鱼, 1=成鱼]
    aq_baked_frame_t turtle[2][AQ_TURTLE_MODES][AQ_TURTLE_FRAMES];
    aq_baked_frame_t crab[AQ_CRAB_FRAMES];
    aq_baked_frame_t shrimp[2][AQ_SHRIMP_FRAMES];
    aq_baked_frame_t snail[2][AQ_SNAIL_FRAMES];
    aq_baked_frame_t bubble[2][2];                     // [0=day, 1=night][0=7px, 1=9px]
    bool christmas;
    bool night_ready;
    uint8_t *bg_day_buf;
    lv_image_dsc_t bg_day_dsc;
    uint8_t *bg_night_buf;
    lv_image_dsc_t bg_night_dsc;
} aq_atlas_t;

static aq_atlas_t s_atlas;

static void *aq_psram_alloc(size_t size) {
#ifdef ESP_PLATFORM
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(size);
#else
    return malloc(size);
#endif
}

static void sample_bgra_pm(const uint8_t *src, int w, int h, float fx, float fy, uint8_t out[4]) {
    if (fx < -0.5f || fy < -0.5f || fx > (float)w - 0.5f || fy > (float)h - 0.5f) {
        out[0] = out[1] = out[2] = out[3] = 0;
        return;
    }
    const int x0 = (int)floorf(fx);
    const int y0 = (int)floorf(fy);
    const float dx = fx - (float)x0;
    const float dy = fy - (float)y0;
    const float wts[4] = {(1.0f - dx) * (1.0f - dy), dx * (1.0f - dy), (1.0f - dx) * dy, dx * dy};
    const int xs[4] = {x0, x0 + 1, x0, x0 + 1};
    const int ys[4] = {y0, y0, y0 + 1, y0 + 1};

    float acc_b = 0.0f, acc_g = 0.0f, acc_r = 0.0f, acc_a = 0.0f;
    for (int k = 0; k < 4; ++k) {
        if (xs[k] < 0 || xs[k] >= w || ys[k] < 0 || ys[k] >= h) continue;
        const uint8_t *p = src + ((size_t)ys[k] * (size_t)w + (size_t)xs[k]) * 4u;
        const float af = (float)p[3] * (1.0f / 255.0f);
        const float wt = wts[k];
        acc_b += (float)p[0] * af * wt;
        acc_g += (float)p[1] * af * wt;
        acc_r += (float)p[2] * af * wt;
        acc_a += (float)p[3] * wt;
    }
    const int a = (int)lroundf(acc_a);
    if (a <= 2) {
        out[0] = out[1] = out[2] = out[3] = 0;
        return;
    }
    const float inv_a = 255.0f / acc_a;
    int b = (int)lroundf(acc_b * inv_a);
    int g = (int)lroundf(acc_g * inv_a);
    int r = (int)lroundf(acc_r * inv_a);
    out[0] = (uint8_t)(b > 255 ? 255 : (b < 0 ? 0 : b));
    out[1] = (uint8_t)(g > 255 ? 255 : (g < 0 ? 0 : g));
    out[2] = (uint8_t)(r > 255 ? 255 : (r < 0 ? 0 : r));
    out[3] = (uint8_t)(a > 255 ? 255 : a);
}

static bool alloc_frame(aq_baked_frame_t *f, int w, int h) {
    const size_t bytes = (size_t)w * (size_t)h * 4u;
    f->buf = (uint8_t *)aq_psram_alloc(bytes);
    if (!f->buf) return false;
    f->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    f->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    f->dsc.header.w = (uint32_t)w;
    f->dsc.header.h = (uint32_t)h;
    f->dsc.header.stride = (uint32_t)(w * 4);
    f->dsc.data_size = (uint32_t)bytes;
    f->dsc.data = f->buf;
    return true;
}

static bool mirror_frame(const aq_baked_frame_t *src, aq_baked_frame_t *dst) {
    const int w = (int)src->dsc.header.w;
    const int h = (int)src->dsc.header.h;
    if (!src->buf || !alloc_frame(dst, w, h)) return false;
    const uint32_t *sp = (const uint32_t *)src->buf;
    uint32_t *dp = (uint32_t *)dst->buf;
    for (int y = 0; y < h; ++y) {
        const uint32_t *sr = sp + (size_t)y * (size_t)w;
        uint32_t *dr = dp + (size_t)y * (size_t)w;
        for (int x = 0; x < w; ++x) dr[x] = sr[w - 1 - x];
    }
    return true;
}

// 预烘焙 7px / 9px 透明气泡精灵，替代昂贵的 LVGL 圆角边框遮罩对象。
static void aq_bake_bubbles(void) {
    static const int sizes[2] = {7, 9};
    for (int night = 0; night < 2; ++night) {
        for (int sz = 0; sz < 2; ++sz) {
            const int d = sizes[sz];
            aq_baked_frame_t *fr = &s_atlas.bubble[night][sz];
            if (!alloc_frame(fr, d, d)) continue;
            const float c = (float)(d - 1) * 0.5f;
            const float r = c - 0.3f;
            for (int y = 0; y < d; ++y) {
                for (int x = 0; x < d; ++x) {
                    const float dist = hypotf((float)x - c, (float)y - c);
                    uint8_t *p = fr->buf + ((size_t)y * (size_t)d + (size_t)x) * 4u;
                    p[0] = p[1] = p[2] = p[3] = 0;
                    if (dist <= r + 0.5f) {
                        const bool rim = fabsf(dist - r) < 0.85f;
                        const bool spec = (x == (int)(c - r * 0.45f) && y == (int)(c - r * 0.45f));
                        if (spec) {
                            p[0] = 255; p[1] = 255; p[2] = 255; p[3] = night ? 150 : 225;
                        } else if (rim) {
                            p[0] = night ? 190 : 255;
                            p[1] = night ? 175 : 255;
                            p[2] = night ? 130 : 235;
                            p[3] = night ? 92 : 140;
                        } else {
                            p[0] = 255; p[1] = 255; p[2] = 255; p[3] = night ? 16 : 30;
                        }
                    }
                }
            }
        }
    }
}

// 6 帧 S 形行波摆尾 + 1 帧饱满微侧身弯曲掉头（0.78x 宽度 + 尾鳍内弧，绝不变纸片）。
static void aq_ensure_fish_bank(uint8_t kind, bool adult) {
    if (kind >= DUSK_AQUARIUM_KINDS) kind = 0;
    aq_fish_bank_t *bank = &s_atlas.fish[kind][adult ? 1 : 0];
    if (bank->baked) return;

    const lv_image_dsc_t *src = &s_aqua_fish_dsc[kind];
    const int sw = (int)src->header.w;
    const int sh = (int)src->header.h;
    const float sc = adult ? 1.0f : 0.74f;
    const int rw = (int)lroundf((float)sw * sc);
    const int rh = (int)lroundf((float)sh * sc);
    const int pad_x = 5;
    const int pad_y = (int)lroundf(11.0f * sc) + 2;
    const int nw = rw + pad_x * 2;
    const int nh = rh + pad_y * 2;
    const float inv_sc = 1.0f / sc;
    const float tail_root = (float)sw * 0.50f;

    for (int k = 0; k < AQ_FISH_SWIM_FRAMES; ++k) {
        aq_baked_frame_t *fr = &bank->frames[0][k];
        if (!alloc_frame(fr, nw, nh)) continue;
        const float theta = (float)k * (AQ_TAU / (float)AQ_FISH_SWIM_FRAMES);
        const float foreshorten = 1.0f - 0.13f * fabsf(sinf(theta));
        for (int y = 0; y < nh; ++y) {
            for (int x = 0; x < nw; ++x) {
                const float rx = (float)(x - pad_x) * inv_sc;
                const float ry = (float)(y - pad_y) * inv_sc;
                float sx = rx, sy = ry;
                if (rx < tail_root) {
                    const float t = fminf(1.0f, fmaxf(0.0f, (tail_root - rx) / tail_root));
                    const float sweep = sinf(theta - 1.6f * t);
                    sx = tail_root - (tail_root - rx) / foreshorten;
                    sy = ry - ((float)sh * 0.17f) * (t * sqrtf(t)) * sweep;
                }
                sample_bgra_pm(src->data, sw, sh, sx, sy,
                               fr->buf + ((size_t)y * (size_t)nw + (size_t)x) * 4u);
            }
        }
        mirror_frame(fr, &bank->frames[1][k]);
    }

    // 转身帧：温和收窄至 0.78x 并让尾鳍大幅弧形甩弯，保持鱼体立体饱满不变成薄片。
    aq_baked_frame_t *tf = &bank->frames[0][AQ_FISH_TURN_FRAME];
    if (alloc_frame(tf, nw, nh)) {
        const float mid_x = (float)(sw - 1) * 0.5f;
        for (int y = 0; y < nh; ++y) {
            for (int x = 0; x < nw; ++x) {
                const float rx = (float)(x - pad_x) * inv_sc;
                const float ry = (float)(y - pad_y) * inv_sc;
                float sx = mid_x + (rx - mid_x) / 0.78f;
                float sy = ry;
                if (sx < tail_root) {
                    const float t = fminf(1.0f, fmaxf(0.0f, (tail_root - sx) / tail_root));
                    sy = ry - ((float)sh * 0.18f) * (t * t);
                }
                sample_bgra_pm(src->data, sw, sh, sx, sy,
                               tf->buf + ((size_t)y * (size_t)nw + (size_t)x) * 4u);
            }
        }
        mirror_frame(tf, &bank->frames[1][AQ_FISH_TURN_FRAME]);
    }
    bank->baked = true;
}

static void aq_bake_turtle(void) {
    const lv_image_dsc_t *src = &s_aqua_mate_dsc[MATE_TURTLE];
    const int sw = (int)src->header.w, sh = (int)src->header.h;
    const int pad = 15;
    const int nw = sw + pad * 2, nh = sh + pad * 2;
    const float cx = (float)(sw - 1) * 0.5f, cy = (float)(sh - 1) * 0.5f;
    static const float mode_deg[AQ_TURTLE_MODES] = {0.0f, -26.0f, 24.0f};

    for (int m = 0; m < AQ_TURTLE_MODES; ++m) {
        const float rad = -mode_deg[m] * (3.1415926f / 180.0f);
        const float cr = cosf(rad), sr = sinf(rad);
        for (int k = 0; k < AQ_TURTLE_FRAMES; ++k) {
            aq_baked_frame_t *fr = &s_atlas.turtle[0][m][k];
            if (!alloc_frame(fr, nw, nh)) continue;
            const float phase = (float)k * (AQ_TAU / (float)AQ_TURTLE_FRAMES);
            const float s_front = sinf(phase);
            const float c_front = fmaxf(0.0f, cosf(phase));
            const float s_hind = sinf(phase + 3.1415926f);
            const float c_hind = fmaxf(0.0f, cosf(phase + 3.1415926f));
            for (int y = 0; y < nh; ++y) {
                for (int x = 0; x < nw; ++x) {
                    const float rx = (float)(x - pad) - cx;
                    const float ry = (float)(y - pad) - cy;
                    const float sx0 = rx * cr - ry * sr + cx;
                    const float sy0 = rx * sr + ry * cr + cy;
                    const float u = sx0 / (float)(sw - 1);
                    const float v = sy0 / (float)(sh - 1);
                    float dx = 0.0f, dy = 0.0f;
                    float leg_w = (v > 0.52f) ? fminf(1.0f, (v - 0.52f) / 0.14f) : 0.0f;
                    if (leg_w > 0.0f) {
                        if (u > 0.42f) {
                            dx = -leg_w * 9.0f * s_front;
                            dy = leg_w * 5.2f * c_front;
                        } else {
                            dx = -leg_w * 9.0f * s_hind;
                            dy = leg_w * 5.2f * c_hind;
                        }
                    }
                    const float head_w = ((u > 0.68f) ? fminf(1.0f, (u - 0.68f) / 0.14f) : 0.0f) * (1.0f - leg_w);
                    dy -= head_w * 1.6f * s_front;
                    sample_bgra_pm(src->data, sw, sh, sx0 + dx, sy0 + dy,
                                   fr->buf + ((size_t)y * (size_t)nw + (size_t)x) * 4u);
                }
            }
            mirror_frame(fr, &s_atlas.turtle[1][m][k]);
        }
    }
}

static void aq_bake_crab(void) {
    const lv_image_dsc_t *src = &s_aqua_mate_dsc[MATE_CRAB];
    const int sw = (int)src->header.w, sh = (int)src->header.h;
    const int pad_x = 4, pad_y = 5;
    const int nw = sw + pad_x * 2, nh = sh + pad_y * 2;
    const float leg_y = (float)sh * 0.54f;

    for (int k = 0; k < AQ_CRAB_FRAMES; ++k) {
        aq_baked_frame_t *fr = &s_atlas.crab[k];
        if (!alloc_frame(fr, nw, nh)) continue;
        const float body_bob = (k == 1 || k == 3) ? -1.0f : 0.0f;
        for (int y = 0; y < nh; ++y) {
            for (int x = 0; x < nw; ++x) {
                const float sx0 = (float)(x - pad_x);
                const float sy0 = (float)(y - pad_y);
                const float u = sx0 / (float)(sw - 1);
                float dx = 0.0f, dy = body_bob;
                if (sy0 >= leg_y && (u < 0.34f || u > 0.66f)) {
                    const int group = ((int)floorf(sx0 / ((float)sw / 8.0f))) & 1;
                    const bool lift = (k == 1 && group == 0) || (k == 3 && group == 1);
                    if (lift) {
                        dy = 3.5f;
                        dx = (k == 1) ? -1.5f : 1.5f;
                    }
                }
                sample_bgra_pm(src->data, sw, sh, sx0 + dx, sy0 + dy,
                               fr->buf + ((size_t)y * (size_t)nw + (size_t)x) * 4u);
            }
        }
    }
}

static void aq_bake_shrimp_and_snail(void) {
    const lv_image_dsc_t *ss = &s_aqua_mate_dsc[MATE_SHRIMP];
    const int sw = (int)ss->header.w, sh = (int)ss->header.h;
    const int spx = 5, spy = 5, snw = sw + spx * 2, snh = sh + spy * 2;
    for (int k = 0; k < AQ_SHRIMP_FRAMES; ++k) {
        aq_baked_frame_t *fr = &s_atlas.shrimp[0][k];
        if (!alloc_frame(fr, snw, snh)) continue;
        const float phase = (float)k * (AQ_TAU / (float)AQ_SHRIMP_FRAMES);
        for (int y = 0; y < snh; ++y) {
            for (int x = 0; x < snw; ++x) {
                const float sx0 = (float)(x - spx), sy0 = (float)(y - spy);
                const float u = sx0 / (float)(sw - 1), v = sy0 / (float)(sh - 1);
                float dx = 0.0f, dy = 0.0f;
                if (v > 0.48f && u > 0.25f && u < 0.82f) {
                    const float lw = fminf(1.0f, (v - 0.48f) / 0.16f);
                    dx = -lw * 4.0f * sinf(phase * 2.0f + u * 14.0f);
                    dy = lw * 2.5f * cosf(phase * 2.0f + u * 14.0f);
                }
                if (u < 0.28f) dy -= fminf(1.0f, (0.28f - u) / 0.20f) * 3.5f * sinf(phase);
                if (u > 0.76f) dy -= fminf(1.0f, (u - 0.76f) / 0.18f) * 3.0f * sinf(phase - 1.0f);
                sample_bgra_pm(ss->data, sw, sh, sx0 + dx, sy0 + dy,
                               fr->buf + ((size_t)y * (size_t)snw + (size_t)x) * 4u);
            }
        }
        mirror_frame(fr, &s_atlas.shrimp[1][k]);
    }

    const lv_image_dsc_t *sn = &s_aqua_mate_dsc[MATE_SNAIL];
    const int nw0 = (int)sn->header.w, nh0 = (int)sn->header.h;
    const int npx = 3, npy = 3, nnw = nw0 + npx * 2, nnh = nh0 + npy * 2;
    for (int k = 0; k < AQ_SNAIL_FRAMES; ++k) {
        aq_baked_frame_t *fr = &s_atlas.snail[0][k];
        if (!alloc_frame(fr, nnw, nnh)) continue;
        const float phase = (float)k * (AQ_TAU / (float)AQ_SNAIL_FRAMES);
        for (int y = 0; y < nnh; ++y) {
            for (int x = 0; x < nnw; ++x) {
                const float sx0 = (float)(x - npx), sy0 = (float)(y - npy);
                const float u = sx0 / (float)(nw0 - 1);
                float dy = (u > 0.72f) ? -fminf(1.0f, (u - 0.72f) / 0.20f) * 2.2f * sinf(phase) : 0.0f;
                sample_bgra_pm(sn->data, nw0, nh0, sx0, sy0 + dy,
                               fr->buf + ((size_t)y * (size_t)nnw + (size_t)x) * 4u);
            }
        }
        mirror_frame(fr, &s_atlas.snail[1][k]);
    }
}

static void aq_ensure_mates_baked(void) {
    if (s_atlas.mates_ready) return;
    aq_bake_bubbles();
    aq_bake_turtle();
    aq_bake_crab();
    aq_bake_shrimp_and_snail();
    s_atlas.mates_ready = true;
}

static void aq_build_night_from_day_rgb888(const uint8_t *day, uint32_t w, uint32_t h) {
    const size_t bytes = (size_t)w * (size_t)h * 3u;
    uint8_t *dst = s_atlas.bg_night_buf ? s_atlas.bg_night_buf : (uint8_t *)aq_psram_alloc(bytes);
    if (!dst) return;
    for (size_t i = 0; i < bytes; i += 3u) {
        dst[i + 0] = (uint8_t)((day[i + 0] * 110u + 42u * 146u) >> 8);
        dst[i + 1] = (uint8_t)((day[i + 1] * 110u + 14u * 146u) >> 8);
        dst[i + 2] = (uint8_t)((day[i + 2] * 110u +  3u * 146u) >> 8);
        // 圣诞树灯与金色缎带夜间保留暖光，水体沿用原夜色。
        if (s_atlas.christmas && day[i + 2] > 200 && day[i + 1] > day[i]) {
            const unsigned x = i / 3u % w, y = i / (3u * w);
            const bool tree = x >= 112 && x <= 335 && y >= 70 && y <= 351;
            const bool gifts = x >= 1000 && y >= 238 && y <= 368;
            if (!tree && !gifts) continue;
            const unsigned warmth = day[i + 1] - day[i];
            const unsigned light = (day[i + 2] - 200u) * 3u * (warmth < 48 ? warmth : 48) / 48u;
            for (unsigned c = 0; c < 3; ++c)
                dst[i + c] = (dst[i + c] * (256u - light) + day[i + c] * light) >> 8;
        }
    }
    s_atlas.night_ready = true;
    s_atlas.bg_night_buf = dst;
    s_atlas.bg_night_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s_atlas.bg_night_dsc.header.cf = LV_COLOR_FORMAT_RGB888;
    s_atlas.bg_night_dsc.header.w = w;
    s_atlas.bg_night_dsc.header.h = h;
    s_atlas.bg_night_dsc.header.stride = w * 3u;
    s_atlas.bg_night_dsc.data_size = (uint32_t)bytes;
    s_atlas.bg_night_dsc.data = dst;
}

static void aq_expand_original(uint8_t *dst, const uint8_t *src_pixels, size_t src_stride) {
    const uint32_t cw = AQ_W, ch = AQ_H;
    for (uint32_t y = 0; y < ch; ++y) {
        const uint16_t *srow = (const uint16_t *)(src_pixels + (size_t)y * src_stride);
        uint8_t *drow = dst + (size_t)y * (size_t)cw * 3u;
        for (uint32_t x = 0; x < cw; ++x) {
            const uint16_t v = srow[x];
            const uint8_t r5 = (uint8_t)((v >> 11) & 0x1Fu);
            const uint8_t g6 = (uint8_t)((v >> 5) & 0x3Fu);
            const uint8_t b5 = (uint8_t)(v & 0x1Fu);
            drow[0] = (uint8_t)((b5 << 3) | (b5 >> 2));
            drow[1] = (uint8_t)((g6 << 2) | (g6 >> 4));
            drow[2] = (uint8_t)((r5 << 3) | (r5 >> 2));
            drow += 3;
        }
    }
}

// 先验证输入并保存选择，最后覆盖现有缓冲。切换失败时继续显示原水景。
static bool aq_load_background(bool christmas, bool persist) {
    const size_t bytes = AQ_W * AQ_H * 3u;
    const uint8_t *src = NULL;
    size_t stride = 0;
#ifdef ESP_PLATFORM
    uint8_t *decoded = NULL;
    if (christmas) {
        if ((size_t)(_binary_christmas_bgr_end - _binary_christmas_bgr_start) != bytes) return false;
        src = _binary_christmas_bgr_start;
    } else {
        size_t len = 0, w = 0, h = 0;
        const size_t jpg_len = (size_t)(_binary_tank_jpg_end - _binary_tank_jpg_start);
        esp_err_t err = jpeg_to_image(_binary_tank_jpg_start, jpg_len, &decoded, &len, &w, &h, &stride);
        if (err != ESP_OK || !decoded || w < AQ_W || h < AQ_H || stride < AQ_W * 2u ||
            len < (AQ_H - 1u) * stride + AQ_W * 2u) {
            heap_caps_free(decoded);
            ESP_LOGW(TAG, "原版鱼缸底图解码失败");
            return false;
        }
        src = decoded;
    }
#else
    if (christmas) {
        if (dusk_aquarium_host_christmas) src = dusk_aquarium_host_christmas();
    } else {
        const lv_image_dsc_t *img = dusk_aquarium_host_bg ? dusk_aquarium_host_bg() : NULL;
        if (img && img->header.w == AQ_W && img->header.h == AQ_H) {
            src = img->data;
            stride = img->header.stride;
        }
    }
    if (!src) return false;
#endif
    uint8_t *dst = s_atlas.bg_day_buf ? s_atlas.bg_day_buf : aq_psram_alloc(bytes);
    const bool ok = dst && (!persist || dusk_aquarium_set_christmas(christmas));
    if (ok) {
        if (christmas) memcpy(dst, src, bytes);
        else aq_expand_original(dst, src, stride);
        s_atlas.christmas = christmas;
        s_atlas.night_ready = false;
        s_atlas.bg_day_buf = dst;
        s_atlas.bg_day_dsc = (lv_image_dsc_t){
            .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB888,
                       .w = AQ_W, .h = AQ_H, .stride = AQ_W * 3u},
            .data_size = bytes, .data = dst,
        };
        ESP_LOGI(TAG, "鱼缸水景已加载，圣诞=%d", christmas);
    } else if (!s_atlas.bg_day_buf) {
        free(dst);
    }
#ifdef ESP_PLATFORM
    heap_caps_free(decoded);
#endif
    return ok;
}

static const lv_image_dsc_t *aq_bg_for_lighting(bool daytime) {
    if (!s_atlas.bg_day_buf) {
        const bool preferred = dusk_aquarium_christmas();
        if (!aq_load_background(preferred, false) && !aq_load_background(!preferred, false)) return NULL;
    }
    if (!daytime) {
        // 白天首次进入鱼缸时，不分配和生成夜景。
        if (!s_atlas.night_ready) {
            aq_build_night_from_day_rgb888(s_atlas.bg_day_buf,
                                          s_atlas.bg_day_dsc.header.w,
                                          s_atlas.bg_day_dsc.header.h);
        }
        if (s_atlas.night_ready) return &s_atlas.bg_night_dsc;
    }
    return &s_atlas.bg_day_dsc;
}
