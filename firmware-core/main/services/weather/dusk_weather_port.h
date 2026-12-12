// -*- coding: utf-8 -*-
// [INPUT]: 天气纯逻辑、NVS 城市编号与 Wi-Fi 状态。
// [OUTPUT]: 启动天气刷新任务、已保存城市切换、即时刷新触发以及详情快照读取。
// [POS]: 6.2 寸显示与设置页调用天气服务的端口。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "dusk_weather.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool has_cache;
    bool online;
    bool fetching;
    bool clock_valid;
    bool failed;
    int32_t city;
    int64_t fetched_unix;
    dusk_weather_reading_t reading;
} dusk_weather_snapshot_t;

void dusk_weather_start(void);
void dusk_weather_set_city(int32_t city);
void dusk_weather_get_snapshot(dusk_weather_snapshot_t *out);
void dusk_weather_request_refresh(bool force);

#ifdef __cplusplus
}
#endif
