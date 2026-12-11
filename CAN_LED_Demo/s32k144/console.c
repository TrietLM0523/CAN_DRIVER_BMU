#include "console.h"
#include "S32K144.h"
#include <stdio.h>
#include <string.h>

static uint8_t bytes[64];
static volatile unsigned head, tail;
static bool snapshot;

void Console_Init(void)
{
    /* OpenSDA VCOM, SOSCDIV2 = 8 MHz, 8 MHz / (23 * 3) = 115942 baud. */
    PORTC->PCR[6] = PORTC->PCR[7] = PORT_PCR_MUX(2u);
    PCC->PCCn[PCC_LPUART1_INDEX] = PCC_PCCn_PCS(1u) | PCC_PCCn_CGC_MASK;
    LPUART1->BAUD = LPUART_BAUD_OSR(22u) | LPUART_BAUD_SBR(3u);
    LPUART1->CTRL = LPUART_CTRL_TE_MASK | LPUART_CTRL_RE_MASK | LPUART_CTRL_RIE_MASK;
    S32_NVIC->ISER[LPUART1_RxTx_IRQn / 32u] = 1u << (LPUART1_RxTx_IRQn % 32u);
}

void LPUART1_RxTx_IRQHandler(void)
{
    if (LPUART1->STAT & LPUART_STAT_OR_MASK) LPUART1->STAT = LPUART_STAT_OR_MASK;
    if (LPUART1->STAT & LPUART_STAT_RDRF_MASK) {
        uint8_t c = (uint8_t)LPUART1->DATA;
        unsigned next = (head + 1u) % sizeof bytes;
        if (next != tail) { bytes[head] = c; head = next; }
    }
}

unsigned Console_Keys(void)
{
    static char line[16];
    static unsigned used;
    while (tail != head) {
        char c = (char)bytes[tail];
        tail = (tail + 1u) % sizeof bytes;
        if (c == '\r' || c == '\n') {
            if (used < sizeof line) {
                line[used] = 0;
                used = 0;
                if (!strcmp(line, "START")) return 1;
                if (!strcmp(line, "RESET")) return 2;
                if (!strcmp(line, "STATUS")) snapshot = true;
            }
            used = 0;
        } else if (used < sizeof line) line[used++] = c;
    }
    return 0;
}

void Console_Service(uint32_t now, const BatteryProtection *p, const volatile uint16_t mv[4],
                     uint8_t tec, uint8_t rec, unsigned errorState)
{
    static char line[192];
    static unsigned pos, size;
    static uint32_t last;
    if (pos == size && (snapshot || now - last >= 500u)) {
        int len = snprintf(line, sizeof line,
            "{\"ms\":%lu,\"state\":%u,\"flags\":%u,\"closed\":%u,\"fan\":%u,\"balance\":%u,"
            "\"tec\":%u,\"rec\":%u,\"can\":%u,\"mv\":[%u,%u,%u,%u]}\r\n",
            (unsigned long)now, (unsigned)p->state, p->flags, p->contactorClosed, p->fanPercent,
            p->balanceMask, tec, rec, errorState, mv[0], mv[1], mv[2], mv[3]);
        if (len > 0 && (unsigned)len < sizeof line) { pos = 0; size = (unsigned)len; }
        snapshot = false;
        last = now;
    }
    if (pos < size && (LPUART1->STAT & LPUART_STAT_TDRE_MASK)) LPUART1->DATA = line[pos++];
}
