// -*- coding: utf-8 -*-
// [INPUT]: 无操作超时配置（秒）、背光调节回调与当前页面忙碌标志。
// [OUTPUT]: 打开互动或静置鱼缸、关闭鱼缸、查询覆盖状态与检查超时。
// [POS]: 暮蓝远山静置息屏控制模块。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*dusk_idle_backlight_cb_t)(bool dim);

void dusk_idle_set_backlight_cb(dusk_idle_backlight_cb_t cb);
void dusk_idle_set_timeout_sec(int32_t seconds);
int32_t dusk_idle_get_timeout_sec(void);
void dusk_idle_enter(void);
void dusk_idle_open_aquarium(void);
void dusk_idle_close_aquarium(void);
bool dusk_idle_is_active(void);
void dusk_idle_check(uint32_t inactive_ms, bool allow_sleep);

#ifdef __cplusplus
}
#endif
