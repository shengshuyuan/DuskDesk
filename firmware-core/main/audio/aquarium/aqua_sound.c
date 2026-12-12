// [INPUT]: 伪随机种子和投喂事件，算法源自 AquaDays，采用 Apache-2.0 许可。
// [OUTPUT]: 合成 16 kHz 单声道气泵水声和鱼食落水声。
// [POS]: 纯 C 合成器，播放线程独占内部状态。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "aqua_sound.h"
#include <math.h>

static int16_t SINE[256];
static bool sine_ready;
// 小扬声器上提高持续水声，投喂声沿用原音量。
static const int32_t bubble_gain = 5;

static void build_sine(void) {
    for (int i = 0; i < 256; i++) SINE[i] = (int16_t)floor(sin(i * 6.283185307179586 / 256) * 32767 + 0.5);
    sine_ready = true;
}

static uint32_t rnd(aq_sound_t *s) { return s->seed = s->seed * 1664525u + 1013904223u; }
static int32_t between(aq_sound_t *s, int32_t lo, int32_t hi) { return lo + (int32_t)((rnd(s) >> 8) % (uint32_t)(hi - lo + 1)); }
static uint32_t hz(int32_t f) { return (uint32_t)((uint64_t)f * 4294967296ull / AQ_SOUND_RATE); }

static void start_voice(aq_sound_t *s, int32_t f0, int32_t amp, int32_t decay, int sweep_shift) {
    aq_voice_t *v = &s->voice[0];
    for (int i = 0; i < AQ_SOUND_VOICES; i++) if (s->voice[i].env < v->env) v = &s->voice[i];
    *v = (aq_voice_t){0, hz(f0), amp, decay, sweep_shift};
}

void aq_sound_init(aq_sound_t *s, uint32_t seed) {
    if (!sine_ready) build_sine();
    *s = (aq_sound_t){.seed = seed, .lfo = 26000, .lfo_target = 26000, .next_bubble = AQ_SOUND_RATE};
}

void aq_sound_plop(aq_sound_t *s) {
    s->splash = 5000;
    start_voice(s, between(s, 380, 620), between(s, 7000, 9000), 32702, 10);
}

void aq_sound_render(aq_sound_t *s, int16_t *out, int n, bool water, bool immersive) {
    const int32_t target = water ? (immersive ? 26000 : 21000) : 0;
    for (int i = 0; i < n; i++, s->clock++) {
        if (s->gain < target) s->gain++;
        else if (s->gain > target) s->gain--;

        int32_t white = (int32_t)(rnd(s) >> 16) - 32768;
        s->lp_fast += ((white - s->lp_fast) * 14580) >> 15;
        s->lp_slow += ((s->lp_fast - s->lp_slow) * 3064) >> 15;
        int32_t fizz = s->lp_fast - s->lp_slow;

        if ((int32_t)(s->clock - s->next_lfo) >= 0) {
            s->lfo_target = between(s, 22000, 32767);
            s->next_lfo = s->clock + (uint32_t)between(s, 6000, 26000);
        }
        s->lfo += (s->lfo_target - s->lfo) >> 12;

        if (s->gain > 0 && (int32_t)(s->clock - s->next_tiny) >= 0) {
            start_voice(s, between(s, 1400, 3200),
                        (between(s, 700, 1800) * bubble_gain * s->gain) >> 15, 32480, 10);
            s->next_tiny = s->clock + (uint32_t)between(s, 300, 1400);
        }
        if (s->gain > 0 && (int32_t)(s->clock - s->next_bubble) >= 0) {
            start_voice(s, between(s, 500, 900),
                        (between(s, 1500, 2800) * bubble_gain * s->gain) >> 15, 32640, 11);
            s->next_bubble = s->clock + (uint32_t)between(s, 12000, 40000);
        }

        int32_t mix = (int32_t)(((((int64_t)fizz * s->lfo) >> 15) * s->gain) >> 15) >> 2;

        if (s->splash > 8) {
            s->splash_lp += ((white - s->splash_lp) * 20000) >> 15;
            mix += (s->splash_lp * s->splash) >> 15;
            s->splash = (s->splash * 32420) >> 15;
        }
        for (int v = 0; v < AQ_SOUND_VOICES; v++) {
            aq_voice_t *b = &s->voice[v];
            if (b->env < 16) continue;
            mix += (SINE[b->phase >> 24] * b->env) >> 15;
            b->phase += b->inc;
            b->inc += b->inc >> b->sweep_shift;
            b->env = (b->env * b->decay) >> 15;
        }
        out[i] = (int16_t)(mix > 32767 ? 32767 : mix < -32768 ? -32768 : mix);
    }
}
