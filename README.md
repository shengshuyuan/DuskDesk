# DuskDesk · 暮蓝远山

**[图文使用手册](docs/user-guide.md)** · [首次安装](docs/user-guide.md#install) · [联网设置](docs/user-guide.md#setup) · [养鱼与换肤](docs/user-guide.md#tank) · [常见问题](docs/user-guide.md#faq)

[下载 DuskDesk v0.3.0 安装包](https://github.com/shengshuyuan/DuskDesk/releases/download/v0.3.0/DuskDesk-6.2in-v0.3.0.zip)

DuskDesk 是一款可触控的桌面小屏，适配 6.2 寸 ESP32-P4X + ESP32-C5 AIBox。1280 × 452 的横屏主页显示时间、农历和天气，也可以一键打开番茄钟、淡水鱼缸和 Mac 应用。

![DuskDesk 主页的 LVGL 模拟器截图](docs/screenshots/desktop.png)

*主页为 LVGL 模拟器截图，时间、天气和电量为演示数据。*

## 可以做什么

| 功能 | 使用方式 |
| --- | --- |
| 时钟与农历 | 主页显示北京时间。联网后自动校时，点日期进入农历日历。 |
| 动态天气 | 在设置中选择城市，查看当前天气和逐小时预报。断网时可查看最近的同城缓存。 |
| 番茄钟 | 在专注和休息之间切换，可以暂停、继续或结束计时。 |
| 淡水鱼缸 | 点主页入口打开，也可在静置后进入。点「换肤」切换圣诞和清溪，重启保留选择。支持选鱼和切换水声。每天可手动投喂三次，每次 32 粒，其中 6 粒沉底供两只蟹和田螺。 |
| Mac 应用启动 | 通过 USB 配对，之后可在同一局域网从小屏启动已配置的 Mac 应用。 |
| 设备设置 | 在小屏上连接 Wi-Fi，设置天气城市、息屏时间和声音。 |

## 鱼缸预览

![美人鱼在清溪中转头吐出两颗心形泡泡，LVGL 模拟器截图](docs/screenshots/mermaid.png)

美人鱼会从画面一侧游入，偶尔转向你，吐出两颗心形泡泡。她游出画面后，会在 12–24 秒后掉头游回来。两套水景都能看到她，不占养鱼名额，也不用喂食。

![圣诞水景的白天互动模式](docs/screenshots/christmas-day.png)

首次使用默认显示圣诞水景。轻点静置屏幕唤醒，再点右上角「换肤」切回清溪。换肤保留鱼群、成长进度、余粮和水声设置。

![圣诞水景的夜间静置模式](docs/screenshots/christmas-night.png)

*LVGL 模拟器截图。点亮操作时显示时钟和日期，静置观赏时隐藏。*

<details>
<summary>查看美人鱼夜景、清溪水景和天气设计样稿</summary>

![清溪白天模式](docs/screenshots/aquarium-preview.png)
![淡水鱼缸夜间模式，显示时间 21:30、星期和农历](docs/screenshots/aquarium-night.png)
![美人鱼在圣诞夜景中回眸](docs/screenshots/mermaid-night.png)
![动态天气设计样稿](docs/screenshots/weather-preview.png)

</details>

## 硬件和发布状态

目标板为 `sila-p4c5-6.2in`，使用 ESP32-P4X（P4 芯片 v3.x）、ESP32-C5（ESP-Hosted Wi-Fi）、AXS15260D 触控屏和 ES8389 音频。面板物理分辨率为 452 × 1280，界面旋转后按 1280 × 452 绘制。固件使用 [ESP-IDF 6.1](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32p4/get-started/index.html) 和 LVGL 9.5。

## 下载和运行

- [Mac 快捷操作接收端](mac-shortcuts/README.md)支持 macOS，搭配已刷入兼容 DuskDesk 固件的板子使用。
- [固件组件与测试](firmware-core/README.md)包含鱼缸、天气、农历、番茄钟、校时、LVGL 页面、音效和开放字库，可在电脑上运行五项宿主测试。
- 从 [Releases](https://github.com/shengshuyuan/DuskDesk/releases/latest) 下载设备端 ZIP，解压后按 `INSTALL.txt` 通过 P4 下载口刷入同款 6.2 寸设备。ZIP 包含烧录文件、地址清单和校验值。

## 版本维护

当前公开设备端安装包为 [v0.3.0](https://github.com/shengshuyuan/DuskDesk/releases/tag/v0.3.0)。兼容修复增加补丁号，新增功能增加次版本号，涉及分区、板型支持或配对协议的不兼容变更时，在发布说明中写明迁移和回退方法。已发布标签对应固定提交。发布记录见 [CHANGELOG.md](CHANGELOG.md)，构建和验收要求见 [发布流程](docs/releasing.md)。

固件基于 [ESP32-P4/C5 AIBox](https://gitee.com/Ergou-/esp32-p4xc5-aibox) 的 6.2 寸桌面分支开发，并沿用 [小智 ESP32](https://github.com/78/xiaozhi-esp32) 的部分组件。仓库的 [LICENSE](LICENSE) 适用于本仓库发布的原创代码。
