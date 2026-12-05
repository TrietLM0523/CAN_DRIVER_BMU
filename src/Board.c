#include "Board.h"
#include "S32K144.h"

#define RGB_PINS (BOARD_RGB_RED | BOARD_RGB_GREEN | BOARD_RGB_BLUE)

void Board_InitRgb(void)
{
    PCC->PCCn[PCC_PORTD_INDEX] |= PCC_PCCn_CGC_MASK;
    PTD->PSOR = RGB_PINS; /* Preload high (off) before enabling outputs. */
    PORTD->PCR[15] = PORT_PCR_MUX(1u);
    PORTD->PCR[16] = PORT_PCR_MUX(1u);
    PORTD->PCR[0] = PORT_PCR_MUX(1u);
    PTD->PDDR |= RGB_PINS;
}

void Board_SetRgb(Board_RgbColor color)
{
    PTD->PSOR = RGB_PINS & ~(uint32_t)color;
    PTD->PCOR = RGB_PINS & (uint32_t)color;
}

bool Board_CanClockAndPins(void)
{
    if ((SCG->SOSCCSR & SCG_SOSCCSR_SOSCEN_MASK) == 0u) {
        SCG->SOSCDIV = (SCG->SOSCDIV & ~SCG_SOSCDIV_SOSCDIV2_MASK) | SCG_SOSCDIV_SOSCDIV2(1u);
        SCG->SOSCCFG = SCG_SOSCCFG_RANGE(2u) | SCG_SOSCCFG_EREFS_MASK;
        SCG->SOSCCSR = SCG_SOSCCSR_SOSCEN_MASK;
    }
    uint32_t attempts = 1000000u;
    while (!(SCG->SOSCCSR & SCG_SOSCCSR_SOSCVLD_MASK) && --attempts) {}
    if (!attempts || !(SCG->SOSCCFG & SCG_SOSCCFG_EREFS_MASK) ||
        (SCG->SOSCDIV & SCG_SOSCDIV_SOSCDIV2_MASK) != SCG_SOSCDIV_SOSCDIV2(1u)) return false;
    PCC->PCCn[PCC_PORTE_INDEX] |= PCC_PCCn_CGC_MASK;
    PORTE->PCR[4] = PORT_PCR_MUX(5u);
    PORTE->PCR[5] = PORT_PCR_MUX(5u);
    PCC->PCCn[PCC_FlexCAN0_INDEX] |= PCC_PCCn_CGC_MASK;
    return true;
}
