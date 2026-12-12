// -*- coding: utf-8 -*-
// [INPUT]: 离线农历服务 dusk_lunar 与 dusk_theme 样式。
// [OUTPUT]: 打开、关闭和刷新 1280x452 农历日历页。
// [POS]: 暮蓝远山农历日历页控制器。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void dusk_calendar_page_open(lv_obj_t *parent);
void dusk_calendar_page_close(void);
void dusk_calendar_page_refresh(void);
bool dusk_calendar_page_is_open(void);

#ifdef __cplusplus
}
#endif
