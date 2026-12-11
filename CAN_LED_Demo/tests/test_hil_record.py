"""Check the saved two-board observations, without opening a probe or COM port."""
import json
import os
from pathlib import Path
import re

import pytest


@pytest.fixture(scope="module")
def samples():
    default = Path(__file__).resolve().parents[1] / "build/s32-temperature/four-cell-hil.log"
    path = Path(os.environ.get("BMS_HIL_LOG", default))
    rows = {}
    for name, record in re.findall(r"^PASS ([^\r\n{]+?)\s+(\{[^{}]+\})",
                                   path.read_text(encoding="utf-8-sig"), flags=re.M):
        # Windows PowerShell's information stream can hard-wrap a JSON line.
        rows[name] = json.loads("".join(record.splitlines()))
    return rows


@pytest.mark.parametrize("case,flag", [
    ("missing", 16), ("crc", 64), ("replay", 64), ("invalid", 8),
    ("short", 16), ("sensor", 8), ("alarm", 8), ("listen-only, missing ACK", 16),
])
def test_ten_repetitions(samples, case, flag):
    for repetition in range(1, 11):
        row = samples[f"{repetition} {case}"]
        assert row["state"] == 6 and row["closed"] == 0 and row["flags"] & flag
        if case.startswith("listen"):
            assert row["can"] == 1 and row["tec"] >= 128


def test_voltage(samples):
    high = samples["C2 high fault"]
    low = samples["C2 low fault"]
    assert high["mv"][1] > 4250 and high["flags"] & 1 and not high["closed"]
    assert low["mv"][1] < 2800 and low["flags"] & 2 and not low["closed"]
    assert samples["C2 balance mask"]["balance"] == 2


def test_environment(samples):
    humid = samples["90% RH"]
    hot = samples["60 C fault"]
    assert humid["flags"] & 128 and humid["fan"] >= 50
    assert hot["flags"] & 4 and hot["fan"] == 100 and not hot["closed"]


def test_operator_reset(samples):
    assert samples["unsafe RESET rejected"]["state"] == 6
    safe = samples["reset to STANDBY"]
    assert safe["state"] == 2 and not safe["closed"] and safe["flags"] == 0
