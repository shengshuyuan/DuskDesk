# DuskDesk 固件组件

本目录提供 6.2 寸设备端的公开源码。宿主测试可从仓库直接运行。LVGL 页面、联网和音频适配依赖完整板级工程。设备烧录包的交付状态见[项目主页](../README.md#下载和运行)。

| 路径 | 内容 |
| --- | --- |
| [main/services](main/services/) | 鱼缸状态、番茄钟、农历、校时与天气 |
| [main/ui/dusk](main/ui/dusk/) | 鱼缸动画、日历、番茄钟、天气、静置与 Mac 快捷操作页面 |
| [main/audio/aquarium](main/audio/aquarium/) | 水声合成与扬声器适配 |
| [main/ui/dusk/fonts](main/ui/dusk/fonts/) | Noto Sans SC 和 Montserrat 的 LVGL 位图字库及各自的 SIL OFL 1.1 许可 |

## 接入 v0.2.0 组件

- 鱼缸使用同一组昼夜缓冲。板级工程嵌入清溪底图 `tank.jpg` 和圣诞底图 `christmas.bgr`。后者为 1280 × 452、每行 3840 字节的 BGR888 数据。完整美术资源随设备安装包交付。模拟器使用 `dusk_aquarium_host_christmas()` 提供同格式数据。
- 城市偏好写入成功后调用 `dusk_weather_set_city()`。在 LVGL 线程将保存结果传给 `dusk_weather_page_city_saved()`。首页按快照刷新。
- 番茄钟到点时唤醒屏幕，调用 `dusk_pomodoro_show_completion()`。原页面继续保留。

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
