// [INPUT]: 设置页保存的城市编号。
// [OUTPUT]: 六座城市的名称、坐标、腾讯天气参数与国内天气城市编号。
// [POS]: 设置页和天气服务共用的城市表。编号写入 NVS 后不可重排。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define DUSK_CITY_COUNT 6

typedef struct {
    const char *name;
    const char *latitude;
    const char *longitude;
    const char *province_q;
    const char *city_q;
    const char *itboy_id;
} dusk_city_t;

extern const dusk_city_t dusk_cities[DUSK_CITY_COUNT];

#ifdef __cplusplus
}
#endif
