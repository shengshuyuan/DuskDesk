# DuskDesk 公开固件组件

> L2 | Parent: ../AGENTS.md

- `main/services/` 提供设备状态、时间与天气逻辑。UI 和宿主测试依赖这些接口。
- `main/ui/dusk/` 提供 LVGL 页面。板级工程负责初始化屏幕、触摸和资源。水景、城市保存回调和跨页提醒的接入方式见 [README](README.md)。
- `main/audio/aquarium/` 将合成水声送入设备扬声器任务。
- `tools/gen_dusk_mermaid.cpp` 从 `tools/mermaid-views.png` 烘焙人体动作，生成 `main/ui/dusk/aquarium_assets/mermaid.inc`。页面通过 `dusk_mermaid.inc` 解码。
- `tools/tests/` 由 Python 调用宿主编译器验证核心逻辑。

[PROTOCOL]: Update this header on change, then check AGENTS.md
