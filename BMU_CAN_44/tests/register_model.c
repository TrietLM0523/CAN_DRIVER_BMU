/* Minimal external stimuli for the host tests. No simulated time or arbitration. */
#include "S32K144.h"
#include "Board.h"
#include <string.h>
CAN_Type Can_TestRegs;
bool Test_HoldAck, Test_ClockOK = true;
bool Board_CanClockAndPins(void) { return Test_ClockOK; }
Board_RgbColor Test_LedColor;
void Board_SetRgb(Board_RgbColor color) { Test_LedColor = color; }

void Can_TestStep(void)
{
    CAN_Type *h = &Can_TestRegs;
    if (Test_HoldAck) return;
    if (h->MCR & CAN_MCR_SOFTRST_MASK) {
        h->MCR &= ~CAN_MCR_SOFTRST_MASK;
        h->ECR = 0u;
        h->ESR1 = 0u;
    }
    h->MCR &= ~(CAN_MCR_LPMACK_MASK | CAN_MCR_FRZACK_MASK | CAN_MCR_NOTRDY_MASK);
    if (h->MCR & CAN_MCR_MDIS_MASK) h->MCR |= CAN_MCR_LPMACK_MASK | CAN_MCR_NOTRDY_MASK;
    else if (h->MCR & CAN_MCR_HALT_MASK) h->MCR |= CAN_MCR_FRZACK_MASK | CAN_MCR_NOTRDY_MASK;
}

/* External completion, gated by the actual mailbox command, ID and HW masks. */
void Test_Complete(unsigned index)
{
    CAN_Type *h = &Can_TestRegs;
    volatile uint32_t *tx = &h->RAMn[4u*index];
    if ((tx[0] >> 24) != 12u || (h->MCR & CAN_MCR_NOTRDY_MASK)) return;
    bool remote = (tx[0] & CAN_WMBn_CS_RTR_MASK) != 0u;
    if (!remote && (h->CTRL1 & CAN_CTRL1_LPB_MASK) && !(h->MCR & CAN_MCR_SRXDIS_MASK)) {
        for (unsigned i = 0u; i < 32u; ++i) {
            volatile uint32_t *rx = &h->RAMn[4u*i];
            if ((rx[0] >> 24) != 4u || ((rx[1] ^ tx[1]) & h->RXIMR[i])) continue;
            rx[0] = (2u << 24) | (tx[0] & CAN_WMBn_CS_DLC_MASK);
            rx[1] = tx[1]; rx[2] = tx[2]; rx[3] = tx[3];
            h->IFLAG1 |= 1ul << i;
            break;
        }
    }
    tx[0] = (remote ? 4u : 8u) << 24;
    h->IFLAG1 |= 1ul << index;
}
