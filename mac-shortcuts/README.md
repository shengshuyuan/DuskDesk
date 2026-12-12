# Mac 快捷操作接收端

在 macOS 上接收 DuskDesk 发来的动作编号。接收端按本地配置启动 App、运行快捷指令或触发组合键，并返回执行结果。组合键功能需要给接收端所在的终端授予 macOS 辅助功能权限。

## 运行

需要 macOS、Python 3.10+ 和 pySerial。先安装依赖，再复制示例配置。

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install pyserial
cp mac-shortcuts/actions.example.json mac-shortcuts/actions.json
python -m unittest discover -s mac-shortcuts -v
```

板子需要运行支持 Mac 快捷操作的 DuskDesk 固件。用 USB 连接设备，打开板上的「Mac电脑APP启动」，关闭串口监视器。将命令中的串口替换为此设备在 Mac 上的实际路径。

```sh
python mac-shortcuts/bridge.py --port /dev/cu.usbmodemXXXX --config mac-shortcuts/actions.json
```

动作编号取 1–99。自定义动作时，将板上按钮的编号与配置中的编号对应。已有固件的示例编号 9 对应备忘录。需要生成板上自定义按钮时，使用 Swift 导出器在本机从已安装 App 取图标，再用生成的 `dusk_mac_apps.inc` 构建固件。

## 无线配对

Mac 和板子需处于可相互访问的同一局域网。首次配对时先接 USB，再运行以下命令。配对成功后，日常启动接收端时省略 `--pair`。

```sh
python mac-shortcuts/bridge.py --port /dev/cu.usbmodemXXXX \
  --config mac-shortcuts/actions.json \
  --wireless "$HOME/Library/Application Support/DuskDesk/mac-launch.key" --pair
```

配对密钥由接收端保存在指定路径，设备保存对应的配对信息。无线请求使用签名和一次性挑战。USB 串口速率为 115200，协议为以换行结束的 ASCII 帧。

| 请求 | 回执示例 |
| --- | --- |
| `@DUSK-MAC/1 PING 8f03d822` | `@DUSK-MAC/1 PONG 8f03d822` |
| `@DUSK-MAC/1 RUN 8f03d823 9` | `@DUSK-MAC/1 RESULT 8f03d823 OK` |

动作超时为 15 秒。进程会缓存最近 32 个动作回执，重发相同请求时返回已有结果。
