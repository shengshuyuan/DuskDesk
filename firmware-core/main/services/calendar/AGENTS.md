# 离线农历与公历计算

上级规则见 [firmware/AGENTS.md](../../../AGENTS.md)。

本目录提供 1901–2100 年离线农历转换与公历月历辅助函数，不依赖网络。主页、日历页与宿主机测试共用同一套算法。

- `dusk_lunar.h`：声明 `dusk_lunar_date_t`、农历换算与公历月天数/星期计算。
- `dusk_lunar.c`：1901–2100 压缩农历年表与纯 C 换算实现。

[PROTOCOL]: Update this header on change, then check AGENTS.md
