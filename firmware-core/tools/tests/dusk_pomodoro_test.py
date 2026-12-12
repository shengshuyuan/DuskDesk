#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""宿主机测试：验证番茄钟状态转移、暂停恢复、结束与到点单次提醒。"""

from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = ROOT / "main/services/pomodoro"
OUT_DIR = ROOT / ".cache/dusk-pomodoro-test"
OUT_DIR.mkdir(parents=True, exist_ok=True)

prog = OUT_DIR / "dusk_pomodoro_test.c"
prog.write_text(r'''
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "dusk_pomodoro.h"

int main(void) {
    dusk_pomodoro_snapshot_t snap;
    dusk_pomodoro_init();
    dusk_pomodoro_snapshot(1000, &snap);
    assert(snap.phase == DUSK_POMO_FOCUS);
    assert(snap.state == DUSK_POMO_READY);
    assert(!snap.active);
    assert(strcmp(snap.mmss, "25:00") == 0);
    assert(strcmp(snap.main_action, "开始专注") == 0);

    // 切休息模式并开始
    dusk_pomodoro_set_phase(DUSK_POMO_REST);
    dusk_pomodoro_snapshot(1000, &snap);
    assert(snap.phase == DUSK_POMO_REST);
    assert(strcmp(snap.mmss, "05:00") == 0);

    // 切回专注并开始
    dusk_pomodoro_set_phase(DUSK_POMO_FOCUS);
    dusk_pomodoro_toggle(10000);
    assert(!dusk_pomodoro_tick(10000));
    dusk_pomodoro_snapshot(10000 + 60000, &snap);
    assert(snap.state == DUSK_POMO_RUNNING);
    assert(snap.active);
    assert(strcmp(snap.mmss, "24:00") == 0);
    assert(strcmp(snap.main_action, "暂停") == 0);

    // 运行中不允许直接切模式
    dusk_pomodoro_set_phase(DUSK_POMO_REST);
    dusk_pomodoro_snapshot(10000 + 60000, &snap);
    assert(snap.phase == DUSK_POMO_FOCUS);

    // 暂停 5 分钟后再继续，剩余时间不变
    dusk_pomodoro_toggle(10000 + 60000);
    dusk_pomodoro_snapshot(10000 + 360000, &snap);
    assert(snap.state == DUSK_POMO_PAUSED);
    assert(strcmp(snap.mmss, "24:00") == 0);
    assert(strcmp(snap.main_action, "继续") == 0);

    dusk_pomodoro_toggle(10000 + 360000);
    assert(!dusk_pomodoro_tick(10000 + 360000 + 1439000));

    // 到点：仅首次 tick 返回 true
    int64_t done_ms = 10000 + 360000 + 1440000;
    assert(dusk_pomodoro_tick(done_ms));
    assert(!dusk_pomodoro_tick(done_ms + 1000));
    dusk_pomodoro_snapshot(done_ms + 5000, &snap);
    assert(snap.state == DUSK_POMO_DONE);
    assert(strcmp(snap.mmss, "00:00") == 0);
    assert(strcmp(snap.main_action, "开始休息") == 0);

    // 完成后点主按钮自动进入休息并开始
    dusk_pomodoro_toggle(done_ms + 6000);
    dusk_pomodoro_snapshot(done_ms + 6000, &snap);
    assert(snap.phase == DUSK_POMO_REST);
    assert(snap.state == DUSK_POMO_RUNNING);
    assert(strcmp(snap.mmss, "05:00") == 0);

    // 结束回到当前模式就绪态
    dusk_pomodoro_end();
    dusk_pomodoro_snapshot(done_ms + 7000, &snap);
    assert(snap.state == DUSK_POMO_READY);
    assert(!snap.active);
    assert(strcmp(snap.mmss, "05:00") == 0);

    puts("dusk_pomodoro_test ok");
    return 0;
}
''', encoding="utf-8")

binary = OUT_DIR / "dusk_pomodoro_test"
comp = subprocess.run(
    ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(SRC_DIR),
     str(prog), str(SRC_DIR / "dusk_pomodoro.c"), "-o", str(binary)],
    check=False, text=True, capture_output=True
)
if comp.returncode != 0:
    raise SystemExit(comp.stderr)

run = subprocess.run([str(binary)], check=False, text=True, capture_output=True)
if run.returncode != 0:
    raise SystemExit(run.stdout + run.stderr)
print(run.stdout.strip())
