#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# [INPUT]: 绑定的 USB 串口与 Mac 本地动作配置。
# [OUTPUT]: 执行动作并返回对应请求编号和结果。
# [POS]: Mac 接收端，串口只传指令编号。
# [PROTOCOL]: Update this header on change, then check AGENTS.md

import argparse
from collections import OrderedDict
import json
from pathlib import Path
import re
import socket
import subprocess
import threading
import time

import serial
import lan


PREFIX = b"@DUSK-MAC/1"
PING = re.compile(rb"@DUSK-MAC/1 PING ([0-9a-f]{8})")
RUN = re.compile(rb"@DUSK-MAC/1 RUN ([0-9a-f]{8}) ([1-9][0-9]?)")
ACTION_ID = re.compile(r"[1-9][0-9]?")
APP_ID = re.compile(r"[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)+")
MODIFIERS = {"command", "control", "option", "shift"}
FRAME_LIMIT = 96
RECEIPT_LIMIT = 32


def load_actions(path: Path) -> dict[int, list[str]]:
    raw = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(raw, dict) or not raw:
        raise ValueError("请在配置中填写至少一个动作")

    actions = {}
    for action_id, spec in raw.items():
        if not ACTION_ID.fullmatch(action_id) or not isinstance(spec, dict):
            raise ValueError(f"动作配置无效，编号须为 1–99：{action_id}")
        kind = spec.get("kind")
        if kind == "app" and set(spec) <= {"kind", "bundle_id", "label", "icon_resource"}:
            bundle_id = spec.get("bundle_id")
            label = spec.get("label", bundle_id)
            if (isinstance(bundle_id, str) and APP_ID.fullmatch(bundle_id)
                    and isinstance(label, str) and label.strip() and label.isprintable()):
                actions[int(action_id)] = ["/usr/bin/open", "-b", bundle_id]
                continue
        if kind == "shortcut" and set(spec) == {"kind", "name"}:
            name = spec["name"]
            if isinstance(name, str) and name.strip() and not name.startswith("-") and name.isprintable():
                actions[int(action_id)] = ["/usr/bin/shortcuts", "run", name]
                continue
        if kind == "hotkey" and set(spec) == {"kind", "keycode", "modifiers"}:
            keycode, modifiers = spec["keycode"], spec["modifiers"]
            if (type(keycode) is int and 0 <= keycode <= 127 and isinstance(modifiers, list)
                    and modifiers and all(isinstance(key, str) and key in MODIFIERS for key in modifiers)):
                keys = ", ".join(f"{key} down" for key in dict.fromkeys(modifiers))
                script = f'tell application "System Events" to key code {keycode} using {{{keys}}}'
                actions[int(action_id)] = ["/usr/bin/osascript", "-e", script]
                continue
        raise ValueError(f"动作 {action_id} 的类型或参数无效")
    return actions


def execute(command: list[str]) -> bytes:
    try:
        result = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL, timeout=15, check=False)
    except subprocess.TimeoutExpired:
        return b"TIMEOUT"
    except OSError:
        return b"FAILED"
    return b"OK" if result.returncode == 0 else b"FAILED"


def log_result(action_id: int, request_id: bytes, result: bytes) -> None:
    print(f"动作 {action_id} · {request_id.decode()} · {result.decode()}", flush=True)


def log_wireless_result(action_id: int, request_id: bytes, result: bytes) -> None:
    print(f"Wi-Fi 动作 {action_id} · {request_id.decode()} · {result.decode()}", flush=True)


def serve(port: serial.Serial, actions: dict[int, list[str]], run=execute, pair_key=None) -> None:
    receipts: OrderedDict[bytes, tuple[int, bytes]] = OrderedDict()
    buffer = bytearray()
    discard = False
    while True:
        for byte in port.read(port.in_waiting or 1):
            if byte != 10:
                if len(buffer) == FRAME_LIMIT:
                    discard = True
                if not discard:
                    buffer.append(byte)
                continue

            line = bytes(buffer).removesuffix(b"\r") if not discard else b""
            discard = False
            buffer.clear()

            if ping := PING.fullmatch(line):
                port.write(PREFIX + b" PONG " + ping[1] + b"\n")
                if pair_key:
                    port.write(PREFIX + b" PAIR " + pair_key + b"\n")
                    pair_key = None
                continue
            if not (request := RUN.fullmatch(line)):
                continue

            request_id, action_id = request[1], int(request[2])
            if request_id in receipts:
                saved_action, result = receipts[request_id]
                if saved_action != action_id:
                    result = b"CONFLICT"
            else:
                command = actions.get(action_id)
                result = run(command) if command is not None else b"UNKNOWN"
                log_result(action_id, request_id, result)
                receipts[request_id] = (action_id, result)
                if len(receipts) > RECEIPT_LIMIT:
                    receipts.popitem(last=False)
            port.write(PREFIX + b" RESULT " + request_id + b" " + result + b"\n")


def main() -> None:
    parser = argparse.ArgumentParser(description="通过板卡 USB 串口接收 Mac 快捷操作")
    parser.add_argument("--port", required=True, help="板卡的 /dev/cu.usbmodem… 端口")
    parser.add_argument("--config", type=Path, required=True, help="本地动作配置 JSON")
    parser.add_argument("--wireless", type=Path, metavar="KEY_FILE", help="启用局域网接收和指定配对文件")
    parser.add_argument("--pair", action="store_true", help="通过 USB 把配对密钥写入当前板卡")
    args = parser.parse_args()
    if not re.fullmatch(r"/dev/cu\.usbmodem[A-Za-z0-9]+", args.port):
        parser.error("请指定板卡的 USB 调制解调器端口")
    if args.pair and not args.wireless:
        parser.error("配对需要 --wireless")
    try:
        actions = load_actions(args.config)
        if args.wireless:
            key = lan.pairing_key(args.wireless, args.pair)
            udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            udp.bind(("", lan.PORT))
            apps = {n: command for n, command in actions.items() if command[:2] == ["/usr/bin/open", "-b"]}
            receiver = lan.Receiver(key, apps, execute, log_wireless_result)
            threading.Thread(target=receiver.serve, args=(udp,), daemon=True).start()
    except (OSError, ValueError) as exc:
        parser.exit(1, f"无法载入 Mac 快捷操作配置：{exc}\n")
    try:
        waiting = False
        while True:
            try:
                with serial.Serial(None, 115200, timeout=0.25, write_timeout=0.5, exclusive=True) as port:
                    port.port = args.port
                    port.dtr = False
                    port.rts = False
                    port.open()
                    waiting = False
                    print(f"正在监听 {args.port}，已配置 {len(actions)} 个动作", flush=True)
                    serve(port, actions, pair_key=key if args.pair else None)
            except OSError:
                if not waiting:
                    print(f"等待板卡串口 {args.port}", flush=True)
                    waiting = True
                time.sleep(1)
    except KeyboardInterrupt:
        return


if __name__ == "__main__":
    main()
