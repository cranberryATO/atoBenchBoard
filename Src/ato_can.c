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

static const ato_cli_param_t can_dump_params[] = {
    ATO_CLI_INT("n", "FDCAN instance", 1, COUNT_OF(FDCANs)),
    ATO_CLI_INT("id", "CAN ID to filter", 0, 0x7FF),
    ATO_CLI_INT_OPTIONAL("nb messages",
                         "Number of frames to dump before exiting", 1, 100)};

static const ato_cli_param_t can_status_params[] = {
    ATO_CLI_INT("n", "FDCAN instance", 1, COUNT_OF(FDCANs))};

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
  can->tx_mutex = xSemaphoreCreateMutexStatic(&can->tx_mutex_semaphore_static);
  can->rx_queue =
      xQueueCreateStatic(ATO_CAN_RX_QUEUE_SIZE, sizeof(ato_can_rx_msg_t),
                         (uint8_t *)can->rx_queue_data, &can->rx_queue_static);
  can->use_irq = NVIC_GetEnableIRQ(ato_get_can_IRQ(can));
  can->nb_rx_hard_overrun = 0;
  can->nb_rx_soft_drop = 0;
  can->tx_fifo_binary_semaphore =
      xSemaphoreCreateBinaryStatic(&can->tx_fifo_binary_semaphore_static);

  // ConfigGlobalFilter can be called only when READY (before Start)
  if (HAL_FDCAN_ConfigGlobalFilter(can->hfdcan, FDCAN_REJECT, FDCAN_REJECT,
                                   FDCAN_FILTER_REMOTE,
                                   FDCAN_FILTER_REMOTE) != HAL_OK) {
    fatalError("HAL_FDCAN_ConfigGlobalFilter failed");
  }
  if (HAL_FDCAN_Start(can->hfdcan) != HAL_OK) {
    fatalError("HAL_FDCAN_Start failed");
  }
  if (can->use_irq) {
    if (HAL_FDCAN_ActivateNotification(
            can->hfdcan,
            FDCAN_IT_TX_COMPLETE | FDCAN_IT_TX_ABORT_COMPLETE |
                FDCAN_IT_RX_FIFO0_NEW_MESSAGE | FDCAN_IT_RX_FIFO0_MESSAGE_LOST,
            FDCAN_TX_BUFFER0 | FDCAN_TX_BUFFER1 | FDCAN_TX_BUFFER2) != HAL_OK) {
      fatalError("Failed to activate FDCAN Interrupt");
    }
  }
}

// return true if sent, false if timeout.
bool ato_can_send(ato_can_t *can, const FDCAN_TxHeaderTypeDef *tx_header,
                  const uint8_t *data, uint32_t timeoutMs) {
  TimeOut_t xTimeOut;
  TickType_t xTicksToWait = pdMS_TO_TICKS(timeoutMs);
  vTaskSetTimeOutState(&xTimeOut);

  if (xSemaphoreTake(can->tx_mutex, xTicksToWait) == pdFALSE) {
    return false;
  }
  while (HAL_FDCAN_GetTxFifoFreeLevel(can->hfdcan) == 0) {
    if (xTaskCheckForTimeOut(&xTimeOut, &xTicksToWait) != pdFALSE) {
      xSemaphoreGive(can->tx_mutex);
      return false;
    }
    if (can->use_irq) {
      // wait for TX completion (or abort) to recheck the level
      if (xSemaphoreTake(can->tx_fifo_binary_semaphore, xTicksToWait) ==
          pdFALSE) {
        xSemaphoreGive(can->tx_mutex);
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
  xSemaphoreGive(can->tx_mutex);
  return true;
}

void ato_can_read(ato_can_t *can, ato_can_rx_msg_t *msg) {
  if (can->use_irq) {
    xQueueReceive(can->rx_queue, msg, portMAX_DELAY);
  } else {
    while (HAL_FDCAN_GetRxFifoFillLevel(can->hfdcan, FDCAN_RX_FIFO0) == 0) {
      taskYIELD();
    }
    if (HAL_FDCAN_GetRxMessage(can->hfdcan, FDCAN_RX_FIFO0, &msg->rx_header,
                               &msg->rx_data[0]) != HAL_OK) {
      fatalError("HAL_FDCAN_GetRxMessage");
    }
  }
}

void ato_can_reset_rx_queue(ato_can_t *can) { xQueueReset(can->rx_queue); }

ATO_CLI_COMMAND_FUNCTION(can_status) {
  FDCAN_HandleTypeDef *hfdcan = ato_get_hfdcan_by_id(args[0].i);
  if (hfdcan == NULL) {
    ato_cli_printf(cli, "Invalid CAN ID\n\r");
    return;
  }
  ato_can_t *can = ato_get_can_by_hfdcan(hfdcan);
  FDCAN_ProtocolStatusTypeDef ps;
  FDCAN_ErrorCountersTypeDef ec;
  HAL_FDCAN_GetProtocolStatus(hfdcan, &ps);
  HAL_FDCAN_GetErrorCounters(hfdcan, &ec);
  ato_cli_printf(
      cli,
      "LastErrorCode=%lu TxErrorCnt=%lu RxErrorCnt=%lu "
      "ErrorPassive=%lu BusOff=%lu RxHardDrop=%lu RxSoftDrop=%lu\n\r",
      ps.LastErrorCode, ec.TxErrorCnt, ec.RxErrorCnt, ps.ErrorPassive,
      ps.BusOff, can->nb_rx_hard_overrun, can->nb_rx_soft_drop);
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
  static FDCAN_TxHeaderTypeDef tx_header;

  /* Add message to Tx FIFO */
  tx_header.Identifier = args[1].i;
  tx_header.IdType = FDCAN_STANDARD_ID;
  tx_header.TxFrameType = FDCAN_DATA_FRAME;
  tx_header.DataLength = len;
  tx_header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  tx_header.BitRateSwitch = FDCAN_BRS_OFF;
  tx_header.FDFormat = FDCAN_CLASSIC_CAN;
  tx_header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  tx_header.MessageMarker = 0x42;
  if (!ato_can_send(can, &tx_header, msg, 10)) {
    ato_cli_printf(cli, "Timeout\n\r");
  }
}

ATO_CLI_COMMAND_FUNCTION(can_dump) {
  int fdcan_idx = args[0].i;
  int filter_id = args[1].i;
  int nb_frames_to_dump = argc > 2 ? args[2].i : 100;
  ato_can_t *can = ato_get_can_by_id(fdcan_idx);
  if (can == NULL) {
    ato_cli_printf(cli, "Invalid FDCAN ID %ld\n\r", args[0].i);
    return;
  }
  FDCAN_FilterTypeDef filter_config;

  filter_config.IdType = FDCAN_STANDARD_ID;
  filter_config.FilterIndex = 0;
  filter_config.FilterType = FDCAN_FILTER_MASK;
  filter_config.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
  filter_config.FilterID1 = filter_id;
  filter_config.FilterID2 = 0x7FF;
  if (HAL_FDCAN_ConfigFilter(can->hfdcan, &filter_config) != HAL_OK) {
    fatalError("ConfigFilter failed");
  }

  ato_can_rx_msg_t rx_msg;

  ato_can_reset_rx_queue(can);
  ato_cli_printf(cli, "FDCAN   ID LEN DATA\n\r");
  int nb_frames_received = 0;
  while (nb_frames_received < nb_frames_to_dump) {
    ato_can_read(can, &rx_msg);
    ato_cli_printf(cli, "FDCAN%lu %3lx [%lu]", can->idx + 1,
                   rx_msg.rx_header.Identifier, rx_msg.rx_header.DataLength);
    for (int i = 0; i < rx_msg.rx_header.DataLength; i++) {
      ato_cli_printf(cli, " %x", rx_msg.rx_data[i]);
    }
    ato_cli_printf(cli, "\n\r");
    nb_frames_received++;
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

void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan,
                               uint32_t RxFifo0ITs) {
  ato_can_t *can = ato_get_can_by_hfdcan(hfdcan);
  BaseType_t pxHigherPriorityTaskWoken = pdFALSE;
  if (RxFifo0ITs & FDCAN_IT_RX_FIFO0_MESSAGE_LOST) {
    can->nb_rx_hard_overrun++;
  }
  if (RxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE) {
    ato_can_rx_msg_t msg;
    while (HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0) > 0) {
      if (HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &msg.rx_header,
                                 &msg.rx_data[0]) != HAL_OK) {
        fatalError("HAL_FDCAN_GetRxMessage");
      }
      if (xQueueSendFromISR(can->rx_queue, &msg, &pxHigherPriorityTaskWoken) !=
          pdTRUE) {
        can->nb_rx_soft_drop++;
      }
    }
  }
  portYIELD_FROM_ISR(pxHigherPriorityTaskWoken);
}