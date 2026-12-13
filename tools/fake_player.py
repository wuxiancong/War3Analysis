#!/usr/bin/env python3
"""
War3Bot 本地第二客户端模拟脚本 (fake_player.py)

用途：
  在仅有一台本地测试机的情况下，模拟第二个 Launcher 客户端与 W3GS 玩家连接本地 War3Bot，
  用于复现并验证阶段 1（PlayerSession + roomGeneration + 状态谓词）相关的多端与跨房竞态：
    - A5(a) 房主/成员跨房伪造 roomName 命令路由
    - A5(b) 非房主发送房主指令 (/unhost /start /roomset /rkick 等) 权限拦截
    - A5(c) 同账号多 clientId 并发会话告警 (E-18)
    - A5(d) 客户端停止心跳触发 60s onBotClientExpired 回收（房主 vs 成员）
    - E-5 / E-6 旧房迟到事件（如 playerLeft / gameCancelled）不误清玩家新房状态
    - 普通成员 /leave 与 W3GS REQJOIN (0x1E) 进退房

安全约束：
  - 默认且仅建议连接本地回环地址 127.0.0.1:6116，禁止用于远程生产服务器。
  - 脚本内不包含任何明文密码或密钥；请通过 --secret 或环境变量 WAR3BOT_APP_SECRET 传入签名密钥。

示例（Windows PowerShell）：
  $env:WAR3BOT_APP_SECRET = "<从本地 War3Bot 源码或配置获取>"

  # 1. 交互模式（推荐）：注册为 playerB 并保持心跳，可随时发命令 / prejoin / w3gs / 断心跳
  python fake_player.py interactive --user playerB --client-id cid-playerB

  # 2. 单发命令（复现 A5(a)/(b)：playerB 携带他人房名发 /unhost 或 /roomset）
  python fake_player.py cmd --user playerB --client-id cid-playerB --room "HostARoom" --command "/unhost"

  # 3. 预加入 + W3GS 进房 5 秒后断开（复现成员进退房 / E-5 / E-6）
  python fake_player.py join-and-leave --user playerB --client-id cid-playerB --room "HostARoom" --host-name "HostA" --w3gs-port 6113 --hold 5

  # 4. 注册后停止心跳等待 65 秒（复现 A5(d) onBotClientExpired）
  python fake_player.py cmd --user playerB --client-id cid-playerB --room "HostARoom" --command "/ready" --no-heartbeat --wait 65
"""

import argparse
import shlex
import hashlib
import os
import socket
import struct
import sys
import threading
import time
import uuid

# ==================== War3Bot 控制协议常量 (include/protocol.h) ====================
PROTOCOL_MAGIC = 0xF801
PROTOCOL_VERSION = 0x02  # 0x02：roomId 移到房间相关包首字段

PKT_S_C_SERVERINFO = 0x01
PKT_C_S_HEARTBEAT = 0x02
PKT_C_S_REGISTER = 0x03
PKT_S_C_REGISTER = 0x04
PKT_C_S_UNREGISTER = 0x05
PKT_C_S_COMMAND = 0x09
PKT_S_C_COMMAND = 0x0A
PKT_C_S_PING = 0x0D
PKT_S_C_PONG = 0x0E
PKT_S_C_ERROR = 0x0F
PKT_S_C_MESSAGE = 0x10
PKT_C_S_PREJOINROOM = 0x14
PKT_S_C_PREJOINROOM = 0x15
PKT_S_C_REPORT_BOT_INFO = 0x29

PKT_NAMES = {
    0x01: "S_C_SERVERINFO",
    0x02: "C_S_HEARTBEAT",
    0x03: "C_S_REGISTER",
    0x04: "S_C_REGISTER",
    0x05: "C_S_UNREGISTER",
    0x06: "S_C_UNREGISTER",
    0x09: "C_S_COMMAND",
    0x0A: "S_C_COMMAND",
    0x0D: "C_S_PING",
    0x0E: "S_C_PONG",
    0x0F: "S_C_ERROR",
    0x10: "S_C_MESSAGE",
    0x12: "S_C_GAME_PING_LIST",
    0x13: "S_C_READY_LIST",
    0x14: "C_S_PREJOINROOM",
    0x15: "S_C_PREJOINROOM",
    0x17: "S_C_ROOM_PONG",
    0x29: "S_C_REPORT_BOT_INFO",
}

# PacketHeader: <H B B I Q H H 16s  (总计 36 字节)
HEADER_FMT = "<HBBIQHH16s"
HEADER_SIZE = struct.calcsize(HEADER_FMT)
assert HEADER_SIZE == 36

# SCMessagePacket: <I B B Q 64s  (78 字节，roomId 首字段)
SC_MSG_FMT = "<IBBQ64s"
# SCRegisterPacket: <I B  (5 字节)
SC_REG_FMT = "<IB"
# SCPreJoinRoomPacket: <I 32s 32s B B I  (74 字节，roomId 首字段)
SC_PREJOIN_FMT = "<I32s32sBBI"


def pad_bytes(text: str, size: int) -> bytes:
    raw = text.encode("utf-8")[: size - 1] if size > 0 else b""
    return raw + b"\x00" * (size - len(raw))


def cstr(raw: bytes) -> str:
    return raw.split(b"\x00", 1)[0].decode("utf-8", errors="replace")


def calculate_standard_crc16(data: bytes) -> int:
    """与 War3Bot/src/calculate.cpp::calculateStandardCRC16 完全一致的 CRC-16/CCITT-FALSE"""
    crc = 0xFFFF
    for byte in data:
        x = ((crc >> 8) ^ byte) & 0xFF
        x ^= (x >> 4)
        crc = ((crc << 8) ^ (x << 12) ^ (x << 5) ^ x) & 0xFFFF
    return crc


def build_control_packet(
    cmd: int,
    payload: bytes,
    secret: bytes,
    session_id: int = 0,
    seq: int = 1,
) -> bytes:
    """
    构造符合 NetManager::processPacket (netmanager.cpp:1025-1060) 校验顺序的数据包：
      1. checksum = 0, signature = 0x00*16
      2. signature = SHA256(header_with_zeros + payload + secret)[:16]
      3. checksum  = CRC16(header_with_signature_and_zero_crc + payload)
    """
    zero_sig = b"\x00" * 16
    hdr_zero = struct.pack(
        HEADER_FMT,
        PROTOCOL_MAGIC,
        PROTOCOL_VERSION,
        cmd,
        session_id,
        seq,
        len(payload),
        0,
        zero_sig,
    )
    sig = hashlib.sha256(hdr_zero + payload + secret).digest()[:16]
    hdr_signed = struct.pack(
        HEADER_FMT,
        PROTOCOL_MAGIC,
        PROTOCOL_VERSION,
        cmd,
        session_id,
        seq,
        len(payload),
        0,
        sig,
    )
    crc = calculate_standard_crc16(hdr_signed + payload)
    hdr_final = struct.pack(
        HEADER_FMT,
        PROTOCOL_MAGIC,
        PROTOCOL_VERSION,
        cmd,
        session_id,
        seq,
        len(payload),
        crc,
        sig,
    )
    return hdr_final + payload


class FakeControlClient:
    def __init__(self, host: str, port: int, secret: str, user_name: str, client_id: str, hw_id: str = ""):
        self.host = host
        self.port = port
        self.secret = secret.encode("utf-8")
        self.user_name = user_name
        self.client_id = client_id
        self.hw_id = hw_id or f"FAKE-HW-{uuid.uuid4().hex[:16]}"
        self.sock: socket.socket | None = None
        self.session_id = 0
        self.seq = 0
        self._stop = threading.Event()
        self._hb_enabled = threading.Event()
        self._hb_enabled.set()
        self._lock = threading.Lock()
        self._room_id_lock = threading.Lock()
        self.learned_room_id = 0
        self._recv_thread: threading.Thread | None = None
        self._hb_thread: threading.Thread | None = None

    def get_learned_room_id(self) -> int:
        with self._room_id_lock:
            return self.learned_room_id

    def _learn_room_id(self, room_id: int, source: str):
        if room_id == 0:
            return
        with self._room_id_lock:
            changed = (self.learned_room_id != room_id)
            self.learned_room_id = room_id
        if changed:
            print(f"[STATE] learned_room_id=0x{room_id:08X} ({source})")

    def connect(self, enable_heartbeat: bool = True):
        self.sock = socket.create_connection((self.host, self.port), timeout=5.0)
        self.sock.settimeout(1.0)
        if not enable_heartbeat:
            self._hb_enabled.clear()
        print(f"[CTRL] 已连接 {self.host}:{self.port} | user={self.user_name} | cid={self.client_id}")

        self._recv_thread = threading.Thread(target=self._recv_loop, daemon=True)
        self._recv_thread.start()

        self._hb_thread = threading.Thread(target=self._heartbeat_loop, daemon=True)
        self._hb_thread.start()

    def close(self):
        self._stop.set()
        if self.sock:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def set_heartbeat(self, enabled: bool):
        if enabled:
            self._hb_enabled.set()
            print("[HB] 心跳已开启")
        else:
            self._hb_enabled.clear()
            print("[HB] 心跳已停止（可用于触发 War3Bot 60s 客户端过期回收）")

    def _send(self, cmd: int, payload: bytes):
        with self._lock:
            if not self.sock:
                raise RuntimeError("控制连接未建立")
            self.seq += 1
            pkt = build_control_packet(cmd, payload, self.secret, self.session_id, self.seq)
            self.sock.sendall(pkt)

    def register(self, local_ip: str = "127.0.0.1", local_port: int = 6112):
        # CSRegisterPacket: char[40] cid, char[65] hwid, char[32] user, char[16] localIp,
        #                   char[16] publicIp, uint16 localPort, uint16 publicPort, uint8 natType
        payload = struct.pack(
            "<40s65s32s16s16sHHB",
            pad_bytes(self.client_id, 40),
            pad_bytes(self.hw_id, 65),
            pad_bytes(self.user_name, 32),
            pad_bytes(local_ip, 16),
            pad_bytes(local_ip, 16),
            local_port,
            local_port,
            0,
        )
        self._send(PKT_C_S_REGISTER, payload)
        print(f"[SEND] C_S_REGISTER user={self.user_name} cid={self.client_id}")

    def send_command(self, command: str, text: str = "", room_name: str = "", flag: int = 0, room_id: int | None = 0):
        # CSCommandPacket: uint32 roomId, char[40] cid, char[32] user, char[32] room, char[16] cmd, char[200] text, uint8 flag (325 字节)
        # room_id is None 时发 321 字节短包（无 roomId，用于验证 Bot 按长度不足丢弃）
        body = struct.pack(
            "<40s32s32s16s200sB",
            pad_bytes(self.client_id, 40),
            pad_bytes(self.user_name, 32),
            pad_bytes(room_name, 32),
            pad_bytes(command, 16),
            pad_bytes(text, 200),
            flag,
        )
        payload = body if room_id is None else struct.pack("<I", room_id & 0xFFFFFFFF) + body
        self._send(PKT_C_S_COMMAND, payload)
        rid_str = f"0x{room_id:08X}" if room_id is not None else "<short-321B>"
        print(f"[SEND] C_S_COMMAND cmd={command!r} text={text!r} room={room_name!r} flag={flag} roomId={rid_str}")

    def pre_join_room(self, room_name: str, host_name: str, password: str = "", join_source: int = 1):
        # CSPreJoinRoomPacket: uint8 joinSource, char[32] user, char[32] room, char[32] host, char[64] cid, char[16] pwd
        payload = struct.pack(
            "<B32s32s32s64s16s",
            join_source,
            pad_bytes(self.user_name, 32),
            pad_bytes(room_name, 32),
            pad_bytes(host_name, 32),
            pad_bytes(self.client_id, 64),
            pad_bytes(password, 16),
        )
        self._send(PKT_C_S_PREJOINROOM, payload)
        print(f"[SEND] C_S_PREJOINROOM room={room_name!r} host={host_name!r} pwd={'***' if password else ''}")

    def _heartbeat_loop(self):
        while not self._stop.is_set():
            self._stop.wait(10.0)
            if self._stop.is_set():
                break
            if self._hb_enabled.is_set() and self.session_id != 0:
                try:
                    self._send(PKT_C_S_HEARTBEAT, b"")
                except OSError:
                    break

    def _recv_loop(self):
        buf = bytearray()
        while not self._stop.is_set() and self.sock:
            try:
                chunk = self.sock.recv(4096)
                if not chunk:
                    print("[CTRL] 服务端已关闭连接")
                    self._stop.set()
                    break
                buf.extend(chunk)
                while len(buf) >= HEADER_SIZE:
                    magic, ver, cmd, sid, seq, plen, crc, sig = struct.unpack_from(HEADER_FMT, buf, 0)
                    if magic != PROTOCOL_MAGIC:
                        del buf[0]
                        continue
                    total = HEADER_SIZE + plen
                    if len(buf) < total:
                        break
                    payload = bytes(buf[HEADER_SIZE:total])
                    del buf[:total]
                    self._handle_packet(cmd, sid, seq, payload)
            except socket.timeout:
                continue
            except OSError:
                break

    def _handle_packet(self, cmd: int, sid: int, seq: int, payload: bytes):
        name = PKT_NAMES.get(cmd, f"0x{cmd:02X}")
        if cmd == PKT_S_C_REGISTER and len(payload) >= struct.calcsize(SC_REG_FMT):
            new_sid, status = struct.unpack_from(SC_REG_FMT, payload, 0)
            self.session_id = new_sid
            print(f"[RECV] {name} sessionId={new_sid} status={status}")
        elif cmd in (PKT_S_C_MESSAGE, PKT_S_C_ERROR) and len(payload) >= struct.calcsize(SC_MSG_FMT):
            room_id, msg_type, code, data, tag_raw = struct.unpack_from(SC_MSG_FMT, payload, 0)
            print(f"[RECV] {name} type={msg_type} code={code} data={data} tag={cstr(tag_raw)!r} roomId=0x{room_id:08X}")
            # MSG_HOST_CREATED_GAME(1), MSG_HOST_JOINED_GAME(2), MSG_ROOM_HOST_CHANGE(10)
            if cmd == PKT_S_C_MESSAGE and room_id != 0 and msg_type == 16 and code in (1, 2, 10):
                self._learn_room_id(room_id, f"S_C_MESSAGE code={code}")
        elif cmd == PKT_S_C_PREJOINROOM and len(payload) >= struct.calcsize(SC_PREJOIN_FMT):
            room_id, u, h, status, err, crc = struct.unpack_from(SC_PREJOIN_FMT, payload, 0)
            print(
                f"[RECV] {name} user={cstr(u)!r} host={cstr(h)!r} "
                f"status={status} errorCode={err} mapCRC=0x{crc:08X} roomId=0x{room_id:08X}"
            )
            if status == 1 and room_id != 0:
                self._learn_room_id(room_id, "S_C_PREJOINROOM")
        elif cmd == PKT_S_C_COMMAND and len(payload) >= 292:
            room_id, c_cid, c_user, c_cmd, c_text = struct.unpack_from("<I40s32s16s200s", payload, 0)
            cmd_str = cstr(c_cmd)
            print(
                f"[RECV] {name} cmd={cmd_str!r} text={cstr(c_text)!r} "
                f"cid={cstr(c_cid)!r} roomId=0x{room_id:08X}"
            )
            if room_id != 0 and cmd_str.upper() == "ENTER_ROOM":
                self._learn_room_id(room_id, "S_C_COMMAND ENTER_ROOM")
        elif cmd == PKT_S_C_REPORT_BOT_INFO and len(payload) >= 232:
            room_id, r_name, h_name, u_name, addr, port, b_state, is_local, srv = struct.unpack_from(
                "<I32s32s32s64sHBB64s", payload, 0
            )
            if room_id != 0:
                print(
                    f"[RECV] {name} bot={cstr(u_name)!r} state={b_state} "
                    f"room={cstr(r_name)!r} host={cstr(h_name)!r} roomId=0x{room_id:08X}"
                )
        elif cmd == PKT_S_C_PONG:
            pass
        else:
            print(f"[RECV] {name} sid={sid} seq={seq} len={len(payload)}")


# --w3gs-log：W3GS 事件（槽位表 / 玩家信息 / 玩家离开）另外追加写到这个文件，测试脚本运行中就能读
W3GS_EVENT_LOG = ""
AUTO_GAME = False


def w3gs_event(line: str):
    print(line, flush=True)
    if W3GS_EVENT_LOG:
        try:
            with open(W3GS_EVENT_LOG, "a", encoding="utf-8") as f:
                f.write(f"{time.strftime('%H:%M:%S')}.{int(time.time() * 1000) % 1000:03d} {line}\n")
        except OSError:
            pass


class FakeW3GSClient:
    """最小化 W3GS 客户端：发送 REQJOIN (0xF7 0x1E)，之后后台线程持续读 Bot 发来的包并解码
    SLOTINFOJOIN(0x04) / REJECTJOIN(0x05) / PLAYERINFO(0x06) / PLAYERLEFT(0x07) / SLOTINFO(0x09)，
    让测试看到真实魔兽客户端会收到的槽位与玩家名（参考 War3Bot/test/tcp.py、client_w3gs.cpp）"""

    def __init__(self, host: str, port: int, player_name: str, host_counter: int = 1, auto_game: bool = False):
        self.auto_game = auto_game   # 回 MAPCHECK（声称有图）、倒计时结束后报加载完成，用于跟真实 war3 一起进游戏
        self.host = host
        self.port = port
        self.player_name = player_name
        self.host_counter = host_counter
        self.sock: socket.socket | None = None
        self.reader: threading.Thread | None = None
        self.names: dict[int, str] = {}
        self.my_pid = 0

    def connect_and_join(self):
        self.sock = socket.create_connection((self.host, self.port), timeout=5.0)
        self.sock.settimeout(1.0)

        name_bytes = self.player_name.encode("utf-8") + b"\x00"
        # 与 War3Bot client.cpp W3GS_REQJOIN 解析一致：
        # HostCounter(4) EntryKey(4) Unknown8(1) ListenPort(2) PeerKey(4) Name\0 Unknown32(4) InternalPort(2) InternalIP(4)
        body = (
            struct.pack("<IIBHI", self.host_counter, 0, 0, 6112, 0)
            + name_bytes
            + struct.pack("<IH", 0, 6112)
            + socket.inet_aton("127.0.0.1")
        )
        total_len = 4 + len(body)
        pkt = struct.pack("<BBH", 0xF7, 0x1E, total_len) + body
        self.sock.sendall(pkt)
        print(f"[W3GS] 已发送 REQJOIN -> {self.host}:{self.port} player={self.player_name!r} len={total_len}")
        self.reader = threading.Thread(target=self._read_loop, args=(self.sock,), daemon=True)
        self.reader.start()

    @staticmethod
    def _parse_slots(data: bytes, off: int):
        """槽位块：数量(1) + 每槽 9 字节 pid,download,status,computer,team,color,race,ctype,handicap"""
        n = data[off]
        slots = []
        for i in range(n):
            b = data[off + 1 + i * 9: off + 10 + i * 9]
            if len(b) < 9:
                break
            slots.append({"pid": b[0], "dl": b[1], "status": b[2], "computer": b[3], "team": b[4]})
        return slots

    def _slots_line(self, slots) -> str:
        names = {0: "open", 1: "closed", 2: "occupied"}
        parts = []
        for i, sl in enumerate(slots, 1):
            st = names.get(sl["status"], str(sl["status"]))
            if sl["status"] == 2 and sl["computer"]:
                st = "computer"
            who = self.names.get(sl["pid"], "") if sl["pid"] else ""
            parts.append(f"{i}={st}:{sl['pid']}" + (f":{who}" if who else ""))
        return " ".join(parts)

    def _handle(self, op: int, data: bytes):
        if op == 0x04 and len(data) >= 3:
            block = struct.unpack_from("<H", data, 0)[0]
            slots = self._parse_slots(data, 2)
            if len(data) > 2 + block:
                self.my_pid = data[2 + block]
                self.names[self.my_pid] = self.player_name
            print(f"[W3GS] 收到响应 opcode=0x04 len={len(data) + 4}", flush=True)
            w3gs_event(f"[W3GS] SLOTINFOJOIN mypid={self.my_pid}")
            w3gs_event(f"[W3GS] SLOTS {self._slots_line(slots)}")
        elif op == 0x05:
            reason = struct.unpack_from("<I", data, 0)[0] if len(data) >= 4 else -1
            print(f"[W3GS] 收到响应 opcode=0x05 len={len(data) + 4}", flush=True)
            w3gs_event(f"[W3GS] REJECTJOIN reason={reason}")
        elif op == 0x06 and len(data) >= 6:
            pid = data[4]
            end = data.index(b"\x00", 5) if b"\x00" in data[5:] else len(data)
            name = data[5:end].decode("utf-8", "replace")
            self.names[pid] = name
            w3gs_event(f"[W3GS] PLAYERINFO pid={pid} name={name}")
        elif op == 0x07 and len(data) >= 1:
            pid = data[0]
            reason = struct.unpack_from("<I", data, 1)[0] if len(data) >= 5 else -1
            name = self.names.pop(pid, "")
            w3gs_event(f"[W3GS] PLAYERLEFT pid={pid} name={name} reason=0x{reason:02X}")
        elif op == 0x09 and len(data) >= 3:
            w3gs_event(f"[W3GS] SLOTS {self._slots_line(self._parse_slots(data, 2))}")
        elif op == 0x3D and self.auto_game and len(data) >= 9:
            # MAPCHECK：未知(4) 路径\0 地图大小(4) ...；回 MAPSIZE(0x42) 未知=1 标志=1(有图) 大小
            end = data.index(b"\x00", 4)
            size = struct.unpack_from("<I", data, end + 1)[0]
            body = struct.pack("<IBI", 1, 1, size)
            self.sock.sendall(struct.pack("<BBH", 0xF7, 0x42, 4 + len(body)) + body)
            w3gs_event(f"[W3GS] MAPCHECK size={size} -> MAPSIZE 已有地图")
        elif op == 0x0A:
            w3gs_event("[W3GS] COUNTDOWN_START")
        elif op == 0x0B:
            w3gs_event("[W3GS] COUNTDOWN_END")
            if self.auto_game:
                self.sock.sendall(struct.pack("<BBH", 0xF7, 0x23, 4))
                w3gs_event("[W3GS] GAMELOADED_SELF 已发送")
        elif op == 0x0F and len(data) >= 3:
            # CHAT_FROM_HOST：接收者数(1) 接收者 pid... 发送者 pid(1) 标志(1) [0x11-0x14: 1 字节 | 0x20: 4 字节范围] 文本\0
            n = data[0]
            off = 1 + n
            from_pid, flag = data[off], data[off + 1]
            off += 2
            if 0x11 <= flag <= 0x14:
                w3gs_event(f"[W3GS] CHATCTL from={from_pid} flag=0x{flag:02X} value={data[off] if off < len(data) else -1}")
                return
            if flag == 0x20:
                off += 4
            raw = data[off:]
            end = raw.find(b"\x00")
            text = (raw if end < 0 else raw[:end]).decode("utf-8", "replace")
            who = self.names.get(from_pid, "")
            w3gs_event(f"[W3GS] CHAT from={from_pid}" + (f":{who}" if who else "") + f" flag=0x{flag:02X} text={text}")

    def _read_loop(self, sock: socket.socket):
        buf = b""
        while self.sock is sock:
            try:
                chunk = sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            if not chunk:
                w3gs_event("[W3GS] 连接被对方关闭")
                break
            buf += chunk
            while len(buf) >= 4:
                if buf[0] != 0xF7:
                    buf = buf[1:]
                    continue
                op, length = buf[1], struct.unpack_from("<H", buf, 2)[0]
                if length < 4 or len(buf) < length:
                    break
                try:
                    self._handle(op, buf[4:length])
                except (struct.error, IndexError, ValueError) as e:
                    print(f"[W3GS] 解析 0x{op:02X} 失败: {e}", flush=True)
                buf = buf[length:]

    def say(self, text: str, in_game: bool = False):
        """CHAT_TO_HOST (0x28)：接收者数 0（Bot 视为发给所有人）、发送者 pid、标志、文本\0。
        大厅标志 0x10；游戏内标志 0x20 + 4 字节范围（0 = 所有人）"""
        if not self.sock:
            print("[W3GS] 未连接，不能发言", flush=True)
            return
        head = struct.pack("<BBB", 0, self.my_pid, 0x20 if in_game else 0x10)
        if in_game:
            head += struct.pack("<I", 0)
        body = head + text.encode("utf-8") + b"\x00"
        self.sock.sendall(struct.pack("<BBH", 0xF7, 0x28, 4 + len(body)) + body)
        w3gs_event(f"[W3GS] SAY mypid={self.my_pid} flag=0x{0x20 if in_game else 0x10:02X} text={text}")

    def disconnect(self):
        if self.sock:
            sock = self.sock
            self.sock = None
            try:
                sock.close()
            except OSError:
                pass
            print("[W3GS] 已断开 W3GS 连接")


def resolve_secret(args_secret: str) -> str:
    secret = args_secret or os.environ.get("WAR3BOT_APP_SECRET", "")
    if not secret:
        print("错误：缺少协议签名密钥，请通过 --secret 或环境变量 WAR3BOT_APP_SECRET 传入。", file=sys.stderr)
        sys.exit(2)
    return secret


def check_local_host(host: str, allow_non_local: bool):
    if host not in ("127.0.0.1", "localhost", "::1") and not allow_non_local:
        print(
            f"安全拦截：目标地址 {host!r} 不是本地回环地址。本脚本仅用于本地测试，严禁连远程服务器。",
            file=sys.stderr,
        )
        sys.exit(2)


def run_interactive(ctrl: FakeControlClient):
    w3gs: FakeW3GSClient | None = None
    print(
        "\n交互命令：\n"
        "  cmd <command> [text]        发送 C_S_COMMAND（当前 roomName / roomId 可用 room / roomid 设置）\n"
        "  room <roomName>             设置后续命令携带的 roomName 字段（空表示不带）\n"
        "  roomid <auto|hex|int|none>  设置后续命令携带的 roomId（默认 auto 自动学习；none=发 321B 短包）\n"
        "  prejoin <room> <host> [pwd] 发送 C_S_PREJOINROOM\n"
        "  w3gs join <port> [counter]  发送 W3GS REQJOIN (0x1E) 到本地 Bot 端口\n"
        "  w3gs say <text>             在房间里发一句大厅聊天 (0x28)\n"
        "  w3gs saygame <text>         游戏内对所有人发言 (0x28 标志 0x20)\n"
        "  w3gs drop                   断开当前 W3GS 连接\n"
        "  hb on | hb off              开启/关闭控制连接心跳（测试 60s 超时回收）\n"
        "  quit                        退出\n"
    )
    current_room = ""
    room_id_mode = "auto"
    explicit_room_id: int | None = 0
    while True:
        try:
            # PowerShell 重定向 stdin 时首行会带 UTF-8 BOM，去掉后再解析
            line = input("fake_player> ").lstrip("\ufeff").strip()
        except (EOFError, KeyboardInterrupt):
            break
        if not line:
            continue
        parts = line.split()
        op = parts[0].lower()
        if op in ("quit", "exit"):
            break
        elif op == "room":
            current_room = line[len("room") :].strip()
            print(f"[STATE] current_room={current_room!r}")
        elif op == "roomid" and len(parts) >= 2:
            val = parts[1].lower()
            if val == "auto":
                room_id_mode = "auto"
                print(f"[STATE] current_room_id=auto (learned=0x{ctrl.get_learned_room_id():08X})")
            elif val in ("none", "legacy", "short"):
                room_id_mode = "short"
                explicit_room_id = None
                print("[STATE] current_room_id=None (321B 短包)")
            else:
                room_id_mode = "fixed"
                explicit_room_id = int(val, 0)
                print(f"[STATE] current_room_id=0x{explicit_room_id:08X}")
        elif op == "cmd" and len(parts) >= 2:
            cmd_name = parts[1]
            cmd_text = line.split(None, 2)[2] if len(parts) >= 3 else ""
            if room_id_mode == "auto":
                rid: int | None = 0 if cmd_name.lower() == "/host" else ctrl.get_learned_room_id()
            elif room_id_mode == "short":
                rid = None
            else:
                rid = explicit_room_id
            ctrl.send_command(cmd_name, cmd_text, current_room, 0, rid)
        elif op == "prejoin" and len(shlex.split(line)) >= 3:
            parts = shlex.split(line)  # 房名带空格时用引号："[AP83] Room" Host
            pwd = parts[3] if len(parts) >= 4 else ""
            # --auto-game 时按「魔兽客户端」来源预加入（War3Bot JoinSource War3Client=2），Bot 直接算已连上 war3，开局不等它
            ctrl.pre_join_room(parts[1], parts[2], pwd, 2 if AUTO_GAME else 1)
        elif op == "hb" and len(parts) == 2:
            ctrl.set_heartbeat(parts[1].lower() == "on")
        elif op == "w3gs" and len(parts) >= 2:
            if parts[1] == "join" and len(parts) >= 3:
                if w3gs:
                    w3gs.disconnect()
                counter = int(parts[3]) if len(parts) >= 4 else 1
                w3gs = FakeW3GSClient(ctrl.host, int(parts[2]), ctrl.user_name, counter, auto_game=AUTO_GAME)
                w3gs.connect_and_join()
            elif parts[1] in ("say", "saygame") and len(parts) >= 3:
                if w3gs:
                    w3gs.say(line.split(None, 2)[2], in_game=(parts[1] == "saygame"))
                else:
                    print("[W3GS] 先 w3gs join", flush=True)
            elif parts[1] == "drop":
                if w3gs:
                    w3gs.disconnect()
                    w3gs = None
        else:
            print("未知指令，请输入 cmd / room / prejoin / w3gs / hb / quit")

    if w3gs:
        w3gs.disconnect()


def main():
    parser = argparse.ArgumentParser(description="War3Bot 本地第二客户端模拟工具")
    parser.add_argument("--host", default="127.0.0.1", help="War3Bot 地址（默认 127.0.0.1）")
    parser.add_argument("--port", type=int, default=6116, help="War3Bot 控制端口（默认 6116）")
    parser.add_argument("--secret", default="", help="协议签名密钥（也可通过环境变量 WAR3BOT_APP_SECRET 传入）")
    parser.add_argument("--user", required=True, help="玩家用户名")
    parser.add_argument("--client-id", default="", help="客户端 ID（默认自动生成）")
    parser.add_argument("--allow-non-local", action="store_true", help="显式允许非回环地址（默认禁止）")
    parser.add_argument("--auto-game", action="store_true", help="W3GS 回地图检查并在倒计时结束后报加载完成，能跟真实 war3 一起进游戏")
    parser.add_argument("--w3gs-log", default="", help="W3GS 事件（槽位表 / 玩家信息 / 离开）另外追加写到这个文件")

    sub = parser.add_subparsers(dest="mode", required=True)

    p_int = sub.add_parser("interactive", help="交互模式")
    p_int.add_argument("--no-heartbeat", action="store_true", help="启动时即关闭心跳")

    p_cmd = sub.add_parser("cmd", help="注册并发送单条 C_S_COMMAND")
    p_cmd.add_argument("--room", default="", help="包内附带的 roomName（可用于测试跨房伪造）")
    p_cmd.add_argument("--command", required=True, help="命令，如 /unhost /leave /roomset")
    p_cmd.add_argument("--text", default="", help="命令参数")
    p_cmd.add_argument("--flag", type=int, default=0, help="CommandFlag")
    p_cmd.add_argument("--room-id", default=None, help="roomId（支持十进制或 0x 十六进制；不传则为 0）")
    p_cmd.add_argument("--no-heartbeat", action="store_true", help="不发送心跳")
    p_cmd.add_argument("--wait", type=float, default=3.0, help="发送后等待接收响应的秒数")

    p_jl = sub.add_parser("join-and-leave", help="PreJoin + W3GS REQJOIN 进房并保持若干秒后断开")
    p_jl.add_argument("--room", required=True, help="目标房间名")
    p_jl.add_argument("--host-name", required=True, help="目标房主名")
    p_jl.add_argument("--password", default="", help="房间密码")
    p_jl.add_argument("--w3gs-port", type=int, required=True, help="Bot 监听的 W3GS TCP 端口")
    p_jl.add_argument("--host-counter", type=int, default=1, help="W3GS HostCounter")
    p_jl.add_argument("--hold", type=float, default=5.0, help="保持在房间内的秒数")
    p_jl.add_argument("--send-leave", action="store_true", help="断开前发送控制命令 /leave")

    args = parser.parse_args()
    global W3GS_EVENT_LOG, AUTO_GAME
    W3GS_EVENT_LOG = args.w3gs_log
    AUTO_GAME = args.auto_game
    check_local_host(args.host, args.allow_non_local)
    secret = resolve_secret(args.secret)
    cid = args.client_id or f"fake-{args.user}-{uuid.uuid4().hex[:8]}"

    ctrl = FakeControlClient(args.host, args.port, secret, args.user, cid)
    try:
        ctrl.connect(enable_heartbeat=not getattr(args, "no_heartbeat", False))
        ctrl.register()
        time.sleep(0.5)

        if args.mode == "interactive":
            run_interactive(ctrl)
        elif args.mode == "cmd":
            rid = int(args.room_id, 0) if args.room_id is not None else 0
            ctrl.send_command(args.command, args.text, args.room, args.flag, rid)
            time.sleep(args.wait)
        elif args.mode == "join-and-leave":
            ctrl.pre_join_room(args.room, args.host_name, args.password)
            time.sleep(0.5)
            w3gs = FakeW3GSClient(args.host, args.w3gs_port, args.user, args.host_counter)
            w3gs.connect_and_join()
            time.sleep(args.hold)
            if args.send_leave:
                ctrl.send_command("/leave", "", args.room, 0, ctrl.get_learned_room_id())
                time.sleep(0.5)
            w3gs.disconnect()
            time.sleep(1.0)
    finally:
        ctrl.close()


if __name__ == "__main__":
    main()
