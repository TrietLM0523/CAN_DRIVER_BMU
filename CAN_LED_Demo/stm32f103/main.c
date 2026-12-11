#include "stm32f1xx_hal.h"

enum { REQUEST_ID = 0x110u, REPLY_ID = 0x200u };
#define RGB_PINS (GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2)
static CAN_HandleTypeDef hcan;
static const uint16_t colors[] = { GPIO_PIN_0, GPIO_PIN_1, GPIO_PIN_2 };
static unsigned nextColor;
volatile struct {
    uint32_t bootError, txQueued, rxCount, readErrors, sendErrors, lastRxId;
    uint8_t lastTxByte, lastRxByte, lastDlc;
    uint16_t colorPin;
} StmLed;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void fail(uint32_t code)
{
    StmLed.bootError = code;
    for (;;) __WFI();
}

static void initClock(void)
{
    /* Blue Pill with 8 MHz external crystal. CAN1 is clocked from APB1. */
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLMUL = RCC_PLL_MUL9;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) fail(1u);

    RCC_ClkInitTypeDef clk = {0};
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK) fail(2u);
}

static void initLeds(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA, RGB_PINS, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    GPIO_InitTypeDef gpio = {0};
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin = RGB_PINS;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOC, &gpio);
}

static void initCan(void)
{
    hcan.Instance = CAN1;
    hcan.Init.Prescaler = 9u;
    hcan.Init.Mode = CAN_MODE_NORMAL;
    hcan.Init.SyncJumpWidth = CAN_SJW_1TQ;
    hcan.Init.TimeSeg1 = CAN_BS1_6TQ;
    hcan.Init.TimeSeg2 = CAN_BS2_1TQ;
    hcan.Init.AutoBusOff = ENABLE;
    hcan.Init.AutoRetransmission = ENABLE;
    if (HAL_CAN_Init(&hcan) != HAL_OK) fail(3u);

    CAN_FilterTypeDef filter = {0};
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterIdHigh = REPLY_ID << 5;
    filter.FilterMaskIdHigh = 0x7FFu << 5;
    filter.FilterMaskIdLow = 0x6u; /* Match IDE=0 and RTR=0. */
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterActivation = ENABLE;
    if (HAL_CAN_ConfigFilter(&hcan, &filter) != HAL_OK) fail(4u);
    if (HAL_CAN_Start(&hcan) != HAL_OK) fail(5u);
}

static void receiveReplies(void)
{
    while (HAL_CAN_GetRxFifoFillLevel(&hcan, CAN_RX_FIFO0) != 0u) {
        CAN_RxHeaderTypeDef rx;
        uint8_t data[8];
        if (HAL_CAN_GetRxMessage(&hcan, CAN_RX_FIFO0, &rx, data) != HAL_OK) {
            ++StmLed.readErrors;
            return;
        }
        if (rx.IDE != CAN_ID_STD || rx.RTR != CAN_RTR_DATA ||
            rx.StdId != REPLY_ID || rx.DLC != 1u) continue;
        StmLed.lastRxId = rx.StdId;
        StmLed.lastDlc = (uint8_t)rx.DLC;
        StmLed.lastRxByte = data[0];
        ++StmLed.rxCount;
        StmLed.colorPin = colors[nextColor];
        GPIOA->BSRR = ((uint32_t)(RGB_PINS & ~StmLed.colorPin) << 16) | StmLed.colorPin;
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
        nextColor = (nextColor + 1u) % 3u;
    }
}

static void sendRequest(void)
{
    /* At most one frame outstanding if the other board is powered off. */
    if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan) != 3u) return;
    CAN_TxHeaderTypeDef tx = { .StdId = REQUEST_ID, .IDE = CAN_ID_STD,
                               .RTR = CAN_RTR_DATA, .DLC = 1u };
    uint8_t data[8] = { (uint8_t)StmLed.txQueued };
    uint32_t mailbox;
    if (HAL_CAN_AddTxMessage(&hcan, &tx, data, &mailbox) == HAL_OK) {
        StmLed.lastTxByte = data[0];
        ++StmLed.txQueued;
    } else {
        ++StmLed.sendErrors;
    }
}

int main(void)
{
    if (HAL_Init() != HAL_OK) fail(6u);
    initClock();
    initLeds();
    initCan();
    uint32_t lastTx = HAL_GetTick();
    for (;;) {
        receiveReplies();
        uint32_t now = HAL_GetTick();
        if (now - lastTx >= 1000u) {
            lastTx = now;
            sendRequest();
        }
        __WFI(); /* SysTick wakes the main loop every millisecond. */
    }
}
