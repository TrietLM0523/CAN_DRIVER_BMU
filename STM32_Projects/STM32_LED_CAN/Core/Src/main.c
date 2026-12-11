/* USER CODE BEGIN Header */
/*
 * Copyright (c) 2026 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "cmu_i2c.h"
#include "cell_adc.h"
#include "cmu_console.h"
#include <string.h>
#include "thermal_can.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* Both enabled: temperature demo. Disable temperature alone for the RGB
 * echo demo. Disable both for the original BMS peer. */
#ifndef CAN_RGB_DEMO
#define CAN_RGB_DEMO 1
#endif
#ifndef CAN_TEMPERATURE_DEMO
#define CAN_TEMPERATURE_DEMO CAN_RGB_DEMO
#endif
#define CAN_TX_PERIOD_MS (CAN_TEMPERATURE_DEMO ? ENV_PERIOD_MS : (CAN_RGB_DEMO ? 1000U : 100U))
#define CAN_PEER_DLC     (CAN_TEMPERATURE_DEMO ? THERMAL_DLC : (CAN_RGB_DEMO ? 1U : 8U))
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
CAN_HandleTypeDef hcan;
I2C_HandleTypeDef hi2c1;

/* USER CODE BEGIN PV */
static volatile HAL_StatusTypeDef canQueueStatus;
/* Last frame accepted by the peer, observable on the STM32 receiver. */
static volatile struct {
  uint32_t count, id, dlc;
  uint8_t data[8];
} Peer_Rx200;
static uint32_t peerRemotePending;
static uint8_t peerCounter;
static uint32_t lastCellMs;
static uint8_t cellCounter;
static volatile uint32_t cellTxQueued, cellTxMissed;
static volatile uint32_t peerTxQueued;
static volatile uint32_t canLastLec;
static bool statusFresh;
static ProtectedStream statusStream, cmdStream;
static uint8_t requestedBalance;
static volatile struct {
  uint32_t sent, echoes, lost, maxRttMs, intervals, minPeriodMs, maxPeriodMs;
} BenchStats;
static uint32_t probeAt, probeToken, prevStatus;
static bool probeRunning, probePending, measuredStatus;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_CAN_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void packEnvironment(uint8_t data[8], uint32_t now)
{
  const CmuEnvSample *sample = CmuI2c_GetEnv();
  bool valid = sample->status == CMU_ENV_OK && now - sample->updated_ms < 2u * ENV_PERIOD_MS;
  uint16_t t = valid ? (uint16_t)sample->temperature_centi_c : 0u;
  uint16_t rh = valid ? sample->humidity_centi_pct : 0u;
  if (CellSource == CELL_HOT) { t = 6000u; rh = 5000u; valid = true; }
  if (CellSource == CELL_HUMID) { t = 2500u; rh = 9000u; valid = true; }
  if (CellSource == CELL_SENSOR_ERROR) valid = false;
  data[0] = (uint8_t)(t >> 8);
  data[1] = (uint8_t)t;
  data[2] = (uint8_t)(rh >> 8);
  data[3] = (uint8_t)rh;
  data[4] = valid ? 0u : (sample->status == CMU_ENV_CRC_ERROR ? 2u : 1u);
  data[5] = sample->crc_errors;
  data[6] = peerCounter;
  data[7] = ThermalCan_Crc(ENV_CAN_ID, data);
}

static void publishCells(uint32_t now)
{
  if (now - lastCellMs < CELL_PERIOD_MS) return;
  lastCellMs = now;
  bool sampleOK = CellSample_Update(now);
  static uint8_t badAdc, alarmSeq;
  static uint8_t sentReasons;
  if (sampleOK) badAdc = 0;
  else if (badAdc < 3) ++badAdc;
  const CmuEnvSample *env = CmuI2c_GetEnv();
  uint8_t reasons = badAdc == 3 || CellSource == CELL_ALARM ? WARN_SENSOR : 0u;
  if (CellSource == CELL_HOT || (env->status == CMU_ENV_OK && env->temperature_centi_c > 5500))
    reasons |= WARN_HOT;
  sentReasons &= reasons;
  if ((reasons & ~sentReasons) && HAL_CAN_GetTxMailboxesFreeLevel(&hcan)) {
      CAN_TxHeaderTypeDef alarm = {.StdId=ALARM_CAN_ID,.IDE=CAN_ID_STD,.RTR=CAN_RTR_DATA,.DLC=8};
      uint8_t bytes[8] = {reasons,0,0,0,0,0,alarmSeq,0};
      bytes[7] = ThermalCan_Crc(ALARM_CAN_ID, bytes);
      uint32_t mb;
      if (HAL_CAN_AddTxMessage(&hcan,&alarm,bytes,&mb) == HAL_OK) {
        sentReasons = reasons; alarmSeq = (alarmSeq + 1u) % 15u;
      }
  }
  if (!sampleOK || CellSource == CELL_MISSING) return;

  CAN_TxHeaderTypeDef header = {.StdId = CELL_CAN_ID, .IDE = CAN_ID_STD,
                                .RTR = CAN_RTR_DATA, .DLC = THERMAL_DLC};
  uint8_t data[THERMAL_DLC];
  uint32_t mailbox;
  CellCan_Pack(CellTxMv, data);
  data[6] = CellSource == CELL_REPLAY ? 0 : cellCounter;
  data[7] = ThermalCan_Crc(CELL_CAN_ID, data);
  if (CellSource == CELL_BAD_CRC) data[7] ^= 1u;
  if (CellSource == CELL_SHORT) header.DLC = 6;
  if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan) &&
      HAL_CAN_AddTxMessage(&hcan, &header, data, &mailbox) == HAL_OK) {
    cellCounter = (uint8_t)((cellCounter + 1u) % 15u);
    ++cellTxQueued;
  } else {
    ++cellTxMissed;
  }
}

/* F1: the STM32 only listens for up to two seconds. Restore normal bxCAN afterwards. */
static bool serviceListenOnly(uint32_t now)
{
  static bool silent, changing;
  static uint32_t since, retryAt;
  if (silent && now - since >= 2000u && CellSimMode == CELL_LISTEN) CellSimMode = CELL_ADC;
  bool wantSilent = CellSimMode == CELL_LISTEN;
  if (!changing && wantSilent == silent) return silent;
  if (changing && (int32_t)(now - retryAt) < 0) return true;
  changing = true;
  retryAt = now + 20u;
  if (HAL_CAN_GetState(&hcan) == HAL_CAN_STATE_LISTENING) {
    (void)HAL_CAN_AbortTxRequest(&hcan,CAN_TX_MAILBOX0|CAN_TX_MAILBOX1|CAN_TX_MAILBOX2);
    if (HAL_CAN_Stop(&hcan) != HAL_OK) { CellSimMode = CELL_ADC; return true; }
  }
  hcan.Init.Mode = wantSilent ? CAN_MODE_SILENT : CAN_MODE_NORMAL;
  if (HAL_CAN_Init(&hcan) != HAL_OK || HAL_CAN_Start(&hcan) != HAL_OK) {
    CellSimMode = CELL_ADC;
    return true;
  }
  changing = false;
  silent = wantSilent;
  since = now;
  return silent;
}

static void serviceProbe(uint32_t now)
{
  if (CellSource != CELL_RTT) { probeRunning = probePending = false; return; }
  if (!probeRunning) {
    memset((void *)&BenchStats, 0, sizeof BenchStats);
    BenchStats.minPeriodMs = UINT32_MAX;
    probeRunning = true;
    measuredStatus = false;
    probeAt = now - 25u;
  }
  if (now - probeAt < 25u) return;
  if (probePending) { ++BenchStats.lost; probePending = false; }
  if (BenchStats.sent >= 1000u || !HAL_CAN_GetTxMailboxesFreeLevel(&hcan)) return;
  CAN_TxHeaderTypeDef tx = {.StdId=TEST_REQ_ID,.IDE=CAN_ID_STD,.RTR=CAN_RTR_DATA,.DLC=8u};
  uint8_t bytes[8];
  uint32_t mb;
  ++probeToken;
  memcpy(bytes, &probeToken, 4);
  memcpy(bytes + 4, &now, 4);
  if (HAL_CAN_AddTxMessage(&hcan,&tx,bytes,&mb) == HAL_OK) {
    ++BenchStats.sent; probePending = true; probeAt = now;
  }
}

static void pollBmu(void)
{
  CAN_RxHeaderTypeDef rx;
  uint8_t data[8];
  if (HAL_CAN_GetRxFifoFillLevel(&hcan, CAN_RX_FIFO0) &&
      HAL_CAN_GetRxMessage(&hcan, CAN_RX_FIFO0, &rx, data) == HAL_OK &&
      rx.IDE == CAN_ID_STD) {
    if (rx.StdId == STATUS_CAN_ID && rx.RTR == CAN_RTR_DATA && rx.DLC == CAN_PEER_DLC) {
      if (CAN_TEMPERATURE_DEMO) {
        uint32_t received = HAL_GetTick();
        if (!BmsCan_Accept(&statusStream, STATUS_CAN_ID, data, received)) return;
        if (probeRunning && BenchStats.intervals < 1000u) {
          if (measuredStatus) {
            uint32_t dt = received - prevStatus;
            if (dt < BenchStats.minPeriodMs) BenchStats.minPeriodMs = dt;
            if (dt > BenchStats.maxPeriodMs) BenchStats.maxPeriodMs = dt;
            ++BenchStats.intervals;
          }
          measuredStatus = true;
          prevStatus = received;
        }
        statusFresh = true;
      }
      Peer_Rx200.id = rx.StdId;
      Peer_Rx200.dlc = rx.DLC;
      for (unsigned i = 0; i < rx.DLC; ++i) Peer_Rx200.data[i] = data[i];
      ++Peer_Rx200.count;
      if (CAN_RGB_DEMO) HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
    } else if (rx.StdId == 0x300U && rx.RTR == CAN_RTR_REMOTE && rx.DLC == 0U) {
      peerRemotePending = 1U;
    } else if (CAN_TEMPERATURE_DEMO && rx.StdId == CMD_CAN_ID && rx.RTR == CAN_RTR_DATA && rx.DLC == 8) {
      if (BmsCan_Accept(&cmdStream,CMD_CAN_ID,data,HAL_GetTick())) requestedBalance = data[0] & 15u;
    } else if (CAN_TEMPERATURE_DEMO && rx.StdId == TEST_RESP_ID && rx.RTR == CAN_RTR_DATA && rx.DLC == 8 && probePending) {
      uint32_t token, stamp;
      memcpy(&token,data,4); memcpy(&stamp,data+4,4);
      if (token == probeToken && stamp == probeAt) {
        uint32_t dt = HAL_GetTick() - probeAt;
        if (dt > BenchStats.maxRttMs) BenchStats.maxRttMs = dt;
        ++BenchStats.echoes; probePending = false;
      }
    }
  }
  if (peerRemotePending && HAL_CAN_GetTxMailboxesFreeLevel(&hcan)) {
    CAN_TxHeaderTypeDef answer = {.StdId=0x300U, .IDE=CAN_ID_STD, .RTR=CAN_RTR_DATA, .DLC=8U};
    uint8_t info[8] = {1,0,0,4,0x35,0,0,0};
    uint32_t mb;
    if (HAL_CAN_AddTxMessage(&hcan, &answer, info, &mb) == HAL_OK) peerRemotePending = 0U;
  }
}
/* USER CODE END 0 */

int main(void)
{
  /* USER CODE BEGIN 1 */
  /* USER CODE END 1 */

  HAL_Init();

  /* USER CODE BEGIN Init */
  /* USER CODE END Init */

  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
  /* USER CODE END SysInit */

  MX_GPIO_Init();
  MX_CAN_Init();
  MX_I2C1_Init();

  /* USER CODE BEGIN 2 */
  CAN_FilterTypeDef filter = {.FilterBank=0, .FilterMode=CAN_FILTERMODE_IDLIST,
      .FilterScale=CAN_FILTERSCALE_32BIT, .FilterFIFOAssignment=CAN_RX_FIFO0,
      .FilterIdHigh=0x200U << 5, .FilterMaskIdHigh=0x300U << 5,
      .FilterMaskIdLow=2U, .FilterActivation=ENABLE, .SlaveStartFilterBank=14};
  if (HAL_CAN_ConfigFilter(&hcan, &filter) != HAL_OK) Error_Handler();
  if (CAN_TEMPERATURE_DEMO) {
    filter.FilterBank = 1;
    filter.FilterIdHigh = CMD_CAN_ID << 5;
    filter.FilterMaskIdHigh = TEST_RESP_ID << 5;
    filter.FilterMaskIdLow = 0;
    if (HAL_CAN_ConfigFilter(&hcan,&filter) != HAL_OK) Error_Handler();
  }
  if (HAL_CAN_Start(&hcan) != HAL_OK)
  {
    Error_Handler();
  }

  CAN_TxHeaderTypeDef txHeader = {
      .StdId = CAN_TEMPERATURE_DEMO ? ENV_CAN_ID : 0x110U,
      .IDE = CAN_ID_STD,
      .RTR = CAN_RTR_DATA,
      .DLC = CAN_PEER_DLC,
      .TransmitGlobalTime = DISABLE,
  };
  uint8_t payload[8] = {0x80, 0x21, 0x34, 0x56, 0x78, 0x9a, 0, 0}; /* bench vector */

  uint32_t lastCanSendMs = HAL_GetTick() - CAN_TX_PERIOD_MS;
  lastCellMs = HAL_GetTick() - CELL_PERIOD_MS;

  CmuI2c_Init(&hi2c1);
  if (CAN_TEMPERATURE_DEMO) CmuConsole_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint32_t now = HAL_GetTick();
    if (CAN_TEMPERATURE_DEMO) {
      CmuConsole_Service();
      if (serviceListenOnly(now)) {
        if (now - statusStream.lastGood >= STATUS_TIMEOUT_MS) CmuI2c_SetStatus(false,0,0,0);
        CmuI2c_Task();
        continue;
      }
    }
    pollBmu();
    now = HAL_GetTick();
    if (CAN_TEMPERATURE_DEMO) {
      publishCells(now);
      serviceProbe(now);
      if (now - statusStream.lastGood >= STATUS_TIMEOUT_MS || statusStream.linkFault) statusFresh = false;
      uint8_t mask = cmdStream.linkFault || now - cmdStream.lastGood >= 3u*CMD_PERIOD_MS ? 0 : requestedBalance;
      CmuI2c_SetStatus(statusFresh, Peer_Rx200.data[0], Peer_Rx200.data[1], mask);
    }
    if ((uint32_t)(now - lastCanSendMs) >= CAN_TX_PERIOD_MS && HAL_CAN_GetTxMailboxesFreeLevel(&hcan)) {
      uint32_t mailbox;
      if (CAN_TEMPERATURE_DEMO) {
        packEnvironment(payload, now);
      } else if (CAN_RGB_DEMO) {
        payload[0] = (uint8_t)peerTxQueued;
      } else {
        payload[6] = peerCounter;
        payload[7] = ThermalCan_Crc(0x110U, payload);
      }
      canQueueStatus = HAL_CAN_AddTxMessage(&hcan, &txHeader, payload, &mailbox);
      if (canQueueStatus == HAL_OK) {
        lastCanSendMs = now;
        ++peerTxQueued;
        if (CAN_TEMPERATURE_DEMO || !CAN_RGB_DEMO) peerCounter = (uint8_t)((peerCounter + 1U) % 15U);
      }
    }
    canLastLec = (hcan.Instance->ESR >> 4) & 7U;
    CmuI2c_Task();
  }
  /* USER CODE END 3 */
}

/**
 * @brief System Clock Configuration.
 */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI_DIV2;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                              | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
 * @brief CAN Initialization Function.
 */
static void MX_CAN_Init(void)
{
  /* USER CODE BEGIN CAN_Init 0 */
  /* USER CODE END CAN_Init 0 */

  /* USER CODE BEGIN CAN_Init 1 */
  /* USER CODE END CAN_Init 1 */
  hcan.Instance = CAN1;
  hcan.Init.Prescaler = 9;
  hcan.Init.Mode = CAN_MODE_NORMAL;
  hcan.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan.Init.TimeSeg1 = CAN_BS1_6TQ;
  hcan.Init.TimeSeg2 = CAN_BS2_1TQ;
  hcan.Init.TimeTriggeredMode = DISABLE;
  hcan.Init.AutoBusOff = ENABLE;
  hcan.Init.AutoWakeUp = DISABLE;
  hcan.Init.AutoRetransmission = ENABLE;
  hcan.Init.ReceiveFifoLocked = DISABLE;
  hcan.Init.TransmitFifoPriority = DISABLE;
  if (HAL_CAN_Init(&hcan) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN CAN_Init 2 */
  /* USER CODE END CAN_Init 2 */
}

/**
 * @brief I2C1 Initialization Function.
 */
static void MX_I2C1_Init(void)
{
  /* USER CODE BEGIN I2C1_Init 0 */
  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */
  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 400000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */
  /* USER CODE END I2C1_Init 2 */
}

/**
 * @brief GPIO Initialization Function.
 */
static void MX_GPIO_Init(void)
{
  /* USER CODE BEGIN MX_GPIO_Init_1 */
  /* USER CODE END MX_GPIO_Init_1 */

  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  if (CAN_RGB_DEMO) {
    /* Blue Pill user LED, active low. Toggle only on a received CAN echo. */
    __HAL_RCC_GPIOC_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET);
    GPIO_InitTypeDef led = {.Pin = GPIO_PIN_13, .Mode = GPIO_MODE_OUTPUT_PP,
                            .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(GPIOC, &led);
  }
  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/* USER CODE END 4 */

void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  (void)file;
  (void)line;
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
