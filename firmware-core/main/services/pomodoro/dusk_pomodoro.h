// -*- coding: utf-8 -*-
// [INPUT]: 单调毫秒时间戳与用户控制操作。
// [OUTPUT]: 番茄钟状态推进、单次到点触发和界面显示快照。
// [POS]: 番茄钟纯逻辑服务，供桌面首页、番茄钟页与主循环共用。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DUSK_POMO_FOCUS_SECONDS (25 * 60)
#define DUSK_POMO_REST_SECONDS  (5 * 60)

typedef enum {
    DUSK_POMO_FOCUS = 0,
    DUSK_POMO_REST,
} dusk_pomodoro_phase_t;

typedef enum {
    DUSK_POMO_READY = 0,
    DUSK_POMO_RUNNING,
    DUSK_POMO_PAUSED,
    DUSK_POMO_DONE,
} dusk_pomodoro_state_t;

typedef struct {
    dusk_pomodoro_phase_t phase;
    dusk_pomodoro_state_t state;
    bool active;
    int32_t total_seconds;
    int32_t remaining_seconds;
    int32_t progress_permille;  // 0..1000（剩余比例）
    char mmss[8];
    char phase_title[24];
    char state_text[24];
    char main_action[24];
    char home_summary[24];
} dusk_pomodoro_snapshot_t;

void dusk_pomodoro_init(void);
void dusk_pomodoro_set_phase(dusk_pomodoro_phase_t phase);
void dusk_pomodoro_toggle(int64_t now_ms);
void dusk_pomodoro_end(void);
// 仅在由 RUNNING 刚到点进入 DONE 的那一次返回 true
bool dusk_pomodoro_tick(int64_t now_ms);
void dusk_pomodoro_snapshot(int64_t now_ms, dusk_pomodoro_snapshot_t *out);

#ifdef __cplusplus
}
#endif
