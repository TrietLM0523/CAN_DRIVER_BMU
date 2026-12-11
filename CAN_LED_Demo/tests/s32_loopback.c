/* RAM-only harness. The flash firmwares never link this file. */
#include "Board.h"
#include "Can_FlexCan.h"
#include "S32K144.h"

void __real_Can_Init(const Can_ConfigType *cfg);
void __real_Can_MainFunction_Read(void);

void __wrap_Can_Init(const Can_ConfigType *cfg)
{
    __real_Can_Init(cfg);
    Flex_Loopback(true);
}

/* Inject through MB9, leaving MB8 exclusively for the application's echo. */
static const struct { Can_IdType id; uint8 length, byte; } frames[] = {
    {0x110u, 1u, 0u}, {0x110u, 1u, 0u}, {0x120u, 1u, 1u},
    {0x110u, 2u, 2u}, {0x110u, 1u, 2u}, {0x110u, 1u, 0xffu}
};
volatile uint32 LedPinSamples[sizeof frames / sizeof frames[0]];
volatile uint32 LedInjectErrors;
volatile uint32 LedReadyPins, LedIdlePins;

void LedTestFinished(void)
{
    for (;;) __asm volatile ("wfi");
}

void __wrap_Can_MainFunction_Read(void)
{
    static uint32 polls, sent;
    __real_Can_MainFunction_Read();
    /* Allow the ready pulse to finish, then leave 50 ms between frames. */
    ++polls;
    uint32 litPins = ~PTD->PDOR & (BOARD_RGB_RED | BOARD_RGB_GREEN | BOARD_RGB_BLUE);
    if (polls == 4u) LedReadyPins = litPins;
    if (polls == 48u) LedIdlePins = litPins;
    if (polls < 50u || polls % 10u != 0u) return;
    if (sent) {
        LedPinSamples[sent - 1u] = litPins;
    }
    if (sent == sizeof frames / sizeof frames[0]) LedTestFinished();
    uint8 bytes[2] = { frames[sent].byte, 0u };
    Can_PduType request = { .length = frames[sent].length, .id = frames[sent].id, .sdu = bytes };
    if (!Flex_Load(9u, &request, false)) ++LedInjectErrors;
    ++sent;
}
