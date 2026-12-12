// [INPUT]: 无外部模块。时区名和 NTP 主机写在本文件。
// [OUTPUT]: 声明时区初始化与联网校时接口，以及北京时间所用的时区与 NTP 主机。
// [POS]: 显示初始化时设置时区，应用网络回调在 Wi-Fi 取到 IP 后校时。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#define DUSK_CLOCK_TZ "CST-8"
#define DUSK_CLOCK_NTP "ntp.aliyun.com"

#ifdef __cplusplus
extern "C" {
#endif

void dusk_clock_set_timezone(void);
void dusk_clock_on_wifi_connected(void);

#ifdef __cplusplus
}
#endif
