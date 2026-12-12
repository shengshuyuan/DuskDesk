# 番茄钟后台计时服务

上级规则见 [firmware/AGENTS.md](../../../AGENTS.md)。

本目录提供与界面解耦的番茄钟纯计时状态机，支持在后台、切换页面和静置息屏期间持续计时，到点仅触发一次完成通知。

- `dusk_pomodoro.h`：声明模式、状态、快照结构体与控制接口。
- `dusk_pomodoro.c`：专注 25 分钟 / 休息 5 分钟状态机实现。

[PROTOCOL]: Update this header on change, then check AGENTS.md
