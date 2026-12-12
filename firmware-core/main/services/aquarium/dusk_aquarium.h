// [INPUT]: 鱼缸页面提供品种、入缸大小、水声和水景选择。
// [OUTPUT]: 提供鱼群、每日三次投喂额度与水声与水景偏好，报告养成操作是否保存成功。
// [POS]: 桌面鱼缸与静置鱼缸共用此接口。调用方使用 LVGL 线程。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    DUSK_AQUARIUM_KINDS = 7,
    DUSK_AQUARIUM_CAPACITY = 8,
    DUSK_AQUARIUM_DAILY_FOOD = 3,
    DUSK_AQUARIUM_GROWTH = 24,
};

typedef struct {
    uint8_t kind;
    uint8_t growth;
    uint8_t adult;
} dusk_aquarium_fish_t;

typedef struct {
    uint8_t count;
    uint8_t remaining;
    uint8_t sound;
    dusk_aquarium_fish_t fish[DUSK_AQUARIUM_CAPACITY];
} dusk_aquarium_state_t;

const char *dusk_aquarium_kind_name(uint8_t kind);
const dusk_aquarium_state_t *dusk_aquarium_state(void);
bool dusk_aquarium_feed(void);
bool dusk_aquarium_add(uint8_t kind, bool adult);
bool dusk_aquarium_set_sound(bool enabled);
bool dusk_aquarium_christmas(void);
bool dusk_aquarium_set_christmas(bool enabled);

#ifdef __cplusplus
}
#endif
