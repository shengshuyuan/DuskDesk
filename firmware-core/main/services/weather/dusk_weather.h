// [INPUT]: 腾讯天气、Open-Meteo、国内天气 JSON 与已保存城市编号。
// [OUTPUT]: 天气解析、天气类型、同日缓存判断、桌面摘要和失败退避。
// [POS]: 天气服务的纯逻辑。网络与 NVS 在 dusk_weather_port.cc。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dusk_cities.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DUSK_WEATHER_HOURS 12
#define DUSK_WEATHER_MAGIC 0x44575332u
#define DUSK_WEATHER_MAX_AGE_SEC 1800

typedef enum {
    DUSK_SKY_UNKNOWN,
    DUSK_SKY_CLEAR,
    DUSK_SKY_PARTLY_CLOUDY,
    DUSK_SKY_OVERCAST,
    DUSK_SKY_FOG,
    DUSK_SKY_RAIN,
    DUSK_SKY_SNOW,
    DUSK_SKY_THUNDERSTORM,
} dusk_weather_sky_t;

typedef struct {
    int16_t current_c;
    int16_t apparent_c;
    int16_t today_max_c;
    int16_t today_min_c;
    int16_t humidity_pct;   // 0..100，未知为 -1
    int16_t wind_kmh;       // 0..250，未知为 -1
    int16_t weather_code;
    int16_t hour_count;
    int16_t hour_clock[DUSK_WEATHER_HOURS];
    int16_t hour_temp_c[DUSK_WEATHER_HOURS];
    int16_t hour_code[DUSK_WEATHER_HOURS];
} dusk_weather_reading_t;

typedef struct {
    uint32_t magic;
    int32_t city;
    int64_t fetched_unix;
    dusk_weather_reading_t reading;
} dusk_weather_cache_t;

dusk_weather_sky_t dusk_weather_sky(int code);
const char *dusk_weather_phrase(int code);
bool dusk_weather_same_day(int64_t fetched_unix, int64_t now_unix);
bool dusk_weather_parse(const char *json, dusk_weather_reading_t *out);
bool dusk_weather_parse_qq(const char *json, dusk_weather_reading_t *out);
bool dusk_weather_parse_itboy(const char *json, dusk_weather_reading_t *out);
bool dusk_weather_cache_matches(const dusk_weather_cache_t *cache, int32_t city);
uint32_t dusk_weather_retry_seconds(unsigned failures);
bool dusk_weather_should_fetch(bool online, bool clock_valid, int32_t city,
                               const dusk_weather_cache_t *cache, int64_t now_unix);
void dusk_weather_format(const dusk_weather_cache_t *cache, int32_t city, bool online,
                         bool fetching, bool clock_valid, char *out, size_t capacity);

#ifdef __cplusplus
}
#endif
