// [INPUT]: esp_netif 的 SNTP 接口，以及 dusk_clock.h 中的时区与主机。
// [OUTPUT]: 把系统时区设为北京时间，并向 NTP 主机发起校时。
// [POS]: 显示初始化时设置时区。Wi-Fi 取得 IP 后由应用网络回调启动或重启校时。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_clock.h"

#include <esp_log.h>
#include <esp_netif_sntp.h>

#include <cstdlib>
#include <ctime>

namespace {

constexpr char kTag[] = "DuskClock";

void LogClockSync(struct timeval* tv) {
    struct tm local_time;
    char timestamp[24];
    if (localtime_r(&tv->tv_sec, &local_time) &&
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &local_time)) {
        ESP_LOGI(kTag, "北京时间已同步：%s", timestamp);
    }
}

}  // namespace

void dusk_clock_set_timezone(void) {
    setenv("TZ", DUSK_CLOCK_TZ, 1);
    tzset();
}

void dusk_clock_on_wifi_connected(void) {
    static bool started = false;

    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(DUSK_CLOCK_NTP);
    config.wait_for_sync = false;
    config.sync_cb = LogClockSync;
    const esp_err_t err = started ? esp_netif_sntp_start() : esp_netif_sntp_init(&config);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "启动北京时间校时失败：%s", esp_err_to_name(err));
        return;
    }
    started = true;
    ESP_LOGI(kTag, "已向 %s 请求北京时间", DUSK_CLOCK_NTP);
}
