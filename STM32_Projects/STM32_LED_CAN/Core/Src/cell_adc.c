#include "cell_adc.h"
#include "main.h"

enum { SCANS = 8, ADC_FULL_SCALE = 4095, TIMEOUT_MS = 5 };

CellAdcSample CmuCells;
volatile uint8_t CellSimMode;
uint8_t CellSource;
uint16_t CellTxMv[CELL_COUNT];

bool CellSample_Update(uint32_t now)
{
    static uint32_t started;
    uint8_t mode = CellSimMode;
    if (mode > CELL_SENSOR_ERROR) mode = CELL_ADC;
    if (mode != CellSource) { started = now; CellSource = mode; }
    bool valid = CellAdc_Read();
    if (!mode && !valid) return false;
    for (unsigned i = 0; i < CELL_COUNT; ++i)
        CellTxMv[i] = mode ? 3400u : CmuCells.cellMv[i];
    /* Linear bench stimulus, 100 mV/s. Saturate at the ADC model endpoints. */
    uint32_t change = (now - started) / 10u;
    if (mode == 1 || mode == 2) {
        if (change > 900u) { change = 900u; started = now - 9000u; }
        CellTxMv[1] = mode == 1 ? 3400u + change : 3400u - change;
    }
    if (mode == CELL_IMPLAUSIBLE) CellTxMv[1] = 1000u;
    return true;
}
static volatile uint16_t conversions[SCANS][CELL_COUNT];

static bool calibrate(uint32_t bit)
{
    uint32_t start = HAL_GetTick();
    ADC1->CR2 |= bit;
    while (ADC1->CR2 & bit) {
        if (HAL_GetTick() - start >= TIMEOUT_MS) return false;
    }
    return true;
}

static bool configureAdc(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3,
                             .Mode = GPIO_MODE_ANALOG, .Pull = GPIO_NOPULL};
    HAL_GPIO_Init(GPIOA, &pins);

    __HAL_RCC_ADC_CONFIG(RCC_ADCPCLK2_DIV4); /* APB2 = 36 MHz, ADC1 = 9 MHz. */
    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_ADC1_FORCE_RESET();
    __HAL_RCC_ADC1_RELEASE_RESET();
    __HAL_RCC_DMA1_CLK_ENABLE();
    DMA1_Channel1->CCR = DMA_CCR_MINC | DMA_CCR_MSIZE_0 | DMA_CCR_PSIZE_0;
    DMA1_Channel1->CPAR = (uint32_t)&ADC1->DR;
    DMA1_Channel1->CMAR = (uint32_t)&conversions[0][0];

    ADC1->CR1 = ADC_CR1_SCAN;
    ADC1->SMPR2 = ADC_SMPR2_SMP0 | ADC_SMPR2_SMP1 | ADC_SMPR2_SMP2 | ADC_SMPR2_SMP3;
    ADC1->SQR1 = (CELL_COUNT - 1u) << ADC_SQR1_L_Pos;
    ADC1->SQR3 = (1u << ADC_SQR3_SQ2_Pos) | (2u << ADC_SQR3_SQ3_Pos) |
                 (3u << ADC_SQR3_SQ4_Pos);
    ADC1->CR2 = ADC_CR2_DMA | ADC_CR2_EXTSEL | ADC_CR2_EXTTRIG | ADC_CR2_ADON;
    HAL_Delay(1); /* ADC power-up stabilization before calibration. */
    return calibrate(ADC_CR2_RSTCAL) && calibrate(ADC_CR2_CAL);
}

bool CellAdc_Read(void)
{
    static bool configured;
    CmuCells.active = true;
    if (!configured) configured = configureAdc();
    if (configured) {
        DMA1->IFCR = DMA_IFCR_CGIF1;
        DMA1_Channel1->CNDTR = SCANS * CELL_COUNT;
        DMA1_Channel1->CCR |= DMA_CCR_EN;
        uint32_t start = HAL_GetTick();
        for (unsigned scan = 0; scan < SCANS; ++scan) {
            unsigned remaining = (SCANS - scan - 1u) * CELL_COUNT;
            ADC1->CR2 |= ADC_CR2_SWSTART;
            while (DMA1_Channel1->CNDTR > remaining) {
                if ((DMA1->ISR & DMA_ISR_TEIF1) || HAL_GetTick() - start >= TIMEOUT_MS) {
                    configured = false;
                    break;
                }
            }
            if (!configured) break;
        }
        DMA1_Channel1->CCR &= ~DMA_CCR_EN;
    }
    CmuCells.valid = configured;
    if (!configured) {
        ++CmuCells.errors;
        return false;
    }
    for (unsigned ch = 0; ch < CELL_COUNT; ++ch) {
        uint32_t sum = 0;
        for (unsigned scan = 0; scan < SCANS; ++scan) sum += conversions[scan][ch];
        uint32_t raw = (sum + SCANS / 2u) / SCANS;
        CmuCells.raw[ch] = (uint16_t)raw;
        CmuCells.pinMv[ch] = (uint16_t)((raw * 3300u + ADC_FULL_SCALE / 2u) / ADC_FULL_SCALE);
        CmuCells.cellMv[ch] = (uint16_t)(2500u + (raw * 1800u + ADC_FULL_SCALE / 2u) / ADC_FULL_SCALE);
    }
    ++CmuCells.samples;
    return true;
}
