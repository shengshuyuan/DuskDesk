// [INPUT]: Open-Meteo JSON 文本与缓存结构。
// [OUTPUT]: 解析三路预报、映射天气类型、判断同城与同日缓存、生成桌面摘要和失败退避。
// [POS]: 天气服务中可在主机上单独验证的部分。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_weather.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *skip_ws(const char *s, const char *end) {
    while (s < end && (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t')) s++;
    return s;
}

static const char *find_key(const char *begin, const char *end, const char *key) {
    const size_t length = strlen(key);
    for (const char *p = begin; p + length + 2 < end; ++p) {
        if (*p != '"' || memcmp(p + 1, key, length) != 0 || p[1 + length] != '"') continue;
        // 值里也会出现同样的引号文本，例如温度 "7"。只认后面紧跟冒号的键。
        const char *after = skip_ws(p + length + 2, end);
        if (after < end && *after == ':') return p;
    }
    return NULL;
}

static bool slice_object(const char *json, const char *key, const char **begin, const char **end) {
    const char *key_at = find_key(json, json + strlen(json), key);
    if (!key_at) return false;
    const char *cursor = strchr(key_at, '{');
    if (!cursor) return false;
    int depth = 0;
    bool in_string = false;
    for (const char *p = cursor; *p; ++p) {
        if (in_string) {
            if (*p == '\\' && p[1]) {
                ++p;
                continue;
            }
            if (*p == '"') in_string = false;
            continue;
        }
        if (*p == '"') in_string = true;
        else if (*p == '{') ++depth;
        else if (*p == '}') {
            if (--depth == 0) {
                *begin = cursor;
                *end = p + 1;
                return true;
            }
        }
    }
    return false;
}

static bool parse_number(const char *s, const char *end, int *out, const char **next) {
    s = skip_ws(s, end);
    if (s >= end) return false;
    int sign = 1;
    if (*s == '-') {
        sign = -1;
        ++s;
    }
    if (s >= end || *s < '0' || *s > '9') return false;
    int whole = 0;
    while (s < end && *s >= '0' && *s <= '9') whole = whole * 10 + (*s++ - '0');
    int tenths = 0;
    if (s < end && *s == '.') {
        ++s;
        if (s < end && *s >= '0' && *s <= '9') tenths = *s++ - '0';
        while (s < end && *s >= '0' && *s <= '9') ++s;
    }
    if (tenths >= 5) ++whole;
    *out = sign < 0 ? -whole : whole;
    *next = s;
    return true;
}

static bool number_after_key(const char *begin, const char *end, const char *key, int *out) {
    const char *key_at = find_key(begin, end, key);
    if (!key_at) return false;
    const char *colon = memchr(key_at, ':', end - key_at);
    if (!colon) return false;
    const char *cursor = skip_ws(colon + 1, end);
    if (cursor < end && *cursor == '[') cursor++;
    const char *next = NULL;
    return parse_number(cursor, end, out, &next);
}

static int numbers_after_key(const char *begin, const char *end, const char *key, int *out, int max_count) {
    const char *key_at = find_key(begin, end, key);
    if (!key_at) return 0;
    const char *bracket = memchr(key_at, '[', end - key_at);
    if (!bracket) return 0;
    const char *cursor = bracket + 1;
    int count = 0;
    while (count < max_count && cursor < end) {
        cursor = skip_ws(cursor, end);
        if (cursor >= end || *cursor == ']') break;
        int value = 0;
        const char *next = NULL;
        if (!parse_number(cursor, end, &value, &next)) {
            ++cursor;
            continue;
        }
        out[count++] = value;
        cursor = next;
    }
    return count;
}

static int hours_after_time(const char *begin, const char *end, int *out, int max_count) {
    const char *key_at = find_key(begin, end, "time");
    if (!key_at) return 0;
    const char *bracket = memchr(key_at, '[', end - key_at);
    if (!bracket) return 0;
    int count = 0;
    for (const char *p = bracket; p + 3 < end && count < max_count; ++p) {
        if (*p == 'T' && p[1] >= '0' && p[1] <= '9' && p[2] >= '0' && p[2] <= '9' && p[3] == ':') {
            out[count++] = (p[1] - '0') * 10 + (p[2] - '0');
        }
        if (*p == ']') break;
    }
    return count;
}

static bool in_range(int value, int low, int high) { return value >= low && value <= high; }

bool dusk_weather_parse(const char *json, dusk_weather_reading_t *out) {
    if (!json || !out) return false;
    const char *current_begin = NULL;
    const char *current_end = NULL;
    const char *hourly_begin = NULL;
    const char *hourly_end = NULL;
    const char *daily_begin = NULL;
    const char *daily_end = NULL;
    if (!slice_object(json, "current", &current_begin, &current_end) ||
        !slice_object(json, "hourly", &hourly_begin, &hourly_end) ||
        !slice_object(json, "daily", &daily_begin, &daily_end)) {
        return false;
    }

    dusk_weather_reading_t reading = {0};
    int current = 0;
    int apparent = 0;
    int code = 0;
    int day_max = 0;
    int day_min = 0;
    if (!number_after_key(current_begin, current_end, "temperature_2m", &current) ||
        !number_after_key(current_begin, current_end, "apparent_temperature", &apparent) ||
        !number_after_key(current_begin, current_end, "weather_code", &code) ||
        !number_after_key(daily_begin, daily_end, "temperature_2m_max", &day_max) ||
        !number_after_key(daily_begin, daily_end, "temperature_2m_min", &day_min)) {
        return false;
    }
    if (day_max < day_min || !in_range(current, -80, 60) || !in_range(apparent, -80, 60) ||
        !in_range(day_max, -80, 60) || !in_range(day_min, -80, 60) || !in_range(code, 0, 99)) {
        return false;
    }

    int temps[DUSK_WEATHER_HOURS] = {0};
    int codes[DUSK_WEATHER_HOURS] = {0};
    int clocks[DUSK_WEATHER_HOURS] = {0};
    const int temp_count = numbers_after_key(hourly_begin, hourly_end, "temperature_2m", temps, DUSK_WEATHER_HOURS);
    const int code_count = numbers_after_key(hourly_begin, hourly_end, "weather_code", codes, DUSK_WEATHER_HOURS);
    const int clock_count = hours_after_time(hourly_begin, hourly_end, clocks, DUSK_WEATHER_HOURS);
    if (temp_count < 1) return false;

    reading.current_c = (int16_t)current;
    reading.apparent_c = (int16_t)apparent;
    reading.today_max_c = (int16_t)day_max;
    reading.today_min_c = (int16_t)day_min;
    int humidity = -1;
    int wind = -1;
    if (number_after_key(current_begin, current_end, "relative_humidity_2m", &humidity) &&
        in_range(humidity, 0, 100)) {
        reading.humidity_pct = (int16_t)humidity;
    } else {
        reading.humidity_pct = -1;
    }
    if (number_after_key(current_begin, current_end, "wind_speed_10m", &wind) &&
        in_range(wind, 0, 250)) {
        reading.wind_kmh = (int16_t)wind;
    } else {
        reading.wind_kmh = -1;
    }
    reading.weather_code = (int16_t)code;
    reading.hour_count = (int16_t)temp_count;
    for (int i = 0; i < temp_count; ++i) {
        if (!in_range(temps[i], -80, 60)) return false;
        reading.hour_temp_c[i] = (int16_t)temps[i];
        reading.hour_clock[i] = (int16_t)(i < clock_count ? clocks[i] : -1);
        const int hour_code = i < code_count ? codes[i] : code;
        if (!in_range(hour_code, 0, 99)) return false;
        reading.hour_code[i] = (int16_t)hour_code;
    }
    *out = reading;
    return true;
}

static bool slice_object_in(const char *begin, const char *end, const char *key,
                            const char **out_begin, const char **out_end) {
    const char *key_at = find_key(begin, end, key);
    if (!key_at) return false;
    const char *cursor = memchr(key_at, '{', (size_t)(end - key_at));
    if (!cursor) return false;
    int depth = 0;
    bool in_string = false;
    for (const char *p = cursor; p < end; ++p) {
        if (in_string) {
            if (*p == '\\' && p + 1 < end) {
                ++p;
                continue;
            }
            if (*p == '"') in_string = false;
            continue;
        }
        if (*p == '"') in_string = true;
        else if (*p == '{') ++depth;
        else if (*p == '}') {
            if (--depth == 0) {
                *out_begin = cursor;
                *out_end = p + 1;
                return true;
            }
        }
    }
    return false;
}

static bool string_after_key(const char *begin, const char *end, const char *key, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    const char *key_at = find_key(begin, end, key);
    if (!key_at) return false;
    const char *colon = memchr(key_at, ':', (size_t)(end - key_at));
    if (!colon) return false;
    const char *q1 = skip_ws(colon + 1, end);
    if (q1 >= end || *q1 != 0x22) return false;
    ++q1;
    size_t n = 0;
    while (q1 < end && *q1 != 0x22 && n + 1 < cap) {
        if (*q1 == '\\' && q1 + 1 < end) ++q1;
        out[n++] = *q1++;
    }
    out[n] = '\0';
    return q1 < end && *q1 == 0x22;
}

static bool int_from_str_key(const char *begin, const char *end, const char *key, int *out) {
    char buf[32];
    if (!string_after_key(begin, end, key, buf, sizeof(buf))) return false;
    const char *next = NULL;
    return parse_number(buf, buf + strlen(buf), out, &next);
}

static int cma_code_to_wmo(int cma) {
    if (cma == 0) return 0;                          // 晴
    if (cma == 1) return 2;                          // 多云
    if (cma == 2) return 3;                          // 阴
    if (cma == 4 || cma == 5) return 95;             // 雷雨
    if (cma == 3 || (cma >= 6 && cma <= 12) || cma == 19 || (cma >= 21 && cma <= 25) || cma == 301) {
        return 61;                                   // 雨
    }
    if ((cma >= 13 && cma <= 17) || (cma >= 26 && cma <= 28) || cma == 302) {
        return 71;                                   // 雪
    }
    if (cma == 18 || cma == 20 || (cma >= 29 && cma <= 32) || cma == 49 || (cma >= 53 && cma <= 58)) {
        return 45;                                   // 雾
    }
    return 2;
}

static int beaufort_str_to_kmh(const char *s) {
    static const int k_bft[13] = {1, 4, 9, 15, 24, 34, 44, 56, 68, 81, 95, 110, 125};
    if (!s || !*s) return -1;
    const char *p = s;
    while (*p && (*p < '0' || *p > '9')) ++p;
    if (!*p) return -1;
    int lo = 0;
    while (*p >= '0' && *p <= '9') lo = lo * 10 + (*p++ - '0');
    int hi = lo;
    while (*p && (*p < '0' || *p > '9')) ++p;
    if (*p >= '0' && *p <= '9') {
        hi = 0;
        while (*p >= '0' && *p <= '9') hi = hi * 10 + (*p++ - '0');
    }
    if (lo < 0) lo = 0;
    if (lo > 12) lo = 12;
    if (hi < 0) hi = 0;
    if (hi > 12) hi = 12;
    return (k_bft[lo] + k_bft[hi] + 1) / 2;
}

static int estimate_apparent_c(int temp_c, int humidity_pct, int wind_kmh) {
    const double t = (double)temp_c;
    const double rh = (humidity_pct >= 0 && humidity_pct <= 100) ? (double)humidity_pct : 55.0;
    // 城市近地面持续风速约取阵风风力折算值的 0.65，更贴近实际体感。
    const double ws = (wind_kmh >= 0) ? ((double)wind_kmh / 3.6 * 0.65) : 1.5;
    const double vp = (rh / 100.0) * 6.105 * exp((17.27 * t) / (237.7 + t));
    const double at = t + 0.33 * vp - 0.70 * ws - 3.20;
    const int rounded = (int)lround(at);
    return rounded < -80 ? -80 : (rounded > 60 ? 60 : rounded);
}

bool dusk_weather_parse_qq(const char *json, dusk_weather_reading_t *out) {
    if (!json || !out) return false;
    const char *end = json + strlen(json);
    const char *obs_b = NULL, *obs_e = NULL;
    const char *f1_b = NULL, *f1_e = NULL;
    const char *f24_b = NULL, *f24_e = NULL;
    if (!slice_object_in(json, end, "observe", &obs_b, &obs_e)) return false;

    int current = 0, cma_code = 0;
    if (!int_from_str_key(obs_b, obs_e, "degree", &current) ||
        !int_from_str_key(obs_b, obs_e, "weather_code", &cma_code) ||
        !in_range(current, -80, 60)) {
        return false;
    }

    int humidity = -1;
    if (!int_from_str_key(obs_b, obs_e, "humidity", &humidity) || !in_range(humidity, 0, 100)) {
        humidity = -1;
    }
    char wind_str[24] = "";
    int wind_kmh = -1;
    if (string_after_key(obs_b, obs_e, "wind_power", wind_str, sizeof(wind_str))) {
        wind_kmh = beaufort_str_to_kmh(wind_str);
    }

    dusk_weather_reading_t reading = {0};
    reading.current_c = (int16_t)current;
    reading.apparent_c = (int16_t)estimate_apparent_c(current, humidity, wind_kmh);
    reading.humidity_pct = (int16_t)humidity;
    reading.wind_kmh = (int16_t)wind_kmh;
    reading.weather_code = (int16_t)cma_code_to_wmo(cma_code);
    reading.today_max_c = (int16_t)current;
    reading.today_min_c = (int16_t)current;

    // forecast_24h 索引 1 为今日，不存在时回退索引 0。
    if (slice_object_in(json, end, "forecast_24h", &f24_b, &f24_e)) {
        const char *day_b = NULL, *day_e = NULL;
        if (slice_object_in(f24_b, f24_e, "1", &day_b, &day_e) ||
            slice_object_in(f24_b, f24_e, "0", &day_b, &day_e)) {
            int hi = current, lo = current;
            if (int_from_str_key(day_b, day_e, "max_degree", &hi) &&
                int_from_str_key(day_b, day_e, "min_degree", &lo) &&
                hi >= lo && in_range(hi, -80, 60) && in_range(lo, -80, 60)) {
                reading.today_max_c = (int16_t)hi;
                reading.today_min_c = (int16_t)lo;
            }
        }
    }

    int count = 0;
    if (slice_object_in(json, end, "forecast_1h", &f1_b, &f1_e)) {
        for (int i = 0; i < DUSK_WEATHER_HOURS; ++i) {
            char key[8];
            snprintf(key, sizeof(key), "%d", i);
            const char *hb = NULL, *he = NULL;
            if (!slice_object_in(f1_b, f1_e, key, &hb, &he)) break;
            int ht = 0, hc = cma_code;
            if (!int_from_str_key(hb, he, "degree", &ht) || !in_range(ht, -80, 60)) break;
            (void)int_from_str_key(hb, he, "weather_code", &hc);
            char ts[24] = "";
            int hour_val = -1;
            if (string_after_key(hb, he, "update_time", ts, sizeof(ts)) && strlen(ts) >= 10 &&
                ts[8] >= '0' && ts[8] <= '9' && ts[9] >= '0' && ts[9] <= '9') {
                hour_val = (ts[8] - '0') * 10 + (ts[9] - '0');
            }
            reading.hour_temp_c[count] = (int16_t)ht;
            reading.hour_code[count] = (int16_t)cma_code_to_wmo(hc);
            reading.hour_clock[count] = (int16_t)hour_val;
            ++count;
        }
    }
    if (count < 1) {
        reading.hour_temp_c[0] = reading.current_c;
        reading.hour_code[0] = reading.weather_code;
        reading.hour_clock[0] = -1;
        count = 1;
    }
    reading.hour_count = (int16_t)count;
    *out = reading;
    return true;
}

static int phrase_to_wmo(const char *text) {
    if (!text || text[0] == '\0') return 2;
    if (strstr(text, "雷") != NULL) return 95;
    if (strstr(text, "雪") != NULL) return 71;
    if (strstr(text, "雨") != NULL) return 61;
    if (strstr(text, "雾") != NULL || strstr(text, "霾") != NULL) return 45;
    if (strstr(text, "阴") != NULL) return 3;
    if (strstr(text, "云") != NULL) return 2;
    if (strstr(text, "晴") != NULL) return 0;
    return 2;
}

static bool number_in_text(const char *text, int *out) {
    if (!text || !out) return false;
    const char *p = text;
    while (*p != '\0' && (*p < '0' || *p > '9') && *p != '-') ++p;
    const char *next = NULL;
    return parse_number(p, p + strlen(p), out, &next);
}

static bool first_array_object(const char *begin, const char *end, const char *key,
                               const char **out_begin, const char **out_end) {
    const char *key_at = find_key(begin, end, key);
    if (!key_at) return false;
    const char *bracket = memchr(key_at, '[', (size_t)(end - key_at));
    if (!bracket) return false;
    const char *cursor = memchr(bracket, '{', (size_t)(end - bracket));
    if (!cursor) return false;
    int depth = 0;
    bool in_string = false;
    for (const char *p = cursor; p < end; ++p) {
        if (in_string) {
            if (*p == '\\' && p + 1 < end) {
                ++p;
                continue;
            }
            if (*p == '"') in_string = false;
            continue;
        }
        if (*p == '"') in_string = true;
        else if (*p == '{') ++depth;
        else if (*p == '}') {
            if (--depth == 0) {
                *out_begin = cursor;
                *out_end = p + 1;
                return true;
            }
        }
    }
    return false;
}

bool dusk_weather_parse_itboy(const char *json, dusk_weather_reading_t *out) {
    if (!json || !out) return false;
    const char *end = json + strlen(json);
    const char *data_b = NULL;
    const char *data_e = NULL;
    if (!slice_object_in(json, end, "data", &data_b, &data_e)) return false;

    int current = 0;
    if (!int_from_str_key(data_b, data_e, "wendu", &current) &&
        !number_after_key(data_b, data_e, "wendu", &current)) {
        return false;
    }
    if (!in_range(current, -80, 60)) return false;

    int humidity = -1;
    char humid[16] = "";
    if (string_after_key(data_b, data_e, "shidu", humid, sizeof(humid))) {
        int parsed = 0;
        if (number_in_text(humid, &parsed) && in_range(parsed, 0, 100)) humidity = parsed;
    }
    int wind_kmh = -1;
    char wind[24] = "";
    if (string_after_key(data_b, data_e, "fl", wind, sizeof(wind))) {
        wind_kmh = beaufort_str_to_kmh(wind);
    }

    int hi = current;
    int lo = current;
    char type[32] = "";
    const char *day_b = NULL;
    const char *day_e = NULL;
    if (first_array_object(data_b, data_e, "forecast", &day_b, &day_e)) {
        char high[32] = "";
        char low[32] = "";
        int parsed_hi = current;
        int parsed_lo = current;
        if (string_after_key(day_b, day_e, "high", high, sizeof(high)) &&
            number_in_text(high, &parsed_hi) &&
            string_after_key(day_b, day_e, "low", low, sizeof(low)) &&
            number_in_text(low, &parsed_lo) &&
            parsed_hi >= parsed_lo && in_range(parsed_hi, -80, 60) && in_range(parsed_lo, -80, 60)) {
            hi = parsed_hi;
            lo = parsed_lo;
        }
        (void)string_after_key(day_b, day_e, "type", type, sizeof(type));
    }

    dusk_weather_reading_t reading = {0};
    reading.current_c = (int16_t)current;
    reading.apparent_c = (int16_t)estimate_apparent_c(current, humidity, wind_kmh);
    reading.humidity_pct = (int16_t)humidity;
    reading.wind_kmh = (int16_t)wind_kmh;
    reading.weather_code = (int16_t)phrase_to_wmo(type);
    reading.today_max_c = (int16_t)hi;
    reading.today_min_c = (int16_t)lo;
    reading.hour_temp_c[0] = reading.current_c;
    reading.hour_code[0] = reading.weather_code;
    reading.hour_clock[0] = -1;
    reading.hour_count = 1;
    *out = reading;
    return true;
}

bool dusk_weather_cache_matches(const dusk_weather_cache_t *cache, int32_t city) {
    if (!cache || cache->magic != DUSK_WEATHER_MAGIC) return false;
    if (city < 0 || city >= DUSK_CITY_COUNT || cache->city != city) return false;
    const dusk_weather_reading_t *reading = &cache->reading;
    if (!in_range(reading->current_c, -80, 60) || !in_range(reading->weather_code, 0, 99)) return false;
    return reading->hour_count >= 1 && reading->hour_count <= DUSK_WEATHER_HOURS;
}

bool dusk_weather_same_day(int64_t fetched_unix, int64_t now_unix) {
    if (fetched_unix <= 0 || now_unix < fetched_unix) return false;
    const time_t fetched = (time_t)fetched_unix;
    const time_t now = (time_t)now_unix;
    struct tm fetched_day, today;
    return localtime_r(&fetched, &fetched_day) && localtime_r(&now, &today) &&
           fetched_day.tm_year == today.tm_year && fetched_day.tm_yday == today.tm_yday;
}

uint32_t dusk_weather_retry_seconds(unsigned failures) {
    static const uint16_t delays[] = {0, 30, 60, 300, 900};
    return delays[failures < 4 ? failures : 4];
}

bool dusk_weather_should_fetch(bool online, bool clock_valid, int32_t city,
                               const dusk_weather_cache_t *cache, int64_t now_unix) {
    if (!online) return false;
    if (!dusk_weather_cache_matches(cache, city)) return true;
    if (!clock_valid) return false;
    return !dusk_weather_same_day(cache->fetched_unix, now_unix) ||
           now_unix - cache->fetched_unix >= DUSK_WEATHER_MAX_AGE_SEC;
}

dusk_weather_sky_t dusk_weather_sky(int code) {
    if (code == 0 || code == 1) return DUSK_SKY_CLEAR;
    if (code == 2) return DUSK_SKY_PARTLY_CLOUDY;
    if (code == 3) return DUSK_SKY_OVERCAST;
    if (code == 45 || code == 48) return DUSK_SKY_FOG;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return DUSK_SKY_RAIN;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return DUSK_SKY_SNOW;
    if (code >= 95 && code <= 99) return DUSK_SKY_THUNDERSTORM;
    return DUSK_SKY_UNKNOWN;
}

const char *dusk_weather_phrase(int code) {
    static const char *const phrases[] = {
        [DUSK_SKY_UNKNOWN] = "天气",
        [DUSK_SKY_CLEAR] = "晴",
        [DUSK_SKY_PARTLY_CLOUDY] = "多云",
        [DUSK_SKY_OVERCAST] = "阴",
        [DUSK_SKY_FOG] = "雾",
        [DUSK_SKY_RAIN] = "雨",
        [DUSK_SKY_SNOW] = "雪",
        [DUSK_SKY_THUNDERSTORM] = "雷雨",
    };
    return phrases[dusk_weather_sky(code)];
}

void dusk_weather_format(const dusk_weather_cache_t *cache, int32_t city, bool online,
                         bool fetching, bool clock_valid, char *out, size_t capacity) {
    if (!out || capacity == 0) return;
    if (!dusk_weather_cache_matches(cache, city)) {
        snprintf(out, capacity, "%s", (online || fetching) ? "正在获取天气" : "尚未获取天气");
        return;
    }
    if (online) {
        snprintf(out, capacity, "%s %d℃", dusk_weather_phrase(cache->reading.weather_code),
                 cache->reading.current_c);
        return;
    }
    if (!clock_valid) {
        snprintf(out, capacity, "%s %d℃ · 待校时", dusk_weather_phrase(cache->reading.weather_code),
                 cache->reading.current_c);
        return;
    }
    struct tm local_time;
    const time_t fetched = (time_t)cache->fetched_unix;
    if (localtime_r(&fetched, &local_time) == NULL) {
        snprintf(out, capacity, "%s %d℃ · 待校时", dusk_weather_phrase(cache->reading.weather_code),
                 cache->reading.current_c);
        return;
    }
    snprintf(out, capacity, "%s %d℃ · %02d:%02d", dusk_weather_phrase(cache->reading.weather_code),
             cache->reading.current_c, local_time.tm_hour, local_time.tm_min);
}
