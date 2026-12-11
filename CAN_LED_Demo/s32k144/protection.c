#include "protection.h"
#include <math.h>


bool Protection_Cells(BatteryProtection *p, const uint8_t *d, uint32_t now)
{
    if (!BmsCan_Accept(&p->cells, CELL_CAN_ID, d, now)) {
        p->previousHigh = p->previousLow = 0;
        return false;
    }
    uint16_t mv[CELL_COUNT];
    CellCan_Unpack(d, mv);
    p->minMv = p->maxMv = mv[0];
    uint8_t high = 0, low = 0;
    for (unsigned i = 0; i < CELL_COUNT; ++i) {
        if (mv[i] < p->minMv) p->minMv = mv[i];
        if (mv[i] > p->maxMv) p->maxMv = mv[i];
        if (mv[i] > 4250) high |= 1u << i;
        if (mv[i] < 2800) low |= 1u << i;
    }
    p->spreadMv = p->maxMv - p->minMv;
    p->invalidVoltage = p->minMv < 2500u || p->maxMv > 4300u;
    /* Each bit requests balancing of the corresponding high cell. */
    for (unsigned i = 0; i < CELL_COUNT; ++i) {
        unsigned aboveMin = mv[i] - p->minMv;
        if (aboveMin > 100u) p->balanceMask |= 1u << i;
        if (aboveMin < 50u) p->balanceMask &= ~(1u << i);
    }
    if (p->maxMv > 4150) p->voltageWarnings |= WARN_HIGH;
    if (p->minMv < 3000) p->voltageWarnings |= WARN_LOW;
    if (p->spreadMv > 100) p->voltageWarnings |= WARN_BALANCE;
    if (p->spreadMv < 50) p->voltageWarnings &= ~WARN_BALANCE;
    if (p->maxMv < 4100) {
        p->voltageWarnings &= ~WARN_HIGH;
        p->voltageTrip &= ~WARN_HIGH;
    }
    if (p->minMv > 3050) {
        p->voltageWarnings &= ~WARN_LOW;
        p->voltageTrip &= ~WARN_LOW;
    }
    if (high & p->previousHigh) p->voltageTrip |= WARN_HIGH;
    if (low & p->previousLow) p->voltageTrip |= WARN_LOW;
    p->previousHigh = high;
    p->previousLow = low;
    return true;
}

bool Protection_Env(BatteryProtection *p, const uint8_t *d, uint32_t now)
{
    if (!BmsCan_Accept(&p->env, ENV_CAN_ID, d, now)) return false;
    uint16_t rh = (uint16_t)((unsigned)d[2] << 8 | d[3]);
    int16_t t = (int16_t)((unsigned)d[0] << 8 | d[1]);
    p->sensorOK = d[4] == 0 && rh <= 10000u && t >= -4000 && t <= 12500;
    if (!p->sensorOK) {
        if (p->sensorErrors < 3) ++p->sensorErrors;
        return true;
    }
    p->sensorErrors = 0;
    float temp = t / 100.0f;
    float margin = 1000.0f; /* At zero RH there is no finite dew point. */
    if (rh != 0u) {
        float gamma = logf(rh / 10000.0f) + 17.62f * temp / (243.12f + temp);
        margin = temp - 243.12f * gamma / (17.62f - gamma);
    }
    if (margin < 3.0f || rh > 8500u) p->condensation = true;
    if (margin > 5.0f && rh < 8000u) p->condensation = false;
    p->coolingDemand = t < 3500 ? 0u : t >= 4500 ? 100u : 30u + (unsigned)(t - 3500) * 70u / 1000u;
    if (p->condensation && p->coolingDemand < 50u) p->coolingDemand = 50u;
    p->hot = t > TEMP_LIMIT_CENTI_C;
    if (t > 5500) p->heatTrip = true;
    if (t < 5000) p->heatTrip = false;
    return true;
}

void Protection_Tick(BatteryProtection *p, uint32_t now, bool online, bool start, bool reset)
{
    bool cellsFresh = p->cells.seen && now - p->cells.lastGood < 3u * CELL_PERIOD_MS;
    bool envFresh = p->env.seen && now - p->env.lastGood < ENV_TIMEOUT_MS;
    bool connected = online && cellsFresh && envFresh && p->info;
    bool ready = connected && p->sensorOK;
    uint8_t faults = p->voltageTrip;
    if (p->heatTrip) faults |= WARN_HOT;
    if (p->sensorErrors == 3 || p->invalidVoltage) faults |= WARN_SENSOR;
    if (p->cells.linkFault || p->env.linkFault) faults |= WARN_E2E;
    if (!cellsFresh) {
        p->previousHigh = p->previousLow = 0;
        p->cells.good = 0;
    }
    if (!envFresh) p->env.good = 0;
    if (p->state == BMU_INIT) p->state = BMU_SELF_CHECK;
    if (!connected && (p->state != BMU_SELF_CHECK || now >= 2000u)) faults |= WARN_CAN;
    if (faults) {
        p->latched |= faults;
        p->state = BMU_FAULT;
    }
    uint8_t warnings = p->voltageWarnings | (p->hot ? WARN_HOT : 0);
    if (p->condensation) warnings |= WARN_DEW;
    if (p->env.seen && !p->sensorOK) warnings |= WARN_SENSOR;
    switch (p->state) {
    case BMU_SELF_CHECK:
        if (ready) p->state = BMU_STANDBY;
        break;
    case BMU_FAULT:
        if (faults || !ready || p->cells.good < 3 || p->env.good < 3 ||
            (warnings & p->latched & (WARN_HIGH | WARN_LOW))) {
            p->recovering = false;
        } else {
            if (!p->recovering) p->recoverySince = now;
            p->recovering = true;
            if (reset && now - p->recoverySince >= 2000u) {
                p->latched = 0;
                p->recovering = false;
                p->state = BMU_STANDBY;
            }
        }
        break;
    case BMU_STANDBY:
        if (start && ready) {
            p->prechargeSince = now;
            p->state = BMU_PRECHARGE;
        }
        break;
    case BMU_PRECHARGE:
        if (now - p->prechargeSince >= 500u) p->state = warnings ? BMU_WARNING : BMU_ACTIVE;
        break;
    case BMU_ACTIVE:
    case BMU_WARNING:
        p->state = warnings ? BMU_WARNING : BMU_ACTIVE;
        break;
    default: break;
    }
    p->flags = p->state == BMU_FAULT ? p->latched : warnings;
    p->fanPercent = p->state == BMU_FAULT ? 100u : p->coolingDemand;
    p->contactorClosed = p->state == BMU_ACTIVE || p->state == BMU_WARNING;
}
