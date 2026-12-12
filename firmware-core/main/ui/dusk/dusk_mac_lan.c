// [INPUT]: ESP-NETIF、非阻塞 UDP、NVS 与 mbedTLS。
// [OUTPUT]: 配对后的 Wi-Fi 发现、启动请求和回执。
// [POS]: 在 LVGL 轮询中工作，限制每次读取的数据包数量。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "dusk_mac_lan.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "esp_netif.h"
#include "esp_random.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "psa/crypto.h"

enum { PORT = 39764, KEY_LEN = 64, TOKEN_LEN = 32, PACKET_LEN = 161 };
static const char *const NAMESPACE = "dusk_mac_lan";
static int s_socket = -1;
static struct sockaddr_in s_mac;
static char s_key[KEY_LEN + 1], s_probe[TOKEN_LEN + 1], s_token[TOKEN_LEN + 1];
static char s_launch_token[TOKEN_LEN + 1];
static uint32_t s_request;
static uint32_t s_local_ip;
static int64_t s_last_reply, s_next_probe;

static bool is_hex(const char *value, size_t length) {
    return strlen(value) == length && strspn(value, "0123456789abcdef") == length;
}

static void to_hex(const uint8_t *bytes, size_t count, char *out) {
    const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        out[2 * i] = hex[bytes[i] >> 4];
        out[2 * i + 1] = hex[bytes[i] & 15];
    }
    out[count * 2] = 0;
}

static bool sign_frame(const char *body, char signature[KEY_LEN + 1]) {
    const psa_algorithm_t algorithm = PSA_ALG_HMAC(PSA_ALG_SHA_256);
    psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attrs, PSA_KEY_TYPE_HMAC);
    psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attrs, algorithm);
    psa_key_id_t key;
    if (psa_crypto_init() != PSA_SUCCESS ||
        psa_import_key(&attrs, (const uint8_t *)s_key, KEY_LEN, &key) != PSA_SUCCESS) return false;
    uint8_t digest[32];
    size_t length;
    const psa_status_t status = psa_mac_compute(key, algorithm, (const uint8_t *)body,
                                                strlen(body), digest, sizeof(digest), &length);
    psa_destroy_key(key);
    if (status != PSA_SUCCESS || length != sizeof(digest)) return false;
    to_hex(digest, sizeof(digest), signature);
    return true;
}

static bool authenticated(char *packet) {
    char *suffix = strrchr(packet, ' ');
    if (!suffix || !is_hex(suffix + 1, KEY_LEN)) return false;
    *suffix++ = 0;
    char expected[KEY_LEN + 1];
    if (!sign_frame(packet, expected)) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < KEY_LEN; ++i) diff |= expected[i] ^ suffix[i];
    return diff == 0;
}

static bool send_frame(const char *body, const struct sockaddr_in *address) {
    char packet[PACKET_LEN], signature[KEY_LEN + 1];
    if (!sign_frame(body, signature)) return false;
    const int n = snprintf(packet, sizeof(packet), "%s %s", body, signature);
    return n > 0 && n < sizeof(packet) &&
           sendto(s_socket, packet, n, MSG_DONTWAIT, (const struct sockaddr *)address,
                  sizeof(*address)) == n;
}

void dusk_mac_lan_close(void) {
    if (s_socket >= 0) close(s_socket);
    s_socket = -1;
    s_probe[0] = s_token[0] = s_launch_token[0] = 0;
    s_local_ip = 0;
    s_next_probe = 0;
}

void dusk_mac_lan_open(void) {
    s_key[0] = 0;
    nvs_handle_t handle;
    if (nvs_open(NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return;
    size_t length = sizeof(s_key);
    if (nvs_get_str(handle, "key", s_key, &length) != ESP_OK || !is_hex(s_key, KEY_LEN)) {
        s_key[0] = 0;
    }
    nvs_close(handle);
}

bool dusk_mac_lan_pair(const char *key) {
    if (!is_hex(key, KEY_LEN)) return false;
    if (strcmp(key, s_key) == 0) return true;
    nvs_handle_t handle;
    esp_err_t status = nvs_open(NAMESPACE, NVS_READWRITE, &handle);
    if (status != ESP_OK) return false;
    status = nvs_set_str(handle, "key", key);
    if (status == ESP_OK) status = nvs_commit(handle);
    nvs_close(handle);
    if (status != ESP_OK) return false;
    dusk_mac_lan_close();
    memcpy(s_key, key, sizeof(s_key));
    return true;
}

bool dusk_mac_lan_online(int64_t now) {
    return s_socket >= 0 && s_token[0] && now - s_last_reply < 4500;
}

bool dusk_mac_lan_launch(uint32_t request, unsigned action) {
    char frame[64];
    snprintf(frame, sizeof(frame), "LAUNCH %s %08" PRIx32 " %u", s_token, request, action);
    if (!s_token[0] || !send_frame(frame, &s_mac)) return false;
    s_request = request;
    memcpy(s_launch_token, s_token, sizeof(s_token));
    return true;
}

bool dusk_mac_lan_poll(int64_t now, bool pending, char result[16]) {
    esp_netif_ip_info_t ip;
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!s_key[0] || !sta || !esp_netif_is_netif_up(sta) ||
        esp_netif_get_ip_info(sta, &ip) != ESP_OK || !ip.ip.addr) {
        dusk_mac_lan_close();
        return false;
    }
    if (s_local_ip && s_local_ip != ip.ip.addr) dusk_mac_lan_close();
    if (s_socket < 0) {
        if (now < s_next_probe) return false;
        s_next_probe = now + 1500;
        s_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s_socket < 0) return false;
        const int enabled = 1;
        struct sockaddr_in local = {.sin_family = AF_INET, .sin_addr.s_addr = ip.ip.addr};
        if (setsockopt(s_socket, SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled)) != 0 ||
            bind(s_socket, (const struct sockaddr *)&local, sizeof(local)) != 0) {
            dusk_mac_lan_close();
            s_next_probe = now + 1500;
            return false;
        }
        s_local_ip = ip.ip.addr;
        s_next_probe = now;
    }
    for (unsigned i = 0; i < 4; ++i) {
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        char frame[PACKET_LEN + 1];
        const int n = recvfrom(s_socket, frame, PACKET_LEN, MSG_DONTWAIT,
                               (struct sockaddr *)&from, &size);
        if (n <= 0) break;
        if (n >= PACKET_LEN || size != sizeof(from) || from.sin_port != htons(PORT) ||
            memchr(frame, 0, n)) continue;
        frame[n] = 0;
        if (!authenticated(frame)) continue;
        char prefix[55];
        snprintf(prefix, sizeof(prefix), "HERE %s ", s_probe);
        const size_t hello_len = strlen(prefix);
        if (!pending && s_probe[0] && !strncmp(frame, prefix, hello_len) &&
            is_hex(frame + hello_len, TOKEN_LEN)) {
            memcpy(s_token, frame + hello_len, sizeof(s_token));
            s_probe[0] = 0;
            s_mac = from;
            s_last_reply = now;
            continue;
        }
        snprintf(prefix, sizeof(prefix), "DONE %s %08" PRIx32 " ", s_launch_token, s_request);
        const size_t done_len = strlen(prefix);
        if (pending && s_launch_token[0] && from.sin_addr.s_addr == s_mac.sin_addr.s_addr &&
            !strncmp(frame, prefix, done_len) && strlen(frame + done_len) < 16) {
            strcpy(result, frame + done_len);
            s_launch_token[0] = s_token[0] = 0;
            s_next_probe = now;
            return true;
        }
    }
    if (!pending && now >= s_next_probe) {
        uint8_t random[TOKEN_LEN / 2];
        esp_fill_random(random, sizeof(random));
        to_hex(random, sizeof(random), s_probe);
        struct sockaddr_in broadcast = {
            .sin_family = AF_INET,
            .sin_port = htons(PORT),
            .sin_addr.s_addr = ip.ip.addr | ~ip.netmask.addr,
        };
        char frame[44];
        snprintf(frame, sizeof(frame), "DISCOVER %s", s_probe);
        send_frame(frame, &broadcast);
        s_next_probe = now + 1500;
    }
    return false;
}
