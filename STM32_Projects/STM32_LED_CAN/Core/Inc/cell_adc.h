#ifndef CELL_ADC_H
#define CELL_ADC_H

#include <stdbool.h>
#include "thermal_can.h"

typedef struct {
    uint16_t raw[CELL_COUNT], pinMv[CELL_COUNT], cellMv[CELL_COUNT];
    uint32_t samples, errors;
    bool active, valid;
} CellAdcSample;

extern CellAdcSample CmuCells;
enum CellBenchMode {
    CELL_ADC, CELL_CHARGE, CELL_DISCHARGE, CELL_BALANCED, CELL_HOT, CELL_HUMID,
    CELL_MISSING, CELL_BAD_CRC, CELL_REPLAY, CELL_SHORT, CELL_ALARM, CELL_RTT,
    CELL_IMPLAUSIBLE, CELL_SENSOR_ERROR, CELL_LISTEN
};
extern volatile uint8_t CellSimMode;
extern uint8_t CellSource;
extern uint16_t CellTxMv[CELL_COUNT];
bool CellSample_Update(uint32_t now);
bool CellAdc_Read(void);

#endif
