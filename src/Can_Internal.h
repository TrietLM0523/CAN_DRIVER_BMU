#ifndef CAN_INTERNAL_H
#define CAN_INTERNAL_H
#include <stdbool.h>
#include "Can.h"
bool Can_CanConfigure(uint8 controller, uint8 sid);
Std_ReturnType Can_Submit(Can_HwHandleType h, const Can_PduType *pdu, bool remote);
#endif
