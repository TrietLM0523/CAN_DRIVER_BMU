#ifndef CMU_I2C_H
#define CMU_I2C_H

#include "stm32f1xx_hal.h"
#include <stdbool.h>

#ifndef CMU_SHT35_ADDR
#define CMU_SHT35_ADDR 0x44u
#endif

#ifndef CMU_SSD1306_ADDR
#define CMU_SSD1306_ADDR 0x3Cu
#endif

typedef enum {
    CMU_ENV_WAITING,
    CMU_ENV_OK,
    CMU_ENV_I2C_ERROR,
    CMU_ENV_CRC_ERROR
} CmuEnvStatus;

typedef struct {
    int16_t temperature_centi_c;
    uint16_t humidity_centi_pct;
    uint32_t updated_ms; /* Tick of the last CRC-valid sample. */
    CmuEnvStatus status;
    uint8_t crc_errors; /* Saturating count reported in CMU_Env. */
} CmuEnvSample;

/* Call once after CubeMX has initialized I2C. */
void CmuI2c_Init(I2C_HandleTypeDef *i2c);

/* Call from the main loop. Each call issues at most one I2C transaction. */
void CmuI2c_Task(void);
void CmuI2c_SetStatus(bool fresh, uint8_t state, uint8_t flags, uint8_t balanceMask);

/* Read from the main loop. Use the values only while status is CMU_ENV_OK. */
const CmuEnvSample *CmuI2c_GetEnv(void);

#endif
