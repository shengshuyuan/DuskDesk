# 鱼缸状态服务

> L2 | Parent: ../../../AGENTS.md

- `dusk_aquarium.h` 定义鱼群状态、每日三次投喂额度与养成接口。水景开关独立读写。
- `dusk_aquarium.c` 按本地日期刷新额度。读取旧存档时保留已投次数。一次 NVS 提交同时保存余粮、鱼群和水声设置。水景使用同一命名空间的独立键 `christmas`。缺省为圣诞，0 为清溪。保留 32 字节养成存档。

[PROTOCOL]: Update this header on change, then check AGENTS.md
