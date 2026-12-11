"""Independent DBC decoder checks against the example frames and C wire format."""
from pathlib import Path

import cantools
import pytest


DATABASE = cantools.database.load_file(Path(__file__).resolve().parents[1] / "BMS_4cell.dbc")


@pytest.mark.parametrize("frame_id,cycle", [(0x110, 100), (0x120, 500), (0x200, 100), (0x210, 500)])
def test_periodic_frames(frame_id, cycle):
    msg = DATABASE.get_message_by_frame_id(frame_id)
    assert not msg.is_extended_frame and msg.length == 8 and msg.cycle_time == cycle
    assert msg.get_signal_by_name("Counter").start == 48
    assert msg.get_signal_by_name("CRC8").start == 56


@pytest.mark.parametrize("frame_id,raw,expected", [
    (0x050, "0c00000000000e99", {"Reasons": 12, "Counter": 14, "CRC8": 153}),
    (0x110, "000fff123abc0ebc", {"C1": 1000, "C2": 5095, "C3": 1291, "C4": 3748, "Counter": 14}),
    (0x120, "ff832328000301ab", {"Temperature": -1.25, "Humidity": 90, "SensorCrcErrors": 3}),
    (0x200, "0610ff6480000400", {"State": 6, "Flags": 16, "SOC": 255, "FanDemand": 100, "TEC": 128}),
    (0x210, "0200000000000500", {"BalanceMask": 2, "Command": 0, "Counter": 5}),
    (0x300, "0100000435000000", {"InfoByte0": 1, "CellCount": 4, "SensorCode": 0x35}),
    (0x7E0, "cdab000078563412", {"Token": 0xabcd, "Tick": 0x12345678}),
    (0x7E8, "cdab000078563412", {"Token": 0xabcd, "Tick": 0x12345678}),
])
def test_decode(frame_id, raw, expected):
    # CRC bytes are data here. Validation of the polynomial runs in the C tests.
    decoded = DATABASE.decode_message(frame_id, bytes.fromhex(raw), decode_choices=False)
    for field, value in expected.items():
        assert decoded[field] == value
