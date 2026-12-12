# [INPUT]: 天气纯逻辑和本地样本。
# [OUTPUT]: 验证天气解析、同城缓存、退避和桌面摘要。
# [POS]: 天气服务的宿主机回归测试。
# [PROTOCOL]: Update this header on change, then check AGENTS.md
from pathlib import Path
import os
import subprocess

root = Path(__file__).resolve().parents[2]
source = root / "main/services/weather"
out = root / ".cache/dusk-weather-test"
out.mkdir(parents=True, exist_ok=True)

sample = (
    '{"current":{"time":"2026-12-10T21:30","temperature_2m":5.2,'
    '"apparent_temperature":2.3,"relative_humidity_2m":68,"wind_speed_10m":13.6,"weather_code":1},'
    '"hourly":{"time":["2026-12-10T21:00","2026-12-10T22:00"],'
    '"temperature_2m":[5.4,-3.6],"weather_code":[1,71]},'
    '"daily":{"time":["2026-12-10"],"temperature_2m_max":[8.6],'
    '"temperature_2m_min":[4.5]}}'
)
literal = '"' + sample.replace("\\", "\\\\").replace('"', '\\"') + '"'
program = out / "dusk_weather_test.c"
program.write_text(r'''
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "dusk_weather.h"

static const char *kSample = SAMPLE_JSON;

static dusk_weather_cache_t cache_from(int city, int64_t fetched) {
    dusk_weather_cache_t cache;
    memset(&cache, 0, sizeof(cache));
    assert(dusk_weather_parse(kSample, &cache.reading));
    cache.magic = DUSK_WEATHER_MAGIC;
    cache.city = city;
    cache.fetched_unix = fetched;
    return cache;
}

int main(void) {
    dusk_weather_reading_t reading;
    assert(dusk_weather_parse(kSample, &reading));
    assert(reading.current_c == 5);
    assert(reading.apparent_c == 2);
    assert(reading.humidity_pct == 68);
    assert(reading.wind_kmh == 14);
    assert(reading.weather_code == 1);
    assert(reading.today_max_c == 9);
    assert(reading.today_min_c == 5);
    assert(reading.hour_count == 2);
    assert(reading.hour_clock[0] == 21);
    assert(reading.hour_temp_c[1] == -4);
    assert(reading.hour_code[1] == 71);
    assert(!dusk_weather_parse("{\"current\":{}}", &reading));

    const int64_t now = 1760000000;
    assert(!dusk_weather_should_fetch(false, true, 0, NULL, now));
    assert(dusk_weather_should_fetch(true, false, 0, NULL, now));

    dusk_weather_cache_t fresh = cache_from(0, now - 60);
    assert(!dusk_weather_should_fetch(true, true, 0, &fresh, now));
    assert(dusk_weather_should_fetch(true, true, 1, &fresh, now));
    dusk_weather_cache_t stale = cache_from(0, now - DUSK_WEATHER_MAX_AGE_SEC);
    assert(dusk_weather_should_fetch(true, true, 0, &stale, now));
    assert(!dusk_weather_should_fetch(true, false, 0, &stale, now));
    assert(!dusk_weather_should_fetch(false, true, 0, &stale, now));
    dusk_weather_cache_t before_midnight = cache_from(0, 1796918340);
    assert(dusk_weather_should_fetch(true, true, 0, &before_midnight, 1796918460));
    assert(!dusk_weather_should_fetch(false, true, 0, &before_midnight, 1796918460));

    char text[64];
    dusk_weather_format(NULL, 0, false, false, false, text, sizeof(text));
    assert(strcmp(text, "尚未获取天气") == 0);
    dusk_weather_format(NULL, 0, true, true, false, text, sizeof(text));
    assert(strcmp(text, "正在获取天气") == 0);
    dusk_weather_format(&fresh, 0, true, false, true, text, sizeof(text));
    assert(strcmp(text, "晴 5℃") == 0);
    dusk_weather_format(&fresh, 0, false, false, false, text, sizeof(text));
    assert(strcmp(text, "晴 5℃ · 待校时") == 0);
    dusk_weather_format(&fresh, 1, false, false, true, text, sizeof(text));
    assert(strcmp(text, "尚未获取天气") == 0);

    fresh.fetched_unix = 1765348200;
    dusk_weather_format(&fresh, 0, false, true, true, text, sizeof(text));
    assert(strcmp(text, "晴 5℃ · 14:30") == 0);
    assert(strcmp(dusk_cities[0].name, "上海") == 0);
    assert(strcmp(dusk_cities[5].name, "成都") == 0);
    assert(strcmp(dusk_weather_phrase(0), "晴") == 0);
    assert(strcmp(dusk_weather_phrase(2), "多云") == 0);
    assert(strcmp(dusk_weather_phrase(61), "雨") == 0);
    assert(strcmp(dusk_weather_phrase(95), "雷雨") == 0);
    assert(dusk_weather_sky(0) == DUSK_SKY_CLEAR);
    assert(dusk_weather_sky(2) == DUSK_SKY_PARTLY_CLOUDY);
    assert(dusk_weather_sky(3) == DUSK_SKY_OVERCAST);
    assert(dusk_weather_sky(45) == DUSK_SKY_FOG);
    assert(dusk_weather_sky(82) == DUSK_SKY_RAIN);
    assert(dusk_weather_sky(86) == DUSK_SKY_SNOW);
    assert(dusk_weather_sky(99) == DUSK_SKY_THUNDERSTORM);
    assert(dusk_weather_sky(-1) == DUSK_SKY_UNKNOWN);

    // 验证腾讯天气国内直连 JSON 解析（实况/湿度/风力/今日高低温/逐小时）
    const char *qq_sample =
        "{\"status\":200,\"data\":{"
        "\"observe\":{\"degree\":\"17\",\"humidity\":\"93\",\"weather_code\":\"01\",\"wind_power\":\"4-5\"},"
        "\"forecast_1h\":{"
        "\"0\":{\"degree\":\"15\",\"tag\":\"2\",\"update_time\":\"20261211180000\",\"weather_code\":\"01\"},"
        "\"1\":{\"degree\":\"14\",\"update_time\":\"20261211190000\",\"weather_code\":\"07\"},"
        "\"2\":{\"degree\":\"6\",\"update_time\":\"20261211200000\",\"weather_code\":\"00\"}},"
        "\"forecast_24h\":{"
        "\"0\":{\"max_degree\":\"21\",\"min_degree\":\"14\"},"
        "\"1\":{\"max_degree\":\"18\",\"min_degree\":\"13\"}}}}";
    dusk_weather_reading_t qq;
    assert(dusk_weather_parse_qq(qq_sample, &qq));
    assert(qq.current_c == 17);
    assert(qq.humidity_pct == 93);
    assert(qq.wind_kmh == 29);
    assert(qq.weather_code == 2);
    assert(qq.today_max_c == 18 && qq.today_min_c == 13);
    assert(qq.hour_count == 3);
    assert(qq.hour_clock[0] == 18 && qq.hour_temp_c[0] == 15 && qq.hour_code[0] == 2);
    assert(qq.hour_clock[1] == 19 && qq.hour_temp_c[1] == 14 && qq.hour_code[1] == 61);
    assert(qq.hour_clock[2] == 20 && qq.hour_temp_c[2] == 6 && qq.hour_code[2] == 0);

    const char *itboy_sample =
        "{\"status\":200,\"data\":{\"shidu\":\"66%\",\"wendu\":\"7.8\","
        "\"forecast\":[{\"high\":\"高温 10℃\",\"low\":\"低温 5℃\",\"type\":\"阴\",\"fl\":\"1级\"}]}}";
    dusk_weather_reading_t itboy;
    assert(dusk_weather_parse_itboy(itboy_sample, &itboy));
    assert(itboy.current_c == 8);
    assert(itboy.humidity_pct == 66);
    assert(itboy.today_max_c == 10 && itboy.today_min_c == 5);
    assert(itboy.weather_code == 3);
    assert(itboy.hour_count == 1 && itboy.hour_temp_c[0] == 8);

    const unsigned retry[] = {0, 30, 60, 300, 900, 900};
    for (unsigned i = 0; i < 6; ++i) assert(dusk_weather_retry_seconds(i) == retry[i]);
    puts("dusk_weather_test ok");
    return 0;
}
'''.replace("SAMPLE_JSON", literal), encoding="utf-8")

binary = out / "dusk_weather_test"
compile = subprocess.run(
    ["cc", "-std=c11", "-Wall", "-Werror", "-I", str(source),
     str(program), str(source / "dusk_weather.c"), str(source / "dusk_cities.c"),
     "-lm", "-o", str(binary)],
    check=False, text=True, capture_output=True)
if compile.returncode != 0:
    raise SystemExit(compile.stderr)
env = os.environ.copy()
env["TZ"] = "Asia/Shanghai"
run = subprocess.run([str(binary)], check=False, text=True, capture_output=True, env=env)
if run.returncode != 0:
    raise SystemExit(run.stdout + run.stderr)
print(run.stdout.strip())
