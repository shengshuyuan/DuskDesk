# 北京时间

上级规则见 [firmware/AGENTS.md](../../../AGENTS.md)。

桌面时钟和天气缓存的更新时间都读 `localtime`。显示初始化时设定东八区。Wi-Fi 取得 IP 后启动 SNTP。

- `dusk_clock.h`：时区 `CST-8`、NTP 主机 `ntp.aliyun.com`、时区初始化与联网校时接口。POSIX 时区里 `CST-8` 表示 UTC+8。
- `dusk_clock.cc`：初始化时区。首次联网启动 SNTP，重连后重新发起校时。LwIP 异步重试，成功后记录北京时间。

[PROTOCOL]: Update this header on change, then check AGENTS.md
