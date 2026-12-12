// -*- coding: utf-8 -*-
// [INPUT]: 番茄钟服务 dusk_pomodoro 与 dusk_theme 样式。
// [OUTPUT]: 打开、关闭和刷新 1280x452 番茄钟页面。提供跨页到点提醒。
// [POS]: 暮蓝远山番茄钟界面控制器。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

void dusk_pomodoro_show_completion(void);
void dusk_pomodoro_page_open(lv_obj_t *parent);
void dusk_pomodoro_page_close(void);
void dusk_pomodoro_page_refresh(void);
bool dusk_pomodoro_page_is_open(void);

#ifdef __cplusplus
}
#endif
