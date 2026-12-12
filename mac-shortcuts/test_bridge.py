# -*- coding: utf-8 -*-
# [INPUT]: Mac 接收端、临时动作配置与伪终端。
# [OUTPUT]: 验证 USB 回执、局域网认证与重放防护。
# [POS]: 使用伪终端和动作替身验证接收端。
# [PROTOCOL]: Update this header on change, then check AGENTS.md

import json
import os
from pathlib import Path
import pty
import select
import tempfile
import threading
import unittest

import serial

from bridge import execute, load_actions, serve
from lan import Receiver, sign


class BridgeTest(unittest.TestCase):
    def test_loads_only_typed_local_actions(self):
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory) / "actions.json"
            config.write_text(json.dumps({
                "1": {"kind": "app", "bundle_id": "com.apple.calculator"},
                "2": {"kind": "hotkey", "keycode": 12, "modifiers": ["option", "shift"]},
                "3": {"kind": "shortcut", "name": "我的快捷指令"},
            }), encoding="utf-8")
            actions = load_actions(config)
            self.assertEqual(actions[1], ["/usr/bin/open", "-b", "com.apple.calculator"])
            self.assertIn("key code 12 using {option down, shift down}", actions[2][2])
            self.assertEqual(actions[3], ["/usr/bin/shortcuts", "run", "我的快捷指令"])

            for invalid in [
                {"kind": "shell", "command": "echo text"},
                {"kind": "shortcut", "name": "--help"},
                {"kind": "hotkey", "keycode": True, "modifiers": ["command"]},
                {"kind": "hotkey", "keycode": 12, "modifiers": ["invalid"]},
            ]:
                config.write_text(json.dumps({"1": invalid}), encoding="utf-8")
                with self.assertRaises(ValueError):
                    load_actions(config)

    def test_serial_receipts_and_duplicate_requests(self):
        master, slave = pty.openpty()
        calls = []
        failures = []
        port = serial.Serial(os.ttyname(slave), 115200, timeout=0.1)

        def record(command):
            calls.append(command)
            return b"OK"

        def listen():
            try:
                serve(port, {1: ["/usr/bin/open", "-b", "com.apple.calculator"]}, run=record)
            except OSError:
                pass
            except Exception as exc:
                failures.append(exc)

        worker = threading.Thread(target=listen, daemon=True)
        worker.start()
        self.addCleanup(os.close, slave)
        self.addCleanup(port.close)

        def receive(expected):
            response = bytearray()
            while not response.endswith(b"\n"):
                self.assertTrue(select.select([master], [], [], 2)[0])
                response.extend(os.read(master, 1))
            self.assertEqual(response, b"@DUSK-MAC/1 " + expected + b"\n")

        try:
            os.write(master, b"boot log\n" + b"x" * 100 + b"@DUSK-MAC/1 RUN abcdef00 1\n")
            os.write(master, b"@DUSK-MAC/1 PING ")
            os.write(master, b"abcdef01\r\n")
            receive(b"PONG abcdef01")
            os.write(master, b"@DUSK-MAC/1 RUN abcdef02 1\n")
            receive(b"RESULT abcdef02 OK")
            os.write(master, b"@DUSK-MAC/1 RUN abcdef02 1\n")
            receive(b"RESULT abcdef02 OK")
            os.write(master, b"@DUSK-MAC/1 RUN abcdef02 2\n")
            receive(b"RESULT abcdef02 CONFLICT")
            os.write(master, b"@DUSK-MAC/1 RUN abcdef03 2\n")
            receive(b"RESULT abcdef03 UNKNOWN")
            self.assertEqual(len(calls), 1)
            self.assertFalse(failures)
        finally:
            os.close(master)
            worker.join(timeout=2)

    def test_maps_local_exit_status(self):
        self.assertEqual(execute(["/usr/bin/true"]), b"OK")
        self.assertEqual(execute(["/usr/bin/false"]), b"FAILED")

    def test_wireless_launch_requires_valid_key_and_unused_challenge(self):
        key = b"a" * 64
        peer = ("192.168.1.2", 59111)
        other_peer = ("192.168.1.3", 59111)
        calls = []

        def record(command):
            calls.append(command)
            return b"OK"

        receiver = Receiver(key, {2: ["open", "-b", "example.app"]}, record, lambda *args: None)
        discover = b"DISCOVER " + b"1" * 32
        self.assertIsNone(receiver.reply(sign(b"b" * 64, discover), peer))
        here = receiver.reply(sign(key, discover), peer)
        body = here.rsplit(b" ", 1)[0]
        self.assertEqual(sign(key, body), here)
        _, nonce, challenge = body.split()
        self.assertEqual(nonce, b"1" * 32)
        launch = sign(key, b"LAUNCH " + challenge + b" abcdef12 2")
        self.assertIsNone(receiver.reply(launch, other_peer))
        self.assertEqual(receiver.reply(launch, peer), sign(key, b"DONE " + challenge + b" abcdef12 OK"))
        self.assertIsNone(receiver.reply(launch, peer))
        self.assertEqual(calls, [["open", "-b", "example.app"]])


if __name__ == "__main__":
    unittest.main()
