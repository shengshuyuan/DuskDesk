// -*- coding: utf-8 -*-
// [INPUT]: 公历年月日整数。
// [OUTPUT]: 农历年月日、闰月标志以及中文全称/短称文本。
// [POS]: 桌面首页与农历日历页共用的离线历算契约。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int lunar_year;
    int lunar_month;      // 1..12
    int lunar_day;        // 1..30
    bool is_leap;
    char full_text[32];   // 如 "十一月初二"、"闰六月初一"、"腊月三十"
    char short_text[16];  // 初一显示月名（如 "十一月"、"腊月"），其余显示日名（如 "初二"、"廿五"）
} dusk_lunar_date_t;

bool dusk_lunar_from_solar(int year, int month, int day, dusk_lunar_date_t *out);
int dusk_solar_days_in_month(int year, int month);
int dusk_solar_weekday(int year, int month, int day);  // 0=星期日 .. 6=星期六

#ifdef __cplusplus
}
#endif
