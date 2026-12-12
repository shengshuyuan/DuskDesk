// [INPUT]: 鱼缸显示状态、水声偏好和成功投喂事件。
// [OUTPUT]: 控制水声播放和单次落水声。
// [POS]: 鱼缸界面访问设备音频的 C 接口。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif
#ifdef ESP_PLATFORM
void dusk_aquarium_sound_set_active(bool active);
void dusk_aquarium_sound_feed(void);
#else
static inline void dusk_aquarium_sound_set_active(bool active) { (void)active; }
static inline void dusk_aquarium_sound_feed(void) {}
#endif
#ifdef __cplusplus
}
#endif
