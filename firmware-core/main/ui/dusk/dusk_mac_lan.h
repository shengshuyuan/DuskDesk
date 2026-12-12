// [INPUT]: 单调时钟、当前动作编号及 USB 配对密钥。
// [OUTPUT]: Mac 无线发现状态、启动请求和认证回执。
// [POS]: Mac电脑APP启动页的局域网传输接口。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once
#include <stdbool.h>
#include <stdint.h>

void dusk_mac_lan_open(void);
void dusk_mac_lan_close(void);
bool dusk_mac_lan_pair(const char *key);
bool dusk_mac_lan_online(int64_t now);
bool dusk_mac_lan_launch(uint32_t request, unsigned action);
bool dusk_mac_lan_poll(int64_t now, bool pending, char result[16]);
