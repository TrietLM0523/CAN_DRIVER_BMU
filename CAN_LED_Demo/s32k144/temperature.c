#include "Board.h"
#include "CanIf_Can.h"
#include "S32K144.h"
#include "system_S32K144.h"
#include "thermal_can.h"
#include "protection.h"
#include "Can_Ext.h"
#include "console.h"

enum { CELL_HRH = 1u, ENV_HRH = 2u, STATUS_HTH = 5u, BLINK_HALF_MS = 250u };
static volatile uint32 millis;
BatteryProtection Pack;
static uint32 warningSinceMs;
static uint32 restartAt;
static uint8 restartAttempts, lastTec, lastRec;
static Can_ErrorStateType lastErrorState;
static bool restarting;

volatile struct {
    Can_ControllerStateType mode;
    uint32 lastRxMs, rxCount, txConfirmed, busOff;
    int16_t temperatureCentiC;
    uint8 sensorStatus, lastCounter, warning;
    Board_RgbColor color;
} Thermal;

volatile struct {
    uint16_t millivolts[CELL_COUNT];
    uint8_t data[THERMAL_DLC];
    uint32_t rxCount, lastRxMs;
} BmuCells;

void SysTick_Handler(void) { ++millis; }

void CanIf_RxIndication(const Can_HwType *mb, const PduInfoType *pdu)
{
    if (mb->ControllerId != 0u || pdu->SduLength != THERMAL_DLC) return;
    const uint8 *d = pdu->SduDataPtr;
    if (mb->Hoh == 4u && mb->CanId == TEST_REQ_ID) {
        (void)CanIf_Transmit(7u, pdu);
        return;
    }
    if (mb->Hoh == 0u && mb->CanId == ALARM_CAN_ID) {
        static uint8 last = 0xff;
        static uint32 receivedAt;
        if (d[6] < 15 && (d[6] != last || millis - receivedAt >= ENV_TIMEOUT_MS) &&
            d[7] == ThermalCan_Crc(ALARM_CAN_ID,d) && d[0] && !(d[0] & ~(WARN_SENSOR | WARN_HOT))) {
            last = d[6];
            receivedAt = millis;
            if (d[0] & WARN_HOT) Pack.heatTrip = true;
            Pack.latched |= d[0];
            Pack.state = BMU_FAULT;
            Pack.recovering = false;
            Pack.contactorClosed = false;
        }
        return;
    }
    if (mb->Hoh == CELL_HRH && mb->CanId == CELL_CAN_ID) {
        if (!Protection_Cells(&Pack, d, millis)) return;
        uint16_t mv[CELL_COUNT];
        CellCan_Unpack(d, mv);
        for (unsigned i = 0; i < CELL_COUNT; ++i) BmuCells.millivolts[i] = mv[i];
        for (unsigned i = 0; i < THERMAL_DLC; ++i) BmuCells.data[i] = d[i];
        BmuCells.lastRxMs = millis;
        ++BmuCells.rxCount;
        return;
    }
    if (mb->Hoh == 3u && mb->CanId == 0x300u) {
        Pack.info = d[3] == CELL_COUNT;
        return;
    }
    if (mb->Hoh != ENV_HRH || mb->CanId != ENV_CAN_ID ||
        !Protection_Env(&Pack, d, millis)) return;
    Thermal.temperatureCentiC = (int16_t)((uint16_t)d[0] << 8 | d[1]);
    Thermal.sensorStatus = d[4];
    Thermal.lastCounter = d[6];
    Thermal.lastRxMs = millis;
    ++Thermal.rxCount;
}

void CanIf_TxConfirmation(PduIdType handle)
{
    if (handle == STATUS_HTH) ++Thermal.txConfirmed;
}

void CanIf_ControllerModeIndication(uint8 controller, Can_ControllerStateType mode)
{
    (void)controller;
    Thermal.mode = mode;
}

void CanIf_ControllerBusOff(uint8 controller)
{
    (void)controller;
    Thermal.mode = CAN_CS_STOPPED;
    Pack.info = false;
    Pack.latched |= WARN_CAN;
    Pack.state = BMU_FAULT;
    Pack.contactorClosed = false;
    Pack.recovering = false;
    Pack.cells.good = Pack.env.good = 0;
    restarting = true;
    restartAt = millis + (restartAttempts < 3u ? 100u : 1000u);
    ++Thermal.busOff;
}

/* Kit buttons are active high; accept a new edge after 25 ms of stability. */
static unsigned buttonEdges(uint32 now)
{
    static unsigned raw, stable;
    static uint32 changed;
    unsigned pins = (PTC->PDIR >> 12) & 3u;
    if (pins != raw) { raw = pins; changed = now; }
    if (now - changed < 25u) return 0;
    unsigned pressed = raw & ~stable;
    stable = raw;
    return pressed;
}

static void updateWarning(uint32 now)
{
    static uint32 lastQuery = (uint32)-500;
    bool online = Thermal.mode == CAN_CS_STARTED;
    if (!Pack.info && online && now - lastQuery >= 500u) {
        if (Can_Ext_SendRemote(8u) == E_OK) lastQuery = now;
    }
    unsigned keys = buttonEdges(now) | Console_Keys();
    Protection_Tick(&Pack, now, online, keys & 1u, keys & 2u);
    if (Thermal.warning != Pack.flags) warningSinceMs = now;
    Thermal.warning = Pack.flags;
    bool blinkOff = ((now - warningSinceMs) / BLINK_HALF_MS) % 2u;
    Board_RgbColor color = BOARD_RGB_BLUE;
    if (Pack.state == BMU_FAULT || (Pack.flags & WARN_SENSOR)) color = BOARD_RGB_RED;
    else if (Pack.flags & WARN_HOT) color = blinkOff ? BOARD_RGB_OFF : BOARD_RGB_RED;
    else if (Pack.flags) color = BOARD_RGB_RED | BOARD_RGB_GREEN;
    else if (Pack.state == BMU_ACTIVE) color = BOARD_RGB_GREEN;
    else if (Pack.state == BMU_PRECHARGE) color = blinkOff ? BOARD_RGB_OFF : BOARD_RGB_GREEN;
    else if (Pack.state == BMU_SELF_CHECK && blinkOff) color = BOARD_RGB_OFF;
    if (color != Thermal.color) {
        Thermal.color = color;
        Board_SetRgb(color);
    }
}

static void publishStatus(uint32 now)
{
    static uint32 lastQueuedMs;
    static uint8 counter;
    if (Thermal.mode != CAN_CS_STARTED ||
        now - lastQueuedMs < STATUS_PERIOD_MS) return;
    uint8 data[THERMAL_DLC] = {0u};
    data[0] = Pack.state;
    data[1] = Thermal.warning;
    data[2] = 0xffu; /* SOC unavailable: no current measurement or cell model. */
    data[3] = Pack.fanPercent;
    data[4] = lastTec;
    data[5] = lastRec;
    data[6] = counter;
    data[7] = ThermalCan_Crc(STATUS_CAN_ID, data);
    PduInfoType pdu = {.SduLength = THERMAL_DLC, .SduDataPtr = data};
    if (CanIf_Transmit(STATUS_HTH, &pdu) == E_OK) {
        counter = (uint8)((counter + 1u) % 15u);
        lastQueuedMs = now;
    }
}

static void publishCommand(uint32 now)
{
    static uint32 last;
    static uint8 seq;
    if (Thermal.mode != CAN_CS_STARTED || now-last < CMD_PERIOD_MS) return;
    uint8 data[8] = {0};
    if (Pack.contactorClosed) data[0] = Pack.balanceMask;
    data[6] = seq;
    data[7] = ThermalCan_Crc(CMD_CAN_ID, data);
    PduInfoType cmd = {.SduLength=8u, .SduDataPtr=data};
    if (CanIf_Transmit(6u,&cmd) == E_OK) { last = now; seq = (seq+1u)%15u; }
}

int main(void)
{
    Board_InitRgb();
    PCC->PCCn[PCC_PORTC_INDEX] |= PCC_PCCn_CGC_MASK;
    PORTC->PCR[12] = PORTC->PCR[13] = PORT_PCR_MUX(1u);
    PTC->PDDR &= ~(3u << 12);
    updateWarning(0u);
    SystemCoreClockUpdate();
    S32_SysTick->RVR = SystemCoreClock / 1000u - 1u;
    S32_SysTick->CVR = 0u;
    S32_SysTick->CSR = S32_SysTick_CSR_CLKSOURCE_MASK | S32_SysTick_CSR_TICKINT_MASK |
                       S32_SysTick_CSR_ENABLE_MASK;
    Can_Init(&Can_ConfigSets[0]);
    Can_ControllerStateType mode;
    if (Can_GetControllerMode(0u, &mode) != E_OK || mode != CAN_CS_STOPPED)
        for (;;) __asm volatile ("wfi");
    Thermal.mode = mode;
    Console_Init();
    (void)Can_SetControllerMode(0u, CAN_CS_STARTED);
    uint32 lastIo = millis, lastMode = millis;
    for (;;) {
        uint32 now = millis;
        if (now - lastMode >= 10u) {
            lastMode = now;
            Can_MainFunction_BusOff();
            Can_MainFunction_Mode();
            (void)Can_GetControllerTxErrorCounter(0u,&lastTec);
            (void)Can_GetControllerRxErrorCounter(0u,&lastRec);
            (void)Can_GetControllerErrorState(0u,&lastErrorState);
            if (restarting && Thermal.mode == CAN_CS_STOPPED && (int32_t)(now-restartAt) >= 0) {
                if (restartAttempts < 3u) ++restartAttempts;
                restartAt = now + (restartAttempts < 3u ? 100u : 1000u);
                (void)Can_SetControllerMode(0u, CAN_CS_STARTED);
            }
            if (restarting && Thermal.mode == CAN_CS_STARTED && Pack.info && Pack.cells.good >= 3u &&
                Pack.env.good >= 3u) { restarting = false; restartAttempts = 0u; }
        }
        if (now - lastIo >= 5u) {
            lastIo = now;
            Can_MainFunction_Write();
            Can_MainFunction_Read();
            updateWarning(millis);
            publishStatus(millis);
            publishCommand(millis);
        }
        Console_Service(millis, &Pack, BmuCells.millivolts, lastTec, lastRec, lastErrorState);
        __asm volatile ("wfi");
    }
}
