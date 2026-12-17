#ifndef ATO_CAN_H
#define ATO_CAN_H

#include "FreeRTOS.h"
#include "semphr.h"
#include "fdcan.h"
#include "ato_cli.h"
#include <stdbool.h>

#define ATO_CAN_COMMANDS(X)                                                    \
  X("can send", "Send a string to a CAN ID",                                   \
    can_send, can_send_params)                                                 \
  X("can dump", "Dump frames received on the CAN",                             \
    can_dump, can_dump_params)                                                 \
  X("can show", "Show CAN controllers information",                            \
    can_show)                                                                  \
  X("can status", "Display CAN controller status",                             \
    can_status, can_status_params)                                             \
  X("can test send", "Test CAN send timings",                                  \
    can_test_send)

#define ATO_CAN_RX_QUEUE_SIZE 32

typedef struct {
    FDCAN_RxHeaderTypeDef rx_header;
    uint8_t rx_data[8];
} ato_can_rx_msg_t;

typedef struct {
  FDCAN_HandleTypeDef *hfdcan;
  uint32_t idx;
  bool use_irq;
  uint32_t nb_rx_hard_overrun;
  uint32_t nb_rx_soft_drop;
  StaticSemaphore_t tx_fifo_binary_semaphore_static;
  SemaphoreHandle_t tx_fifo_binary_semaphore;
  StaticSemaphore_t tx_mutex_semaphore_static;
  SemaphoreHandle_t tx_mutex;
  QueueHandle_t rx_queue;
  StaticQueue_t rx_queue_static;
  ato_can_rx_msg_t rx_queue_data[ATO_CAN_RX_QUEUE_SIZE];
} ato_can_t;

void ato_can_init(ato_can_t * can, FDCAN_HandleTypeDef * hfdcan);

bool ato_can_send(ato_can_t *can, const FDCAN_TxHeaderTypeDef *tx_header,
                  const uint8_t *data, uint32_t timeoutMs);

// Blocking read, currently only reads FIFO0
void ato_can_read(ato_can_t *can,  ato_can_rx_msg_t *msg);

void ato_can_reset_rx_queue(ato_can_t *can);

typedef struct {
  ATO_CLI_ITEMS(ATO_CAN_COMMANDS, cmd_items);
} ato_can_cli_t;


void ato_can_cli_init(ato_can_cli_t *can_cli, ato_cli_catalog_t *cli_catalog);

#endif // ATO_CAN_H
