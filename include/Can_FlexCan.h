#ifndef CAN_FLEXCAN_H
#define CAN_FLEXCAN_H
#include <stdbool.h>
#include "Can.h"
bool Flex_Init(const Can_ConfigType *cfg);
bool Flex_Disable(void);
void Flex_RequestMode(Can_ControllerStateType target, bool recovering);
bool Flex_ModeAck(Can_ControllerStateType target, bool recovering);
void Flex_ResetObjects(const Can_ConfigType *cfg);
void Flex_SetTiming(const Can_BitTimingConfigType *timing);
void Flex_Loopback(bool enabled);
void Flex_MaskInterrupts(void);
void Flex_RestoreInterrupts(void);
Can_ErrorStateType Flex_ErrorState(void);
bool Flex_BusOff(void);
void Flex_ClearBusOff(void);
uint32 Flex_Counters(void);
bool Flex_Load(uint8 mb, const Can_PduType *pdu, bool remote);
bool Flex_TxDone(const Can_HwObjectConfigType *obj);
void Flex_Read(const Can_HwObjectConfigType *obj);
#endif
