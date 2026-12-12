// [INPUT]: 鱼缸遮挡状态、USB Serial/JTAG、Mac 局域网传输、单调时钟与 App 图标。
// [OUTPUT]: Mac 连接状态、App 图标按钮和对应的动作回执。
// [POS]: 6.2 寸 Mac电脑APP启动页，统一显示 USB 和 Wi-Fi 状态及回执。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_mac_page.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "app_task_manager.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "dusk_mac_lan.h"
#include "dusk_idle.h"
#include "dusk_theme.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"

static const char *TAG = "DuskMac";
typedef struct {
    unsigned id;
    const char *label;
    const char *success;
    const lv_image_dsc_t *icon;
} mac_action_t;

#include "dusk_mac_apps.inc"

enum { APP_COLUMNS = 4, APP_WIDTH = 280, APP_HEIGHT = 132, APP_GAP = 16 };
static const uint32_t k_link_light_off = 0x94A9C6;
static lv_obj_t *s_root, *s_link, *s_link_light, *s_feedback;
static lv_obj_t *s_buttons[sizeof(k_actions) / sizeof(k_actions[0])];
static lv_timer_t *s_timer;
static dusk_status_pill_t s_pill;
static char s_line[96];
static size_t s_length;
typedef enum { MAC_OFFLINE, MAC_USB, MAC_WIFI } mac_link_t;
static mac_link_t s_link_mode, s_action_link;
static bool s_discard, s_pending, s_probe_pending, s_usb_ready, s_suspended;
static uint32_t s_probe, s_request;
static const mac_action_t *s_requested_action;
static int64_t s_next_probe, s_last_reply, s_deadline;

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static bool write_frame(const char *line) {
    const size_t length = strlen(line);
    return usb_serial_jtag_write_bytes(line, length, 0) == length;
}

static void show_connection(mac_link_t mode) {
    if (s_link_mode != mode) {
        s_link_mode = mode;
        lv_obj_set_style_bg_color(s_link_light,
                                  lv_color_hex(mode ? 0x71D6AD : k_link_light_off), 0);
        const char *text = mode == MAC_WIFI ? "Wi-Fi 已连接" :
                           mode == MAC_USB ? "USB 已连接" : "Mac 未连接";
        lv_label_set_text(s_link, text);
        ESP_LOGI(TAG, "%s", text);
    }
    for (size_t i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); ++i) {
        lv_obj_set_state(s_buttons[i], LV_STATE_DISABLED, mode == MAC_OFFLINE || s_pending);
    }
}

static void show_result(const char *result) {
    const char *feedback = NULL;
    if (!strcmp(result, "OK")) feedback = s_requested_action->success;
    else if (!strcmp(result, "UNKNOWN")) feedback = "Mac 未设置此操作";
    else if (!strcmp(result, "TIMEOUT")) feedback = "Mac 执行超时";
    else if (!strcmp(result, "FAILED") || !strcmp(result, "CONFLICT")) feedback = "Mac 执行失败";
    if (!feedback) return;
    s_pending = false;
    lv_label_set_text(s_feedback, feedback);
    ESP_LOGI(TAG, "动作回执 %08" PRIx32 "：%s", s_request, feedback);
}

static void receive_line(const char *line, int64_t now) {
    const char pair[] = "@DUSK-MAC/1 PAIR ";
    if (!strncmp(line, pair, sizeof(pair) - 1)) {
        if (dusk_mac_lan_pair(line + sizeof(pair) - 1)) ESP_LOGI(TAG, "无线配对已保存");
        return;
    }
    char expected[44];
    snprintf(expected, sizeof(expected), "@DUSK-MAC/1 PONG %08" PRIx32, s_probe);
    if (s_probe_pending && strcmp(line, expected) == 0) {
        s_probe_pending = false;
        s_last_reply = now;
        return;
    }
    if (!s_pending || s_action_link != MAC_USB) return;
    snprintf(expected, sizeof(expected), "@DUSK-MAC/1 RESULT %08" PRIx32 " ", s_request);
    const size_t prefix = strlen(expected);
    if (strncmp(line, expected, prefix) != 0) return;
    show_result(line + prefix);
    if (!s_pending) s_last_reply = now;
}

static void poll_usb(lv_timer_t *timer) {
    (void)timer;
    const int64_t now = now_ms();
    char chunk[256];
    const int count = s_usb_ready ? usb_serial_jtag_read_bytes(chunk, sizeof(chunk), 0) : 0;
    for (int i = 0; i < count; ++i) {
        const char byte = chunk[i];
        if (byte == '\n') {
            if (s_length && s_line[s_length - 1] == '\r') --s_length;
            s_line[s_length] = 0;
            if (!s_discard) receive_line(s_line, now);
            s_length = 0;
            s_discard = false;
        } else if (!s_discard) {
            if (s_length < sizeof(s_line) - 1 && byte != 0) s_line[s_length++] = byte;
            else s_discard = true;
        }
    }
    // 继续接收配对和在途回执，遮挡时停止主动探测。
    if (!s_pending && dusk_idle_is_active()) {
        if (!s_suspended) {
            s_suspended = true;
            dusk_mac_lan_close();
            s_probe_pending = false;
            s_next_probe = 0;
            s_last_reply = -3000;
            show_connection(MAC_OFFLINE);
        }
        return;
    }
    s_suspended = false;
    const bool usb = s_usb_ready && usb_serial_jtag_is_connected();
    const bool usb_pending = s_pending && s_action_link == MAC_USB;
    char result[16];
    if (dusk_mac_lan_poll(now, s_pending && s_action_link == MAC_WIFI, result)) show_result(result);
    if (s_pending && (now >= s_deadline || (usb_pending && !usb))) {
        s_pending = false;
        lv_label_set_text(s_feedback, "未收到 Mac 回执");
    }
    if (!usb) {
        s_probe_pending = false;
        s_last_reply = -3000;
    }
    if (usb && !usb_pending && now >= s_next_probe) {
        if (!s_probe_pending) s_probe = esp_random();
        char frame[44];
        snprintf(frame, sizeof(frame), "\n@DUSK-MAC/1 PING %08" PRIx32 "\n", s_probe);
        s_probe_pending = write_frame(frame);
        s_next_probe = now + 1000;
    }
    show_connection(dusk_mac_lan_online(now) ? MAC_WIFI :
                    usb && now - s_last_reply < 3000 ? MAC_USB : MAC_OFFLINE);
}

static void run_action(lv_event_t *event) {
    if (s_link_mode == MAC_OFFLINE || s_pending) return;
    const mac_action_t *action = lv_event_get_user_data(event);
    char frame[44];
    s_request = esp_random();
    snprintf(frame, sizeof(frame), "\n@DUSK-MAC/1 RUN %08" PRIx32 " %u\n", s_request, action->id);
    const bool sent = s_link_mode == MAC_WIFI ? dusk_mac_lan_launch(s_request, action->id) :
                                                write_frame(frame);
    if (!sent) {
        lv_label_set_text(s_feedback, "未发送，请重试");
        return;
    }
    s_requested_action = action;
    s_action_link = s_link_mode;
    s_pending = true;
    s_deadline = now_ms() + 18000;
    lv_label_set_text(s_feedback, "等待 Mac 回执");
    ESP_LOGI(TAG, "%s 发送动作 %u，编号 %08" PRIx32,
             s_action_link == MAC_WIFI ? "Wi-Fi" : "USB", action->id, s_request);
    show_connection(s_link_mode);
}

static void go_home(lv_event_t *event) {
    (void)event;
    app_task_manager_request_switch(APP_PAGE_HOME);
}

static lv_obj_t *create_app_button(lv_obj_t *list, const mac_action_t *app, size_t index) {
    lv_obj_t *button = lv_button_create(list);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, APP_WIDTH, APP_HEIGHT);
    lv_obj_set_pos(button, (index % APP_COLUMNS) * (APP_WIDTH + APP_GAP),
                   (index / APP_COLUMNS) * (APP_HEIGHT + APP_GAP));
    dusk_apply_button_style(button, false, 20);
    lv_obj_add_event_cb(button, run_action, LV_EVENT_CLICKED, (void *)app);

    lv_obj_t *icon = lv_image_create(button);
    lv_image_set_src(icon, app->icon);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 17);
    lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label = dusk_label(button, app->label, 10, 84, APP_WIDTH - 20,
                                 DUSK_COL_TEXT, dusk_font_24());
    lv_obj_set_height(label, lv_font_get_line_height(dusk_font_24()));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    return button;
}

void dusk_mac_page_open(lv_obj_t *parent) {
    if (s_root) return;
    s_root = dusk_box(parent, 0, 0, 1280, 452);
    lv_obj_add_flag(s_root, LV_OBJ_FLAG_CLICKABLE);
    dusk_create_wallpaper(s_root, 46);
    lv_obj_t *bar = dusk_create_topbar(s_root, "Mac电脑APP启动", go_home, NULL, &s_pill, NULL, NULL);
    s_link_light = dusk_box(bar, 903, 37, 10, 10);
    lv_obj_set_style_radius(s_link_light, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_link_light, lv_color_hex(k_link_light_off), 0);
    lv_obj_set_style_bg_opa(s_link_light, LV_OPA_COVER, 0);
    s_link = dusk_label(bar, "Mac 未连接", 925, 30, 128, DUSK_COL_MUTED, dusk_font_18());
    lv_obj_t *list = dusk_box(s_root, 56, 96, 1168, 288);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, lv_color_hex(DUSK_COL_MUTED), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_70, LV_PART_SCROLLBAR);
    for (size_t i = 0; i < sizeof(k_actions) / sizeof(k_actions[0]); ++i) {
        s_buttons[i] = create_app_button(list, &k_actions[i], i);
    }
    s_feedback = dusk_label(s_root, "", 56, 407, 1168, DUSK_COL_MUTED, dusk_font_24());
    lv_obj_set_height(s_feedback, lv_font_get_line_height(dusk_font_24()));
    lv_label_set_long_mode(s_feedback, LV_LABEL_LONG_MODE_DOTS);
    s_length = 0;
    s_next_probe = 0;
    s_last_reply = -3000;
    s_discard = s_pending = s_probe_pending = s_suspended = false;
    s_link_mode = MAC_OFFLINE;
    show_connection(MAC_OFFLINE);
    dusk_mac_lan_open();
    if (!usb_serial_jtag_is_driver_installed()) {
        usb_serial_jtag_driver_config_t config = {.tx_buffer_size = 1024, .rx_buffer_size = 256};
        if (usb_serial_jtag_driver_install(&config) == ESP_OK) {
            usb_serial_jtag_vfs_use_driver();
        }
    }
    s_usb_ready = usb_serial_jtag_is_driver_installed();
    s_timer = lv_timer_create(poll_usb, 100, NULL);
}

void dusk_mac_page_close(void) {
    if (!s_root) return;
    if (s_timer) lv_timer_delete(s_timer);
    dusk_mac_lan_close();
    s_timer = NULL;
    lv_obj_delete(s_root);
    s_root = NULL;
    memset(&s_pill, 0, sizeof(s_pill));
}
