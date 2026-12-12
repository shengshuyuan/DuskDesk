// [INPUT]: 鱼缸触控事件、设备状态和空闲扬声器回调。
// [OUTPUT]: 设备空闲且水声已开启时，产生水声和投喂声。
// [POS]: 连接 LVGL 场景与音频服务，播放线程独占合成器。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "ui/dusk/dusk_aquarium_sound.h"
#include "aqua_sound.h"
#include "application.h"
#include <atomic>

namespace {
aq_sound_t synth;
bool active = false;  // 界面线程独占
std::atomic<bool> restart{true};
std::atomic<bool> feed_requested{false};

bool Render(int16_t* samples, size_t count, int rate) {
    const DeviceState state = Application::GetInstance().GetDeviceState();
    if (rate != AQ_SOUND_RATE || (state != kDeviceStateIdle && state != kDeviceStateWifiConfiguring)) {
        feed_requested.store(false);
        return false;
    }
    if (restart.exchange(false)) aq_sound_init(&synth, 0xa9d4u);
    if (feed_requested.exchange(false)) aq_sound_plop(&synth);
    aq_sound_render(&synth, samples, static_cast<int>(count), true, false);
    return true;
}
}

void dusk_aquarium_sound_set_active(bool enabled) {
    if (enabled == active) return;
    active = enabled;
    if (enabled) restart.store(true);
    Application::GetInstance().GetAudioService().SetIdlePcmRenderer(enabled ? Render : nullptr);
    if (!enabled) feed_requested.store(false);
}

void dusk_aquarium_sound_feed(void) {
    if (active) feed_requested.store(true);
}
