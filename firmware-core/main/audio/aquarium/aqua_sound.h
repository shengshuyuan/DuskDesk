// [INPUT]: 固定采样率的单声道缓冲区和养鱼动作。
// [OUTPUT]: 声部状态、初始化、投喂和生成 PCM 的函数。
// [POS]: 音频桥与 AquaDays 纯 C 合成器之间的接口。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AQ_SOUND_RATE 16000
#define AQ_SOUND_VOICES 8

typedef struct {
    uint32_t phase, inc;
    int32_t env, decay;
    int sweep_shift;
} aq_voice_t;

typedef struct {
    uint32_t seed, clock, next_bubble, next_tiny, next_lfo;
    int32_t lp_fast, lp_slow, lfo, lfo_target, gain, splash, splash_lp;
    aq_voice_t voice[AQ_SOUND_VOICES];
} aq_sound_t;

void aq_sound_init(aq_sound_t *s, uint32_t seed);

void aq_sound_plop(aq_sound_t *s);
void aq_sound_render(aq_sound_t *s, int16_t *out, int n, bool water, bool immersive);

#ifdef __cplusplus
}
#endif
