import csv
import json
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import patch

from test_bms_pc import Port, sample

try:
    import serial
    from serial.tools.list_ports_common import ListPortInfo
    import tkinter as tk
    from bms_gui import BMU_ONLY, Monitor
except ImportError:
    tk = None


class GuiPort(Port):
    def __init__(self):
        super().__init__()
        self.closed = False

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.closed = True


@unittest.skipUnless(tk, "GUI requires Tkinter and pyserial")
class GuiTests(unittest.TestCase):
    def setUp(self):
        try:
            self.root = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.root.withdraw()
        out = tempfile.TemporaryDirectory()
        self.addCleanup(out.cleanup)
        ports = [ListPortInfo("B"), ListPortInfo("C")]
        ports[0].description, ports[1].description = "OpenSDA", "CP2102"
        with patch("serial.tools.list_ports.comports", return_value=ports[:1]):
            self.ui = Monitor(self.root, Path(out.name))
        self.addCleanup(self.ui.close)
        self.bmu, self.cmu = GuiPort(), GuiPort()
        self.bmu.input.extend(json.dumps(sample()).encode() + b"\r\n")
        self.cmu.on_command = lambda _: self.cmu.input.extend(b"OK\r\n")
        self.ports = ports

    def wait(self, predicate):
        end = time.monotonic() + 4
        while time.monotonic() < end:
            self.root.update()
            if predicate():
                return
            time.sleep(0.01)
        self.fail(f"GUI timeout: {self.ui.status.get()}")

    def test_bmu_only_status_and_report(self):
        with patch.object(serial, "Serial", return_value=self.bmu) as opening:
            self.assertEqual(self.ui.cmu.get(), BMU_ONLY)
            self.ui.connect_button.invoke()
            self.wait(lambda: self.ui.cells[0].get() == "3.400 V")
            self.assertIn("disabled", self.ui.send_button.state())
            self.ui.bmu_buttons[0].invoke()
            self.wait(lambda: self.bmu.writes == [b"STATUS\n"])
            self.ui.connect_button.invoke()
            self.wait(lambda: self.ui.stop is None)
        opening.assert_called_once_with("B", 115200, timeout=0, write_timeout=1)
        self.assertTrue(self.bmu.closed)
        self.assertTrue((self.ui.folder / "report.html").is_file())

    def test_rescan_dual_port_and_restore_on_disconnect(self):
        with patch("serial.tools.list_ports.comports", return_value=self.ports):
            self.ui.refresh_button.invoke()
        with patch.object(serial, "Serial", side_effect=[self.bmu, self.cmu]):
            self.ui.connect_button.invoke()
            self.wait(lambda: self.ui.cells[0].get() == "3.400 V")
            self.ui.mode.set("balanced")
            self.ui.send_button.invoke()
            self.wait(lambda: "disabled" not in self.ui.send_button.state())
            self.ui.connect_button.invoke()
            self.wait(lambda: self.ui.stop is None)
        self.assertTrue(self.bmu.closed and self.cmu.closed)
        self.assertEqual(self.cmu.writes, [b"balanced\n", b"adc\n"])
        with (self.ui.folder / "events.csv").open(encoding="utf-8-sig", newline="") as events:
            acks = [row["case"] for row in csv.DictReader(events) if row["event"] == "RX"]
        self.assertEqual(acks, ["balanced", "cleanup"])

    def test_failed_second_port_releases_first_port(self):
        with patch("serial.tools.list_ports.comports", return_value=self.ports):
            self.ui.refresh()
        with patch.object(serial, "Serial", side_effect=[self.bmu, OSError("port busy")]):
            self.ui.connect_button.invoke()
            self.wait(lambda: self.ui.stop is None)
        self.assertTrue(self.bmu.closed)
        self.assertIn("port busy", self.ui.status.get())
        self.assertNotIn("disabled", self.ui.connect_button.state())
