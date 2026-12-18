#include "ato_can_publisher.h"
#include "FreeRTOSConfig.h"
#include "ato_gpio.h"
#include "ato_utils.h"
#include "projdefs.h"
#include <stdint.h>

#define CAN_PUBLISHER_PRIORITY (tskIDLE_PRIORITY + 2)
#define CAN_PUBLISHER_INTERVAL_MS 100

static void can_publisher_send_can(ato_can_publisher_t *can_publisher,
                                   uint32_t identifier, uint32_t data_length,
                                   const uint8_t *data) {
  FDCAN_TxHeaderTypeDef tx_header;
  tx_header.Identifier = identifier;
  tx_header.IdType = FDCAN_STANDARD_ID;
  tx_header.TxFrameType = FDCAN_DATA_FRAME;
  tx_header.DataLength = data_length;
  tx_header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  tx_header.BitRateSwitch = FDCAN_BRS_OFF;
  tx_header.FDFormat = FDCAN_CLASSIC_CAN;
  tx_header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  tx_header.MessageMarker = 0;

  ato_can_send(can_publisher->can, &tx_header, data, 1);
  // Some CAN controllers (MCP2515) only have 2 RX buffers and drop frames
  // when sending bursts. Insert delay between frames.
  vTaskDelay(pdMS_TO_TICKS(1));
}

static void can_publisher_task(void *argument) {
  ato_can_publisher_t *can_publisher = (ato_can_publisher_t *)argument;
  TickType_t xLastWakeTime = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(CAN_PUBLISHER_INTERVAL_MS));
    // GPIOS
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
        can_publisher_send_can(can_publisher, 0x100 + i, sizeof(tx_data),
                               (uint8_t *)&tx_data);
      }
    }
    // ADCs
    for (int adc_idx = 0; adc_idx < can_publisher->nb_adcs; adc_idx++) {
      ato_adc_t *adc = &can_publisher->adcs[adc_idx];
      // Only list the polling ADCs here
      if (adc->hadc != NULL && adc->hadc->DMA_Handle == NULL) {
        uint16_t lvl = 0;
        ato_adc_read(adc, &lvl, 1);
        can_publisher_send_can(can_publisher, 0x200 + adc_idx, sizeof(lvl),
                               (uint8_t *)&lvl);
      }
    }
  }
}

TaskHandle_t ato_can_publisher_create_task(ato_can_publisher_t *can_publisher,
                                           ato_can_t *can, ato_adc_t *adcs,
                                           int nb_adcs, const char *task_name) {
  can_publisher->can = can;
  can_publisher->adcs = adcs;
  can_publisher->nb_adcs = nb_adcs;
  TaskHandle_t task = xTaskCreateStatic(
      can_publisher_task, task_name, COUNT_OF(can_publisher->task_stack),
      can_publisher, CAN_PUBLISHER_PRIORITY, can_publisher->task_stack,
      &can_publisher->task_tcb);
  if (task == NULL) {
    fatalError("Task creation failed for task %s", task_name);
  }
  return task;
}