#ifndef THERMAL_CAN_H
#define THERMAL_CAN_H

#include <stdint.h>
#include <stdbool.h>

/* Shared by both bench applications. Classic CAN, standard IDs, DLC 8.
 * 0x120: signed temperature (0.01 C, MSB first), RH (0.01 %, MSB first),
 * sensor status (0 = valid), sensor CRC error count, rolling counter, CRC.
 * 0x200: BMU state, warning bits, SOC, fan duty, TEC, REC, counter, CRC. */
enum {
    CELL_CAN_ID = 0x110, CELL_COUNT = 4, CELL_PERIOD_MS = 100,
    ENV_CAN_ID = 0x120, STATUS_CAN_ID = 0x200, THERMAL_DLC = 8,
    ENV_PERIOD_MS = 500, ENV_TIMEOUT_MS = 1500,
    STATUS_PERIOD_MS = 100, STATUS_TIMEOUT_MS = 300,
    TEMP_LIMIT_CENTI_C = 2800,
    WARN_HIGH = 1, WARN_LOW = 2, WARN_HOT = 4, WARN_SENSOR = 8, WARN_CAN = 16,
    WARN_BALANCE = 32, WARN_E2E = 64, WARN_DEW = 128,
    CMD_CAN_ID = 0x210, CMD_PERIOD_MS = 500,
    ALARM_CAN_ID = 0x050, TEST_REQ_ID = 0x7e0, TEST_RESP_ID = 0x7e8
};
enum BmuState { BMU_INIT, BMU_SELF_CHECK, BMU_STANDBY, BMU_PRECHARGE, BMU_ACTIVE,
                BMU_WARNING, BMU_FAULT };

/* Two consecutive 12-bit values per three bytes, most significant bits first.
 * The caller supplies cell voltages in the wire range 1000..5095 mV. */
static inline void CellCan_Pack(const uint16_t mv[CELL_COUNT], uint8_t *data)
{
    for (unsigned ch = 0; ch < CELL_COUNT; ch += 2u, data += 3) {
        unsigned first = mv[ch] - 1000u, second = mv[ch + 1u] - 1000u;
        data[0] = (uint8_t)(first >> 4);
        data[1] = (uint8_t)((first << 4) | (second >> 8));
        data[2] = (uint8_t)second;
    }
}

static inline void CellCan_Unpack(const uint8_t *data, uint16_t mv[CELL_COUNT])
{
    for (unsigned ch = 0; ch < CELL_COUNT; ch += 2u, data += 3) {
        mv[ch] = (uint16_t)(1000u + ((unsigned)data[0] << 4 | data[1] >> 4));
        mv[ch + 1u] = (uint16_t)(1000u + ((unsigned)(data[1] & 15u) << 8 | data[2]));
    }
}

static inline uint8_t BmsCan_CrcByte(uint8_t crc, uint8_t byte)
{
    crc ^= byte;
    for (unsigned bit = 0; bit < 8u; ++bit)
        crc = (uint8_t)((crc << 1) ^ ((crc & 0x80u) ? 0x1du : 0u));
    return crc;
}

static inline uint8_t ThermalCan_Crc(uint16_t id, const uint8_t *data)
{
    uint8_t crc = BmsCan_CrcByte(0xffu, (uint8_t)id);
    for (unsigned i = 0; i < THERMAL_DLC - 1u; ++i) crc = BmsCan_CrcByte(crc,data[i]);
    return crc ^ 0xffu;
}
typedef struct {
    uint32_t lastGood;
    uint8_t lastCounter, bad, good;
    bool synced, seen, linkFault;
} ProtectedStream;

static inline bool BmsCan_Accept(ProtectedStream *s, unsigned id, const uint8_t *d, uint32_t now)
{
    bool valid = d[6] < 15 && ThermalCan_Crc(id, d) == d[7];
    if (valid) {
        uint8_t next = (s->lastCounter + 1u) % 15u;
        bool ordered = !s->synced || d[6] == next;
        s->lastCounter = d[6]; /* Resynchronize after a skipped frame. */
        s->synced = true;
        valid = ordered;
    }
    if (!valid) {
        s->good = 0;
        if (s->bad < 3) ++s->bad;
        if (s->bad == 3) s->linkFault = true;
        return false;
    }
    s->seen = true;
    s->lastGood = now;
    s->bad = 0;
    if (s->good < 3) ++s->good;
    if (s->good == 3) s->linkFault = false;
    return true;
}
#endif
