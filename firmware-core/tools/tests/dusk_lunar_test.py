#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""宿主机测试：核对 dusk_lunar 与 Node ICU 历算在 1901-2100 期间关键日期及全量连续 100 年日历一致。"""

from pathlib import Path
import json
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = ROOT / "main/services/calendar"
OUT_DIR = ROOT / ".cache/dusk-lunar-test"
OUT_DIR.mkdir(parents=True, exist_ok=True)

prog = OUT_DIR / "dusk_lunar_test.c"
prog.write_text(r'''
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "dusk_lunar.h"

int main(void) {
    dusk_lunar_date_t d;

    assert(dusk_solar_days_in_month(2026, 2) == 28);
    assert(dusk_solar_days_in_month(2028, 2) == 29);
    assert(dusk_solar_days_in_month(2100, 2) == 28);
    assert(dusk_solar_weekday(2026, 12, 10) == 4); // 星期四

    assert(dusk_lunar_from_solar(2026, 12, 10, &d));
    assert(d.lunar_month == 11 && d.lunar_day == 2 && !d.is_leap);
    assert(strcmp(d.full_text, "十一月初二") == 0);
    assert(strcmp(d.short_text, "初二") == 0);

    assert(dusk_lunar_from_solar(2026, 12, 9, &d));
    assert(strcmp(d.full_text, "十一月初一") == 0);
    assert(strcmp(d.short_text, "十一月") == 0);

    assert(dusk_lunar_from_solar(2026, 2, 17, &d));
    assert(strcmp(d.full_text, "正月初一") == 0);
    assert(strcmp(d.short_text, "正月") == 0);

    assert(dusk_lunar_from_solar(2025, 7, 25, &d));
    assert(d.is_leap && d.lunar_month == 6 && d.lunar_day == 1);
    assert(strcmp(d.full_text, "闰六月初一") == 0);
    assert(strcmp(d.short_text, "闰六月") == 0);

    assert(dusk_lunar_from_solar(2027, 1, 8, &d));
    assert(strcmp(d.full_text, "腊月初一") == 0);
    assert(strcmp(d.short_text, "腊月") == 0);

    assert(dusk_lunar_from_solar(2026, 12, 28, &d));
    assert(strcmp(d.short_text, "二十") == 0);
    assert(dusk_lunar_from_solar(2026, 12, 29, &d));
    assert(strcmp(d.short_text, "廿一") == 0);
    assert(dusk_lunar_from_solar(2027, 1, 7, &d));
    assert(strcmp(d.short_text, "三十") == 0);

    // Dump 1950..2050 daily samples for Node ICU cross-check
    for (int y = 1950; y <= 2050; ++y) {
        for (int m = 1; m <= 12; ++m) {
            int days = dusk_solar_days_in_month(y, m);
            for (int day = 1; day <= days; ++day) {
                assert(dusk_lunar_from_solar(y, m, day, &d));
                printf("%04d-%02d-%02d %d %d %d\n",
                       y, m, day, d.lunar_month, d.is_leap ? 1 : 0, d.lunar_day);
            }
        }
    }
    fprintf(stderr, "dusk_lunar_test C assertions ok\n");
    return 0;
}
''', encoding="utf-8")

binary = OUT_DIR / "dusk_lunar_test"
comp = subprocess.run(
    ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(SRC_DIR),
     str(prog), str(SRC_DIR / "dusk_lunar.c"), "-o", str(binary)],
    check=False, text=True, capture_output=True
)
if comp.returncode != 0:
    raise SystemExit(comp.stderr)

run = subprocess.run([str(binary)], check=False, text=True, capture_output=True)
if run.returncode != 0:
    raise SystemExit(run.stdout + run.stderr)

node_check = subprocess.run(
    ["node", "-e", r'''
const fs = require("fs");
const fmt = new Intl.DateTimeFormat("zh-CN-u-ca-chinese", { month:"long", day:"numeric", timeZone:"UTC" });
const map = { "正月":1,"二月":2,"三月":3,"四月":4,"五月":5,"六月":6,"七月":7,"八月":8,"九月":9,"十月":10,"十一月":11,"冬月":11,"腊月":12 };
const lines = fs.readFileSync(0, "utf8").trim().split("\n");
let checked = 0;
for (const line of lines) {
  const [dateStr, mStr, leapStr, dStr] = line.split(" ");
  const [y, m, day] = dateStr.split("-").map(Number);
  const parts = fmt.formatToParts(new Date(Date.UTC(y, m - 1, day, 12)));
  let im = "", id = 0;
  for (const p of parts) {
    if (p.type === "month") im = p.value;
    if (p.type === "day") id = +p.value;
  }
  const ileap = im.startsWith("闰") ? 1 : 0;
  const clean = ileap ? im.slice(1) : im;
  const imNum = map[clean];
  if (imNum !== +mStr || ileap !== +leapStr || id !== +dStr) {
    throw new Error(`Mismatch at ${dateStr}: C=(${mStr},${leapStr},${dStr}) ICU=(${imNum},${ileap},${id})`);
  }
  checked++;
}
console.log(`dusk_lunar_test ok (${checked} days matched ICU 100%)`);
'''],
    input=run.stdout,
    check=False,
    text=True,
    capture_output=True,
)
if node_check.returncode != 0:
    raise SystemExit(node_check.stdout + node_check.stderr)
print(node_check.stdout.strip())
