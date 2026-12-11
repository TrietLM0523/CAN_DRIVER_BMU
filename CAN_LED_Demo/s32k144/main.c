#include "Board.h"
#include "CanIf_Can.h"
#include "S32K144.h"
#include "system_S32K144.h"

enum { REQUEST_HRH = 1u, REPLY_HTH = 5u, REQUEST_ID = 0x110u, REPLY_ID = 0x200u };
static const Board_RgbColor colors[] = { BOARD_RGB_RED, BOARD_RGB_GREEN, BOARD_RGB_BLUE };
static unsigned nextColor;
static bool readyPulse;
static uint32 pulseStart;
static volatile uint32 millis;

volatile struct {
    Can_ControllerStateType mode;
    uint32 rxCount, txConfirmed, replyDropped, busOff;
    Can_IdType lastRxId;
    uint8 lastDlc, lastByte;
    PduIdType lastConfirmedHandle;
    Board_RgbColor color;
} S32Led;

void SysTick_Handler(void)
{
    ++millis;
}

void CanIf_RxIndication(const Can_HwType *mb, const PduInfoType *pdu)
{
    if (mb->ControllerId != 0u || mb->Hoh != REQUEST_HRH ||
        mb->CanId != REQUEST_ID || pdu->SduLength != 1u) return;

    S32Led.lastRxId = mb->CanId;
    S32Led.lastDlc = (uint8)pdu->SduLength;
    S32Led.lastByte = pdu->SduDataPtr[0];
    ++S32Led.rxCount;
    readyPulse = false;
    S32Led.color = colors[nextColor];
    Board_SetRgb(S32Led.color);
    nextColor = (nextColor + 1u) % 3u;

    /* Can_Write copies the byte to MB8 before returning. */
    Can_PduType reply = { .swPduHandle = S32Led.lastByte, .length = 1u,
                          .id = REPLY_ID, .sdu = pdu->SduDataPtr };
    if (Can_Write(REPLY_HTH, &reply) != E_OK) ++S32Led.replyDropped;
}

void CanIf_TxConfirmation(PduIdType handle)
{
    S32Led.lastConfirmedHandle = handle;
    ++S32Led.txConfirmed;
}

void CanIf_ControllerModeIndication(uint8 controller, Can_ControllerStateType mode)
{
    (void)controller;
    S32Led.mode = mode;
    if (mode == CAN_CS_STARTED && S32Led.rxCount == 0u) {
        readyPulse = true;
        pulseStart = millis;
        Board_SetRgb((Board_RgbColor)(BOARD_RGB_RED | BOARD_RGB_GREEN | BOARD_RGB_BLUE));
    }
}

void CanIf_ControllerBusOff(uint8 controller)
{
    (void)controller;
    S32Led.mode = CAN_CS_STOPPED;
    ++S32Led.busOff;
}

int main(void)
{
    Board_InitRgb();
    SystemCoreClockUpdate();
    S32_SysTick->RVR = SystemCoreClock / 1000u - 1u;
    S32_SysTick->CVR = 0u;
    S32_SysTick->CSR = S32_SysTick_CSR_CLKSOURCE_MASK | S32_SysTick_CSR_TICKINT_MASK |
                       S32_SysTick_CSR_ENABLE_MASK;
    Can_Init(&Can_ConfigSets[0]);
    Can_ControllerStateType mode;
    if (Can_GetControllerMode(0u, &mode) != E_OK || mode != CAN_CS_STOPPED) {
        for (;;) __asm volatile ("wfi");   /* Inspect Det_Last for the cause. */
    }
    S32Led.mode = mode;
    (void)Can_SetControllerMode(0u, CAN_CS_STARTED); /* Poll a late hardware ACK below. */
    uint32 lastIo = millis, lastMode = millis;
    for (;;) {
        uint32 now = millis;
        if (now - lastMode >= 10u) {
            lastMode = now;
            Can_MainFunction_BusOff();
            Can_MainFunction_Mode();
        }
        if (now - lastIo >= 5u) {
            lastIo = now;
            Can_MainFunction_Write();
            Can_MainFunction_Read();
        }
        if (readyPulse && millis - pulseStart >= 200u) {
            readyPulse = false;
            Board_SetRgb(BOARD_RGB_OFF);
        }
        __asm volatile ("wfi");
    }
}
