"""Flash the four-cell BMU ELF with the OpenSDA tools bundled with S32DS 3.4."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time


DEMO = Path(__file__).resolve().parent
S32DS = Path(os.environ.get("S32DS_HOME", DEMO.parent.parent / "S32_VER3.4"))
BIN = S32DS / "S32DS/build_tools/gcc_v6.3/gcc-6.3-arm32-eabi/bin"
ELF = DEMO / "build/s32-temperature/s32-temperature.elf"


def flash_sections():
    header = subprocess.check_output([BIN / "arm-none-eabi-objdump.exe", "-h", ELF], text=True)
    rows = re.findall(r"^\s*\d+\s+(\S+)\s+(\w+)\s+\w+\s+(\w+)\s+(\w+)[^\n]*\n([^\n]+)", header, re.M)
    sections = [(name, int(size, 16), int(lma, 16), int(offset, 16))
                for name, size, lma, offset, flags in rows if "LOAD" in flags and "CONTENTS" in flags]
    if not sections or any(lma + size > 512 * 1024 for _, size, lma, _ in sections):
        raise ValueError("Expected an S32K144 Flash image")
    return sections


def flash(probe, port):
    if not ELF.is_file():
        raise SystemExit("Build the BMU first: python CAN_LED_Demo/build.py s32-temperature")
    pe = next(S32DS.glob("eclipse/plugins/com.pemicro*/win32/pegdbserver_console.exe"))
    sections = flash_sections()
    end = max(lma + size for _, size, lma, _ in sections)
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        script = work / "flash.gdb"
        script.write_text(f"set confirm off\nset pagination off\nset remotetimeout 25\n"
                          f"set mem inaccessible-by-default off\ntarget remote localhost:{port}\n"
                          f"load\nmonitor reset\ndump binary memory read.bin 0 {end:#x}\ndetach\n")
        pe_log = work / "pemicro.log"
        with pe_log.open("wb") as output:
            server = subprocess.Popen(
                [pe, "-startserver", "-singlesession", "-interface=OPENSDA", f"-port={probe}",
                 "-device=NXP_S32K1xx_S32K144F512M15", f"-serverport={port}", "-speed=1000"],
                cwd=pe.parent, stdout=output, stderr=subprocess.STDOUT,
                creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                deadline = time.monotonic() + 20
                while True:
                    messages = pe_log.read_text(errors="replace")
                    if "All Servers Running" in messages:
                        break
                    if server.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(f"OpenSDA did not start. {messages[-1500:]}")
                    time.sleep(0.15)
                subprocess.run([BIN / "arm-none-eabi-gdb.exe", "-q", "-nx", "-batch", ELF, "-x", script],
                               cwd=work, check=True, stderr=subprocess.STDOUT, timeout=70)
            finally:
                if server.poll() is None:
                    server.terminate()
                server.wait(timeout=10)
        received = (work / "read.bin").read_bytes()
        image = ELF.read_bytes()
        for name, size, lma, offset in sections:
            if received[lma:lma + size] != image[offset:offset + size]:
                raise RuntimeError(f"Readback mismatch in {name} at {lma:#x}")
        print(f"PASS {len(sections)} sections, {sum(s for _, s, _, _ in sections)} bytes verified on {probe}")
        print(f"{hashlib.sha256(image).hexdigest()}  {ELF}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", required=True, help="OpenSDA serial number shown by PEmicro")
    parser.add_argument("--port", type=int, default=7546, help="local PEmicro GDB server port")
    args = parser.parse_args()
    flash(args.probe, args.port)
