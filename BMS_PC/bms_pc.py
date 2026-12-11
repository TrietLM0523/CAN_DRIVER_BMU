"""BMS bench console, dual-UART test runner and offline report generator."""
import argparse
from contextlib import ExitStack, contextmanager
from pathlib import Path
import queue
import sys
import threading
import time

from records import Report, decode, replay


BMU_COMMANDS = ("STATUS", "START", "RESET")
CMU_COMMANDS = ("adc", "balanced", "charge", "discharge", "hot", "humid", "missing",
                "crc", "replay", "short", "alarm", "rtt", "invalid", "sensor", "listen")

# Required BMS flags in FAULT. Humidity has a separate WARNING criterion.
FAULT_FLAGS = {"charge": 1, "discharge": 2, "hot": 4, "missing": 16, "crc": 64,
               "replay": 64, "invalid": 8, "short": 16, "sensor": 8, "alarm": 8, "listen": 16}
CASES = (*FAULT_FLAGS, "humid")
HEAT_OR_DEW_WARNING = 4 | 128


def expected(case, data):
    if case == "humid":
        return (data["state"] == 5 and data["closed"] == 1 and bool(data["flags"] & 128)
                and data["fan"] >= 50)
    if data["state"] != 6 or data["closed"] or not data["flags"] & FAULT_FLAGS[case]:
        return False
    if case == "listen":
        return data["can"] == 1 and data["tec"] >= 128
    if case == "charge":
        return data["mv"][1] > 4250
    if case == "discharge":
        return data["mv"][1] < 2800
    if case == "invalid":
        return data["mv"][1] == 1000
    return case != "hot" or data["fan"] == 100


class Bench:
    def __init__(self, bmu, cmu, report, clock=time.monotonic, sleep=time.sleep):
        self.ports = {"BMU": bmu}
        if cmu is not None:
            self.ports["CMU"] = cmu
        self.buffers = {node: bytearray() for node in self.ports}
        self.clock, self.sleep, self.report = clock, sleep, report
        self.last_sample = clock()
        self.silent = False
        self.changed = False
        self.ack_pending = False

    def poll(self, nodes=("BMU", "CMU")):
        events = []
        for node in nodes:
            if node not in self.ports:
                continue
            port = self.ports[node]
            chunk = port.read(8192)  # Both ports use timeout=0.
            if not chunk:
                continue
            buf = self.buffers[node]
            buf.extend(chunk)
            while b'\n' in buf:
                end = buf.index(b'\n')
                line = bytes(buf[:end]).rstrip(b'\r').decode("ascii", errors="replace")
                del buf[:end + 1]
                if not line:
                    continue
                if node == "BMU":
                    try:
                        data = decode(line)
                    except ValueError as exc:
                        self.report.emit(node, "WARN", f"{exc} | {line}")
                        continue
                    self.last_sample = self.clock()
                    self.silent = False
                    self.report.emit(node, "SAMPLE", line, data)
                    events.append((node, data))
                else:
                    self.report.emit(node, "RX", line)
                    events.append((node, line))
            if len(buf) > 4096:
                buf.clear()
                self.report.emit(node, "WARN", "Dòng UART quá dài hoặc thiếu ký tự xuống dòng")
        if not self.silent and self.clock() - self.last_sample >= 2:
            self.report.emit("PC", "WARN", "Chưa nhận được JSON BMU hợp lệ trong 2 s")
            self.silent = True
        return events

    def send(self, node, command, nodes=("BMU", "CMU")):
        self.poll(nodes)
        self.report.emit(node, "TX", command)
        wire = (command + "\n").encode("ascii")
        if self.ports[node].write(wire) != len(wire):
            raise OSError(f"{node}: incomplete write")

    def wait(self, node, condition, seconds, description, nodes=("BMU", "CMU")):
        deadline = self.clock() + seconds
        while self.clock() < deadline:
            for source, value in self.poll(nodes):
                if source == node and condition(value):
                    return value
            self.sleep(0.01)
        raise TimeoutError(description)

    def mode(self, command, nodes=("BMU", "CMU")):
        if self.ack_pending:
            raise OSError("Phản hồi CMU trước đó chưa xác định")
        self.changed = True
        self.ack_pending = True
        self.send("CMU", command, nodes)
        answer = self.wait("CMU", lambda s: s in ("OK", "ERR"), 2, f"CMU chưa xác nhận {command}", nodes)
        self.ack_pending = False
        if answer == "ERR":
            raise ValueError(f"CMU từ chối lệnh {command}")
        self.changed = command != "adc"

    def restore(self):
        if not self.changed:
            return
        self.report.case = "cleanup"
        if self.ack_pending:
            # An untagged OK may belong to the earlier command.
            self.send("CMU", "adc", ("CMU",))
            raise OSError("Đã gửi adc sau khi mất phản hồi; chưa xác minh CMU trở về ADC")
        self.mode("adc", ("CMU",))

    def baseline(self):
        self.mode("balanced")
        # Allow three good periodic frames and the 2 s operator-reset hold time.
        until = self.clock() + 4
        while self.clock() < until:
            self.poll()
            self.sleep(0.02)
        self.send("BMU", "RESET")
        def ready(d):
            return (d["mv"] == [3400] * 4 and d["state"] in (2, 4, 5)
                    and not d["flags"] & ~HEAT_OR_DEW_WARNING)
        data = self.wait("BMU", ready, 5, "BMU chưa hồi phục với bốn cell 3400 mV")
        if data["state"] == 2:
            self.send("BMU", "START")
        return self.wait("BMU", lambda d: ready(d) and d["closed"] and d["state"] in (4, 5),
                         3, "BMU chưa xác nhận đóng contactor mô phỏng")


def suite(bench, cases, repeat):
    for iteration in range(1, repeat + 1):
        for case in cases:
            bench.report.case = f"{iteration} {case}"
            if bench.ack_pending:
                bench.report.emit("PC", "SKIP", "Dừng gửi kích thích sau khi CMU mất phản hồi")
                continue
            try:
                baseline = bench.baseline()
                if case == "humid" and baseline["flags"] & 128:
                    raise ValueError("Đã có cờ DEW trước kích thích humid")
                bench.mode(case)
                bench.wait("BMU", lambda d: expected(case, d),
                           15 if case in ("charge", "discharge") else 6,
                           f"Không thấy phản ứng yêu cầu cho {case}")
            except (TimeoutError, ValueError) as exc:
                bench.report.emit("PC", "FAIL", str(exc))
            else:
                bench.report.emit("PC", "PASS", case)


def interactive(bench):
    commands = queue.Queue()
    def read_input():
        for line in sys.stdin:
            commands.put(line.strip())
        commands.put("quit")
    threading.Thread(target=read_input, daemon=True).start()
    print("Lệnh: bmu STATUS|START|RESET, cmu <chế độ>, help, quit", flush=True)
    while True:
        bench.poll()
        try:
            line = commands.get(timeout=0.03)
        except queue.Empty:
            continue
        words = line.split()
        if not words:
            continue
        if words == ["quit"]:
            return
        if len(words) == 2:
            node, arg = words[0].upper(), words[1]
            if node == "BMU" and arg.upper() in BMU_COMMANDS:
                bench.send(node, arg.upper())
                continue
            if node == "CMU" and arg.lower() in CMU_COMMANDS:
                bench.report.case = arg.lower()
                bench.mode(arg.lower())
                continue
        print("bmu " + "|".join(BMU_COMMANDS) + " ; cmu " + "|".join(CMU_COMMANDS) + " ; quit")


@contextmanager
def open_bench(bmu_name, cmu_name, report):
    try:
        import serial
    except ImportError as exc:
        raise ValueError("Cần pyserial để dùng UART. Chạy python -m pip install -r requirements.txt") from exc
    if cmu_name and bmu_name.casefold() == cmu_name.casefold():
        raise ValueError("Chọn hai cổng riêng cho BMU và CMU")
    with ExitStack() as ports:
        def open_port(name):
            return ports.enter_context(serial.Serial(name, 115200, timeout=0, write_timeout=1))
        bmu = open_port(bmu_name)
        cmu = open_port(cmu_name) if cmu_name else None
        bench = Bench(bmu, cmu, report)
        try:
            yield bench
        finally:
            active_case = report.case
            try:
                bench.restore()
            except (OSError, ValueError) as exc:
                report.emit("PC", "ERROR", str(exc))
            finally:
                report.case = active_case


def serial_session(args, report):
    with open_bench(args.bmu, args.cmu, report) as bench:
        if args.action == "suite":
            suite(bench, args.cases, args.repeat)
        else:
            interactive(bench)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="action", required=True)
    gui = modes.add_parser("gui", help="Mở bảng điều khiển BMS")
    gui.add_argument("--out", type=Path, default=Path(__file__).resolve().parent / "runs")
    for name in ("replay", "live", "suite"):
        p = modes.add_parser(name)
        p.add_argument("--out", type=Path, default=Path(__file__).resolve().parent / "runs",
                       help="parent directory for a new session")
        if name == "replay":
            p.add_argument("log", type=Path, nargs="?", default=Path(__file__).with_name("example.log"))
        else:
            p.add_argument("--bmu", required=True, help="S32 OpenSDA COM port")
            p.add_argument("--cmu", required=True, help="STM32 USART1 USB-TTL COM port")
        if name == "suite":
            p.add_argument("--cases", nargs="+", choices=CASES, default=CASES)
            p.add_argument("--repeat", type=int, default=1)
    if argv is None:
        argv = sys.argv[1:]
    args = parser.parse_args(argv or ["gui"])
    if args.action == "gui":
        from bms_gui import run_gui
        return run_gui(args.out)
    if args.action == "suite" and args.repeat < 1:
        parser.error("--repeat must be positive")
    offline = args.action == "replay"
    source = (f"Đọc lại {args.log.name}. PASS/FAIL lấy từ bản ghi đầu vào." if offline else
              f"Phiên UART {args.action} · BMU {args.bmu} · CMU {args.cmu} · 115200 8N1")
    try:
        report = Report(args.out, source, show=not offline)
    except OSError as exc:
        print(f"Không tạo được thư mục phiên: {exc}", file=sys.stderr)
        return 1
    print(f"Thư mục phiên: {report.folder}", flush=True)
    try:
        if offline:
            replay(args.log, report)
        else:
            serial_session(args, report)
        if not report.counts.get("SAMPLE"):
            report.emit("PC", "ERROR", "Phiên không có mẫu BMU hợp lệ")
    except KeyboardInterrupt:
        report.emit("PC", "NOTE" if args.action == "live" else "ERROR", "Người dùng dừng phiên")
    except (OSError, ValueError) as exc:
        report.emit("PC", "ERROR", str(exc))
    finally:
        report.close()
    print(" · ".join(f"{k}={report.counts.get(k, 0)}" for k in ("SAMPLE", "PASS", "FAIL", "SKIP", "ERROR")))
    return int(bool(report.counts.get("FAIL") or report.counts.get("ERROR")))


if __name__ == "__main__":
    if sys.stdout is not None:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    raise SystemExit(main())
