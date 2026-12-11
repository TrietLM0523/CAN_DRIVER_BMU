"""Desktop monitor for the BMU and optional CMU console."""
from datetime import datetime
from pathlib import Path
import queue
import threading
import tkinter as tk
from tkinter import ttk
import webbrowser

from bms_pc import BMU_COMMANDS, CMU_COMMANDS, open_bench
from records import Report


BMU_ONLY = "Chỉ theo dõi BMU"


def capture(out, bmu, cmu, commands, stop, updates):
    """Own the serial handles and report on one thread, including during cleanup."""
    try:
        def on_row(row):
            updates.put(("row", row))
        source = f"GUI · BMU {bmu} · CMU {cmu or 'chưa nối'} · 115200 8N1"
        report = Report(out, source, on_row=on_row)
        try:
            with open_bench(bmu, cmu, report) as bench:
                updates.put(("open", source))
                while not stop.is_set():
                    bench.poll()
                    try:
                        node, command = commands.get(timeout=0.03)
                    except queue.Empty:
                        continue
                    if stop.is_set():
                        break
                    if node == "CMU":
                        report.case = command
                        bench.mode(command)
                    else:
                        bench.send(node, command)
                    updates.put(("ready", None))
        except (OSError, ValueError) as exc:
            report.emit("PC", "ERROR", str(exc))
        finally:
            if not report.counts.get("SAMPLE"):
                report.emit("PC", "WARN", "Phiên không có mẫu BMU hợp lệ")
            report.close()
            updates.put(("report", report.folder))
    except OSError as exc:
        updates.put(("error", str(exc)))
    finally:
        updates.put(("done", None))


class Monitor:
    def __init__(self, root, out):
        self.root, self.out = root, out
        self.updates = queue.Queue()
        self.stop = None
        self.closing = False
        self.folder = None
        self.error = ""
        self.port_names = {}
        root.title("FPT BMS · Giám sát pin")
        root.minsize(700, 470)
        pane = ttk.Frame(root, padding=16)
        pane.pack(fill="both", expand=True)
        pane.columnconfigure(0, weight=1)
        pane.rowconfigure(5, weight=1)
        ttk.Label(pane, text="Giám sát pin", font=("Segoe UI", 18, "bold")).grid(sticky="w")

        ports = ttk.Frame(pane)
        ports.grid(row=1, sticky="ew", pady=8)
        ports.columnconfigure(1, weight=1)
        self.bmu = self.port_field(ports, 0, "BMU · OpenSDA")
        self.cmu = self.port_field(ports, 1, "CMU · USB–UART")
        self.refresh_button = ttk.Button(ports, text="Quét cổng", command=self.refresh)
        self.refresh_button.grid(row=0, column=2, sticky="ew", padx=(8, 0))
        self.connect_button = ttk.Button(ports, text="Kết nối", command=self.toggle)
        self.connect_button.grid(row=1, column=2, sticky="ew", padx=(8, 0))
        self.status = tk.StringVar(value="Chưa kết nối")
        ttk.Label(pane, textvariable=self.status, wraplength=660).grid(row=2, sticky="w")

        data = ttk.LabelFrame(pane, text="Mẫu mới nhất từ BMU", padding=8)
        data.grid(row=3, sticky="ew", pady=(8, 6))
        self.cells = []
        for i in range(4):
            data.columnconfigure(i, weight=1, uniform="cell")
            ttk.Label(data, text=f"C{i + 1}").grid(row=0, column=i)
            var = tk.StringVar(value="—")
            self.cells.append(var)
            ttk.Label(data, textvariable=var, font=("Segoe UI", 18, "bold")).grid(row=1, column=i)
        self.summary = tk.StringVar()
        self.detail = tk.StringVar()
        ttk.Label(data, textvariable=self.summary).grid(row=2, columnspan=4, sticky="w", pady=(6, 0))
        ttk.Label(data, textvariable=self.detail).grid(row=3, columnspan=4, sticky="w")

        controls = ttk.Frame(pane)
        controls.grid(row=4, sticky="ew", pady=5)
        self.bmu_buttons = []
        for i, name in enumerate(BMU_COMMANDS):
            button = ttk.Button(controls, text=name, command=lambda n=name: self.send("BMU", n))
            button.grid(row=0, column=i, padx=(0, 4))
            self.bmu_buttons.append(button)
        ttk.Label(controls, text="Chế độ CMU").grid(row=0, column=3, padx=(12, 4))
        self.mode = ttk.Combobox(controls, values=CMU_COMMANDS, state="readonly", width=12)
        self.mode.set("adc")
        self.mode.grid(row=0, column=4)
        self.send_button = ttk.Button(controls, text="Gửi", command=lambda: self.send("CMU", self.mode.get()))
        self.send_button.grid(row=0, column=5, padx=4)

        log = ttk.LabelFrame(pane, text="Nhật ký lệnh và lỗi", padding=4)
        log.grid(row=5, sticky="nsew", pady=4)
        self.log = tk.Listbox(log, height=6, activestyle="none")
        scroll = ttk.Scrollbar(log, command=self.log.yview)
        self.log.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.log.pack(fill="both", expand=True)
        self.report_button = ttk.Button(pane, text="Mở báo cáo phiên", state="disabled",
                                        command=lambda: webbrowser.open((self.folder / "report.html").as_uri()))
        self.report_button.grid(row=6, sticky="e", pady=(4, 0))
        self.enable_commands(False)
        self.refresh()
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.timer = root.after(60, self.drain)

    @staticmethod
    def port_field(parent, row, label):
        ttk.Label(parent, text=label).grid(row=row, column=0, sticky="w", padx=(0, 8))
        box = ttk.Combobox(parent, state="readonly")
        box.grid(row=row, column=1, sticky="ew", pady=2)
        return box

    def refresh(self):
        try:
            from serial.tools.list_ports import comports
            ports = sorted(comports())
        except (ImportError, OSError) as exc:
            self.status.set(f"Chưa quét được cổng · {exc}")
            return
        names = {f"{p.device} · {p.description}": p.device for p in ports}
        self.port_names = names
        self.bmu.configure(values=list(names))
        self.cmu.configure(values=[BMU_ONLY, *names])
        if self.bmu.get() not in names:
            self.bmu.set(next((k for k in names if "opensda" in k.lower()), ""))
        if self.cmu.get() not in names:
            self.cmu.set(next((k for k in names if any(tag in k.lower()
                               for tag in ("cp210", "ch340", "ch341", "ft232"))), BMU_ONLY))

    def enable_commands(self, enabled):
        for button in self.bmu_buttons:
            button.configure(state="normal" if enabled else "disabled")
        cmu = enabled and self.cmu.get() in self.port_names
        self.mode.configure(state="readonly" if cmu else "disabled")
        self.send_button.configure(state="normal" if cmu else "disabled")

    def toggle(self):
        if self.stop is not None:
            self.stop.set()
            self.enable_commands(False)
            self.connect_button.configure(state="disabled")
            self.status.set("Đang đóng phiên và lưu báo cáo…")
            return
        bmu, cmu = (self.port_names.get(box.get()) for box in (self.bmu, self.cmu))
        if not bmu or bmu == cmu:
            self.status.set("Chọn cổng BMU và một cổng CMU khác, hoặc chọn Chỉ theo dõi BMU.")
            return
        self.error = ""
        self.log.delete(0, "end")
        for cell in self.cells:
            cell.set("—")
        self.summary.set("")
        self.detail.set("")
        self.status.set("Đang mở cổng…")
        for widget in (self.bmu, self.cmu, self.refresh_button, self.report_button):
            widget.configure(state="disabled")
        self.connect_button.configure(text="Ngắt kết nối")
        self.commands, self.stop = queue.Queue(), threading.Event()
        threading.Thread(target=capture, args=(self.out, bmu, cmu, self.commands,
                                               self.stop, self.updates)).start()

    def send(self, node, command):
        self.enable_commands(False)
        self.commands.put((node, command))

    def log_line(self, line):
        self.log.insert("end", f"{datetime.now():%H:%M:%S}   {line}")
        if self.log.size() > 200:
            self.log.delete(0)
        self.log.see("end")

    def row(self, row):
        event = row["event"]
        if event == "SAMPLE":
            for i, cell in enumerate(self.cells, 1):
                cell.set(f"{row[f'c{i}_mv'] / 1000:.3f} V")
            self.summary.set(f"{row['state']}   ·   Cờ lỗi {row['reasons']}   ·   "
                             f"Contactor {'đóng' if row['closed'] else 'mở'}")
            self.detail.set(f"CAN {row['can']}   ·   TEC/REC {row['tec']}/{row['rec']}   ·   "
                            f"Làm mát {row['fan_pct']}%   ·   Tick {row['bmu_ms']} ms")
            if not self.stop.is_set():
                self.status.set(f"Đang nhận BMU · {datetime.now():%H:%M:%S}")
        else:
            self.log_line(f"{row['node']} {event}   {row['detail']}")
            if event == "WARN" and row["node"] == "PC":
                self.status.set(row["detail"])
            elif event == "ERROR":
                self.error = row["detail"]

    def drain(self):
        while not self.updates.empty():
            kind, value = self.updates.get_nowait()
            if kind == "row":
                self.row(value)
            elif kind == "open":
                self.log_line(value)
                if not self.stop.is_set():
                    self.status.set("Đã mở cổng · Đang chờ mẫu BMU")
                    self.enable_commands(True)
            elif kind == "ready":
                self.enable_commands(not self.stop.is_set())
            elif kind == "report":
                self.folder = value.resolve()
                self.report_button.configure(state="normal")
            elif kind == "error":
                self.error = value
                self.log_line(value)
            elif kind == "done":
                self.stop = None
                if self.closing:
                    self.root.destroy()
                    return
                self.enable_commands(False)
                self.status.set(self.error or "Đã ngắt kết nối")
                self.connect_button.configure(text="Kết nối", state="normal")
                self.refresh_button.configure(state="normal")
                for box in (self.bmu, self.cmu):
                    box.configure(state="readonly")
        self.timer = self.root.after(60, self.drain)

    def close(self):
        if self.stop is None:
            self.root.after_cancel(self.timer)
            self.root.destroy()
        elif not self.closing:
            self.closing = True
            self.toggle()


def run_gui(out):
    root = tk.Tk()
    Monitor(root, Path(out))
    root.mainloop()
    return 0
