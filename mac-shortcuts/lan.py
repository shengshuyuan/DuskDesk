# [INPUT]: 局域网数据包、本地配对密钥与应用动作表。
# [OUTPUT]: 已认证的发现响应和应用启动回执。
# [POS]: Mac 无线接收端。每次启动消耗一个短期挑战。
# [PROTOCOL]: Update this header on change, then check AGENTS.md
from collections import OrderedDict
import hashlib
import hmac
import ipaddress
import os
from pathlib import Path
import re
import secrets
import socket
import time

PORT = 39764
DISCOVER = re.compile(rb"DISCOVER ([0-9a-f]{32})")
LAUNCH = re.compile(rb"LAUNCH ([0-9a-f]{32}) ([0-9a-f]{8}) ([1-9][0-9]?)")
KEY = re.compile(rb"[0-9a-f]{64}")


def pairing_key(path: Path, pair: bool) -> bytes:
    if pair and not path.exists():
        path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as output:
            output.write(secrets.token_hex(32).encode("ascii") + b"\n")
    key = path.read_bytes().strip()
    if not KEY.fullmatch(key) or path.stat().st_mode & 0o077:
        raise ValueError("无线配对密钥格式或文件权限无效")
    return key


def sign(key: bytes, message: bytes) -> bytes:
    mac = hmac.new(key, message, hashlib.sha256).hexdigest().encode("ascii")
    return message + b" " + mac


class Receiver:
    def __init__(self, key, actions, run, log):
        self.key = key
        self.actions = actions
        self.run = run
        self.log = log
        self.challenges = OrderedDict()

    def reply(self, packet: bytes, address: tuple[str, int]) -> bytes | None:
        if len(packet) > 160 or not ipaddress.IPv4Address(address[0]).is_private:
            return None
        body, _, _ = packet.rpartition(b" ")
        if not hmac.compare_digest(sign(self.key, body), packet):
            return None
        now = time.monotonic()
        if query := DISCOVER.fullmatch(body):
            challenge = secrets.token_hex(16).encode("ascii")
            self.challenges[challenge] = (address, now + 8)
            if len(self.challenges) > 64:
                self.challenges.popitem(last=False)
            return sign(self.key, b"HERE " + query[1] + b" " + challenge)
        if action := LAUNCH.fullmatch(body):
            challenge = self.challenges.get(action[1])
            if challenge is None or challenge[0] != address or now >= challenge[1]:
                return None
            del self.challenges[action[1]]
            request, action_id = action[2], int(action[3])
            command = self.actions.get(action_id)
            result = self.run(command) if command else b"UNKNOWN"
            self.log(action_id, request, result)
            return sign(self.key, b"DONE " + action[1] + b" " + request + b" " + result)
        return None

    def serve(self, udp: socket.socket) -> None:
        print(f"正在接收无线启动，UDP {udp.getsockname()[1]}", flush=True)
        while True:
            packet, address = udp.recvfrom(161)
            if reply := self.reply(packet, address):
                try:
                    udp.sendto(reply, address)
                except OSError:
                    continue
