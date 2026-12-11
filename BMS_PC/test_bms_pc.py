"""Run from this directory with python -m unittest -v. No ports required."""
import csv
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import importlib.util
from contextlib import redirect_stdout
import io
import socket
import threading

from bms_pc import Bench, CASES, expected, main, suite
from records import Report, decode, replay


def sample(**updates):
    data = dict(ms=500, state=2, flags=0, closed=0, fan=0, balance=0, tec=0, rec=0,
                can=0, mv=[3400, 3400, 3400, 3400])
    return dict(data, **updates)


class Port:
    def __init__(self):
        self.input = bytearray()
        self.writes = []
        self.on_command = lambda command: None

    @property
    def in_waiting(self):
        return len(self.input)

    def read(self, size):
        out = bytes(self.input[:size])
        del self.input[:size]
        return out

    def write(self, wire):
        self.writes.append(wire)
        self.on_command(wire.decode("ascii").removesuffix("\n"))
        return len(wire)


class ToolTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.report = Report(self.root, "UART giả lập")
        self.addCleanup(self.report.file.close)
        self.now = 0
        self.next_sample = 0
        self.frame = sample()
        self.bmu, self.cmu = Port(), Port()
        self.bench = Bench(self.bmu, self.cmu, self.report, lambda: self.now, self.advance)
        self.bmu.on_command = self.bmu_command
        self.cmu.on_command = self.cmu_command

    def advance(self, delay):
        self.now += delay
        if self.now >= self.next_sample:
            self.frame["ms"] = int(self.now * 1000)
            self.bmu.input.extend(json.dumps(self.frame).encode() + b"\r\n")
            self.next_sample = self.now + 0.5

    def bmu_command(self, cmd):
        if cmd == "RESET":
            self.frame = sample()
        elif cmd == "START":
            self.frame = sample(state=4, closed=1)

    def cmu_command(self, cmd):
        self.cmu.input.extend(b"OK\r\n")
        fixture = {"charge": (1, 4300), "discharge": (2, 2700), "hot": (4, 3400),
                   "missing": (16, 3400), "crc": (80, 3400), "replay": (80, 3400),
                   "invalid": (10, 1000), "short": (16, 3400), "sensor": (8, 3400),
                   "alarm": (8, 3400), "listen": (16, 3400)}
        if cmd in fixture:
            flags, c2 = fixture[cmd]
            self.frame = sample(state=6, flags=flags, closed=0, fan=100, mv=[3400,c2,3400,3400])
            if cmd == "listen":
                self.frame.update(can=1, tec=128)
        elif cmd == "humid":
            self.frame = sample(state=5, flags=128, fan=50, closed=1)
        else:
            self.frame = sample()

    def test_dual_uart_suite_and_cleanup(self):
        suite(self.bench, CASES, 2)
        self.bench.restore()
        self.assertEqual(self.report.counts["PASS"], 2 * len(CASES))
        self.assertNotIn("FAIL", self.report.counts)
        self.assertEqual(self.bmu.writes.count(b"START\n"), 2 * len(CASES))
        self.assertEqual(self.cmu.writes[-1], b"adc\n")
        self.assertFalse(self.bench.changed)

    def test_passive_requires_error_state_and_tec(self):
        row = sample(state=6, flags=16, closed=0, tec=128)
        self.assertFalse(expected("listen", row))
        row.update(can=1, tec=127)
        self.assertFalse(expected("listen", row))
        row.update(tec=128)
        self.assertTrue(expected("listen", row))

    def test_contact_must_open(self):
        self.assertFalse(expected("crc", sample(state=6, closed=1, flags=64)))

    def test_baseline_cannot_pass_with_old_fault(self):
        self.bmu.on_command = lambda cmd: None
        self.cmu.on_command = lambda cmd: self.cmu.input.extend(b"OK\n")
        self.frame = sample(state=6, flags=8)
        suite(self.bench, ["alarm"], 1)
        self.assertEqual(self.report.counts["FAIL"], 1)
        self.assertNotIn(b"alarm\n", self.cmu.writes)

    def test_timeout_is_recorded_without_matching_telemetry(self):
        def no_fault(cmd):
            if cmd == "crc":
                self.cmu.input.extend(b"OK\n")
            else:
                self.cmu_command(cmd)
        self.cmu.on_command = no_fault
        suite(self.bench, ["crc"], 1)
        self.assertEqual(self.report.counts["FAIL"], 1)

    def test_cmu_err_rejected(self):
        self.cmu.on_command = lambda cmd: self.cmu.input.extend(b"ERR\n")
        with self.assertRaisesRegex(ValueError, "CMU"):
            self.bench.mode("hot")

    def test_missing_ack_and_best_effort_adc(self):
        self.cmu.on_command = lambda cmd: None
        suite(self.bench, ["crc", "sensor"], 2)
        self.assertEqual(self.cmu.writes, [b"balanced\n"])
        self.assertEqual(self.report.counts["FAIL"], 1)
        with self.assertRaisesRegex(OSError, "adc"):
            self.bench.restore()
        self.assertEqual(self.cmu.writes[-1], b"adc\n")
        self.assertEqual(self.report.counts["SKIP"], 3)

    def test_cleanup_with_disconnected_bmu(self):
        class Disconnected:
            def read(self, size):
                raise OSError("Disconnected")
        self.bench.mode("hot")
        self.bench.ports["BMU"] = Disconnected()
        self.bench.restore()
        self.assertEqual(self.cmu.writes[-1], b"adc\n")
        self.assertFalse(self.bench.changed)

    def test_partial_and_invalid_live_frames(self):
        raw = json.dumps(sample()).encode()
        self.bmu.input.extend(b'garbage\n' + raw[:14])
        self.assertEqual(self.bench.poll(), [])
        self.bmu.input.extend(raw[14:] + b'\r\n')
        self.assertEqual(self.bench.poll(), [("BMU", sample())])
        self.assertEqual(self.report.counts["WARN"], 1)

    def test_monitor_only_leaves_cmu_alone(self):
        self.bench.restore()
        self.assertFalse(self.cmu.writes)

    def test_schema_rejects_missing_and_out_of_range(self):
        for patch in [dict(mv=[3400]), dict(state=7), dict(tec=256), dict(closed=True), dict(flags=-1)]:
            with self.subTest(patch=patch), self.assertRaises(ValueError):
                decode(json.dumps(sample(**patch)))
        with self.assertRaises(ValueError):
            decode("{}")

    def test_replay_archive_wrap_and_html_escape(self):
        path = self.root/"archive.log"
        wire = json.dumps(sample()).replace('"closed"', '"cl\nosed"')
        path.write_text("PASS 1 example\n" + wire + "\nFAIL example <test>\n", encoding="utf-16")
        replay(path, self.report)
        self.report.close()
        self.assertEqual(self.report.counts, {"SAMPLE": 1, "PASS": 1, "FAIL": 1})
        html = (self.report.folder/"report.html").read_text(encoding="utf-8")
        self.assertIn("&lt;test&gt;", html)
        self.assertNotIn("<test>", html)
        with (self.report.folder/"events.csv").open(encoding="utf-8-sig", newline="") as f:
            rows = list(csv.DictReader(f))
        self.assertEqual(rows[0]["pc_utc"], "")
        self.assertEqual(rows[0]["c4_mv"], "3400")
        self.assertEqual(rows[0]["state"], "STANDBY")

    def test_native_csv_replay_preserves_timestamps_and_fail(self):
        self.report.emit("BMU", "SAMPLE", json.dumps(sample()), sample(), "2026-12-10T00:00:00Z")
        self.report.emit("PC", "FAIL", "timeout")
        self.report.close()
        other = Report(self.root, "replay")
        try:
            replay(self.report.folder/"events.csv", other)
        finally:
            other.close()
        self.assertEqual((other.folder/"events.csv").read_bytes(), (self.report.folder/"events.csv").read_bytes())

    def test_truncated_record_does_not_consume_next(self):
        path = self.root/"broken.log"
        path.write_text('PASS a\n{"m\nPASS b\n' + json.dumps(sample()) + "\nPASS c\n", encoding="utf-8")
        replay(path, self.report)
        self.assertEqual(self.report.counts, {"ERROR": 2, "SAMPLE": 1, "PASS": 1})

    def test_sample_without_verdict(self):
        path = self.root/"uart.jsonl"
        path.write_text(json.dumps(sample()) + "\n", encoding="utf-8")
        replay(path, self.report)
        self.assertEqual(self.report.counts, {"SAMPLE": 1})

    def test_separate_directory_per_session(self):
        other = Report(self.root, "second")
        other.close()
        self.assertNotEqual(self.report.folder, other.folder)

    @unittest.skipUnless(importlib.util.find_spec("serial"), "optional pyserial transport test")
    def test_cli_with_two_virtual_serial_endpoints(self):
        import serial
        # Only this test redirects COM names to local OS sockets. Exercise pyserial
        # and the actual CLI, using one device worker per port and real deadlines.
        servers = {}
        stop = threading.Event()
        for name in ("BMU", "CMU"):
            server = socket.socket()
            server.bind(("127.0.0.1", 0))
            server.listen(1)
            server.settimeout(3)
            self.addCleanup(server.close)
            servers[name] = server
        frame = [sample()]
        commands = []
        def device(name):
            with servers[name].accept()[0] as conn:
                conn.settimeout(0.08)
                pending = b""
                while not stop.is_set():
                    try:
                        chunk = conn.recv(128)
                        if not chunk:
                            return
                        pending += chunk
                    except socket.timeout:
                        pass
                    except ConnectionError:
                        return
                    while b"\n" in pending:
                        line, pending = pending.split(b"\n", 1)
                        cmd = line.decode()
                        commands.append((name, cmd))
                        if name == "CMU":
                            if cmd == "alarm":
                                frame[0] = sample(state=6, flags=8, fan=100)
                            conn.sendall(b"OK\r\n")
                        elif cmd == "START":
                            frame[0] = sample(state=4, closed=1)
                    if name == "BMU":
                        conn.sendall(json.dumps(frame[0]).encode() + b"\r\n")
        def open_virtual(name, baudrate, **kw):
            return serial.serial_for_url("socket://127.0.0.1:" + str(servers[name].getsockname()[1]),
                                         baudrate, **kw)
        threads = [threading.Thread(target=device, args=(name,), daemon=True) for name in servers]
        for thread in threads:
            thread.start()
        output = self.root / "virtual"
        output_text = io.StringIO()
        try:
            with patch.object(serial, "Serial", open_virtual), redirect_stdout(output_text):
                result = main(["suite", "--bmu", "BMU", "--cmu", "CMU", "--cases", "alarm", "--out", str(output)])
        finally:
            stop.set()
            for thread in threads:
                thread.join(3)
        self.assertEqual(result, 0, output_text.getvalue()[-1500:])
        self.assertEqual(commands, [("CMU","balanced"), ("BMU","RESET"), ("BMU","START"),
                                    ("CMU","alarm"), ("CMU","adc")])
        with next(output.glob("*/events.csv")).open(encoding="utf-8-sig", newline="") as f:
            rows = list(csv.DictReader(f))
        self.assertTrue(any(r["case"] == "1 alarm" and r["event"] == "PASS" for r in rows))


if __name__ == "__main__":
    unittest.main()
