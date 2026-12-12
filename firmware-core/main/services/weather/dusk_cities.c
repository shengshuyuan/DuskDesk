// [INPUT]: 无外部依赖。
// [OUTPUT]: 提供 dusk_cities 城市表。
// [POS]: 天气服务的城市坐标。设置页只读取名称。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_cities.h"

const dusk_city_t dusk_cities[DUSK_CITY_COUNT] = {
    {"上海", "31.23", "121.47", "%E4%B8%8A%E6%B5%B7", "%E4%B8%8A%E6%B5%B7", "101020100"},
    {"杭州", "30.25", "120.17", "%E6%B5%99%E6%B1%9F", "%E6%9D%AD%E5%B7%9E", "101210101"},
    {"北京", "39.90", "116.41", "%E5%8C%97%E4%BA%AC", "%E5%8C%97%E4%BA%AC", "101010100"},
    {"广州", "23.13", "113.26", "%E5%B9%BF%E4%B8%9C", "%E5%B9%BF%E5%B7%9E", "101280101"},
    {"深圳", "22.54", "114.06", "%E5%B9%BF%E4%B8%9C", "%E6%B7%B1%E5%9C%B3", "101280601"},
    {"成都", "30.57", "104.07", "%E5%9B%9B%E5%B7%9D", "%E6%88%90%E9%83%BD", "101270101"},
};
