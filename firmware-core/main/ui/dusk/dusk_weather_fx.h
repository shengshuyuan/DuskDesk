// -*- coding: utf-8 -*-
// [INPUT]: 天气类型、昼夜状态、TF 卡 /sdcard/weather/*.jpg 与 PSRAM 硬件 JPEG 解码。
// [OUTPUT]: 1280x452 全屏与 242x190 首页卡片共用的零变换 1:1 动态气象背景与粒子引擎。
// [POS]: 暮蓝远山动态天气的公共渲染层，供桌面天气卡与天气详情页复用。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "dusk_weather.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DUSK_WFX_CLEAR_DAY = 0,
    DUSK_WFX_CLEAR_NIGHT,
    DUSK_WFX_CLOUDY,
    DUSK_WFX_FOG,
    DUSK_WFX_RAIN,
    DUSK_WFX_SNOW,
    DUSK_WFX_THUNDER,
    DUSK_WFX_COUNT,
} dusk_wfx_scene_t;

typedef struct dusk_wfx_s dusk_wfx_t;

bool dusk_wfx_is_daytime_now(void);
dusk_wfx_scene_t dusk_wfx_scene_for(dusk_weather_sky_t sky, bool daytime);
const char *dusk_wfx_scene_key(dusk_wfx_scene_t scene);
const lv_image_dsc_t *dusk_wfx_weather_icon(int weather_code);

// 创建气象背景与实时粒子层（compact=true 用于 242x190 首页天窗卡，false 用于 1280x452 详情页）。
dusk_wfx_t *dusk_wfx_create(lv_obj_t *parent, int32_t w, int32_t h, bool compact);
void dusk_wfx_destroy(dusk_wfx_t *fx);
void dusk_wfx_set_scene(dusk_wfx_t *fx, dusk_weather_sky_t sky, bool daytime);
void dusk_wfx_set_paused(dusk_wfx_t *fx, bool paused);
// 供宿主机单测推进一帧动画。
void dusk_wfx_step(dusk_wfx_t *fx, float dt);

#ifndef ESP_PLATFORM
// 宿主机测试可注入预解码 RGB565 天空图目录（如 /tmp/p4weather-art/rgb565）。
void dusk_wfx_set_host_rgb565_dir(const char *dir);
#endif

#ifdef __cplusplus
}
#endif
