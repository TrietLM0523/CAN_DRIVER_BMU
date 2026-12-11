#include "CanIf_Can.h"
#include <stddef.h>

/* Standalone driver tests use trace callbacks; the full BMU supplies its own. */
#ifndef CANIF_APPLICATION_CALLBACKS
volatile CanIf_TraceType CanIf_Trace;
static const uint8 minDlc[] = {3u, 8u, 8u, 8u, 8u};

void CanIf_RxIndication(const Can_HwType *mb, const PduInfoType *pdu)
{
    const Can_ConfigType *cfg = &Can_ConfigSets[0];
    ++CanIf_Trace.rxCalls;
    if (!mb || !pdu || !pdu->SduDataPtr || mb->ControllerId != 0u ||
        mb->Hoh >= sizeof minDlc || mb->CanId != cfg->hwObjects[mb->Hoh].canId ||
        pdu->SduLength < minDlc[mb->Hoh] || pdu->SduLength > 8u) {
        ++CanIf_Trace.rejected;
        return;
    }
    volatile CanIf_RxRecord *rx = &CanIf_Trace.rx[mb->Hoh];
    rx->id = mb->CanId;
    rx->dlc = pdu->SduLength;
    for (uint8 i = 0; i < rx->dlc; ++i) rx->data[i] = pdu->SduDataPtr[i];
    ++rx->count;
    if (mb->Hoh == 4u) (void)CanIf_Transmit(7u, pdu);
}
void CanIf_TxConfirmation(PduIdType handle)
{
    CanIf_Trace.lastConfirmed = handle;
    ++CanIf_Trace.txCount;
}
void CanIf_ControllerBusOff(uint8 controller)
{
    if (controller == 0u) ++CanIf_Trace.busOffCount;
}
void CanIf_ControllerModeIndication(uint8 controller, Can_ControllerStateType mode)
{
    if (controller == 0u) {
        CanIf_Trace.lastMode = mode;
        ++CanIf_Trace.modeCount;
    }
}
#endif

Std_ReturnType CanIf_Transmit(PduIdType id, const PduInfoType *info)
{
    if (id < 5u || id > 7u || info == NULL || info->SduLength != 8u) return E_NOT_OK;
    Can_PduType pdu = {id, info->SduLength, Can_ConfigSets[0].hwObjects[id].canId, info->SduDataPtr};
    return Can_Write(id, &pdu);
}
