#include <stddef.h>
#include <stdbool.h>
#include "CanIf_Can.h"
#include "Can_Ext.h"
#include "S32K144.h"
#include "system_S32K144.h"
#include "Bmu_Sched.h"
#include "Board.h"

volatile uint32 Bmu_Millis;
volatile uint32 Bmu_BootError;
void SysTick_Handler(void) { ++Bmu_Millis; }

int main(void)
{
    Board_InitRgb();
    Can_Init(&Can_ConfigSets[0]);
    Can_ControllerStateType mode;
    if (Can_GetControllerMode(0u, &mode) != E_OK || mode != CAN_CS_STOPPED) {
        Bmu_BootError = 1u;
        Board_SetRgb(BOARD_RGB_RED);
        for (;;) __asm volatile ("wfi");
    }
    if (Can_SetControllerMode(0u, CAN_CS_STARTED) != E_OK) {
        Bmu_BootError = 2u;
        /* Allow a late hardware ACK; never queue traffic before it arrives. */
    }
    SystemCoreClockUpdate();
    S32_SysTick->RVR = SystemCoreClock / 1000u - 1u;
    S32_SysTick->CVR = 0u;
    S32_SysTick->CSR = S32_SysTick_CSR_CLKSOURCE_MASK | S32_SysTick_CSR_TICKINT_MASK |
                       S32_SysTick_CSR_ENABLE_MASK;
    uint32 served = 0u;
    bool sentRemote = false;
    for (;;) {
        if (served != Bmu_Millis) {
            Sched_Run(++served);
            if (!sentRemote) sentRemote = Can_Ext_SendRemote(8u) == E_OK;
        }
    }
}
