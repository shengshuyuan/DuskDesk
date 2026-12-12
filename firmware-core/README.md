# DuskDesk 固件组件

本目录提供 6.2 寸设备端的公开源码。宿主测试可从仓库直接运行。LVGL 页面、联网和音频适配依赖完整板级工程。设备烧录包的交付状态见[项目主页](../README.md#下载和运行)。

| 路径 | 内容 |
| --- | --- |
| [main/services](main/services/) | 鱼缸状态、番茄钟、农历、校时与天气 |
| [main/ui/dusk](main/ui/dusk/) | 鱼缸动画、日历、番茄钟、天气、静置与 Mac 快捷操作页面 |
| [main/audio/aquarium](main/audio/aquarium/) | 水声合成与扬声器适配 |
| [main/ui/dusk/fonts](main/ui/dusk/fonts/) | Noto Sans SC 和 Montserrat 的 LVGL 位图字库及各自的 SIL OFL 1.1 许可 |

## 接入 v0.3.0 组件

- 鱼缸使用同一组昼夜缓冲。板级工程嵌入清溪底图 `tank.jpg` 和圣诞底图 `christmas.bgr`。后者为 1280 × 452、每行 3840 字节的 BGR888 数据。完整美术资源随设备安装包交付。模拟器使用 `dusk_aquarium_host_christmas()` 提供同格式数据。
- 城市偏好写入成功后调用 `dusk_weather_set_city()`。在 LVGL 线程将保存结果传给 `dusk_weather_page_city_saved()`。首页按快照刷新。
- 番茄钟到点时唤醒屏幕，调用 `dusk_pomodoro_show_completion()`。原页面继续保留。

## 美人鱼动画

`dusk_mermaid.inc` 使用场景定时器驱动巡游、回眸和气泡。美人鱼只占一个 656 × 364 的 ARGB8888 帧缓冲，约 933 KiB。分配失败时鱼群仍能游动。转头与摆尾独立计时。正面停留时吐出两颗气泡。

仓库已包含图集。修改双视角素材或动作骨架后，在 `firmware-core` 目录用 C++17 和 ImageMagick 重新生成。输入 PNG 宽 1536、高 1024，侧脸在上，正脸在下。

```sh
c++ -O3 -std=c++17 tools/gen_dusk_mermaid.cpp -o /tmp/gen_dusk_mermaid
magick tools/mermaid-views.png -depth 8 rgba:- | /tmp/gen_dusk_mermaid > main/ui/dusk/aquarium_assets/mermaid.inc
```

## 在电脑上验证

安装 Python 3、C 编译器和支持中文农历的 Node.js 22，从仓库根目录运行。

```sh
for test in firmware-core/tools/tests/dusk_*_test.py; do
  python3 "$test" || exit 1
done
```

测试覆盖鱼缸存档与投喂次数、北京时间、农历换算、番茄钟和天气逻辑。农历测试用 Node.js 的 ICU 实现核对换算结果。

## 资料与许可

- 公历日期换算参考 [Howard Hinnant 的日期算法](https://howardhinnant.github.io/date_algorithms.html)。
- 水声合成器源自 [AquaDays](https://github.com/shengshuyuan/AquaDays/tree/main/firmware/main)，许可随组件附上。
- 开放字库按各自目录中的 SIL OFL 1.1 许可分发。
