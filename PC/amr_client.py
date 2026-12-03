#!/usr/bin/env python3
"""
amr_client.py — PC side (TCP client) for the STM32H747I-DISCO AMR link.

Frame:  AA 55 | MSG_ID | SEQ | LEN(u16 LE) | PAYLOAD | CRC16-CCITT-FALSE (LE, over ID..PAYLOAD)

Examples
  python amr_client.py --ip 192.168.1.10 ping -n 200
  python amr_client.py status
  python amr_client.py vel 0.3 0.0 --rate 20 --duration 5
  python amr_client.py telemetry --period 50 --duration 3
  python amr_client.py estop on|off
  python amr_client.py power --watch 2           # VDDA, +3V3, VEXT (battery), MCU temp

Library use
  from amr_client import AmrClient
  with AmrClient("192.168.1.10") as amr:
      amr.cmd_vel(0.2, 0.1)
      print(amr.get_status())

Only the standard library is needed (Python 3.8+).
"""
import argparse
import socket
import struct
import threading
import time
from collections import deque

SOF = b"\xAA\x55"
HDR_LEN, CRC_LEN, MAX_PAYLOAD = 6, 2, 256

PING, CMD_VEL, ESTOP, GET_STATUS, SET_TELEMETRY = 0x01, 0x10, 0x11, 0x20, 0x21
PONG, ACK, STATUS, TELEMETRY, NACK = 0x81, 0x90, 0xA0, 0xB0, 0xFF

ERR_NAMES = {0: "OK", 1: "BAD_LEN", 2: "UNKNOWN_MSG", 3: "ESTOP_ACTIVE", 4: "OUT_OF_RANGE"}
LINK_NAMES = {0: "down", 1: "autoneg", 2: "100M-FD", 3: "100M-HD", 4: "10M-FD", 5: "10M-HD", 255: "phy-error"}

# Must match amr_status_t in firmware/amr/Inc/amr_proto.h
STATUS_V1_FMT = "<IIIIffBBBB"                 # 28 bytes, protocol v1
STATUS_V2_FMT = STATUS_V1_FMT + "ffffB3x"     # 48 bytes, protocol v2 (+ power block)
STATUS_V1_FIELDS = ("uptime_ms", "rx_frames", "crc_errors", "tx_drops",
                    "v_cmd", "w_cmd", "estop", "comm_timeout", "link", "proto_ver")
STATUS_V2_FIELDS = STATUS_V1_FIELDS + ("vdda_v", "v3v3_v", "vext_v", "mcu_temp_c", "power_flags")

PWR_VALID, PWR_EXT_SATURATED, PWR_LOW, PWR_ADC_FAULT = 0x01, 0x02, 0x04, 0x08
PWR_FLAG_NAMES = {PWR_VALID: "valid", PWR_EXT_SATURATED: "vext-over-range",
                  PWR_LOW: "low-voltage", PWR_ADC_FAULT: "adc-fault"}


def crc16(data: bytes, crc: int = 0xFFFF) -> int:
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def build_frame(msg_id: int, seq: int, payload: bytes = b"") -> bytes:
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too long")
    body = struct.pack("<BBH", msg_id, seq & 0xFF, len(payload)) + payload
    return SOF + body + struct.pack("<H", crc16(body))


class FrameParser:
    """Byte-stream -> frames. Resyncs on garbage, drops bad CRC."""

    def __init__(self):
        self.buf = bytearray()
        self.crc_errors = 0

    def feed(self, data: bytes):
        self.buf += data
        out = []
        while True:
            i = self.buf.find(SOF)
            if i < 0:
                # keep a trailing 0xAA, it may be the start of the next SOF
                self.buf = self.buf[-1:] if self.buf[-1:] == b"\xAA" else bytearray()
                return out
            if i:
                del self.buf[:i]
            if len(self.buf) < HDR_LEN:
                return out
            msg_id, seq, ln = struct.unpack_from("<BBH", self.buf, 2)
            if ln > MAX_PAYLOAD:
                del self.buf[:1]
                continue
            total = HDR_LEN + ln + CRC_LEN
            if len(self.buf) < total:
                return out
            body = bytes(self.buf[2:HDR_LEN + ln])
            (crc_rx,) = struct.unpack_from("<H", self.buf, HDR_LEN + ln)
            if crc16(body) == crc_rx:
                out.append((msg_id, seq, body[4:]))
                del self.buf[:total]
            else:
                self.crc_errors += 1
                del self.buf[:1]


def power_flags_str(flags: int) -> str:
    names = [n for bit, n in PWR_FLAG_NAMES.items() if flags & bit]
    return ",".join(names) if names else "none"


def decode_status(payload: bytes) -> dict:
    """Decode STATUS/TELEMETRY. Accepts v2 (48 B, with power) and old v1 (28 B) firmware."""
    if len(payload) >= struct.calcsize(STATUS_V2_FMT):
        fmt, fields = STATUS_V2_FMT, STATUS_V2_FIELDS
    elif len(payload) >= struct.calcsize(STATUS_V1_FMT):
        fmt, fields = STATUS_V1_FMT, STATUS_V1_FIELDS
    else:
        raise ValueError(f"STATUS payload too short ({len(payload)} B)")
    d = dict(zip(fields, struct.unpack(fmt, payload[:struct.calcsize(fmt)])))
    d["link_str"] = LINK_NAMES.get(d["link"], str(d["link"]))
    if "power_flags" in d:
        d["power_valid"] = bool(d["power_flags"] & PWR_VALID)
        d["power_str"] = power_flags_str(d["power_flags"])
        for k in ("vdda_v", "v3v3_v", "vext_v", "mcu_temp_c"):
            d[k] = round(d[k], 4)
    return d


class AmrClient:
    def __init__(self, ip: str, port: int = 5000, timeout: float = 1.0):
        self.addr = (ip, port)
        self.timeout = timeout
        self.sock = None
        self.seq = 0
        self.parser = FrameParser()
        self.rx = deque()
        self.cv = threading.Condition()
        self.on_telemetry = None
        self._run = False

    # ---- connection ----
    def connect(self):
        if self.sock is not None:          # already connected (e.g. connect() + "with")
            return self
        self.sock = socket.create_connection(self.addr, timeout=3.0)
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.sock.settimeout(0.2)
        self._run = True
        threading.Thread(target=self._rx_loop, daemon=True).start()
        return self

    def close(self):
        self._run = False
        if self.sock:
            try:
                self.sock.close()
            finally:
                self.sock = None

    def __enter__(self):
        return self.connect()

    def __exit__(self, *exc):
        self.close()

    def _rx_loop(self):
        while self._run:
            try:
                data = self.sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            if not data:
                print("[amr] server closed the connection")
                break
            for msg in self.parser.feed(data):
                if msg[0] == TELEMETRY and self.on_telemetry:
                    self.on_telemetry(decode_status(msg[2]))
                    continue
                with self.cv:
                    self.rx.append(msg)
                    self.cv.notify_all()
        self._run = False

    # ---- request/response ----
    def _send(self, msg_id, payload=b""):
        seq = self.seq
        self.seq = (self.seq + 1) & 0xFF
        self.sock.sendall(build_frame(msg_id, seq, payload))
        return seq

    def _wait(self, want_ids, timeout=None):
        deadline = time.monotonic() + (timeout or self.timeout)
        with self.cv:
            while True:
                for i, m in enumerate(self.rx):
                    if m[0] in want_ids:
                        del self.rx[i]
                        return m
                left = deadline - time.monotonic()
                if left <= 0 or not self._run:
                    raise TimeoutError(f"no reply {[hex(x) for x in want_ids]}")
                self.cv.wait(left)

    def _expect_ack(self, req_id):
        mid, _, pl = self._wait((ACK, NACK))
        if pl[0] != req_id:
            raise RuntimeError(f"ack for 0x{pl[0]:02X}, expected 0x{req_id:02X}")
        if mid == NACK:
            raise RuntimeError(f"NACK: {ERR_NAMES.get(pl[1], pl[1])}")

    def ping(self, payload: bytes = b"amr") -> float:
        t0 = time.perf_counter()
        self._send(PING, payload)
        _, _, pl = self._wait((PONG,))
        if pl != payload:
            raise RuntimeError("PONG payload mismatch")
        return (time.perf_counter() - t0) * 1000.0

    def cmd_vel(self, v: float, w: float, wait_ack: bool = True):
        self._send(CMD_VEL, struct.pack("<ff", v, w))
        if wait_ack:
            self._expect_ack(CMD_VEL)

    def estop(self, engage: bool):
        self._send(ESTOP, bytes([1 if engage else 0]))
        self._expect_ack(ESTOP)

    def get_status(self) -> dict:
        self._send(GET_STATUS)
        _, _, pl = self._wait((STATUS,))
        return decode_status(pl)

    def set_telemetry(self, period_ms: int):
        self._send(SET_TELEMETRY, struct.pack("<H", period_ms))
        self._expect_ack(SET_TELEMETRY)


# ---------------------------------------------------------------- CLI
def _power_tail(s: dict) -> str:
    if not s.get("power_valid"):
        return "" if "power_flags" not in s else f" power=[{s['power_str']}]"
    return f" vext={s['vext_v']:.2f}V 3v3={s['v3v3_v']:.2f}V T={s['mcu_temp_c']:.1f}C"


def main():
    ap = argparse.ArgumentParser(description="AMR STM32H747 TCP client")
    ap.add_argument("--ip", default="192.168.1.10")
    ap.add_argument("--port", type=int, default=5000)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("ping"); p.add_argument("-n", type=int, default=100)
    sub.add_parser("status")
    p = sub.add_parser("vel"); p.add_argument("v", type=float); p.add_argument("w", type=float)
    p.add_argument("--rate", type=float, default=20.0); p.add_argument("--duration", type=float, default=3.0)
    p = sub.add_parser("telemetry"); p.add_argument("--period", type=int, default=100)
    p.add_argument("--duration", type=float, default=3.0)
    p = sub.add_parser("estop"); p.add_argument("state", choices=["on", "off"])
    p = sub.add_parser("power", help="supply voltages + MCU temperature")
    p.add_argument("--watch", type=float, default=0.0, metavar="SEC",
                   help="keep printing for SEC seconds (also keeps the heartbeat alive)")
    a = ap.parse_args()

    with AmrClient(a.ip, a.port) as amr:
        print(f"connected to {a.ip}:{a.port}")
        if a.cmd == "ping":
            rtts = []
            for i in range(a.n):
                rtts.append(amr.ping(struct.pack("<I", i)))
            rtts.sort()
            print(f"{a.n} pings  min {rtts[0]:.3f}  median {rtts[len(rtts)//2]:.3f}  "
                  f"p99 {rtts[int(len(rtts)*0.99)-1]:.3f}  max {rtts[-1]:.3f} ms")
        elif a.cmd == "status":
            for k, v in amr.get_status().items():
                print(f"  {k:13s} {v}")
        elif a.cmd == "vel":
            period = 1.0 / a.rate
            t_end = time.monotonic() + a.duration
            n = 0
            while time.monotonic() < t_end:          # streaming = heartbeat
                amr.cmd_vel(a.v, a.w)
                n += 1
                time.sleep(period)
            amr.cmd_vel(0.0, 0.0)
            print(f"sent {n} CMD_VEL @ {a.rate} Hz, then stop")
        elif a.cmd == "telemetry":
            amr.on_telemetry = lambda s: print(f"  t={s['uptime_ms']:>9} v={s['v_cmd']:+.2f} "
                                               f"w={s['w_cmd']:+.2f} link={s['link_str']} "
                                               f"timeout={s['comm_timeout']}" + _power_tail(s))
            amr.set_telemetry(a.period)
            t_end = time.monotonic() + a.duration
            while time.monotonic() < t_end:
                amr.ping()                           # keep heartbeat alive
                time.sleep(0.1)
            amr.set_telemetry(0)
        elif a.cmd == "estop":
            amr.estop(a.state == "on")
            print(f"e-stop {a.state}")
        elif a.cmd == "power":
            t_end = time.monotonic() + a.watch
            while True:
                s = amr.get_status()
                if "power_flags" not in s:
                    print("firmware is protocol v1: no power data (update the firmware)")
                    break
                print(f"  VDDA {s['vdda_v']:.3f} V   +3V3 {s['v3v3_v']:.3f} V   "
                      f"VEXT {s['vext_v']:.3f} V   MCU {s['mcu_temp_c']:.1f} C   [{s['power_str']}]")
                if time.monotonic() >= t_end:
                    break
                time.sleep(0.5)


if __name__ == "__main__":
    main()
