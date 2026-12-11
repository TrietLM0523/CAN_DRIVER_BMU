"""Measure I01/I02 using the OpenSDA virtual COM port (pyserial required)."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time


def measure(port, probe):
    import serial

    demo = Path(__file__).resolve().parents[1]
    with serial.Serial(port, 115200, timeout=0.02) as uart:
        subprocess.run([sys.executable, demo / "flash_s32.py", "--probe", probe], check=True)
        deadline = time.monotonic() + 4
        buffer = bytearray()

        def records():
            buffer.extend(uart.read(max(1, uart.in_waiting)))
            while b"\n" in buffer:
                end = buffer.index(b"\n")
                line = bytes(buffer[:end])
                del buffer[:end + 1]
                try:
                    yield json.loads(line)
                except (ValueError, UnicodeDecodeError):
                    continue

        standby = None
        while standby is None and time.monotonic() < deadline:
            for row in records():
                if row.get("state") == 2 and row["ms"] <= 2000 and "can" in row:
                    standby = row
                    break
        if standby is None:
            raise RuntimeError("I01: STANDBY not observed within 2000 ms of reset")
        print("I01 STANDBY:", standby, flush=True)
        uart.reset_input_buffer()
        buffer.clear()
        start = time.monotonic()
        uart.write(b"START\n")
        next_query = start
        while time.monotonic() - start < 2:
            if time.monotonic() >= next_query:
                uart.write(b"STATUS\n")
                next_query += 0.04
            for row in records():
                if row.get("state") == 4 and row.get("closed"):
                    elapsed = (time.monotonic() - start) * 1000
                    print(f"I02 START to ACTIVE observed by PC: {elapsed:.1f} ms", row, flush=True)
                    if elapsed > 700:
                        raise RuntimeError("I02 exceeded 700 ms")
                    return
        raise RuntimeError("I02: ACTIVE not observed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--probe", required=True)
    args = parser.parse_args()
    measure(args.port, args.probe)
