#include "ato_can_publisher.h"
#include "FreeRTOSConfig.h"
#include "ato_gpio.h"
#include "ato_utils.h"
#include "projdefs.h"
#include <stdint.h>

#define BEACON_PRIORITY (tskIDLE_PRIORITY + 2)
#define BEACON_INTERVAL_MS 100

static void beacon_send_can(ato_beacon_t *beacon, uint32_t identifier,
                            uint32_t data_length, const uint8_t *data) {
  FDCAN_TxHeaderTypeDef tx_header;
  tx_header.Identifier = identifier;
  tx_header.IdType = FDCAN_STANDARD_ID;
  tx_header.TxFrameType = FDCAN_DATA_FRAME;
  tx_header.DataLength = data_length;
  tx_header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  tx_header.BitRateSwitch = FDCAN_BRS_OFF;
  tx_header.FDFormat = FDCAN_CLASSIC_CAN;
  tx_header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;

  ato_can_send(beacon->can, &tx_header, data, pdMS_TO_TICKS(1));
  vTaskDelay(pdMS_TO_TICKS(1));
}

static void beacon_task(void *argument) {
  ato_beacon_t *beacon = (ato_beacon_t *)argument;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(BEACON_INTERVAL_MS));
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
        beacon_send_can(beacon, 0x100 + i, sizeof(tx_data),
                        (uint8_t *)&tx_data);
      }
    }
    // ADCs
    for (int adc_idx = 0; adc_idx < beacon->nb_adcs; adc_idx++) {
      ato_adc_t *adc = &beacon->adcs[adc_idx];
      // Only list the polling ADCs here
      if (adc != NULL && adc->hadc->DMA_Handle == NULL) {
        uint16_t lvl = 0;
        ato_adc_read(adc, &lvl, 1);
        beacon_send_can(beacon, 0x200 + adc_idx, sizeof(lvl), (uint8_t *)&lvl);
      }
    }
  }
}

TaskHandle_t ato_beacon_create_task(ato_beacon_t *beacon, ato_can_t *can,
                                    ato_adc_t *adcs, int nb_adcs,
                                    const char *task_name) {
  beacon->can = can;
  beacon->adcs = adcs;
  beacon->nb_adcs = nb_adcs;
  TaskHandle_t task = xTaskCreateStatic(
      beacon_task, task_name, COUNT_OF(beacon->task_stack), beacon,
      BEACON_PRIORITY, beacon->task_stack, &beacon->task_tcb);
  if (task == NULL) {
    fatalError("Task creation failed for task %s", task_name);
  }
  return task;
}