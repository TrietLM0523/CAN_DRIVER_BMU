#ifndef BMU_SCHED_H
#define BMU_SCHED_H
#include "Platform_Types.h"
extern volatile uint8 Bmu_Tec, Bmu_Rec;
void Sched_Run(uint32 ms);
#endif
