#ifndef PROTECTION_H
#define PROTECTION_H
#include <stdbool.h>
#include "thermal_can.h"


typedef struct {
    ProtectedStream cells, env;
    uint16_t minMv, maxMv, spreadMv;
    uint8_t voltageWarnings, previousHigh, previousLow, voltageTrip;
    uint8_t sensorErrors, flags, latched, balanceMask, coolingDemand, fanPercent;
    bool condensation, invalidVoltage;
    bool info, heatTrip, hot, sensorOK, recovering, contactorClosed;
    uint32_t recoverySince, prechargeSince;
    enum BmuState state;
} BatteryProtection;

bool Protection_Cells(BatteryProtection *p, const uint8_t *data, uint32_t now);
bool Protection_Env(BatteryProtection *p, const uint8_t *data, uint32_t now);
void Protection_Tick(BatteryProtection *p, uint32_t now, bool online, bool start, bool reset);
#endif
