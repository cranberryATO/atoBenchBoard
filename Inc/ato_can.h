#ifndef ATO_CAN_H
#define ATO_CAN_H

#include "FreeRTOS.h"
#include "semphr.h"
#include "fdcan.h"
#include "ato_cli.h"

#define ATO_CAN_COMMANDS(X)                                                    \
  X("can test loop_poll", "Test FDCAN1 in loopback mode, polling",             \
    can_test_loop_poll)                                                        \
  X("can send", "Send a string to a CAN ID",                                   \
    can_send, can_send_params)                                                 \
  X("can show", "Show CAN controllers information",                            \
    can_show)                                                                  \
  X("can status", "Display CAN controller status",                             \
    can_status, can_status_params)                                             \
  X("can test send", "Test CAN send timings",                                  \
    can_test_send)

typedef struct {
  FDCAN_HandleTypeDef *hfdcan;
  uint32_t idx;
  bool use_irq;
  StaticSemaphore_t tx_fifo_binary_semaphore_static;
  SemaphoreHandle_t tx_fifo_binary_semaphore;
  StaticSemaphore_t mutex_semaphore_static;
  SemaphoreHandle_t mutex;
} ato_can_t;

void ato_can_init(ato_can_t * can, FDCAN_HandleTypeDef * hfdcan);
bool ato_can_send(ato_can_t *can, const FDCAN_TxHeaderTypeDef *tx_header,
                  const uint8_t *data, uint32_t timeoutMs);

typedef struct {
  ATO_CLI_ITEMS(ATO_CAN_COMMANDS, cmd_items);
} ato_can_cli_t;


void ato_can_cli_init(ato_can_cli_t *can_cli, ato_cli_catalog_t *cli_catalog);

#endif // ATO_CAN_H
