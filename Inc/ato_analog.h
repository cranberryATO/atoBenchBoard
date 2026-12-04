#ifndef ATO_ANALOG_H
#define ATO_ANALOG_H


/* 
 * Manages ADC and DAC and provides CLI commands to 
 * manipulate them. 
 * Based on CubeMX config. 
 * ADC 1 and DAC 1 use DMA and are ticked by TIM7. 
 * TIM7 starts at init and then keeps running. 
 * Period set in CubeMX for 20 KHz sampling (8499). 
 */

#include "FreeRTOS.h"
#include "ato_adc.h"
#include "ato_cli.h"
#include "main.h"
#include "semphr.h"
#include <stdint.h>

#define ATO_ADC_ACQ_BUFFER_LEN 2000
#define ATO_DAC_GEN_TABLE_LEN 1000

// Handlers and parameter tables are defined in ato_analog.c.
#define ATO_ANALOG_COMMANDS(X)                                                 \
  X("adc read", "Read an ADC channel (raw and mV)", adc_read_command,          \
    adc_read_params)                                                           \
  X("adc list", "List the ADCs and their channels configured in CubeMX",       \
    adc_list_command)                                                          \
  X("dac set", "Set a DAC channel", dac_set_command, dac_params)               \
  X("dac list", "List the DAC channels, enabled or not, and their output",     \
    dac_list_command)                                                          \
  X("dac gen", "Generate a waveform on DAC1 OUT1",                            \
    gen_command, gen_params)                                                   \
  X("adc acq", "Acquire data on ADC1", acq_command)

typedef struct ato_analog {
  ato_adc_t adcs[ATO_ADC_COUNT];
  uint16_t acq_buffer[ATO_ADC_ACQ_BUFFER_LEN];
  uint16_t dac_table[ATO_DAC_GEN_TABLE_LEN];

  ATO_CLI_ITEMS(ATO_ANALOG_COMMANDS, cmd_items);
} ato_analog_t;

void ato_analog_init(ato_analog_t *analog, 
                     ato_cli_catalog_t *cli_catalog);

#endif /* ATO_ANALOG_H */
