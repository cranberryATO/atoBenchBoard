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
    can_send, can_send_params)

typedef struct {
  FDCAN_HandleTypeDef *hfdcan;
  StaticSemaphore_t done_semaphore;
  SemaphoreHandle_t done; // given by the ISR at end of conversion / DMA
  StaticSemaphore_t mutex_semaphore;
  SemaphoreHandle_t mutex;
} ato_can_t;

void ato_can_init(ato_can_t * can, FDCAN_HandleTypeDef * hfdcan);

typedef struct {
  ATO_CLI_ITEMS(ATO_CAN_COMMANDS, cmd_items);
} ato_can_cli_t;


void ato_can_cli_init(ato_can_cli_t *can_cli, ato_cli_catalog_t *cli_catalog);

#endif // ATO_CAN_H
