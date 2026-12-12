// -*- coding: utf-8 -*-
// [INPUT]: 天气快照服务 dusk_weather_port 与 dusk_theme 样式。
// [OUTPUT]: 打开、关闭和刷新天气详情页。接收城市保存结果。
// [POS]: 暮蓝远山天气详情页面控制器。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void dusk_weather_page_open(lv_obj_t *parent);
void dusk_weather_page_close(void);
void dusk_weather_page_refresh(void);
void dusk_weather_page_city_saved(bool saved);
bool dusk_weather_page_is_open(void);

#ifdef __cplusplus
}
#endif
