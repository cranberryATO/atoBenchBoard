#include "ato_beacon.h"
#include "FreeRTOSConfig.h"
#include "ato_gpio.h"
#include "ato_utils.h"
#include "projdefs.h"
#include <stdint.h>

#define BEACON_PRIORITY (tskIDLE_PRIORITY + 2)
#define BEACON_INTERVAL_MS 100

static void beacon_task(void *argument) {
  ato_beacon_t *beacon = (ato_beacon_t *)argument;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(BEACON_INTERVAL_MS));
    uint32_t nb_gpios = gpio_get_count();
    for (int i = 0; i < nb_gpios; i++) {
      // Read GPIOs and send IN mask + levels to CAN
      struct {
        uint16_t lvl;
        uint16_t in_mask;
      } tx_data = {0};
      _Static_assert(sizeof(tx_data) == 4); // this will be sent on the CAN
      gpio_read_in(i, &tx_data.in_mask, &tx_data.lvl);
      // Only send value for GPIOs that have some pins configured as IN
      if (tx_data.in_mask != 0) {
        FDCAN_TxHeaderTypeDef tx_header;
        tx_header.Identifier = 0x100 + i;
        tx_header.IdType = FDCAN_STANDARD_ID;
        tx_header.TxFrameType = FDCAN_DATA_FRAME;
        tx_header.DataLength = sizeof(tx_data);
        tx_header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
        tx_header.BitRateSwitch = FDCAN_BRS_OFF;
        tx_header.FDFormat = FDCAN_CLASSIC_CAN;
        tx_header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;

        ato_can_send(beacon->can, &tx_header, (uint8_t *)&tx_data,
                     pdMS_TO_TICKS(1));
        vTaskDelay(pdMS_TO_TICKS(1));
      }
    }
  }
}

TaskHandle_t ato_beacon_create_task(ato_beacon_t *beacon, ato_can_t *can,
                                    const char *task_name) {
  beacon->can = can;
  TaskHandle_t task = xTaskCreateStatic(
      beacon_task, task_name, COUNT_OF(beacon->task_stack), beacon,
      BEACON_PRIORITY, beacon->task_stack, &beacon->task_tcb);
  if (task == NULL) {
    fatalError("Task creation failed for task %s", task_name);
  }
  return task;
}