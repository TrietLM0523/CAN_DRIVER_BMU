#ifndef BMU_CONSOLE_H
#define BMU_CONSOLE_H
#include "protection.h"
void Console_Init(void);
unsigned Console_Keys(void);
void Console_Service(uint32_t now, const BatteryProtection *pack, const volatile uint16_t mv[4],
                     uint8_t tec, uint8_t rec, unsigned errorState);
#endif
