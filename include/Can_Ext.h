#ifndef CAN_EXT_H
#define CAN_EXT_H
#include "Can.h"
Std_ReturnType Can_Ext_GetErrorCounters(uint8 controller, uint8 *tec, uint8 *rec);
Std_ReturnType Can_Ext_SetLoopback(uint8 controller, uint8 enabled);
Std_ReturnType Can_Ext_SendRemote(PduIdType swPduHandle);
#endif
