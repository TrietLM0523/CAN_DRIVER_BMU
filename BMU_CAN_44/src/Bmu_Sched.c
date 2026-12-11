#include <stdbool.h>
#include <stddef.h>
#include "Bmu_Sched.h"
#include "Board.h"
#include "CanIf_Can.h"
#include "Can_Ext.h"
volatile uint8 Bmu_Tec, Bmu_Rec;
volatile Can_ErrorStateType Bmu_ErrorState;
/* TV1 integration payload. State, protection flags and actuator fields belong
 * to the upper-layer BMS. At bring-up they stay in INIT with outputs off. */
static void transmitPeriodic(PduIdType id, uint8 *counter)
{
    uint8 data[8] = {0u};
    if (id == 5u) { data[4] = Bmu_Tec; data[5] = Bmu_Rec; }
    data[6] = *counter;
    uint8 crc = 0xffu;
    for (uint8 i = 0; i < 8u; ++i) {
        crc ^= i == 0u ? (uint8)Can_ConfigSets[0].hwObjects[id].canId : data[i-1u];
        for (uint8 bit = 0; bit < 8u; ++bit)
            crc = (uint8)((crc << 1u) ^ ((crc & 0x80u) ? 0x1du : 0u));
    }
    data[7] = crc ^ 0xffu;
    PduInfoType pdu = {data, NULL, 8u};
    if (CanIf_Transmit(id, &pdu) == E_OK) *counter = (uint8)((*counter + 1u) % 15u);
}

/* Sample every 10 ms. A queued transmit alone must not light the activity LED. */
static void updateCanLed(uint32 ms)
{
    static uint32 lastEvents;
    static uint8 activeTicks;
    uint32 events = CanIf_Trace.txCount + (CanIf_Trace.rxCalls - CanIf_Trace.rejected);
    Can_ControllerStateType mode;
    Board_RgbColor color = BOARD_RGB_RED;
    if (Can_GetControllerMode(0u, &mode) == E_OK && mode == CAN_CS_STARTED &&
        Bmu_ErrorState != CAN_ERRORSTATE_BUSOFF) {
        if (events != lastEvents) activeTicks = 100u;
        else if (activeTicks > 0u) --activeTicks;
        color = (ms % 1000u < 500u) ?
            (activeTicks ? BOARD_RGB_GREEN : BOARD_RGB_BLUE) : BOARD_RGB_OFF;
    } else {
        activeTicks = 0u;
    }
    lastEvents = events;
    Board_SetRgb(color);
}

void Sched_Run(uint32 ms)
{
    static uint8 statusCounter, cmdCounter, attempts;
    static uint32 seenBusOff, retryAt;
    static bool retry;
    if (ms % 10u == 0u) {
        Can_MainFunction_BusOff();
        Can_MainFunction_Mode();
        uint8 tec, rec;
        Can_ErrorStateType state;
        if (Can_GetControllerErrorState(0u, &state) == E_OK) Bmu_ErrorState = state;
        if (Can_Ext_GetErrorCounters(0u, &tec, &rec) == E_OK) { Bmu_Tec = tec; Bmu_Rec = rec; }
        if (seenBusOff != CanIf_Trace.busOffCount) {
            seenBusOff = CanIf_Trace.busOffCount;
            retryAt = ms + (attempts < 3u ? 100u : 1000u);
            retry = true;
        }
        if (retry && (int32_t)(ms - retryAt) >= 0) {
            Can_ControllerStateType mode;
            (void)Can_GetControllerMode(0u, &mode);
            if (mode == CAN_CS_STARTED) retry = false;
            else {
                if (attempts < 3u) ++attempts;
                retry = Can_SetControllerMode(0u, CAN_CS_STARTED) != E_OK;
                retryAt = ms + (attempts < 3u ? 100u : 1000u);
            }
        }
        static uint32 confirmed;
        if (CanIf_Trace.txCount != confirmed) {
            confirmed = CanIf_Trace.txCount;
            if (!retry) attempts = 0u;
        }
    }
    if (ms % 5u == 0u) { Can_MainFunction_Read(); Can_MainFunction_Write(); }
    if (ms % 10u == 0u) updateCanLed(ms);
    if (ms % 100u == 0u) transmitPeriodic(5u, &statusCounter);
    if (ms % 500u == 0u) transmitPeriodic(6u, &cmdCounter);
}
