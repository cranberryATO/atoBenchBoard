#include "ato_can.h"
#include "ato_cli.h"
#include "stm32g4xx_hal.h"
#include <string.h>

__weak extern FDCAN_HandleTypeDef hfdcan1;
__weak extern FDCAN_HandleTypeDef hfdcan2;
__weak extern FDCAN_HandleTypeDef hfdcan3;

static const ato_cli_param_t can_send_params[] = {
    ATO_CLI_INT("id", "CAN ID of frame", 0, 0x7FF),
    ATO_CLI_STRING("message", "Message - max 8 bytes")};

FDCAN_FilterTypeDef sFilterConfig;
FDCAN_TxHeaderTypeDef TxHeader;
FDCAN_RxHeaderTypeDef RxHeader;
uint8_t TxData0[] = {0x10, 0x32, 0x54, 0x76, 0x98, 0x00,
                     0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
uint8_t TxData1[] = {0x55, 0x55, 0x55, 0x55, 0x55, 0x55,
                     0x55, 0x55, 0x55, 0x55, 0x55, 0x55};
uint8_t TxData2[] = {0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00,
                     0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00};
uint8_t RxData[12];

void ato_can_init(ato_can_t *can, FDCAN_HandleTypeDef *hfdcan) {
  can->hfdcan = hfdcan;
  if (HAL_FDCAN_Start(can->hfdcan) != HAL_OK) {
    Error_Handler();
  }
}

void ato_can_send(ato_can_t *can, const FDCAN_TxHeaderTypeDef *tx_header,
                  const uint8_t *data) {}

ATO_CLI_COMMAND_FUNCTION(can_send) {
  const uint8_t *const msg = (uint8_t *const)args[1].s;
  uint32_t len = strlen(args[1].s);
  if (len > 8) {
    ato_cli_printf(cli, "Message too long, %lu > 8", len);
    return;
  }

  /* Add message to Tx FIFO */
  TxHeader.Identifier = args[0].i;
  TxHeader.IdType = FDCAN_STANDARD_ID;
  TxHeader.TxFrameType = FDCAN_DATA_FRAME;
  TxHeader.DataLength = len;
  TxHeader.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  TxHeader.BitRateSwitch = FDCAN_BRS_OFF;
  TxHeader.FDFormat = FDCAN_CLASSIC_CAN;
  TxHeader.TxEventFifoControl = FDCAN_STORE_TX_EVENTS;
  TxHeader.MessageMarker = 0x42;
  if (HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &TxHeader, msg) != HAL_OK) {
    Error_Handler();
  }

  uint32_t t0 = HAL_GetTick();
  while (HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1) != 3) {
    if (HAL_GetTick() > t0 + 100) {
      ato_cli_printf(cli, "timeout\n");
      FDCAN_ProtocolStatusTypeDef ps;
      FDCAN_ErrorCountersTypeDef ec;
      HAL_FDCAN_GetProtocolStatus(&hfdcan1, &ps);
      HAL_FDCAN_GetErrorCounters(&hfdcan1, &ec);
      ato_cli_printf(cli, "LEC=%lu TEC=%lu REC=%lu EP=%lu BO=%lu\n",
                     ps.LastErrorCode, ec.TxErrorCnt, ec.RxErrorCnt,
                     ps.ErrorPassive, ps.BusOff);
      break;
    }
  }
}

ATO_CLI_COMMAND_FUNCTION(can_test_loop_poll) {
  ato_cli_reply_begin(cli);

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

  /*##-2 Start FDCAN controller (continuous listening CAN bus) ##############*/
  if (HAL_FDCAN_Start(&hfdcan1) != HAL_OK) {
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
  TxHeader.TxEventFifoControl = FDCAN_STORE_TX_EVENTS;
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
  TxHeader.TxEventFifoControl = FDCAN_STORE_TX_EVENTS;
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
  TxHeader.TxEventFifoControl = FDCAN_STORE_TX_EVENTS;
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
