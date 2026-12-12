# Mac 快捷操作接收端

上级规则见 [AGENTS.md](../AGENTS.md)。

- `bridge.py`：配置 USB、首次配对与局域网接收。Mac 配置决定实际动作。
- `lan.py`：验证局域网签名与一次性挑战，仅启动已配置的 App。
- `actions.example.json`：备忘录的示例动作编号和应用标识。
- `export_app_icons.swift`：从已安装 App 取得系统图标，为固件生成图标和按钮列表。
- `README.md`：记录运行方法、配置结构与串口协议。
- `test_bridge.py`：用伪终端检验串口回执和重复请求。

[PROTOCOL]: Update this header on change, then check AGENTS.md
