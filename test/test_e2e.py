#!/usr/bin/env python3
"""End-to-end tests: pc/amr_client.py  <-TCP->  test/host_server (real firmware link + power code).

Run:  make -C test e2e      (or: python3 test/test_e2e.py -v after building host_server)
"""
import os
import socket
import struct
import subprocess
import sys
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "pc"))
import amr_client as ac  # noqa: E402

SERVER = os.path.join(HERE, "host_server")
BASE_PORT = int(os.environ.get("AMR_TEST_PORT", "55100"))


class Server:
    """Starts host_server with given simulated-board options; collects its log."""
    _next = BASE_PORT

    def __init__(self, *opts):
        Server._next += 1
        self.port = Server._next
        self.proc = subprocess.Popen([SERVER, "--port", str(self.port), *map(str, opts)],
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        deadline = time.time() + 5
        while time.time() < deadline:
            try:
                socket.create_connection(("127.0.0.1", self.port), timeout=0.2).close()
                break
            except OSError:
                time.sleep(0.05)
        else:
            self.stop()
            raise RuntimeError("host_server did not start:\n" + self.log())
        time.sleep(0.05)   # let the probe connection's disconnect be processed

    def client(self):
        """Unconnected client: use as  `with srv.client() as amr:`  or call .connect()."""
        return ac.AmrClient("127.0.0.1", self.port)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            self.proc.wait(timeout=3)

    def log(self):
        self.stop()
        out = self.proc.stdout.read()
        self.proc.stdout.close()
        return out


class LinkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.srv = Server()

    @classmethod
    def tearDownClass(cls):
        cls.srv.log()

    def setUp(self):
        self.amr = self.srv.client().connect()

    def tearDown(self):
        self.amr.close()
        time.sleep(0.05)

    def test_ping_200(self):
        for i in range(200):
            self.amr.ping(struct.pack("<I", i))

    def test_cmd_vel_ack_and_status(self):
        self.amr.cmd_vel(0.3, -0.2)
        st = self.amr.get_status()
        self.assertAlmostEqual(st["v_cmd"], 0.3, places=5)
        self.assertAlmostEqual(st["w_cmd"], -0.2, places=5)
        self.assertEqual(st["proto_ver"], 2)

    def test_out_of_range_and_nan_rejected(self):
        with self.assertRaisesRegex(RuntimeError, "OUT_OF_RANGE"):
            self.amr.cmd_vel(9.0, 0.0)
        with self.assertRaisesRegex(RuntimeError, "OUT_OF_RANGE"):
            self.amr.cmd_vel(float("nan"), 0.0)

    def test_estop_blocks_motion(self):
        self.amr.estop(True)
        with self.assertRaisesRegex(RuntimeError, "ESTOP_ACTIVE"):
            self.amr.cmd_vel(0.1, 0.0)
        self.assertEqual(self.amr.get_status()["estop"], 1)
        self.amr.estop(False)
        self.amr.cmd_vel(0.1, 0.0)

    def test_frame_split_across_segments_and_garbage(self):
        frame = ac.build_frame(ac.PING, 7, b"split")
        self.amr.sock.sendall(b"\x00\x13garbage\xAA" + frame[:3])
        time.sleep(0.05)
        self.amr.sock.sendall(frame[3:])
        mid, _, pl = self.amr._wait((ac.PONG,))
        self.assertEqual(pl, b"split")

    def test_bad_crc_counted(self):
        before = self.amr.get_status()["crc_errors"]
        bad = bytearray(ac.build_frame(ac.PING, 1, b"x"))
        bad[-1] ^= 0xFF
        self.amr.sock.sendall(bytes(bad))
        time.sleep(0.05)
        self.assertEqual(self.amr.get_status()["crc_errors"], before + 1)

    def test_heartbeat_timeout(self):
        # Any valid frame (GET_STATUS included) clears comm_timeout, so watch it
        # through telemetry while the PC stays silent.
        got = []
        self.amr.on_telemetry = got.append
        self.amr.cmd_vel(0.5, 0.0)
        self.amr.set_telemetry(50)
        time.sleep(0.8)                      # silent > AMR_CMD_TIMEOUT_MS (500)
        self.amr.set_telemetry(0)
        self.assertEqual(got[0]["v_cmd"], 0.5)
        tripped = [t for t in got if t["comm_timeout"]]
        self.assertTrue(tripped, "no telemetry frame showed comm_timeout=1")
        self.assertTrue(all(t["v_cmd"] == 0.0 for t in tripped))

    def test_telemetry_push_has_power(self):
        got = []
        self.amr.on_telemetry = got.append
        self.amr.set_telemetry(50)
        t_end = time.time() + 0.6
        while time.time() < t_end:
            self.amr.ping()
            time.sleep(0.05)
        self.amr.set_telemetry(0)
        self.assertGreaterEqual(len(got), 8)
        self.assertTrue(all(t["power_valid"] for t in got))
        self.assertTrue(all(abs(t["vext_v"] - 5.0) < 0.05 for t in got))


class PowerTests(unittest.TestCase):
    def check_status(self, srv, wait=0.0):
        time.sleep(wait)
        with srv.client() as amr:
            return amr.get_status()

    def test_nominal_5v(self):
        srv = Server("--vext", 5.0)
        try:
            st = self.check_status(srv)
        finally:
            srv.log()
        self.assertEqual(st["power_str"], "valid")
        self.assertAlmostEqual(st["vdda_v"], 3.30, delta=0.015)
        self.assertAlmostEqual(st["v3v3_v"], 3.30, delta=0.03)
        self.assertAlmostEqual(st["vext_v"], 5.00, delta=0.05)
        self.assertAlmostEqual(st["mcu_temp_c"], 35.0, delta=1.5)

    def test_vdda_drift_compensated(self):
        srv = Server("--vext", 4.75, "--vdda", 3.22)
        try:
            st = self.check_status(srv)
        finally:
            srv.log()
        self.assertAlmostEqual(st["vdda_v"], 3.22, delta=0.015)
        self.assertAlmostEqual(st["vext_v"], 4.75, delta=0.05)

    def test_over_range_flag(self):
        srv = Server("--vext", 7.5)
        try:
            st = self.check_status(srv)
        finally:
            srv.log()
        self.assertIn("vext-over-range", st["power_str"])

    def test_adc_fault(self):
        srv = Server("--adc-fail")           # ADC dies after the first good refresh
        try:
            st = self.check_status(srv, wait=0.3)   # > AMR_POWER_PERIOD_MS
        finally:
            srv.log()
        self.assertFalse(st["power_valid"])
        self.assertIn("adc-fault", st["power_str"])
        self.assertEqual(st["vext_v"], 0.0)

    def test_low_voltage_alarm_once(self):
        # host build has AMR_VEXT_LOW_V = 4.5 V; drain 5.0 V -> below 4.5 V in ~0.25 s
        srv = Server("--vext", 4.62, "--drain", 0.5)
        try:
            with srv.client() as amr:
                flags_seen = set()
                t_end = time.time() + 1.0
                while time.time() < t_end:
                    flags_seen.add(amr.get_status()["power_str"])
                    amr.ping()
                    time.sleep(0.05)
        finally:
            log = srv.log()
        self.assertIn("valid", flags_seen)
        self.assertIn("valid,low-voltage", flags_seen)
        self.assertEqual(log.count("LOW VOLTAGE"), 1, log)


if __name__ == "__main__":
    if not os.path.exists(SERVER):
        sys.exit("build first:  make -C test host_server")
    unittest.main()
