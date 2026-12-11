"""BMU wire schema, incremental CSV recording and offline HTML reports."""
import csv
from datetime import datetime, timezone
from html import escape
import json
from pathlib import Path
import re
import tempfile


STATES = ("INIT", "SELF_CHECK", "STANDBY", "PRECHARGE", "ACTIVE", "WARNING", "FAULT")
FLAGS = ("OV", "UV", "HOT", "SENSOR", "CAN_LOST", "BALANCE", "E2E", "DEW")
CAN = ("ACTIVE", "PASSIVE", "BUS_OFF")
COLUMNS = ("pc_utc", "case", "node", "event", "detail", "bmu_ms", "state", "flags",
           "reasons", "closed", "fan_pct", "balance", "tec", "rec", "can",
           "c1_mv", "c2_mv", "c3_mv", "c4_mv")


def decode(line):
    data = json.loads(line)
    if not isinstance(data, dict):
        raise ValueError("BMU record must be a JSON object")
    limits = {"ms": 0xffffffff, "state": 6, "flags": 255, "closed": 1, "fan": 100,
              "balance": 15, "tec": 255, "rec": 255, "can": 2}
    for key, limit in limits.items():
        value = data.get(key)
        if type(value) is not int or not 0 <= value <= limit:
            raise ValueError(f"Invalid BMU field {key}")
    mv = data.get("mv")
    if not isinstance(mv, list) or len(mv) != 4 or any(type(v) is not int or not 0 <= v <= 65535 for v in mv):
        raise ValueError("Expected four unsigned cell values in mv")
    return data


def reasons(bits):
    return " | ".join(name for bit, name in enumerate(FLAGS) if bits & (1 << bit)) or "—"


class Report:
    def __init__(self, root, source, show=False, on_row=None):
        root.mkdir(exist_ok=True, parents=True)
        self.folder = Path(tempfile.mkdtemp(prefix=datetime.now().strftime("%Y%m%d-%H%M%S-"), dir=root))
        self.source = source
        self.show = show
        self.on_row = on_row
        self.case = ""
        self.counts = {}
        self.results = {}
        self.file = (self.folder / "events.csv").open("w", encoding="utf-8-sig", newline="")
        self.writer = csv.DictWriter(self.file, COLUMNS)
        self.writer.writeheader()

    def emit(self, node, event, detail, data=None, stamp=None):
        if stamp is None:
            stamp = datetime.now(timezone.utc).isoformat(timespec="milliseconds")
        row = dict(pc_utc=stamp, case=self.case, node=node, event=event, detail=detail)
        display = detail
        if data is not None:
            row.update(bmu_ms=data["ms"], state=STATES[data["state"]], flags=data["flags"],
                       reasons=reasons(data["flags"]), closed=data["closed"], fan_pct=data["fan"],
                       balance=data["balance"], tec=data["tec"], rec=data["rec"], can=CAN[data["can"]])
            row.update(zip(COLUMNS[-4:], data["mv"]))
            display = (f"{row['bmu_ms']} ms  {row['state']}  {row['reasons']}  "
                       f"mV={data['mv']}  closed={row['closed']}  TEC/REC={row['tec']}/{row['rec']}  "
                       f"CAN={row['can']}")
        self.writer.writerow(row)
        self.file.flush()
        self.counts[event] = self.counts.get(event, 0) + 1
        if event in ("PASS", "FAIL", "SKIP"):
            group = re.sub(r"^\d+\s+(?=[a-z])", "", self.case) or detail
            totals = self.results.setdefault(group, {"PASS": 0, "FAIL": 0, "SKIP": 0})
            totals[event] += 1
        if self.show:
            print(f"{node} {event} {display}", flush=True)
        if self.on_row is not None:
            self.on_row(row)

    def close(self):
        self.file.close()
        with (self.folder / "events.csv").open(encoding="utf-8-sig", newline="") as capture, (
                self.folder / "report.html").open("w", encoding="utf-8") as page:
            page.write('<!doctype html><html lang="vi"><meta charset="utf-8"><title>Báo cáo BMS</title>'
                       '<style>body{font:15px system-ui;margin:24px;color:#172534}table{border-collapse:collapse}'
                       'th,td{border:1px solid #ccd5dc;padding:4px 7px}th{background:#e6edf3}'
                       '.FAIL,.ERROR{background:#ffd9d9}.PASS{background:#e0f4e4}</style>'
                       '<h1>Báo cáo BMS</h1><p>' + escape(self.source) + '</p>')
            page.write(f"<p>{self.counts.get('SAMPLE', 0)} mẫu BMU · {self.counts.get('PASS', 0)} PASS · "
                       f"{self.counts.get('FAIL', 0)} FAIL · {self.counts.get('SKIP', 0)} chưa chạy · "
                       f"{self.counts.get('ERROR', 0)} lỗi thu/đọc dữ liệu</p>")
            if self.results:
                page.write("<h2>Kết quả theo phép kiểm tra</h2><table><tr><th>Phép kiểm tra</th>"
                           "<th>PASS</th><th>FAIL</th><th>Chưa chạy</th></tr>")
                for name, totals in self.results.items():
                    page.write(f"<tr><td>{escape(name)}</td><td>{totals['PASS']}</td>"
                               f"<td>{totals['FAIL']}</td><td>{totals['SKIP']}</td></tr>")
                page.write("</table>")
            titles = ("PC (UTC)", "BMU (ms)", "Kịch bản", "Sự kiện", "Trạng thái", "Cờ",
                      "C1 / C2 / C3 / C4 (mV)", "Tiếp điểm", "Làm mát (%)", "TEC / REC", "CAN", "Chi tiết")
            page.write("<h2>Nhật ký phiên</h2><table><thead><tr>" + "".join(f"<th>{t}</th>" for t in titles) +
                       "</tr></thead><tbody>")
            for row in csv.DictReader(capture):
                sample = row["event"] == "SAMPLE"
                cells = " / ".join(row[c] for c in COLUMNS[-4:]) if sample else ""
                columns = (row["pc_utc"], row["bmu_ms"], row["case"], row["node"] + " " + row["event"],
                           row["state"], row["reasons"], cells,
                           {"0": "Mở", "1": "Đóng"}.get(row["closed"], ""), row["fan_pct"],
                           row["tec"] + " / " + row["rec"] if sample else "", row["can"],
                           "mask=" + row["balance"] if sample else row["detail"])
                page.write('<tr class="' + escape(row["event"], quote=True) + '">' +
                           "".join("<td>" + escape(value) + "</td>" for value in columns) + "</tr>\n")
            page.write("</tbody></table></html>")


def replay(path, report):
    """Read the HIL harness output (including wrapped JSON), plain UART JSON or our CSV."""
    with path.open("rb") as src:
        encoding = "utf-16" if src.read(2) in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig"
    with path.open(encoding=encoding, newline="") as src:
        if path.suffix.lower() == ".csv":
            reader = csv.DictReader(src)
            if tuple(reader.fieldnames or ()) != COLUMNS:
                raise ValueError("CSV header does not match events.csv")
            for row in reader:
                if None in row or None in row.values():
                    raise ValueError(f"Incomplete CSV row {reader.line_num}")
                report.case = row["case"]
                data = decode(row["detail"]) if row["event"] == "SAMPLE" else None
                report.emit(row["node"], row["event"], row["detail"], data, row["pc_utc"])
            return

        verdict = label = fragment = ""
        def unfinished():
            if fragment or verdict == "PASS":
                report.emit("FILE", "ERROR", f"Thiếu mẫu JSON hoàn chỉnh: {label} {fragment}", stamp="")
            elif verdict == "FAIL":
                report.emit("FILE", "FAIL", label, stamp="")

        for raw in src:
            line = raw.strip()
            if not line:
                continue
            match = re.match(r"^(PASS|FAIL)\s+([^{}]+?)(?=\s*\{|$)", line)
            if match or (fragment and line.startswith("{")):
                unfinished()
                label = verdict = fragment = ""
                report.case = ""
            if match:
                verdict, label = match[1], match[2].strip()
                report.case = label
                line = line[match.end():].strip()
                if not line:
                    continue
            if not fragment and not line.startswith("{"):
                unfinished()
                verdict = label = ""
                report.case = ""
                report.emit("FILE", "NOTE", line, stamp="")
                continue
            fragment += line
            if not fragment.endswith("}") and len(fragment) < 4096:
                continue
            try:
                data = decode(fragment)
                report.emit("BMU", "SAMPLE", fragment, data, "")
                if verdict:
                    report.emit("FILE", verdict, label, stamp="")
            except ValueError as exc:
                report.emit("FILE", "ERROR", str(exc) + " | " + fragment, stamp="")
            label = verdict = fragment = ""
            report.case = ""
        unfinished()
