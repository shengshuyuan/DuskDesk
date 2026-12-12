// -*- coding: utf-8 -*-
// [INPUT]: 腾讯天气、Open-Meteo、国内天气 HTTP、dusk_desktop 命名空间与 Wi-Fi 连接状态。
// [OUTPUT]: 把同城天气缓存写入 NVS，把摘要交给桌面，并向详情页输出线程安全快照。
// [POS]: 天气服务的设备端口。解析规则在 dusk_weather.c。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_weather_port.h"

#include "board.h"
#include "dusk_weather.h"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_lvgl_port.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <lwip/dns.h>
#include <lwip/netdb.h>
#include <nvs.h>
#include <wifi_manager.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>

extern "C" {
#include "desktop_home.h"
}

namespace {

constexpr char kTag[] = "DuskWeather";
constexpr char kPreferences[] = "dusk_desktop";
constexpr char kCacheKey[] = "weather";
constexpr int kTimeoutMs = 12000;
constexpr int kBodyCap = 32768;
constexpr int kPollMs = 10000;

SemaphoreHandle_t s_mutex = nullptr;
TaskHandle_t s_task = nullptr;
std::atomic_bool s_force_refresh{false};
dusk_weather_snapshot_t s_snapshot = {};

void LogHostDns(const char *host) {
    const ip_addr_t *dns0 = dns_getserver(0);
    struct addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = nullptr;
    const int gai = getaddrinfo(host, nullptr, &hints, &res);
    char ip_str[40] = "N/A";
    if (gai == 0 && res && res->ai_addr) {
        auto *in = reinterpret_cast<struct sockaddr_in *>(res->ai_addr);
        inet_ntop(AF_INET, &in->sin_addr, ip_str, sizeof(ip_str));
    }
    if (res) freeaddrinfo(res);
    ESP_LOGI(kTag, "🔍 DNS=%s 解析 %s -> %s (gai=%d)",
             dns0 ? ipaddr_ntoa(dns0) : "null", host, ip_str, gai);
}

int32_t ReadCity() {
    int32_t city = 0;
    nvs_handle_t handle;
    if (nvs_open(kPreferences, NVS_READONLY, &handle) != ESP_OK) return 0;
    if (nvs_get_i32(handle, "city", &city) != ESP_OK || city < 0 || city >= DUSK_CITY_COUNT) city = 0;
    nvs_close(handle);
    return city;
}

bool LoadCache(dusk_weather_cache_t *cache) {
    nvs_handle_t handle;
    if (nvs_open(kPreferences, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t size = sizeof(*cache);
    const esp_err_t err = nvs_get_blob(handle, kCacheKey, cache, &size);
    nvs_close(handle);
    return err == ESP_OK && size == sizeof(*cache);
}

bool SaveCache(const dusk_weather_cache_t *cache) {
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kPreferences, NVS_READWRITE, &handle);
    if (err == ESP_OK) err = nvs_set_blob(handle, kCacheKey, cache, sizeof(*cache));
    if (err == ESP_OK) err = nvs_commit(handle);
    if (handle != 0) nvs_close(handle);
    if (err != ESP_OK) ESP_LOGW(kTag, "保存天气缓存失败：%s", esp_err_to_name(err));
    return err == ESP_OK;
}

bool FetchHttpJson(const char *tag_name, const char *host, const char *url, char *buf, int cap) {
    buf[0] = '\0';
    auto *network = Board::GetInstance().GetNetwork();
    if (network == nullptr) return false;

    auto http = network->CreateHttp(1);
    if (!http) return false;
    http->SetTimeout(kTimeoutMs);
    http->SetHeader("User-Agent", "Mozilla/5.0");
    http->SetHeader("Accept", "application/json");

    if (auto opened = http->Open("GET", url); !opened) {
        ESP_LOGW(kTag, "⚠️ %s 连接失败：%s", tag_name, opened.error().ToString().c_str());
        LogHostDns(host);
        return false;
    }

    auto status = http->GetStatusCode();
    if (!status || *status != 200) {
        ESP_LOGW(kTag, "⚠️ %s 状态码异常：%d", tag_name, status ? *status : -1);
        http->Close();
        return false;
    }

    int total = 0;
    bool overflow = false;
    while (total + 1 < cap) {
        auto n = http->Read(buf + total, static_cast<size_t>(cap - 1 - total));
        if (!n) {
            ESP_LOGW(kTag, "⚠️ %s 读取失败：%s (已读 %dB)", tag_name, n.error().ToString().c_str(), total);
            http->Close();
            return false;
        }
        if (*n == 0) break;
        total += *n;
    }
    if (total + 1 >= cap) overflow = true;
    buf[total] = '\0';
    http->Close();
    if (overflow || total <= 0) {
        ESP_LOGW(kTag, "⚠️ %s 响应异常：len=%d overflow=%d", tag_name, total, overflow ? 1 : 0);
        return false;
    }
    return true;
}

bool FetchReading(int32_t city, dusk_weather_reading_t *reading) {
    char *buf = static_cast<char *>(heap_caps_malloc(kBodyCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<char *>(malloc(kBodyCap));
    if (buf == nullptr) return false;

    char url[384];
    // 主源：腾讯天气国内直连（免费免 Key、国内毫秒响应，含实况/湿度/风力/24h高低温/48h逐小时）。
    snprintf(url, sizeof(url),
             "https://wis.qq.com/weather/common?source=pc"
             "&weather_type=observe%%7Cforecast_1h%%7Cforecast_24h"
             "&province=%s&city=%s",
             dusk_cities[city].province_q, dusk_cities[city].city_q);
    if (FetchHttpJson("腾讯天气", "wis.qq.com", url, buf, kBodyCap) && dusk_weather_parse_qq(buf, reading)) {
        free(buf);
        return true;
    }

    // 备源：Open-Meteo（海外/代理网络下自动兜底）。
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
             "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code"
             "&hourly=temperature_2m,weather_code"
             "&daily=temperature_2m_max,temperature_2m_min"
             "&timezone=Asia%%2FShanghai&forecast_days=1&forecast_hours=12",
             dusk_cities[city].latitude, dusk_cities[city].longitude);
    if (FetchHttpJson("Open-Meteo", "api.open-meteo.com", url, buf, kBodyCap) &&
        dusk_weather_parse(buf, reading)) {
        free(buf);
        return true;
    }

    // 明文 HTTP，国内网络在 HTTPS 握手失败时仍能填上当前温度。
    snprintf(url, sizeof(url), "http://t.weather.itboy.net/api/weather/city/%s",
             dusk_cities[city].itboy_id);
    const bool ok = FetchHttpJson("国内天气", "t.weather.itboy.net", url, buf, kBodyCap) &&
                    dusk_weather_parse_itboy(buf, reading);
    free(buf);
    if (!ok) ESP_LOGW(kTag, "⚠️ 获取%s天气失败（三个数据源均不可达）", dusk_cities[city].name);
    return ok;
}

struct UiText {
    char text[64];
};

void ShowSummary(void *param) {
    auto *text = static_cast<UiText *>(param);
    desktop_home_set_weather(text->text);
    free(text);
}

void PostSummary(const char *text) {
    static char shown[64] = "";
    if (strncmp(shown, text, sizeof(shown)) == 0) return;
    auto *copy = static_cast<UiText *>(malloc(sizeof(UiText)));
    if (copy == nullptr) return;
    snprintf(copy->text, sizeof(copy->text), "%s", text);
    if (lvgl_port_lock(0)) {
        const lv_result_t result = lv_async_call(ShowSummary, copy);
        lvgl_port_unlock();
        if (result == LV_RESULT_OK) {
            snprintf(shown, sizeof(shown), "%s", text);
            return;
        }
    }
    free(copy);
}

void UpdateSnapshot(const dusk_weather_cache_t *cache, bool have_cache, int32_t city,
                    bool online, bool fetching, bool clock_valid) {
    if (s_mutex == nullptr) return;
    dusk_weather_snapshot_t next;
    memset(&next, 0, sizeof(next));
    next.city = city;
    next.online = online;
    next.fetching = fetching;
    next.clock_valid = clock_valid;
    const bool matches = have_cache && dusk_weather_cache_matches(cache, city);
    next.has_cache = matches;
    if (matches) {
        next.fetched_unix = cache->fetched_unix;
        next.reading = cache->reading;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(&s_snapshot, &next, sizeof(s_snapshot));
    xSemaphoreGive(s_mutex);
}

bool ClockValid(int64_t *now_unix) {
    const time_t now = time(nullptr);
    struct tm local_time;
    *now_unix = static_cast<int64_t>(now);
    return localtime_r(&now, &local_time) != nullptr && local_time.tm_year >= 125;
}

void WeatherTask(void *arg) {
    (void)arg;
    dusk_weather_cache_t cache = {};
    bool have_cache = LoadCache(&cache);
    for (;;) {
        const int32_t city = ReadCity();
        int64_t now_unix = 0;
        const bool clock_valid = ClockValid(&now_unix);
        const bool online = WifiManager::GetInstance().IsConnected();
        const bool force = s_force_refresh.exchange(false);
        const bool fetch = online && (force || dusk_weather_should_fetch(online, clock_valid, city, have_cache ? &cache : nullptr, now_unix));

        UpdateSnapshot(&cache, have_cache, city, online, fetch, clock_valid);
        char summary[64];
        dusk_weather_format(have_cache ? &cache : nullptr, city, online, fetch, clock_valid, summary, sizeof(summary));
        PostSummary(summary);

        if (fetch) {
            dusk_weather_reading_t reading = {};
            if (FetchReading(city, &reading)) {
                cache.magic = DUSK_WEATHER_MAGIC;
                cache.city = city;
                cache.fetched_unix = time(nullptr);
                cache.reading = reading;
                have_cache = true;
                SaveCache(&cache);
                int64_t post_unix = 0;
                const bool post_clock = ClockValid(&post_unix);
                UpdateSnapshot(&cache, have_cache, city, true, false, post_clock);
                dusk_weather_format(&cache, city, true, false, post_clock, summary, sizeof(summary));
                PostSummary(summary);
                ESP_LOGI(kTag, "✅ 已更新%s天气：%s", dusk_cities[city].name, summary);
            } else {
                UpdateSnapshot(&cache, have_cache, city, online, false, clock_valid);
                dusk_weather_format(have_cache ? &cache : nullptr, city, online, false, clock_valid, summary, sizeof(summary));
                PostSummary(summary);
            }
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kPollMs));
    }
}

}  // namespace

void dusk_weather_start(void) {
    static bool started = false;
    if (started) return;
    if (s_mutex == nullptr) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == nullptr) return;
    }
    started = true;
    if (xTaskCreate(WeatherTask, "dusk_weather", 20480, nullptr, 3, &s_task) != pdPASS) {
        started = false;
        s_task = nullptr;
        ESP_LOGE(kTag, "❌ 创建天气任务失败");
    }
}

void dusk_weather_get_snapshot(dusk_weather_snapshot_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (s_mutex == nullptr) {
        return;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(out, &s_snapshot, sizeof(*out));
    xSemaphoreGive(s_mutex);
}

void dusk_weather_request_refresh(bool force) {
    if (force) s_force_refresh.store(true);
    if (s_task != nullptr) {
        xTaskNotifyGive(s_task);
    }
}
