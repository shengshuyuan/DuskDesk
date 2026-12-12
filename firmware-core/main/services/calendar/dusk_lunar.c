// -*- coding: utf-8 -*-
// [INPUT]: dusk_lunar.h 公历输入参数与 1901-2100 农历年表。
// [OUTPUT]: 计算并格式化农历日期字符串、公历天数与星期。
// [POS]: 离线农历核心纯逻辑，支持固件与宿主机 C11 测试共用。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_lunar.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const uint32_t k_lunar_info[200] = {
    0x04ae0, 0x0a570, 0x054d5, 0x0d260, 0x0d950, 0x16554, 0x056a0, 0x09ad0, 0x055d2, 0x04ae0,
    0x0a5b6, 0x0a4d0, 0x0d250, 0x1d255, 0x0b540, 0x0d6a0, 0x18da3, 0x095b0, 0x14977, 0x04970,
    0x0a4b0, 0x1b0b6, 0x06a50, 0x06d40, 0x1ab54, 0x02b60, 0x09570, 0x052f2, 0x04970, 0x06566,
    0x0d4a0, 0x0ea50, 0x16a95, 0x05ad0, 0x02b60, 0x186e3, 0x092e0, 0x1c8d7, 0x0c950, 0x0d4a0,
    0x1d8a6, 0x0b550, 0x056a0, 0x1a5b4, 0x025d0, 0x092d0, 0x0d2b2, 0x0a950, 0x0b557, 0x06ca0,
    0x0b550, 0x15355, 0x04db0, 0x025b0, 0x18573, 0x052b0, 0x0a9a8, 0x0e950, 0x06aa0, 0x0aea6,
    0x0ab50, 0x04b60, 0x0aae4, 0x0a570, 0x05260, 0x0f263, 0x0d950, 0x05b57, 0x056a0, 0x096d0,
    0x04dd5, 0x04ad0, 0x0a4d0, 0x0d4d4, 0x0d250, 0x0d558, 0x0b540, 0x0b6a0, 0x195a6, 0x095b0,
    0x049b0, 0x0a974, 0x0a4b0, 0x0b27a, 0x06a50, 0x06d40, 0x1ad47, 0x0ab60, 0x09570, 0x04af5,
    0x04970, 0x064b0, 0x074a3, 0x0ea50, 0x06b58, 0x05ac0, 0x0ab60, 0x096e5, 0x092e0, 0x0c960,
    0x0d954, 0x0d4a0, 0x0da50, 0x07552, 0x056a0, 0x0abb7, 0x025d0, 0x092d0, 0x0cab5, 0x0a950,
    0x0b4a0, 0x0bca4, 0x0ad50, 0x055d9, 0x04ba0, 0x0a5b0, 0x15176, 0x05270, 0x0a930, 0x07954,
    0x06aa0, 0x0ad50, 0x05b52, 0x04b60, 0x0a6e6, 0x0a4f0, 0x05260, 0x0ea65, 0x0d520, 0x0daa0,
    0x076a3, 0x096d0, 0x04afb, 0x04ad0, 0x0a4d0, 0x1d0b6, 0x0d250, 0x0d520, 0x0dd45, 0x0b5a0,
    0x056d0, 0x055b2, 0x049b0, 0x0a577, 0x0a4b0, 0x0aa50, 0x1b255, 0x06d20, 0x0ada0, 0x14b63,
    0x09370, 0x049f8, 0x04970, 0x064b0, 0x168a6, 0x0ea50, 0x06b20, 0x1a6c4, 0x0aae0, 0x092e0,
    0x0d2e3, 0x0c960, 0x0d557, 0x0d4a0, 0x0da50, 0x05d55, 0x056a0, 0x0a6d0, 0x055d4, 0x092d0,
    0x0a9b8, 0x0a950, 0x0b4a0, 0x0b6a6, 0x0ad50, 0x055a0, 0x0aba4, 0x0a5b0, 0x052b0, 0x0b273,
    0x06930, 0x07337, 0x06aa0, 0x0ad50, 0x14b55, 0x04b60, 0x0a570, 0x054e4, 0x0d160, 0x0e968,
    0x0d520, 0x0daa0, 0x16aa6, 0x056d0, 0x04ae0, 0x0a9d4, 0x0a2d0, 0x0d150, 0x0f252, 0x0d520
};

static bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int dusk_solar_days_in_month(int year, int month) {
    static const int k_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 30;
    if (month == 2 && is_leap_year(year)) return 29;
    return k_days[month - 1];
}

// 使用 Sakamoto 公式返回 0=星期日 .. 6=星期六
int dusk_solar_weekday(int year, int month, int day) {
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = year;
    if (month < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[month - 1] + day) % 7;
}

// Howard Hinnant 算法计算公历距离 1970-01-01 的天数
static int64_t days_from_civil(int y, int m, int d) {
    y -= (m <= 2);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static int lunar_leap_month(int year) {
    return (int)(k_lunar_info[year - 1901] & 0xF);
}

static int lunar_leap_days(int year) {
    if (lunar_leap_month(year) == 0) return 0;
    return (k_lunar_info[year - 1901] & 0x10000) ? 30 : 29;
}

static int lunar_month_days(int year, int month) {
    return (k_lunar_info[year - 1901] & (0x10000u >> month)) ? 30 : 29;
}

static int lunar_year_days(int year) {
    int sum = 348;
    const uint32_t info = k_lunar_info[year - 1901];
    for (uint32_t mask = 0x8000; mask > 0x8; mask >>= 1) {
        if (info & mask) sum += 1;
    }
    return sum + lunar_leap_days(year);
}

static void format_lunar_day(int day, char *out, size_t cap) {
    static const char *const k_digits[10] = {"一", "二", "三", "四", "五", "六", "七", "八", "九", "十"};
    if (day <= 10) {
        snprintf(out, cap, "初%s", k_digits[day - 1]);
    } else if (day < 20) {
        snprintf(out, cap, "十%s", k_digits[day - 11]);
    } else if (day == 20) {
        snprintf(out, cap, "二十");
    } else if (day < 30) {
        snprintf(out, cap, "廿%s", k_digits[day - 21]);
    } else {
        snprintf(out, cap, "三十");
    }
}

bool dusk_lunar_from_solar(int year, int month, int day, dusk_lunar_date_t *out) {
    static const char *const k_months[12] = {
        "正月", "二月", "三月", "四月", "五月", "六月",
        "七月", "八月", "九月", "十月", "十一月", "腊月"
    };
    if (!out || year < 1901 || year > 2100 || month < 1 || month > 12 ||
        day < 1 || day > dusk_solar_days_in_month(year, month)) {
        return false;
    }

    // 1901 年正月初一对应公历 1901-02-19
    const int64_t base_days = days_from_civil(1901, 2, 19);
    int64_t offset = days_from_civil(year, month, day) - base_days;
    if (offset < 0) return false;

    int lyear = 1901;
    while (lyear <= 2100) {
        const int ydays = lunar_year_days(lyear);
        if (offset < ydays) break;
        offset -= ydays;
        ++lyear;
    }
    if (lyear > 2100) return false;

    const int leap = lunar_leap_month(lyear);
    int lmonth = 1;
    bool is_leap = false;
    while (lmonth <= 12) {
        const int mdays = is_leap ? lunar_leap_days(lyear) : lunar_month_days(lyear, lmonth);
        if (offset < mdays) break;
        offset -= mdays;
        if (is_leap) {
            is_leap = false;
            ++lmonth;
        } else if (leap > 0 && lmonth == leap) {
            is_leap = true;
        } else {
            ++lmonth;
        }
    }

    const int lday = (int)offset + 1;
    memset(out, 0, sizeof(*out));
    out->lunar_year = lyear;
    out->lunar_month = lmonth;
    out->lunar_day = lday;
    out->is_leap = is_leap;

    char month_buf[16];
    snprintf(month_buf, sizeof(month_buf), "%s%s", is_leap ? "闰" : "", k_months[lmonth - 1]);
    char day_buf[16];
    format_lunar_day(lday, day_buf, sizeof(day_buf));

    snprintf(out->full_text, sizeof(out->full_text), "%s%s", month_buf, day_buf);
    snprintf(out->short_text, sizeof(out->short_text), "%s", lday == 1 ? month_buf : day_buf);
    return true;
}
