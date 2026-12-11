#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "thermal_can.h"

int main(void)
{
    const uint16_t mv[CELL_COUNT] = {1000, 5095, 2500, 4300};
    const uint8_t expected[] = {0x00, 0x0f, 0xff, 0x5d, 0xcc, 0xe4, 0x0e, 0xd3};
    uint16_t decoded[CELL_COUNT];
    uint8_t data[THERMAL_DLC];
    uint8_t crc = 0xff;
    const char *check = "123456789";
    for (unsigned i=0; check[i]; ++i) crc = BmsCan_CrcByte(crc,(uint8_t)check[i]);
    assert((unsigned)(crc ^ 0xffu) == 0x4bu);
    CellCan_Pack(mv, data);
    data[6] = 14;
    data[7] = ThermalCan_Crc(CELL_CAN_ID, data);
    assert(memcmp(data, expected, sizeof data) == 0);
    CellCan_Unpack(expected, decoded);
    assert(memcmp(mv, decoded, sizeof mv) == 0);
    ProtectedStream stream = {0};
    assert(BmsCan_Accept(&stream,CELL_CAN_ID,data,100));
    data[6] = 0; data[7] = ThermalCan_Crc(CELL_CAN_ID,data);
    assert(BmsCan_Accept(&stream,CELL_CAN_ID,data,200));
    assert(!BmsCan_Accept(&stream,CELL_CAN_ID,data,300));
    data[6] = 3; data[7] = ThermalCan_Crc(CELL_CAN_ID,data);
    assert(!BmsCan_Accept(&stream,CELL_CAN_ID,data,400));
    data[7] ^= 1;
    assert(!BmsCan_Accept(&stream,CELL_CAN_ID,data,500) && stream.linkFault && stream.lastGood == 200);

    for (unsigned i = 0; i <= 4095u; ++i) {
        uint16_t cells[] = {1000u + i, 5095u - i, 1000u + (i ^ 0xabcu), 1000u + (i ^ 0x123u)};
        CellCan_Pack(cells, data);
        CellCan_Unpack(data, decoded);
        assert(memcmp(cells, decoded, sizeof cells) == 0);
    }
    puts("PASS: 0x110 known-byte and CRC vector; all 4096 codes in each cell position.");
    return 0;
}
