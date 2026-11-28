#include "ato_adc.h"

#include "ato_error.h"
#include "stm32g4xx_ll_adc.h"
#include "task.h"

static ato_adc_t *s_by_periph[ATO_ADC_COUNT];

static int32_t periph_index(const ADC_TypeDef *inst) {
  int32_t idx = -1;
  if (inst == ADC1)
    idx = 0;
  if (inst == ADC2)
    idx = 1;
  if (inst == ADC3)
    idx = 2;
  if (inst == ADC4)
    idx = 3;
  if (inst == ADC5)
    idx = 4;
  configASSERT(idx != -1);
  return idx;
}

static ato_adc_t *find_instance(const ADC_HandleTypeDef *hadc) {
  int32_t i = periph_index(hadc->Instance);
  ato_adc_t *adc = s_by_periph[i];
  configASSERT(adc != NULL && adc->hadc == hadc);
  return adc;
}

// Call only during init phase
void ato_adc_init(ato_adc_t *adc, ADC_HandleTypeDef *hadc) {
  configASSERT(adc != NULL);
  configASSERT(hadc != NULL);

  int32_t i = periph_index(hadc->Instance);

  adc->hadc = hadc;
  adc->done = xSemaphoreCreateBinaryStatic(&adc->done_semaphore);
  configASSERT(adc->done);
  adc->mutex = xSemaphoreCreateMutexStatic(&adc->mutex_semaphore);
  configASSERT(adc->mutex);

  configASSERT(s_by_periph[i] == NULL); // ADC already attached
  s_by_periph[i] = adc;

  if (HAL_ADCEx_Calibration_Start(adc->hadc, ADC_SINGLE_ENDED) != HAL_OK) {
    fatalError("ADC calibration failed");
  }
}

// Read the ADC. Chooses the right mode (DMA or not) depending on ADC
// configuration.
// Currently only two modes are working :
// 1) DMA mode, NORMAL, half-word
// 2) no DMA, no IT (polling). In that mode we manage only 1 rank and read 1
//    value (len == 1)
void ato_adc_read(ato_adc_t *adc, uint16_t *buf, uint32_t len) {
  configASSERT(adc != NULL);
  configASSERT(buf != NULL);
  configASSERT(len > 0 && len <= 0xFFFF);

  xSemaphoreTake(adc->mutex, portMAX_DELAY);
  xSemaphoreTake(adc->done, 0);
  if (adc->hadc->DMA_Handle) {
    configASSERT(adc->hadc->DMA_Handle->Init.Mode == DMA_NORMAL);
    configASSERT(adc->hadc->DMA_Handle->Init.MemDataAlignment ==
                 DMA_MDATAALIGN_HALFWORD);
    // the HAL takes a uint32_t pointer, but the transfer width is the DMA
    // configuration (half-word)
    if (HAL_ADC_Start_DMA(adc->hadc, (uint32_t *)buf, len) != HAL_OK) {
      fatalError("ADC DMA start failed");
    }
    if (pdFALSE == xSemaphoreTake(adc->done, pdMS_TO_TICKS(2000))) {
      fatalError("Timeout on ADC read");
    }

  } else {
    configASSERT(len == 1);
    configASSERT(adc->hadc->Init.NbrOfConversion == 1);
    if (HAL_ADC_Start(adc->hadc) != HAL_OK) {
      fatalError("ADC start failed");
    }
    if (HAL_ADC_PollForConversion(adc->hadc, 10) != HAL_OK) {
      fatalError("ADC conversion timeout");
    }
    *buf = (uint16_t)HAL_ADC_GetValue(adc->hadc);
  }
  xSemaphoreGive(adc->mutex);
}

// For now the IT mode is only used with DMA.
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc) {
  ato_adc_t *adc = find_instance(hadc);
  configASSERT(adc != NULL);
  configASSERT(hadc->DMA_Handle != NULL);
  BaseType_t woken = pdFALSE;
  if (HAL_ADC_Stop_DMA(hadc) != HAL_OK) {
    fatalError("ADC DMA stop failed");
  }
  xSemaphoreGiveFromISR(adc->done, &woken);
  portYIELD_FROM_ISR(woken);
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc) {
  fatalError("ADC%ld error 0x%lx", periph_index(hadc->Instance) + 1,
             hadc->ErrorCode);
}
