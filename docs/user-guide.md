# DuskDesk v0.3.0 使用手册

**已经看到桌面？** 直接从[首次设置](#setup)开始，无需连接电脑或重复烧录。

[安装固件](#install) · [首次设置](#setup) · [桌面操作](#desktop) · [养鱼与换肤](#tank) · [连接 Mac](#mac) · [升级与回退](#upgrade) · [常见问题](#faq)

<a id="install"></a>
## 1. 首次安装固件

先核对板型。此包仅适用于 **6.2 寸 Sila ESP32-P4X + ESP32-C5 AIBox**，P4 芯片 v3.x、16 MB Flash、AXS15260D 触控屏，横屏 1280 × 452。板型或容量不符时请停止。TF 卡可选，未插卡时天气页使用内置背景。

1. 准备一根支持数据传输的 USB 线，连接板上的 **P4 下载口**。关闭串口监视器和 Mac 快捷操作接收端。
2. 安装 [Python 3](https://www.python.org/downloads/)，建议使用 3.12。Windows 安装时保留 Python 启动器。
3. 在 [v0.3.0 发布页](https://github.com/shengshuyuan/DuskDesk/releases/tag/v0.3.0) 的 Assets 下载 [DuskDesk-6.2in-v0.3.0.zip](https://github.com/shengshuyuan/DuskDesk/releases/download/v0.3.0/DuskDesk-6.2in-v0.3.0.zip) 和同名的 [.sha256 文件](https://github.com/shengshuyuan/DuskDesk/releases/download/v0.3.0/DuskDesk-6.2in-v0.3.0.zip.sha256)。Source code 是源码，无法直接烧录。
4. 在下载目录打开终端。macOS 可在 Finder 中右键文件夹，选择「新建位于文件夹位置的终端窗口」。Windows 可在文件夹地址栏输入 `powershell` 并回车。
5. macOS 运行 `shasum -a 256 -c DuskDesk-6.2in-v0.3.0.zip.sha256`，应显示 OK。Windows 运行 `Get-FileHash .\DuskDesk-6.2in-v0.3.0.zip`，将 Hash 与 .sha256 文本中的 64 位值比对，忽略大小写。校验不符时重新下载。
6. 解压 ZIP，在能看到 `INSTALL.txt` 和 `flash-args.txt` 的文件夹里重新打开终端。以下两组步骤只选自己的系统。

**首次烧录会改变分区布局。先备份，再写入。** 备份文件包含设备私有数据，请单独保管。已有同名备份时先改名保存。备份失败、芯片型号不符或设备启用 Flash 加密时，请停止写入。

### macOS

逐行执行。拔插前后对比最后一行列出的串口，找到新增的一项。

```sh
python3 -m venv .venv
.venv/bin/python -m pip install esptool==5.7.0
ls /dev/cu.usbmodem*
```

把第一行的示例路径换成实际串口，在同一终端备份。

```sh
PORT=/dev/cu.usbmodemXXXX
.venv/bin/python -m esptool --chip esp32p4 --port "$PORT" --before usb-reset read-flash 0 0x1000000 ../p4-backup.bin
wc -c ../p4-backup.bin
```

确认上一级文件夹内的备份为 **16777216 字节**，再执行完整烧录。

```sh
.venv/bin/python -m esptool --chip esp32p4 --port "$PORT" --before usb-reset write-flash "@flash-args.txt"
```

### Windows PowerShell

逐行执行。也可打开「设备管理器 → 端口」，拔插设备后查看新增的 COM 编号。

```powershell
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install esptool==5.7.0
[System.IO.Ports.SerialPort]::GetPortNames()
```

把 COM5 换成实际端口，在同一窗口备份。

```powershell
$port = "COM5"
.\.venv\Scripts\python.exe -m esptool --chip esp32p4 --port $port --before usb-reset read-flash 0 0x1000000 ..\p4-backup.bin
(Get-Item ..\p4-backup.bin).Length
```

确认显示 **16777216**，再执行完整烧录。保留参数文件两边的引号。

```powershell
.\.venv\Scripts\python.exe -m esptool --chip esp32p4 --port $port --before usb-reset write-flash "@flash-args.txt"
```

**写入期间保持连接。** 等待各段写入校验完成、设备重启。看到下图的桌面后继续。出现错误时先看[常见问题](#faq)，请勿整片擦除。

<a id="setup"></a>
## 2. 首次设置

![桌面左侧是日期，中间是番茄钟和天气，右下角是设置](screenshots/desktop.png)

*图为 LVGL 模拟器画面。时间、网络和电量以设备为准。*

1. 点右下角「设置」→「Wi-Fi」→「刷新扫描」。选中自己的网络，输入密码后点「连接」。开放网络可直接连接。**密码会明文显示**，输入时注意遮挡。
2. 等界面显示「已连接」。联网后设备自动校准北京时间。「已保存凭据」表示还在连接，请稍候。
3. 点「天气城市」，选择城市后自动保存。回到桌面，确认天气卡片显示所选城市。
4. 点「息屏时间」选择等待时长。点「预览息屏」可立即看静置鱼缸。此模式会调暗背光，鱼群继续游动。
5. 在「声音」中调节扬声器音量和提示音。鱼缸水声另有独立开关。

<a id="desktop"></a>
## 3. 桌面操作

| 想做什么 | 在屏幕上怎么点 |
| --- | --- |
| 查看农历 | 点左侧日期卡片，切换月份并点选日期。「回到今天」恢复当前日期。 |
| 查看逐小时天气 | 点天气卡片，在「未来 12 小时」轻点时段查看详情。右上角可刷新，点顶栏城市名，在「切换城市」面板中选择地点。 |
| 开始专注 | 点「番茄钟」，选专注 25 分钟或休息 5 分钟，点播放图标开始。切页或息屏后继续计时，到点会出现提醒。 |
| 暂停或结束 | 暂停后可继续。要换模式，先点「结束」再点「确认结束」。想保留进度就选「回到计时」。 |
| 进入鱼缸 | 点上方「淡水鱼缸」，或等设备静置。 |
| 启动 Mac 应用 | 先完成[接收端设置](#mac)，再点右上角「Mac电脑APP启动」。 |

<a id="tank"></a>
## 4. 养鱼与换肤

![圣诞水景互动模式，左上是返回，右上依次为换肤、选鱼、水声](screenshots/christmas-day.png)

**看美人鱼**　打开清溪或圣诞水景，等她游进画面。第一次游过时，她会回头吐出两颗心形泡泡。之后每三趟回头一次。她在画外停留约 12–24 秒，再折返。不需要点击屏幕或投喂，也不会占用 8 条鱼的名额。

![清溪水景中的美人鱼和两颗心形泡泡](screenshots/mermaid.png)

**先看有没有顶栏。** 静置时轻点一下再松手，只会唤醒。看到顶栏后，点水面就会消耗一份鱼食。

- **换肤**　点右上角「换肤」，在圣诞和清溪之间切换。首次默认圣诞。重启保留选择，换肤保留鱼群、成长、余粮和水声设置。
- **加鱼**　点「选鱼」，选鱼种和「幼鱼」或「成鱼」，再点「加入鱼缸」。共有 7 种鱼，最多养 8 条。选鱼时换肤按钮隐藏，点「关闭」即可恢复。
- **投喂**　轻点水面一次，查看底部剩余份数。每天全缸共 3 份，每份 32 粒，其中 6 粒沉底。每次成功投喂都会让所有幼鱼成长，无需逐条喂。新加入的幼鱼累计 6 次后成年。
- **水声与退出**　点「水声」开关流水声。点左上角「返回」回到进入前的页面。

![圣诞水景夜间静置模式，时钟和操作按钮隐藏](screenshots/christmas-night.png)

*鱼缸图均为 LVGL 模拟器截图。每天 06:00 切换白天，19:00 切换夜景。静置隐藏时钟和按钮，白天也能静置，夜间也能互动。*

<a id="mac"></a>
## 5. 连接 Mac（可选）

只用鱼缸、天气、日历和番茄钟时可跳过。建议先用 USB 测试「备忘录」，再设置无线。

1. 在 Mac 下载 [v0.3.0 源码 ZIP](https://github.com/shengshuyuan/DuskDesk/archive/refs/tags/v0.3.0.zip)，解压后在包含 `mac-shortcuts` 文件夹的目录打开终端。接收端需要 Python 3.10 或更高版本。
2. 用 USB 连接设备，在小屏打开「Mac电脑APP启动」。关闭其他串口工具。首次运行以下命令，已有配置会保留。

```sh
python3 -m venv .venv
.venv/bin/python -m pip install pyserial
cp -n mac-shortcuts/actions.example.json mac-shortcuts/actions.json
ls /dev/cu.usbmodem*
```

3. 替换串口路径，启动接收端并保留终端窗口。

```sh
PORT=/dev/cu.usbmodemXXXX
.venv/bin/python mac-shortcuts/bridge.py --port "$PORT" --config mac-shortcuts/actions.json
```

4. 点小屏「备忘录」。如果 Mac 打开备忘录，USB 通信正常。示例配置只启用了这个按钮（编号 9）。其他应用按[接收端说明](../mac-shortcuts/README.md)配置。
5. 想用无线时，让两端接入能互访的同一局域网。保留 USB 连接，按 Control+C 停止上面的接收端，在同一终端执行首次配对。

```sh
.venv/bin/python mac-shortcuts/bridge.py --port "$PORT" --config mac-shortcuts/actions.json --wireless "$HOME/Library/Application Support/DuskDesk/mac-launch.key" --pair
```

6. 配对完成后，保持设备供电，断开 USB 数据连接，再点「备忘录」验证无线。以后重新打开终端时，先回到源码目录并重新设置 PORT，再运行上面的命令，去掉末尾的 `--pair`。接收端需持续运行。请勿分享配对密钥。

<a id="upgrade"></a>
## 6. 升级与回退

已使用原版 v0.1.0 或 v0.2.0，且同板型、分区和资源都未改动、启动地址为 `0x20000` 时，可只更新应用。先按第 1 节备份，跳过完整烧录。在 v0.3.0 解压目录使用前面设置的解释器和端口。

- macOS 用第 1 节的写入命令，把 `write-flash "@flash-args.txt"` 替换成 `write-flash 0x20000 duskdesk-app.bin`。
- Windows PowerShell 同样只替换这段，保留前面的解释器和串口参数。
- 回退到 [v0.2.0](https://github.com/shengshuyuan/DuskDesk/releases/tag/v0.2.0) 时，使用旧包中的应用文件。可将旧包的 `duskdesk-app.bin` 复制到当前目录并另存为 `v0.2.0-app.bin`，再把命令末尾的文件名改为 `v0.2.0-app.bin`。

无法确认分区时不要单写应用。回退应用只恢复程序，无法恢复出厂数据。

<a id="faq"></a>
## 7. 常见问题

| 现象 | 先检查什么 |
| --- | --- |
| 找不到串口，或串口被占用 | 确认使用 P4 下载口和数据线。关闭接收端、串口监视器，再拔插对比端口列表。 |
| 提示找不到 flash-args.txt | 确认已解压设备安装包。在终端输入 `ls` 或 `Get-ChildItem`，应能直接看到该文件和 5 个 .bin 文件。 |
| 写入失败或重启后黑屏 | 保留报错，检查板型、供电、线材和 ZIP 校验值。板型不符时停止操作。已刷错分区时先保留备份，避免再次覆盖。 |
| Wi-Fi 连不上 | 点「刷新扫描」重选网络，核对密码。加密网络密码要求 8 至 63 位。 |
| 天气显示缓存或没有数据 | 核对网络、时间和城市，点「刷新」。首次使用需要联网获取数据，断网时只能查看已保存的同城预报。 |
| 鱼缸没有按钮、不能喂食 | 轻点唤醒，关闭选鱼面板，查看今日剩余份数。用完后按设备本地日期次日恢复，先确认时钟准确。 |
| 打开水声仍听不到 | 同时检查鱼缸水声开关和「设置 → 声音」中的音量。 |
| Mac 其他按钮没有响应 | 先测试示例中的备忘录，核对动作编号。无线失败时检查接收端是否运行、局域网是否允许互访，再用 USB 测试。 |

反馈问题时请附板型、版本、操作步骤和报错。请遮挡密码、密钥和设备标识，不要上传整机备份。
