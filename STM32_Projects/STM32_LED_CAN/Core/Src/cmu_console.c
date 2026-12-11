#include "cmu_console.h"
#include "cell_adc.h"
#include "main.h"
#include <string.h>

/* USART1 115200 8N1 on PA9 TX and PA10 RX. Accept one bench mode per line. */
static char input[64];
static volatile unsigned head, tail;

void CmuConsole_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();
    GPIO_InitTypeDef pin = {.Pin=GPIO_PIN_9,.Mode=GPIO_MODE_AF_PP,.Speed=GPIO_SPEED_FREQ_HIGH};
    HAL_GPIO_Init(GPIOA, &pin);
    pin.Pin=GPIO_PIN_10; pin.Mode=GPIO_MODE_INPUT; pin.Pull=GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &pin);
    USART1->BRR = (HAL_RCC_GetPCLK2Freq() + 57600u) / 115200u;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    HAL_NVIC_SetPriority(USART1_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

void USART1_IRQHandler(void)
{
    uint32_t sr = USART1->SR;
    char c = (char)USART1->DR;
    unsigned next = (head + 1u) % sizeof input;
    if ((sr & USART_SR_RXNE) && !(sr & (USART_SR_ORE|USART_SR_FE|USART_SR_NE)) && next != tail) {
        input[head] = c;
        head = next;
    }
}

void CmuConsole_Service(void)
{
    static const char *const modes[] = {"adc","charge","discharge","balanced","hot","humid","missing",
        "crc","replay","short","alarm","rtt","invalid","sensor","listen"};
    static char line[16];
    static unsigned used;
    static const char *reply;
    if (reply && (USART1->SR & USART_SR_TXE)) {
        USART1->DR = *reply++;
        if (!*reply) reply = NULL;
    }
    if (reply) return;
    while (head != tail) {
        char c = input[tail];
        tail = (tail + 1u) % sizeof input;
        if (c == '\r' || c == '\n') {
            if (!used) continue;
            reply = "ERR\r\n";
            if (used < sizeof line) {
                line[used] = 0;
                for (unsigned i=0; i<sizeof modes / sizeof modes[0]; ++i) {
                    if (!strcmp(line,modes[i])) { CellSimMode = i; reply = "OK\r\n"; break; }
                }
            }
            used = 0;
            return;
        }
        if (used < sizeof line) line[used++] = c;
    }
}
