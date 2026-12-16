#include "ato_can.h"
#include "FreeRTOSConfig.h"
#include "ato_adc.h"
#include "ato_cli.h"
#include "ato_uart.h"
#include "ato_utils.h"
#include "portmacro.h"
#include "projdefs.h"
#include "stm32g4xx_hal.h"
#include "stm32g4xx_hal_fdcan.h"
#include <string.h>

__weak extern FDCAN_HandleTypeDef hfdcan1;
__weak extern FDCAN_HandleTypeDef hfdcan2;
__weak extern FDCAN_HandleTypeDef hfdcan3;

// __weak : value is NULL if symbol does not exist
// => the FDCANs table can hold NULL values
static FDCAN_HandleTypeDef *const FDCANs[] = {&hfdcan1, &hfdcan2, &hfdcan3};

static ato_can_t *ato_cans[COUNT_OF(FDCANs)] = {0};

static const ato_cli_param_t can_send_params[] = {
    ATO_CLI_INT("n", "FDCAN instance", 1, COUNT_OF(FDCANs)),
    ATO_CLI_INT("id", "CAN ID of frame", 0, 0x7FF),
    ATO_CLI_STRING("message", "Message - max 8 bytes")};

static const ato_cli_param_t can_status_params[] = {
    ATO_CLI_INT("n", "FDCAN instance", 1, COUNT_OF(FDCANs))};

FDCAN_FilterTypeDef sFilterConfig;
FDCAN_RxHeaderTypeDef RxHeader;
uint8_t TxData0[] = {0x10, 0x32, 0x54, 0x76, 0x98, 0x00,
                     0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
uint8_t TxData1[] = {0x55, 0x55, 0x55, 0x55, 0x55, 0x55,
                     0x55, 0x55, 0x55, 0x55, 0x55, 0x55};
uint8_t TxData2[] = {0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00,
                     0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00};
uint8_t RxData[12];

static FDCAN_HandleTypeDef *ato_get_hfdcan_by_id(int id) {
  configASSERT(id >= 1);
  configASSERT(id <= COUNT_OF(FDCANs));
  return FDCANs[id - 1];
}

static ato_can_t *ato_get_can_by_id(int id) {
  configASSERT(id >= 1);
  configASSERT(id <= COUNT_OF(FDCANs));
  return ato_cans[id - 1];
}

static uint32_t ato_get_idx_by_hfdcan(FDCAN_HandleTypeDef *hfdcan) {
  for (int i = 0; i < COUNT_OF(FDCANs); i++) {
    if (FDCANs[i] == hfdcan) {
      return i;
    }
  }
  fatalError("invalid hfdcan");
}

static ato_can_t *ato_get_can_by_hfdcan(FDCAN_HandleTypeDef *hfdcan) {
  configASSERT(hfdcan != NULL);
  uint32_t idx = (ato_get_idx_by_hfdcan(hfdcan));
  configASSERT(idx < COUNT_OF(FDCANs));
  configASSERT(ato_cans[idx] != NULL);
  return ato_cans[idx];
}

static uint32_t ato_get_can_IRQ(ato_can_t *can) {
  switch (can->idx) {
  case 0:
    return FDCAN1_IT0_IRQn;
  case 1:
    return FDCAN2_IT0_IRQn;
  case 2:
    return FDCAN3_IT0_IRQn;
  default:
    fatalError("Invalid FDCAN index");
  }
}

void ato_can_init(ato_can_t *can, FDCAN_HandleTypeDef *hfdcan) {
  can->hfdcan = hfdcan;
  can->idx = ato_get_idx_by_hfdcan(hfdcan);
  ato_cans[can->idx] = can;
  if (HAL_FDCAN_Start(can->hfdcan) != HAL_OK) {
    Error_Handler();
  }
  can->mutex = xSemaphoreCreateMutexStatic(&can->mutex_semaphore_static);
  can->use_irq = NVIC_GetEnableIRQ(ato_get_can_IRQ(can));
  uint32_t TxFifoFreeLevel = HAL_FDCAN_GetTxFifoFreeLevel(can->hfdcan);
  configASSERT(TxFifoFreeLevel == 3);
  can->tx_fifo_binary_semaphore =
      xSemaphoreCreateBinaryStatic(&can->tx_fifo_binary_semaphore_static);
  if (can->use_irq) {
    if (HAL_FDCAN_ActivateNotification(
            can->hfdcan, FDCAN_IT_TX_COMPLETE | FDCAN_IT_TX_ABORT_COMPLETE,
            FDCAN_TX_BUFFER0 | FDCAN_TX_BUFFER1 | FDCAN_TX_BUFFER2) != HAL_OK) {
      fatalError("Failed to activate FDCAN Interrupt");
    }
  }
}

// detects if IRQ is enabled or not : if yes, use it,
// if not, poll.
// return true if sent, false if timeout.
bool ato_can_send(ato_can_t *can, const FDCAN_TxHeaderTypeDef *tx_header,
                  const uint8_t *data, uint32_t timeoutMs) {
  TimeOut_t xTimeOut;
  TickType_t xTicksToWait = pdMS_TO_TICKS(timeoutMs);
  vTaskSetTimeOutState(&xTimeOut);

  if (xSemaphoreTake(can->mutex, xTicksToWait) == pdFALSE) {
    return false;
  }
  while (HAL_FDCAN_GetTxFifoFreeLevel(can->hfdcan) == 0) {
    if (xTaskCheckForTimeOut(&xTimeOut, &xTicksToWait) != pdFALSE) {
      xSemaphoreGive(can->mutex);
      return false;
    }
    if (can->use_irq) {
      // wait for TX completion (or abort) to recheck the level
      if (xSemaphoreTake(can->tx_fifo_binary_semaphore, xTicksToWait) ==
          pdFALSE) {
        xSemaphoreGive(can->mutex);
        return false;
      }
    } else {
      // poll for a slot to be available in the fifo
      taskYIELD();
    }
  }

  if (HAL_FDCAN_AddMessageToTxFifoQ(can->hfdcan, tx_header, data) != HAL_OK) {
    fatalError("Failed to add message to FDCAN FIFO.");
  }
  xSemaphoreGive(can->mutex);
  return true;
}

ATO_CLI_COMMAND_FUNCTION(can_status) {
  FDCAN_HandleTypeDef *hfdcan = ato_get_hfdcan_by_id(args[0].i);
  if (hfdcan == NULL) {
    ato_cli_printf(cli, "Invalid CAN ID\n\r");
    return;
  }
  FDCAN_ProtocolStatusTypeDef ps;
  FDCAN_ErrorCountersTypeDef ec;
  HAL_FDCAN_GetProtocolStatus(hfdcan, &ps);
  HAL_FDCAN_GetErrorCounters(hfdcan, &ec);
  uint32_t TxGetIndex =
      ((hfdcan->Instance->TXEFS & FDCAN_TXEFS_EFGI) >> FDCAN_TXEFS_EFGI_Pos);
  ato_cli_printf(cli,
                 "LastErrorCode=%lu TxErrorCnt=%lu RxErrorCnt=%lu "
                 "ErrorPassive=%lu BusOff=%lu TxFifoGetIndex=%lu\n\r",
                 ps.LastErrorCode, ec.TxErrorCnt, ec.RxErrorCnt,
                 ps.ErrorPassive, ps.BusOff, TxGetIndex);
}

ATO_CLI_COMMAND_FUNCTION(can_show) {
  ato_cli_printf(cli, "FDCAN  ST MD FMT N_BAUDS\n\r");
  for (int i = 0; i < COUNT_OF(FDCANs); i++) {
    FDCAN_HandleTypeDef *hfdcan = FDCANs[i];
    if (hfdcan != NULL) {
      HAL_FDCAN_StateTypeDef state = HAL_FDCAN_GetState(hfdcan);
      if (state != HAL_FDCAN_STATE_RESET) {
        int fdcanHz =
            HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_FDCAN) /
            ((hfdcan->Init.ClockDivider == 0 ? 1
                                             : hfdcan->Init.ClockDivider * 2) *
             hfdcan->Init.NominalPrescaler);
        int nominalQuantas =
            hfdcan->Init.NominalTimeSeg1 + hfdcan->Init.NominalTimeSeg2 + 1;
        int nominalBaudRate = fdcanHz / nominalQuantas;
        ato_cli_printf(cli, "FDCAN%d %d  %lu  %3lx %7d\n\r", i + 1, state,
                       hfdcan->Init.Mode, hfdcan->Init.FrameFormat,
                       nominalBaudRate);
      }
    }
  }
}

ATO_CLI_COMMAND_FUNCTION(can_send) {
  ato_can_t *can = ato_get_can_by_id(args[0].i);
  if (can == NULL) {
    ato_cli_printf(cli, "Invalid FDCAN ID %ld\n\r", args[0].i);
    return;
  }
  const uint8_t *const msg = (uint8_t *const)args[2].s;
  uint32_t len = strlen(args[2].s);
  if (len > 8) {
    ato_cli_printf(cli, "Message too long, %lu > 8\n\r", len);
    return;
  }
  static FDCAN_TxHeaderTypeDef TxHeader;

  /* Add message to Tx FIFO */
  TxHeader.Identifier = args[1].i;
  TxHeader.IdType = FDCAN_STANDARD_ID;
  TxHeader.TxFrameType = FDCAN_DATA_FRAME;
  TxHeader.DataLength = len;
  TxHeader.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  TxHeader.BitRateSwitch = FDCAN_BRS_OFF;
  TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
  TxHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  TxHeader.MessageMarker = 0x42;
  if (!ato_can_send(can, &TxHeader, msg, 10)) {
    ato_cli_printf(cli, "Timeout\n\r");
  }
}

ATO_CLI_COMMAND_FUNCTION(can_test_send) {
  ato_can_t *can = ato_get_can_by_id(1);
  uint8_t msg[] = {0xa, 0xb, 0xc, 0xd};

  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  static FDCAN_TxHeaderTypeDef TxHeader;

  TxHeader.Identifier = 0xaa;
  TxHeader.IdType = FDCAN_STANDARD_ID;
  TxHeader.TxFrameType = FDCAN_DATA_FRAME;
  TxHeader.DataLength = 4;
  TxHeader.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  TxHeader.BitRateSwitch = FDCAN_BRS_OFF;
  TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
  TxHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  uint32_t timings[15];
  timings[0] = DWT->CYCCNT;
  for (int i = 1; i < COUNT_OF(timings); i++) {
    TxHeader.MessageMarker = i;
    msg[0] = i;
    ato_can_send(can, &TxHeader, msg, 10);
    timings[i] = DWT->CYCCNT;
    if (i == 9) {
      vTaskDelay(pdMS_TO_TICKS(2));
    }
  }
  ato_cli_printf(cli, "Frame Cycles us\n\r");
  for (int i = 1; i < COUNT_OF(timings); i++) {
    uint32_t dt = timings[i] - timings[i - 1];
    ato_cli_printf(cli, "%5d %6lu %6lu\n\r", i, dt, dt / 170);
  }
}

ATO_CLI_COMMAND_FUNCTION(can_test_loop_poll) {
  ato_cli_reply_begin(cli);
  static FDCAN_TxHeaderTypeDef TxHeader;

  /*##-1 Configure the FDCAN filters ########################################*/
  /* Configure standard ID reception filter to Rx FIFO 0 */
  sFilterConfig.IdType = FDCAN_STANDARD_ID;
  sFilterConfig.FilterIndex = 0;
  sFilterConfig.FilterType = FDCAN_FILTER_DUAL;
  sFilterConfig.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
  sFilterConfig.FilterID1 = 0x444;
  sFilterConfig.FilterID2 = 0x555;
  if (HAL_FDCAN_ConfigFilter(&hfdcan1, &sFilterConfig) != HAL_OK) {
    Error_Handler();
  }

  /* Configure extended ID reception filter to Rx FIFO 1 */
  sFilterConfig.IdType = FDCAN_EXTENDED_ID;
  sFilterConfig.FilterIndex = 0;
  sFilterConfig.FilterType = FDCAN_FILTER_RANGE_NO_EIDM;
  sFilterConfig.FilterConfig = FDCAN_FILTER_TO_RXFIFO1;
  sFilterConfig.FilterID1 = 0x1111111;
  sFilterConfig.FilterID2 = 0x2222222;
  if (HAL_FDCAN_ConfigFilter(&hfdcan1, &sFilterConfig) != HAL_OK) {
    Error_Handler();
  }

  /* Configure global filter:
     Filter all remote frames with STD and EXT ID
     Reject non matching frames with STD ID and EXT ID */
  if (HAL_FDCAN_ConfigGlobalFilter(&hfdcan1, FDCAN_REJECT, FDCAN_REJECT,
                                   FDCAN_FILTER_REMOTE,
                                   FDCAN_FILTER_REMOTE) != HAL_OK) {
    Error_Handler();
  }
  /*##-3 Transmit messages ##################################################*/
  /* Add message to Tx FIFO */
  TxHeader.Identifier = 0x444;
  TxHeader.IdType = FDCAN_STANDARD_ID;
  TxHeader.TxFrameType = FDCAN_DATA_FRAME;
  TxHeader.DataLength = FDCAN_DLC_BYTES_8;
  TxHeader.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  TxHeader.BitRateSwitch = FDCAN_BRS_OFF;
  TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
  TxHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  TxHeader.MessageMarker = 0x52;
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &TxHeader, TxData0) != HAL_OK) {
    Error_Handler();
  }

  /* Add second message to Tx FIFO */
  TxHeader.Identifier = 0x1111112;
  TxHeader.IdType = FDCAN_EXTENDED_ID;
  TxHeader.TxFrameType = FDCAN_DATA_FRAME;
  TxHeader.DataLength = FDCAN_DLC_BYTES_8;
  TxHeader.ErrorStateIndicator = FDCAN_ESI_PASSIVE;
  TxHeader.BitRateSwitch = FDCAN_BRS_OFF;
  TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
  TxHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  TxHeader.MessageMarker = 0xCC;
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &TxHeader, TxData1) != HAL_OK) {
    Error_Handler();
  }

  /* Add third message to Tx FIFO */
  TxHeader.Identifier = 0x1111113;
  TxHeader.IdType = FDCAN_EXTENDED_ID;
  TxHeader.TxFrameType = FDCAN_DATA_FRAME;
  TxHeader.DataLength = FDCAN_DLC_BYTES_8;
  TxHeader.ErrorStateIndicator = FDCAN_ESI_PASSIVE;
  TxHeader.BitRateSwitch = FDCAN_BRS_OFF;
  TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
  TxHeader.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  TxHeader.MessageMarker = 0xDD;
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &TxHeader, TxData2) != HAL_OK) {
    Error_Handler();
  }

  /* Wait transmissions complete */
  while (HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1) != 3) {
  }

  /*##-4 Receive messages ###################################################*/
  /* Check one message is received in Rx FIFO 0 */
  if (HAL_FDCAN_GetRxFifoFillLevel(&hfdcan1, FDCAN_RX_FIFO0) != 1) {
    Error_Handler();
  }

  /* Retrieve message from Rx FIFO 0 */
  if (HAL_FDCAN_GetRxMessage(&hfdcan1, FDCAN_RX_FIFO0, &RxHeader, RxData) !=
      HAL_OK) {
    Error_Handler();
  }

  /* Compare payload to expected data */
  if (memcmp(TxData0, RxData, 8u) != 0) {
    ato_cli_printf(cli, "rx data != tx_data");
  }

  /* Check two messages are received in Rx FIFO 1 */
  if (HAL_FDCAN_GetRxFifoFillLevel(&hfdcan1, FDCAN_RX_FIFO1) != 2) {
    Error_Handler();
  }

  /* Retrieve message from Rx FIFO 1 */
  if (HAL_FDCAN_GetRxMessage(&hfdcan1, FDCAN_RX_FIFO1, &RxHeader, RxData) !=
      HAL_OK) {
    Error_Handler();
  }

  /* Compare payload to expected data */
  if (memcmp(TxData1, RxData, 8u) != 0) {
    ato_cli_printf(cli, "rx data != tx_data");
  }

  /* Retrieve next message from Rx FIFO 1 */
  if (HAL_FDCAN_GetRxMessage(&hfdcan1, FDCAN_RX_FIFO1, &RxHeader, RxData) !=
      HAL_OK) {
    Error_Handler();
  }

  /* Compare payload to expected data */
  if (memcmp(TxData2, RxData, 8u) != 0) {
    ato_cli_printf(cli, "rx data != tx_data");
  }

  if (HAL_FDCAN_Stop(&hfdcan1) != HAL_OK) {
    Error_Handler();
  }

  /* USER CODE END 2 */
  ato_cli_reply_end(cli);
}

ATO_CLI_TABLE(can_commands, ATO_CAN_COMMANDS);

void ato_can_cli_init(ato_can_cli_t *can_cli, ato_cli_catalog_t *cli_catalog) {
  ATO_CLI_REGISTER_TABLE(cli_catalog, can_commands, can_cli->cmd_items,
                         can_cli);
}

void HAL_FDCAN_TxBufferCompleteCallback(FDCAN_HandleTypeDef *hfdcan,
                                        uint32_t BufferIndexes) {
  ato_can_t *can = ato_get_can_by_hfdcan(hfdcan);
  BaseType_t pxHigherPriorityTaskWoken = pdFALSE;
  xSemaphoreGiveFromISR(can->tx_fifo_binary_semaphore,
                        &pxHigherPriorityTaskWoken);
  portYIELD_FROM_ISR(pxHigherPriorityTaskWoken);
}

void HAL_FDCAN_TxBufferAbortCallback(FDCAN_HandleTypeDef *hfdcan,
                                     uint32_t BufferIndexes) {
  HAL_FDCAN_TxBufferCompleteCallback(hfdcan, BufferIndexes);
}