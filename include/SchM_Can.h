#ifndef SCHM_CAN_H
#define SCHM_CAN_H
#include "Platform_Types.h"
/* No configured wakeup source to poll (SWS_Can_00185). */
#define Can_MainFunction_Wakeup() ((void)0)
void Can_MainFunction_Read(void);
void Can_MainFunction_Write(void);
void Can_MainFunction_BusOff(void);
void Can_MainFunction_Mode(void);
static inline uint32 Can_EnterExclusive(void)
{
    uint32 saved = 0u;
#ifndef CAN_HOST_TEST
    __asm volatile ("mrs %0, primask\n cpsid i" : "=r"(saved) :: "memory");
#endif
    return saved;
}
static inline void Can_ExitExclusive(uint32 saved)
{
#ifndef CAN_HOST_TEST
    __asm volatile ("msr primask, %0" :: "r"(saved) : "memory");
#else
    (void)saved;
#endif
}
#endif
