// -*- coding: utf-8 -*-
// [INPUT]: dusk_pomodoro.h 契约与外部单调时钟。
// [OUTPUT]: 番茄钟状态切换、时间推进及格式化文案。
// [POS]: 番茄钟核心状态机，无 LVGL 与硬件依赖，可直接宿主机单测。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_pomodoro.h"

#include <stdio.h>
#include <string.h>

static dusk_pomodoro_phase_t s_phase = DUSK_POMO_FOCUS;
static dusk_pomodoro_state_t s_state = DUSK_POMO_READY;
static int64_t s_remaining_ms = (int64_t)DUSK_POMO_FOCUS_SECONDS * 1000;
static int64_t s_deadline_ms = 0;

static int64_t phase_duration_ms(dusk_pomodoro_phase_t phase) {
    return (int64_t)(phase == DUSK_POMO_FOCUS ? DUSK_POMO_FOCUS_SECONDS : DUSK_POMO_REST_SECONDS) * 1000;
}

static int64_t compute_remaining_ms(int64_t now_ms) {
    if (s_state == DUSK_POMO_RUNNING) {
        const int64_t left = s_deadline_ms - now_ms;
        return left > 0 ? left : 0;
    }
    if (s_state == DUSK_POMO_DONE) {
        return 0;
    }
    return s_remaining_ms;
}

void dusk_pomodoro_init(void) {
    s_phase = DUSK_POMO_FOCUS;
    s_state = DUSK_POMO_READY;
    s_remaining_ms = phase_duration_ms(s_phase);
    s_deadline_ms = 0;
}

void dusk_pomodoro_set_phase(dusk_pomodoro_phase_t phase) {
    if (s_state == DUSK_POMO_RUNNING || s_state == DUSK_POMO_PAUSED) return;
    s_phase = (phase == DUSK_POMO_REST) ? DUSK_POMO_REST : DUSK_POMO_FOCUS;
    s_state = DUSK_POMO_READY;
    s_remaining_ms = phase_duration_ms(s_phase);
    s_deadline_ms = 0;
}

void dusk_pomodoro_toggle(int64_t now_ms) {
    if (s_state == DUSK_POMO_RUNNING) {
        s_remaining_ms = compute_remaining_ms(now_ms);
        if (s_remaining_ms <= 0) {
            s_remaining_ms = 0;
            s_state = DUSK_POMO_DONE;
        } else {
            s_state = DUSK_POMO_PAUSED;
        }
        return;
    }
    if (s_state == DUSK_POMO_DONE) {
        s_phase = (s_phase == DUSK_POMO_FOCUS) ? DUSK_POMO_REST : DUSK_POMO_FOCUS;
        s_remaining_ms = phase_duration_ms(s_phase);
    } else if (s_state == DUSK_POMO_READY) {
        s_remaining_ms = phase_duration_ms(s_phase);
    }
    s_deadline_ms = now_ms + s_remaining_ms;
    s_state = DUSK_POMO_RUNNING;
}

void dusk_pomodoro_end(void) {
    s_state = DUSK_POMO_READY;
    s_remaining_ms = phase_duration_ms(s_phase);
    s_deadline_ms = 0;
}

bool dusk_pomodoro_tick(int64_t now_ms) {
    if (s_state != DUSK_POMO_RUNNING) return false;
    if (now_ms >= s_deadline_ms) {
        s_remaining_ms = 0;
        s_state = DUSK_POMO_DONE;
        return true;
    }
    return false;
}

void dusk_pomodoro_snapshot(int64_t now_ms, dusk_pomodoro_snapshot_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    const int64_t total_ms = phase_duration_ms(s_phase);
    const int64_t left_ms = compute_remaining_ms(now_ms);
    int32_t left_sec = (int32_t)((left_ms + 999) / 1000);
    if (left_sec < 0) left_sec = 0;
    if (left_sec > 5999) left_sec = 5999;
    const unsigned mm = (unsigned)(left_sec / 60);
    const unsigned ss = (unsigned)(left_sec % 60);
    const char *phase_name = (s_phase == DUSK_POMO_FOCUS) ? "专注" : "休息";
    const int mins = (int)(total_ms / 60000);

    out->phase = s_phase;
    out->state = s_state;
    out->active = (s_state != DUSK_POMO_READY);
    out->total_seconds = (int32_t)(total_ms / 1000);
    out->remaining_seconds = left_sec;
    out->progress_permille = (int32_t)((left_ms * 1000) / total_ms);
    if (out->progress_permille < 0) out->progress_permille = 0;
    if (out->progress_permille > 1000) out->progress_permille = 1000;

    snprintf(out->mmss, sizeof(out->mmss), "%02u:%02u", mm, ss);
    snprintf(out->phase_title, sizeof(out->phase_title), "%s %d 分钟", phase_name, mins);

    switch (s_state) {
    case DUSK_POMO_READY:
        snprintf(out->state_text, sizeof(out->state_text), "准备开始");
        snprintf(out->main_action, sizeof(out->main_action), "开始%s", phase_name);
        snprintf(out->home_summary, sizeof(out->home_summary), "%s %d 分钟", phase_name, mins);
        break;
    case DUSK_POMO_RUNNING:
        snprintf(out->state_text, sizeof(out->state_text), "%s进行中", phase_name);
        snprintf(out->main_action, sizeof(out->main_action), "暂停");
        snprintf(out->home_summary, sizeof(out->home_summary), "%s中", phase_name);
        break;
    case DUSK_POMO_PAUSED:
        snprintf(out->state_text, sizeof(out->state_text), "已暂停");
        snprintf(out->main_action, sizeof(out->main_action), "继续");
        snprintf(out->home_summary, sizeof(out->home_summary), "已暂停");
        break;
    case DUSK_POMO_DONE:
        snprintf(out->state_text, sizeof(out->state_text), "%s结束", phase_name);
        snprintf(out->main_action, sizeof(out->main_action), "%s",
                 s_phase == DUSK_POMO_FOCUS ? "开始休息" : "开始专注");
        snprintf(out->home_summary, sizeof(out->home_summary), "%s结束", phase_name);
        break;
    }
}
