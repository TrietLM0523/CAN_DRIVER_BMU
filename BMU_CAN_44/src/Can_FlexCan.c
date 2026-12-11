#include "Can_FlexCan.h"
#include "CanIf_Can.h"
#include "Board.h"
#include "Det.h"
#include <stddef.h>
#include "S32K144.h"

#ifdef CAN_HOST_TEST
extern CAN_Type Can_TestRegs;
extern void Can_TestStep(void);
#define HW (&Can_TestRegs)
#define STEP() Can_TestStep()
static void clearFlags(volatile uint32 *reg, uint32 bits) { *reg &= ~bits; }
#else
#define HW CAN0
#define STEP() ((void)0)
static void clearFlags(volatile uint32 *reg, uint32 bits) { *reg = bits; }
#endif

enum { RX_FULL = 2, RX_EMPTY = 4, RX_OVERRUN = 6, TX_INACTIVE = 8, TX_ONCE = 12 };
#define MB_CODE(x) ((uint32)(x) << 24)
#define STD_ID_SHIFT 18u
#define ERR_MASKS (CAN_CTRL1_BOFFMSK_MASK | CAN_CTRL1_ERRMSK_MASK | CAN_CTRL1_TWRNMSK_MASK | CAN_CTRL1_RWRNMSK_MASK)
static uint32 savedMbMask, savedErrorMask;

static bool waitMcr(uint32 mask, uint32 expected)
{
    for (uint32 n = 0; n < 100000u; ++n) {
        STEP();
        if ((HW->MCR & mask) == expected) return true;
    }
    return false;
}

bool Flex_Disable(void)
{
    HW->MCR |= CAN_MCR_MDIS_MASK;
    return waitMcr(CAN_MCR_LPMACK_MASK, CAN_MCR_LPMACK_MASK);
}

void Flex_SetTiming(const Can_BitTimingConfigType *t)
{
    uint32 timing = CAN_CTRL1_PRESDIV(t->prescaler-1u) | CAN_CTRL1_PROPSEG(t->propSegTq-1u) |
        CAN_CTRL1_PSEG1(t->phaseSeg1Tq-1u) | CAN_CTRL1_PSEG2(t->phaseSeg2Tq-1u) |
        CAN_CTRL1_RJW(t->rjwTq-1u);
    const uint32 mask = CAN_CTRL1_PRESDIV_MASK | CAN_CTRL1_PROPSEG_MASK | CAN_CTRL1_PSEG1_MASK |
                        CAN_CTRL1_PSEG2_MASK | CAN_CTRL1_RJW_MASK;
    HW->CTRL1 = (HW->CTRL1 & ~mask) | timing;
}

void Flex_ResetObjects(const Can_ConfigType *cfg)
{
    /* Called with FRZACK. Re-arm every HRH and discard any old Tx or Rx event. */
    for (uint8 i = 0; i < cfg->hwObjectCount; ++i) {
        const Can_HwObjectConfigType *o = &cfg->hwObjects[i];
        volatile uint32 *mb = &HW->RAMn[4u * o->mailbox];
        mb[0] = 0u;
        mb[1] = o->canId << STD_ID_SHIFT;
        mb[0] = MB_CODE(o->objectType == CAN_HTH ? TX_INACTIVE : RX_EMPTY);
    }
    clearFlags(&HW->IFLAG1, UINT32_MAX);
}

bool Flex_Init(const Can_ConfigType *cfg)
{
    if (!Board_CanClockAndPins() || !Flex_Disable()) return false;
    HW->CTRL1 &= ~CAN_CTRL1_CLKSRC_MASK;
    HW->MCR = CAN_MCR_FRZ_MASK | CAN_MCR_HALT_MASK;
    if (!waitMcr(CAN_MCR_FRZACK_MASK | CAN_MCR_LPMACK_MASK, CAN_MCR_FRZACK_MASK)) return false;
    HW->MCR |= CAN_MCR_SOFTRST_MASK;
    if (!waitMcr(CAN_MCR_SOFTRST_MASK, 0u)) return false;
    HW->MCR = CAN_MCR_FRZ_MASK | CAN_MCR_HALT_MASK | CAN_MCR_IRMQ_MASK |
              CAN_MCR_SRXDIS_MASK | CAN_MCR_MAXMB(31u);
    if (!waitMcr(CAN_MCR_FRZACK_MASK | CAN_MCR_LPMACK_MASK, CAN_MCR_FRZACK_MASK)) return false;
    HW->CTRL1 = CAN_CTRL1_BOFFREC_MASK;
    HW->CTRL2 |= CAN_CTRL2_EACEN_MASK | CAN_CTRL2_RRS_MASK;
    HW->CBT = 0u;
    HW->IMASK1 = 0u;
    for (uint32 i = 0; i < CAN_RAMn_COUNT; ++i) HW->RAMn[i] = 0u;
    for (uint32 i = 0; i < CAN_RXIMR_COUNT; ++i) HW->RXIMR[i] = UINT32_MAX;
    Flex_SetTiming(&cfg->controller->bitTiming);
    Flex_ResetObjects(cfg);
    Flex_ClearBusOff();
    return true;
}

void Flex_RequestMode(Can_ControllerStateType mode, bool recovering)
{
    if (mode == CAN_CS_STARTED) {
        if (recovering) HW->CTRL1 &= ~CAN_CTRL1_BOFFREC_MASK;
        HW->MCR &= ~CAN_MCR_HALT_MASK;
        if (recovering) HW->CTRL1 |= CAN_CTRL1_BOFFREC_MASK;
    } else {
        HW->MCR |= CAN_MCR_FRZ_MASK | CAN_MCR_HALT_MASK;
    }
}
bool Flex_ModeAck(Can_ControllerStateType mode, bool recovering)
{
    STEP();
    if (mode != CAN_CS_STARTED) return (HW->MCR & CAN_MCR_FRZACK_MASK) != 0u;
    return !(HW->MCR & (CAN_MCR_FRZACK_MASK | CAN_MCR_NOTRDY_MASK | CAN_MCR_LPMACK_MASK))
        && (!recovering || Flex_ErrorState() != CAN_ERRORSTATE_BUSOFF);
}
void Flex_Loopback(bool enabled)
{
    if (enabled) {
        HW->MCR &= ~CAN_MCR_SRXDIS_MASK;
        HW->CTRL1 |= CAN_CTRL1_LPB_MASK;
    } else {
        HW->CTRL1 &= ~CAN_CTRL1_LPB_MASK;
        HW->MCR |= CAN_MCR_SRXDIS_MASK;
    }
}
void Flex_MaskInterrupts(void)
{
    savedMbMask = HW->IMASK1;
    savedErrorMask = HW->CTRL1 & ERR_MASKS;
    HW->IMASK1 = 0u;
    HW->CTRL1 &= ~ERR_MASKS;
}
void Flex_RestoreInterrupts(void)
{
    HW->IMASK1 = savedMbMask;
    HW->CTRL1 = (HW->CTRL1 & ~ERR_MASKS) | savedErrorMask;
}
Can_ErrorStateType Flex_ErrorState(void)
{
    uint32 field = (HW->ESR1 & CAN_ESR1_FLTCONF_MASK) >> CAN_ESR1_FLTCONF_SHIFT;
    if (field >= 2u) return CAN_ERRORSTATE_BUSOFF;
    return field == 1u ? CAN_ERRORSTATE_PASSIVE : CAN_ERRORSTATE_ACTIVE;
}
bool Flex_BusOff(void)
{
    return (HW->ESR1 & CAN_ESR1_BOFFINT_MASK) || Flex_ErrorState() == CAN_ERRORSTATE_BUSOFF;
}
void Flex_ClearBusOff(void) { clearFlags(&HW->ESR1, CAN_ESR1_BOFFINT_MASK); }
uint32 Flex_Counters(void) { return HW->ECR; }

bool Flex_Load(uint8 index, const Can_PduType *pdu, bool remote)
{
    volatile uint32 *mb = &HW->RAMn[4u * index];
    uint32 cs = mb[0];
    if ((cs >> 24) != TX_INACTIVE) {
        (void)HW->TIMER;
        return false;
    }
    uint32 words[2] = {0u, 0u};
    for (uint8 i = 0; i < pdu->length; ++i)
        words[i/4u] |= (uint32)pdu->sdu[i] << (24u - 8u*(i%4u));
    clearFlags(&HW->IFLAG1, 1ul << index);
    mb[1] = pdu->id << STD_ID_SHIFT;
    mb[2] = words[0];
    mb[3] = words[1];
    mb[0] = MB_CODE(TX_ONCE) | CAN_WMBn_CS_DLC(pdu->length) | CAN_WMBn_CS_RTR(remote);
    return true;
}

static void deliver(const Can_HwObjectConfigType *o, uint32 cs, uint32 id, const uint32 words[2])
{
    uint8 length = (uint8)((cs & CAN_WMBn_CS_DLC_MASK) >> CAN_WMBn_CS_DLC_SHIFT);
    if ((cs & (CAN_WMBn_CS_IDE_MASK | CAN_WMBn_CS_RTR_MASK)) || id != o->canId || length > 8u) return;
    uint8 bytes[8];
    for (uint8 i = 0; i < length; ++i) bytes[i] = (uint8)(words[i/4u] >> (24u - 8u*(i%4u)));
    Can_HwType mailbox = {id, o->handle, 0u};
    PduInfoType info = {bytes, NULL, length};
    CanIf_RxIndication(&mailbox, &info);
}

/* CS locks Rx. If BUSY, keep IFLAG set and retry on the next poll. */
static bool service(const Can_HwObjectConfigType *o, bool tx)
{
    uint32 flag = 1ul << o->mailbox;
    if (!(HW->IFLAG1 & flag)) return false;
    volatile uint32 *mb = &HW->RAMn[4u * o->mailbox];
    uint32 cs = mb[0];
    uint32 code = (cs >> 24) & 15u;
    bool remote = tx && o->frameType == CAN_FRAME_REMOTE;
    bool received = code == RX_FULL || code == RX_OVERRUN;
    if ((code & 1u) || (tx && (remote ? !(received || code == RX_EMPTY) : code != TX_INACTIVE))) {
        (void)HW->TIMER;
        return false;
    }
    uint32 id = (mb[1] >> STD_ID_SHIFT) & 0x7ffu;
    uint32 words[2] = {mb[2], mb[3]};
    /* After a successful RTR MB11 is an Rx MB. Retire it while servicing its
       flag; if it already captured the answer, deliver it on the logical HRH. */
    if (remote) mb[0] = MB_CODE(TX_INACTIVE);
    clearFlags(&HW->IFLAG1, flag);
    (void)HW->TIMER;
    if (code == RX_OVERRUN)
        (void)Det_ReportRuntimeError(CAN_MODULE_ID, 0u, 0x08u, CAN_E_DATALOST);
    if (received) deliver(remote ? &Can_ConfigSets[0].hwObjects[3] : o, cs, id, words);
    return true;
}
bool Flex_TxDone(const Can_HwObjectConfigType *o) { return service(o, true); }
void Flex_Read(const Can_HwObjectConfigType *o) { (void)service(o, false); }

