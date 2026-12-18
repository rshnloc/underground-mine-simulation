#!/usr/bin/env python3
"""Live HTTP & RFC 6455 WebSocket Integration Tests against running C++ mine_engine."""

import base64
import hashlib
import json
import os
import socket
import struct
import subprocess
import time
import unittest
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE_BIN = ROOT / "engine" / "mine_engine"
DATA_DIR = ROOT / "data"


def get_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class SimpleWsClient:
    """Minimal pure-Python RFC 6455 WebSocket test client."""

    def __init__(self, host: str, port: int, path: str = "/ws"):
        self.sock = socket.create_connection((host, port), timeout=5.0)
        key = base64.b64encode(os.urandom(16)).decode("ascii")
        req = (
            f"GET {path} HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        )
        self.sock.sendall(req.encode("ascii"))
        buf = b""
        while b"\r\n\r\n" not in buf:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("Closed during WS handshake")
            buf += chunk
        header = buf.split(b"\r\n\r\n", 1)[0].decode("ascii")
        assert "101 Switching Protocols" in header
        expected_accept = base64.b64encode(
            hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()
        ).decode("ascii")
        assert expected_accept in header
        self._leftover = buf.split(b"\r\n\r\n", 1)[1]

    def _recv_exact(self, n: int) -> bytes:
        out = bytearray()
        if self._leftover:
            take = min(n, len(self._leftover))
            out.extend(self._leftover[:take])
            self._leftover = self._leftover[take:]
        while len(out) < n:
            chunk = self.sock.recv(n - len(out))
            if not chunk:
                raise RuntimeError("Unexpected EOF")
            out.extend(chunk)
        return bytes(out)

    def recv_json(self) -> dict:
        while True:
            b1, b2 = self._recv_exact(2)
            opcode = b1 & 0x0F
            length = b2 & 0x7F
            if length == 126:
                length = struct.unpack("!H", self._recv_exact(2))[0]
            elif length == 127:
                length = struct.unpack("!Q", self._recv_exact(8))[0]
            payload = self._recv_exact(length)
            if opcode == 0x1:
                return json.loads(payload.decode("utf-8"))

    def send_json(self, obj: dict):
        data = json.dumps(obj).encode("utf-8")
        mask = os.urandom(4)
        hdr = bytearray([0x81])
        n = len(data)
        if n <= 125:
            hdr.append(0x80 | n)
        elif n <= 65535:
            hdr.append(0x80 | 126)
            hdr.extend(struct.pack("!H", n))
        else:
            hdr.append(0x80 | 127)
            hdr.extend(struct.pack("!Q", n))
        hdr.extend(mask)
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
        self.sock.sendall(bytes(hdr) + masked)

    def close(self):
        self.sock.close()


class TestLiveWebSocketAndRest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.port = get_free_port()
        cls.proc = subprocess.Popen(
            [str(ENGINE_BIN), "--data-dir", str(DATA_DIR), "--port", str(cls.port)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        # Wait until /api/health responds
        deadline = time.time() + 6.0
        while time.time() < deadline:
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{cls.port}/api/health", timeout=1.0) as r:
                    if r.status == 200:
                        break
            except Exception:
                time.sleep(0.15)
        else:
            cls.proc.kill()
            raise RuntimeError("mine_engine HTTP server did not start in time")

    @classmethod
    def tearDownClass(cls):
        cls.proc.terminate()
        cls.proc.wait(timeout=5)

    def test_rest_endpoints_and_csv_exports(self):
        with urllib.request.urlopen(f"http://127.0.0.1:{self.port}/api/geology/blocks") as r:
            geo = json.loads(r.read().decode())
        self.assertGreater(len(geo["blocks"]), 1000)

        with urllib.request.urlopen(f"http://127.0.0.1:{self.port}/api/export/production.csv") as r:
            csv_text = r.read().decode()
        self.assertIn("mined_ore_tonnes", csv_text)

        with urllib.request.urlopen(f"http://127.0.0.1:{self.port}/api/export/ventilation.csv") as r:
            vent_csv = r.read().decode()
        self.assertIn("airflow_m3s", vent_csv)

    def test_websocket_live_stream_blast_and_fault_replan(self):
        ws = SimpleWsClient("127.0.0.1", self.port, "/ws")
        try:
            init_state = ws.recv_json()
            self.assertEqual(init_state["type"], "state")
            self.assertIn("mine", init_state)
            self.assertIn("fleet", init_state)

            # Trigger manual blast at E_L2_ST1 -> check post-blast CO > 25 ppm & VENT_CLEAR
            ws.send_json({"action": "blast_heading", "edge_id": "E_L2_ST1"})
            saw_blast_vent_clear = False
            for _ in range(15):
                msg = ws.recv_json()
                if msg.get("type") == "state":
                    stope = next(e for e in msg["mine"]["edges"] if e["id"] == "E_L2_ST1")
                    if stope["co_ppm"] > 25.0 and not stope["vent_ok"]:
                        saw_blast_vent_clear = True
                        break
            self.assertTrue(saw_blast_vent_clear, "Blast did not spike CO and activate VENT_CLEAR interlock")

            # Inject failure on TRUCK-01 -> check FAILED state + replan + repair
            ws.send_json({"action": "fail_equipment", "id": "TRUCK-01", "reason": "Live WS test fault"})
            saw_fail = False
            for _ in range(15):
                msg = ws.recv_json()
                if msg.get("type") == "state":
                    t1 = next(f for f in msg["fleet"] if f["id"] == "TRUCK-01")
                    if t1["status"] == "FAILED":
                        saw_fail = True
                        break
            self.assertTrue(saw_fail)

            ws.send_json({"action": "repair_equipment", "id": "TRUCK-01"})
            saw_repair = False
            for _ in range(15):
                msg = ws.recv_json()
                if msg.get("type") == "state":
                    t1 = next(f for f in msg["fleet"] if f["id"] == "TRUCK-01")
                    if t1["status"] != "FAILED":
                        saw_repair = True
                        break
            self.assertTrue(saw_repair)
        finally:
            ws.close()


if __name__ == "__main__":
    unittest.main()
