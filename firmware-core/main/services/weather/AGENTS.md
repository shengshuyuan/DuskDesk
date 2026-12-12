# 天气数据

上级规则见 [firmware/AGENTS.md](../../../AGENTS.md)。

设置页把城市编号写入 NVS `dusk_desktop` 的 `city`。本目录按该编号读取天气，并把结果写回同命名空间的 `weather`。

- `dusk_cities.h`：六座城市的名称、经纬度、腾讯天气省市参数和国内天气城市编号。编号与设置页保存值一致，只可在末尾追加。声明使用 C 链接。
- `dusk_cities.c`：城市表。供腾讯天气、Open-Meteo 与国内天气 HTTP 查询使用。
- `dusk_weather.h`：预报结构（含温度、体感、高低温、相对湿度与风速）、天气类型与文字映射、腾讯/Open-Meteo/国内天气解析接口、缓存判断、失败退避和桌面摘要。声明使用 C 链接，供 C++ 端口调用。
- `dusk_weather.c`：解析三路天气 JSON。键名必须后接冒号，避免温度文本抢占逐小时键。按同城缓存、北京时间跨日和 30 分钟间隔决定刷新。连续失败依次等待 30、60、300、900 秒。
- `dusk_weather_port.h`：声明天气任务入口、线程安全快照结构与立即刷新接口和已保存城市切换接口。
- `dusk_weather_port.cc`：Wi-Fi 已连接时先请求腾讯天气，再请求 Open-Meteo，最后用明文 HTTP 请求国内天气。启动时读取城市。设置任务在写入成功后通知切城。丢弃异城回包。桌面和详情页共用快照。重连与手动刷新可提前重试。

Open-Meteo 预报接口使用 [CC BY 4.0](https://open-meteo.com/en/licence)。本目录没有复制其代码。北京时间由 [校时服务](../time/AGENTS.md) 设置。

[PROTOCOL]: Update this header on change, then check AGENTS.md
