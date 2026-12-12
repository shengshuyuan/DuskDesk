// [INPUT]: 本地日期、NVS 与 LVGL 线程提交的养成操作。
// [OUTPUT]: 提供每日三次投喂、鱼群成长、入缸、水声和独立的水景偏好，沿用旧存档的已用次数。
// [POS]: 页面共用的鱼缸状态。鱼群与余粮在同一次 NVS 提交中写入。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_aquarium.h"

#include <stddef.h>
#include <time.h>

#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "nvs.h"
#endif

typedef struct {
    uint32_t day;
    uint8_t version;
    dusk_aquarium_state_t tank;
} aquarium_save_t;

_Static_assert(sizeof(aquarium_save_t) == 32, "鱼缸存档布局发生变化");
enum { SAVE_VERSION = 2, LEGACY_SAVE_VERSION = 1, LEGACY_DAILY_FOOD = 2 };

static aquarium_save_t saved;
static bool loaded;
static bool christmas = true;

static aquarium_save_t new_tank(void) {
    // 首次进入时，鱼种、成幼比例与定稿的四鱼画面一致。
    return (aquarium_save_t){
        .version = SAVE_VERSION,
        .tank = {
            .count = 4, .remaining = DUSK_AQUARIUM_DAILY_FOOD,
            .fish = {{0, DUSK_AQUARIUM_GROWTH, true}, {2, DUSK_AQUARIUM_GROWTH, true},
                     {6, 0, false}, {5, 0, false}},
        },
    };
}

const char *dusk_aquarium_kind_name(uint8_t kind) {
    static const char *const names[DUSK_AQUARIUM_KINDS] = {
        "琉金", "兰寿", "鹤顶红", "黑龙睛", "珍珠鳞", "朱文金", "孔雀鱼",
    };
    return kind < DUSK_AQUARIUM_KINDS ? names[kind] : "";
}

static bool valid_save(const aquarium_save_t *record) {
    const dusk_aquarium_state_t *tank = &record->tank;
    bool legacy = record->version == LEGACY_SAVE_VERSION;
    unsigned daily_food = legacy ? LEGACY_DAILY_FOOD : DUSK_AQUARIUM_DAILY_FOOD;
    if ((!legacy && record->version != SAVE_VERSION) || tank->count == 0 ||
        tank->count > DUSK_AQUARIUM_CAPACITY || tank->sound > 1 ||
        tank->remaining > daily_food) return false;
    for (int i = 0; i < tank->count; ++i) {
        const dusk_aquarium_fish_t *fish = &tank->fish[i];
        if (fish->kind >= DUSK_AQUARIUM_KINDS || fish->growth > DUSK_AQUARIUM_GROWTH ||
            fish->adult != (fish->growth == DUSK_AQUARIUM_GROWTH)) return false;
    }
    return true;
}

#if defined(DUSK_AQUARIUM_TEST)
// 宿主测试通过三个接点模拟断电重启、日期回拨与闪存写入失败。
static bool read_record(aquarium_save_t *record);
static bool write_record(const aquarium_save_t *record);
static uint32_t local_day(void);
#else
static uint32_t local_day(void) {
    time_t now = time(NULL);
    struct tm local;
    if (!localtime_r(&now, &local) || local.tm_year < 120) return 0;
    return (uint32_t)(local.tm_year + 1900) * 10000u +
           (uint32_t)(local.tm_mon + 1) * 100u + (uint32_t)local.tm_mday;
}
#ifdef ESP_PLATFORM
static const char *const namespace_name = "dusk_aquarium";
static const char *const record_key = "tank_v1";
static const char *const tag = "dusk_aquarium";

static bool read_record(aquarium_save_t *record) {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(namespace_name, NVS_READONLY, &handle);
    if (err == ESP_OK) {
        size_t size = sizeof(*record);
        err = nvs_get_blob(handle, record_key, record, &size);
        nvs_close(handle);
        if (err == ESP_ERR_NVS_INVALID_LENGTH || (err == ESP_OK && size != sizeof(*record))) {
            record->version = 0;
            return true;
        }
    }
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK) ESP_LOGW(tag, "读取鱼缸存档失败：%s", esp_err_to_name(err));
    return err == ESP_OK;
}

static bool write_record(const aquarium_save_t *record) {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(namespace_name, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, record_key, record, sizeof(*record));
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    if (err != ESP_OK) ESP_LOGW(tag, "写入鱼缸存档失败：%s", esp_err_to_name(err));
    return err == ESP_OK;
}
#else
// 桌面 LVGL 预览的每次进程从定稿的初始鱼群开始。
static bool read_record(aquarium_save_t *record) { (void)record; return true; }
static bool write_record(const aquarium_save_t *record) { (void)record; return true; }
#endif
#endif

const dusk_aquarium_state_t *dusk_aquarium_state(void) {
    if (!loaded) {
        aquarium_save_t record = {0};
        loaded = read_record(&record);
        saved = loaded && valid_save(&record) ? record : new_tank();
        if (saved.version == LEGACY_SAVE_VERSION) {
            saved.tank.remaining += DUSK_AQUARIUM_DAILY_FOOD - LEGACY_DAILY_FOOD;
            saved.version = SAVE_VERSION;
        }
    }
    uint32_t today = local_day();
    // 尚未校时时保留上次日期。首次校时沿用已消耗的份数。
    if (today > saved.day) {
        if (saved.day != 0) saved.tank.remaining = DUSK_AQUARIUM_DAILY_FOOD;
        saved.day = today;
    }
    return &saved.tank;
}

static bool commit(const aquarium_save_t *next) {
    if (!loaded || !write_record(next)) return false;
    saved = *next;
    return true;
}

bool dusk_aquarium_feed(void) {
    if (!dusk_aquarium_state()->remaining) return false;
    aquarium_save_t next = saved;
    --next.tank.remaining;
    for (int i = 0; i < next.tank.count; ++i) {
        dusk_aquarium_fish_t *fish = &next.tank.fish[i];
        if (fish->adult) continue;
        // 成长按投喂次数累计，画面中的抢食不影响成长结算。
        unsigned growth = fish->growth + 4u;
        fish->growth = growth < DUSK_AQUARIUM_GROWTH ? growth : DUSK_AQUARIUM_GROWTH;
        fish->adult = fish->growth == DUSK_AQUARIUM_GROWTH;
    }
    return commit(&next);
}

bool dusk_aquarium_add(uint8_t kind, bool adult) {
    if (kind >= DUSK_AQUARIUM_KINDS ||
        dusk_aquarium_state()->count >= DUSK_AQUARIUM_CAPACITY) return false;
    aquarium_save_t next = saved;
    next.tank.fish[next.tank.count++] = (dusk_aquarium_fish_t){
        .kind = kind, .growth = adult ? DUSK_AQUARIUM_GROWTH : 0, .adult = adult,
    };
    return commit(&next);
}

bool dusk_aquarium_set_sound(bool enabled) {
    if (dusk_aquarium_state()->sound == enabled) return loaded;
    aquarium_save_t next = saved;
    next.tank.sound = enabled;
    return commit(&next);
}

// 单独保存水景，原有 32 字节养成存档保持不变。
bool dusk_aquarium_christmas(void) {
#ifdef ESP_PLATFORM
    nvs_handle_t handle;
    if (nvs_open(namespace_name, NVS_READONLY, &handle) == ESP_OK) {
        uint8_t value;
        if (nvs_get_u8(handle, "christmas", &value) == ESP_OK && value <= 1) christmas = value;
        nvs_close(handle);
    }
#endif
    return christmas;
}

bool dusk_aquarium_set_christmas(bool enabled) {
#ifdef ESP_PLATFORM
    nvs_handle_t handle;
    esp_err_t err = nvs_open(namespace_name, NVS_READWRITE, &handle);
    if (err != ESP_OK) return false;
    err = nvs_set_u8(handle, "christmas", enabled);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    if (err != ESP_OK) return false;
#endif
    christmas = enabled;
    return true;
}
