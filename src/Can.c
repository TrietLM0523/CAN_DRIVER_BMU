#include <stddef.h>
#include <string.h>
#include "Can_Internal.h"
#include "Can_FlexCan.h"
#include "CanIf_Can.h"
#include "Det.h"
#include "SchM_Can.h"

static const Can_ConfigType *config;
static struct {
    bool ready, changing, notify, busOffStop, recovering;
    Can_ControllerStateType mode, target;
    uint32 irqDepth;
    uint8 busOffTec, busOffRec;
    struct { bool pending; PduIdType swPduHandle; } tx[CAN_HW_OBJECT_COUNT];
} Can_State;

static Std_ReturnType error(uint8 sid, uint8 code)
{
#if CAN_DEV_ERROR_DETECT == STD_ON
    (void)Det_ReportError(CAN_MODULE_ID, CAN_INSTANCE_ID, sid, code);
#else
    (void)sid; (void)code;
#endif
    return E_NOT_OK;
}
static bool valid(uint8 controller, uint8 sid)
{
    if (!Can_State.ready) { error(sid, CAN_E_UNINIT); return false; }
    if (controller != 0u) { error(sid, CAN_E_PARAM_CONTROLLER); return false; }
    return true;
}
static bool output(uint8 controller, uint8 sid, const void *ptr)
{
    if (!valid(controller, sid)) return false;
    if (ptr == NULL) { error(sid, CAN_E_PARAM_POINTER); return false; }
    return true;
}
void Can_Init(const Can_ConfigType *cfg)
{
    if (Can_State.ready) { error(0u, CAN_E_TRANSITION); return; }
    if (cfg == NULL) { error(0u, CAN_E_PARAM_POINTER); return; }
    /* This linked variant supports the single generated config set. */
    if (cfg != &Can_ConfigSets[0] || !Flex_Init(cfg)) { error(0u, CAN_E_INIT_FAILED); return; }
    config = cfg;
    Can_State.ready = true;
    Can_State.mode = CAN_CS_STOPPED;
}
void Can_DeInit(void)
{
    if (!Can_State.ready || Can_State.mode == CAN_CS_STARTED || Can_State.changing) {
        error(0x10u, CAN_E_TRANSITION); return;
    }
    if (!Flex_Disable()) { error(0x10u, CAN_E_TRANSITION); return; }
    config = NULL;
    memset(&Can_State, 0, sizeof Can_State);
}
#if CAN_VERSION_INFO_API == STD_ON
void Can_GetVersionInfo(Std_VersionInfoType *v)
{
    if (!v) { error(CAN_GET_VERSION_INFO_SID, CAN_E_PARAM_POINTER); return; }
    *v = (Std_VersionInfoType){CAN_VENDOR_ID, CAN_MODULE_ID, CAN_SW_MAJOR_VERSION,
                               CAN_SW_MINOR_VERSION, CAN_SW_PATCH_VERSION};
}
#endif
static bool finishMode(void)
{
    if (!Flex_ModeAck(Can_State.target, Can_State.recovering)) return false;
    Can_State.mode = Can_State.target;
    Can_State.changing = false;
    if (Can_State.mode == CAN_CS_STOPPED) {
        Flex_ResetObjects(config);
        memset(Can_State.tx, 0, sizeof Can_State.tx);
    }
    if (Can_State.busOffStop) {
        Flex_ClearBusOff();
        Can_State.busOffStop = false;
        Can_State.recovering = true;
        CanIf_ControllerBusOff(0u);
    } else {
        if (Can_State.mode == CAN_CS_STARTED) Can_State.recovering = false;
        Can_State.notify = true;
    }
    return true;
}
void Can_MainFunction_Mode(void)
{
    if (!Can_State.ready) return;
    if (Can_State.changing) (void)finishMode();
    if (Can_State.notify) {
        Can_State.notify = false;
        CanIf_ControllerModeIndication(0u, Can_State.mode);
    }
}
Std_ReturnType Can_SetControllerMode(uint8 c, Can_ControllerStateType target)
{
    if (!valid(c, 3u)) return E_NOT_OK;
    if (Can_State.changing) {
        /* Only the upper layer may reissue a timed-out bus-off restart. */
        if (!Can_State.recovering || Can_State.target != CAN_CS_STARTED ||
            target != CAN_CS_STARTED) return E_NOT_OK;
        Flex_RequestMode(target, true);
        return finishMode() ? E_OK : E_NOT_OK;
    }
    if (Can_State.notify) Can_MainFunction_Mode();
    Can_ControllerStateType from = Can_State.mode;
    bool allowed = (from == CAN_CS_STOPPED && (target == CAN_CS_STARTED || target == CAN_CS_SLEEP)) ||
                   (from == CAN_CS_STARTED && target == CAN_CS_STOPPED) ||
                   (from == CAN_CS_SLEEP && (target == CAN_CS_STOPPED || target == CAN_CS_SLEEP));
    if (!allowed) return error(3u, CAN_E_TRANSITION);
    Can_State.target = target;
    Can_State.changing = true;
    Flex_RequestMode(target, Can_State.recovering);
    for (uint32 n = 0; n < 10000u; ++n) if (finishMode()) return E_OK;
    /* Poll late ACK at 10 ms. GetControllerMode still returns the last ACKed mode. */
    return E_NOT_OK;
}
void Can_MainFunction_BusOff(void)
{
    if (!Can_State.ready || Can_State.mode != CAN_CS_STARTED || Can_State.busOffStop || !Flex_BusOff()) return;
    Can_State.notify = false;
    Can_State.changing = true;
    Can_State.busOffStop = true;
    uint32 counts = Flex_Counters();
    Can_State.busOffTec = (uint8)counts;
    Can_State.busOffRec = (uint8)(counts >> 8);
    Can_State.target = CAN_CS_STOPPED;
    Flex_RequestMode(CAN_CS_STOPPED, false);
    (void)finishMode();
}
Std_ReturnType Can_GetControllerMode(uint8 c, Can_ControllerStateType *out)
{
    if (!output(c, 0x12u, out)) return E_NOT_OK;
    *out = Can_State.mode;
    return E_OK;
}
Std_ReturnType Can_GetControllerErrorState(uint8 c, Can_ErrorStateType *out)
{
    if (!output(c, 0x11u, out)) return E_NOT_OK;
    *out = Flex_ErrorState();
    return E_OK;
}
Std_ReturnType Can_GetControllerRxErrorCounter(uint8 c, uint8 *out)
{
    if (!output(c, 0x30u, out)) return E_NOT_OK;
    *out = (uint8)(Flex_Counters() >> 8);
    return E_OK;
}
Std_ReturnType Can_GetControllerTxErrorCounter(uint8 c, uint8 *out)
{
    if (!output(c, 0x31u, out)) return E_NOT_OK;
    *out = (uint8)Flex_Counters();
    return E_OK;
}
bool Can_CanConfigure(uint8 c, uint8 sid)
{
    return valid(c, sid) && Can_State.mode == CAN_CS_STOPPED && !Can_State.changing;
}
Std_ReturnType Can_SetBaudrate(uint8 c, uint16 id)
{
    if (!valid(c, 0x0fu)) return E_NOT_OK;
    if (id != CAN_BAUDRATE_500K) return error(0x0fu, CAN_E_PARAM_BAUDRATE);
    if (Can_State.mode != CAN_CS_STOPPED || Can_State.changing) return E_NOT_OK;
    Flex_SetTiming(&config->controller->bitTiming);
    return E_OK;
}
void Can_DisableControllerInterrupts(uint8 c)
{
    if (!valid(c, 4u)) return;
    uint32 key = Can_EnterExclusive();
    if (Can_State.irqDepth == 0u) Flex_MaskInterrupts();
    if (Can_State.irqDepth != UINT32_MAX) ++Can_State.irqDepth;
    Can_ExitExclusive(key);
}
void Can_EnableControllerInterrupts(uint8 c)
{
    if (!valid(c, 5u)) return;
    uint32 key = Can_EnterExclusive();
    if (Can_State.irqDepth && --Can_State.irqDepth == 0u) Flex_RestoreInterrupts();
    Can_ExitExclusive(key);
}
#if CAN_WAKEUP_FUNCTIONALITY_API == STD_ON
Std_ReturnType Can_CheckWakeup(uint8 c)
{
    (void)valid(c, 0x0bu);
    return E_NOT_OK;
}
#endif
static bool running(void)
{
    return Can_State.ready && Can_State.mode == CAN_CS_STARTED && !Can_State.changing && !Flex_BusOff();
}
Std_ReturnType Can_Submit(Can_HwHandleType h, const Can_PduType *pdu, bool remote)
{
    uint8 sid = remote ? 0x82u : 6u;
    if (!valid(0u, sid)) return E_NOT_OK;
    if (h >= config->hwObjectCount || config->hwObjects[h].objectType != CAN_HTH ||
        (config->hwObjects[h].frameType == CAN_FRAME_REMOTE) != remote)
        return error(sid, CAN_E_PARAM_HANDLE);
    if (!pdu || (!remote && !pdu->sdu)) return error(sid, CAN_E_PARAM_POINTER);
    if (pdu->length > 8u) return error(sid, CAN_E_PARAM_DATA_LENGTH);
    if (pdu->id > 0x7ffu || !running()) return E_NOT_OK;
    uint32 key = Can_EnterExclusive();
    Std_ReturnType status = CAN_BUSY;
    if (!Can_State.tx[h].pending && Flex_Load(config->hwObjects[h].mailbox, pdu, remote)) {
        Can_State.tx[h].swPduHandle = pdu->swPduHandle;
        Can_State.tx[h].pending = true;
        status = E_OK;
    }
    Can_ExitExclusive(key);
    return status;
}
Std_ReturnType Can_Write(Can_HwHandleType h, const Can_PduType *pdu) { return Can_Submit(h, pdu, false); }
void Can_MainFunction_Write(void)
{
    if (!running()) return;
    for (uint8 i = 0; i < config->hwObjectCount; ++i) {
        if (!Can_State.tx[i].pending || !Flex_TxDone(&config->hwObjects[i])) continue;
        PduIdType handle = Can_State.tx[i].swPduHandle;
        Can_State.tx[i].pending = false;
        CanIf_TxConfirmation(handle);
    }
}
void Can_MainFunction_Read(void)
{
    if (!running()) return;
    for (uint8 i = 0; i < config->hwObjectCount; ++i)
        if (config->hwObjects[i].objectType == CAN_HRH) Flex_Read(&config->hwObjects[i]);
}

