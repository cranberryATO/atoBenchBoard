#ifndef ATO_ADC_H
#define ATO_ADC_H

/**
 * Generic ADC layer over a HAL ADC. Provides IPC for ADC :
 * - Mutex to protect ADC access
 * - Blocking ADC read based on binary semaphore (so that the task
 *   can use its notification for something else)
 *
 * ADC configured in CubeMX. 
 *
 */

#include "FreeRTOS.h"
#include "main.h"
#include "semphr.h"
#include <stdint.h>

#define ATO_ADC_COUNT 5

typedef struct {
  ADC_HandleTypeDef *hadc;
  StaticSemaphore_t done_semaphore;
  SemaphoreHandle_t done; // given by the ISR at end of conversion / DMA
  StaticSemaphore_t mutex_semaphore;
  SemaphoreHandle_t mutex;
} ato_adc_t;

void ato_adc_init(ato_adc_t *adc, ADC_HandleTypeDef *hadc);

void ato_adc_read(ato_adc_t *adc, uint16_t *buf, uint32_t len);

#endif /* ATO_ADC_H */
