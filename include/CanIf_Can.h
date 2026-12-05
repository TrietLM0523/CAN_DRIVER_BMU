#ifndef CANIF_CAN_H
#define CANIF_CAN_H
#include "Can.h"
typedef struct {
    Can_IdType id;
    uint8 dlc;
    uint8 data[8];
    uint32 count;
} CanIf_RxRecord;
typedef struct {
    CanIf_RxRecord rx[5];
    uint32 rejected, rxCalls, txCount, busOffCount, modeCount;
    PduIdType lastConfirmed;
    Can_ControllerStateType lastMode;
} CanIf_TraceType;
extern volatile CanIf_TraceType CanIf_Trace;
void CanIf_RxIndication(const Can_HwType *mailbox, const PduInfoType *pdu);
void CanIf_TxConfirmation(PduIdType handle);
void CanIf_ControllerBusOff(uint8 controller);
void CanIf_ControllerModeIndication(uint8 controller, Can_ControllerStateType mode);
Std_ReturnType CanIf_Transmit(PduIdType pduId, const PduInfoType *info);
#endif
