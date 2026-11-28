#include "ato_analog.h"

#include "FreeRTOS.h"
#include "ato_adc.h"
#include "ato_cli.h"
#include "ato_error.h"
#include "ato_utils.h"
#include "semphr.h"
#include <math.h>
#include <stdbool.h>

#include "stm32g4xx_hal_adc.h"
#include "stm32g4xx_hal_dac.h"
#include "stm32g4xx_ll_dac.h"
#include "tim.h"

// Symbols generated my CubeMX
__weak extern ADC_HandleTypeDef hadc1;
__weak extern ADC_HandleTypeDef hadc2;
__weak extern ADC_HandleTypeDef hadc3;
__weak extern ADC_HandleTypeDef hadc4;
__weak extern ADC_HandleTypeDef hadc5;
static ADC_HandleTypeDef *const ADCs[] = {&hadc1, &hadc2, &hadc3, &hadc4,
                                          &hadc5};
#define ATO_ANALOG_NB_ADC COUNT_OF(ADCs)

__weak extern DAC_HandleTypeDef hdac1;
__weak extern DAC_HandleTypeDef hdac2;
__weak extern DAC_HandleTypeDef hdac3;
__weak extern DAC_HandleTypeDef hdac4;
static DAC_HandleTypeDef *const DACs[] = {&hdac1, &hdac2, &hdac3, &hdac4};
#define ATO_ANALOG_NB_DAC COUNT_OF(DACs)

#define SAMPLE_FREQ 20000
#define VREF_FLOAT 3300.0f
#define DAC_CENTER_VAL_F 2048.0f
#define DAC_MAX_VAL_F 4095.0f
#define DAC_MAX_VAL 4095

#define VREF_MV 3300    // VDDA on the Nucleo board (assumed, not measured)
#define FULL_SCALE 4095 // 12 bits, for both ADC and DAC

ATO_CLI_COMMAND_FUNCTION(adc_read_command);
ATO_CLI_COMMAND_FUNCTION(adc_list_command);
ATO_CLI_COMMAND_FUNCTION(dac_set_command);
ATO_CLI_COMMAND_FUNCTION(dac_list_command);
ATO_CLI_COMMAND_FUNCTION(gen_command);
ATO_CLI_COMMAND_FUNCTION(acq_command);

static const ato_cli_param_t adc_read_params[] = {
    ATO_CLI_INT("n", "ADC number", 1, ATO_ANALOG_NB_ADC),
};
static const ato_cli_param_t dac_params[] = {
    ATO_CLI_INT("n", "DAC number", 1, ATO_ANALOG_NB_DAC),
    ATO_CLI_INT("ch", "channel", 1, 2),
    ATO_CLI_INT("mv", "output voltage (mV)", 0, VREF_MV),
};
static const char *const gen_shapes[] = {"sine", "square", "saw"};
static const ato_cli_param_t gen_params[] = {
    ATO_CLI_ENUM("shape", "shape", gen_shapes),
    ATO_CLI_INT("f", "frequency (Hz)", SAMPLE_FREQ / ATO_DAC_GEN_TABLE_LEN,
                SAMPLE_FREQ / 4),
    ATO_CLI_INT("vpp", "peak to peak amplitude (mV)", 0, VREF_MV),
};

ATO_CLI_TABLE(analog_commands, ATO_ANALOG_COMMANDS);

/* Helpers ------------------------------------------------------------------ */

static uint32_t mv_to_raw(uint32_t mv) {
  if (mv > VREF_MV) {
    mv = VREF_MV;
  }
  return mv * FULL_SCALE / VREF_MV;
}

static uint32_t raw_to_mv(uint32_t raw) { return raw * VREF_MV / FULL_SCALE; }

ATO_CLI_COMMAND_FUNCTION(adc_read_command) {
  ato_analog_t *analog = (ato_analog_t *)user_data;
  (void)argc;
  uint32_t adc_number = args[0].i;
  if (ADCs[adc_number - 1] == NULL) {
    ato_cli_reply_error(cli, "ADC%lu not configured in CubeMX", adc_number);
    return;
  }
  ato_adc_t *adc = &analog->adcs[adc_number - 1];

  uint16_t raw;
  ato_adc_read(adc, &raw, 1);

  ato_cli_reply_begin(cli);
  ato_cli_reply_uint(cli, "raw", raw);
  ato_cli_reply_uint(cli, "mv", raw_to_mv(raw));
  ato_cli_reply_end(cli);
}

static uint32_t ADC_Ranks[] = {
    LL_ADC_REG_RANK_1,  LL_ADC_REG_RANK_2,  LL_ADC_REG_RANK_3,
    LL_ADC_REG_RANK_4,  LL_ADC_REG_RANK_5,  LL_ADC_REG_RANK_6,
    LL_ADC_REG_RANK_7,  LL_ADC_REG_RANK_8,  LL_ADC_REG_RANK_9,
    LL_ADC_REG_RANK_10, LL_ADC_REG_RANK_11, LL_ADC_REG_RANK_12,
    LL_ADC_REG_RANK_13, LL_ADC_REG_RANK_14, LL_ADC_REG_RANK_15,
    LL_ADC_REG_RANK_16,
};

ATO_CLI_COMMAND_FUNCTION(adc_list_command) {
  (void)user_data;
  (void)args;
  (void)argc;
  bool json = ato_cli_mode(cli) == ATO_CLI_MODE_JSON;
  if (json) {
    ato_cli_reply_begin(cli);
    ato_cli_json_arr_begin(cli, "adcs");
  }

  for (int adc_idx = 0; adc_idx < COUNT_OF(ADCs); adc_idx++) {
    ADC_HandleTypeDef *adc = ADCs[adc_idx];
    if (adc) {
      const char *trigger =
          ADCs[adc_idx]->Init.ExternalTrigConv == ADC_SOFTWARE_START
              ? "software"
              : "timer";
      if (json) {
        ato_cli_json_obj_begin(cli, NULL);
        ato_cli_reply_uint(cli, "adc", adc_idx + 1);
        ato_cli_reply_str(cli, "trigger", trigger);
        ato_cli_json_arr_begin(cli, "channels");
      } else {
        ato_cli_printf(cli, "ADC%d %-8s", adc_idx + 1, trigger);
      }
      uint32_t sequence_length =
          (LL_ADC_REG_GetSequencerLength(adc->Instance) >> ADC_SQR1_L_Pos) + 1;
      configASSERT(sequence_length <= COUNT_OF(ADC_Ranks));
      for (int rank_idx = 0; rank_idx < sequence_length; rank_idx++) {
        uint32_t raw_channel =
            LL_ADC_REG_GetSequencerRanks(adc->Instance, ADC_Ranks[rank_idx]);
        int decimal_channel = __LL_ADC_CHANNEL_TO_DECIMAL_NB(raw_channel);
        if (decimal_channel != 0) {
          if (json) {
            ato_cli_reply_uint(cli, NULL, decimal_channel);
          } else {
            ato_cli_printf(cli, " IN%d", decimal_channel);
          }
        }
      }
      if (json) {
        ato_cli_json_arr_end(cli);
        ato_cli_json_obj_end(cli);
      } else {
        ato_cli_puts(cli, "\r\n");
      }
    }
  }
  if (json) {
    ato_cli_json_arr_end(cli);
    ato_cli_reply_end(cli);
  }
}

// Channels of the DACs, enabled or not (EN bit, set by HAL_DAC_Start), and
// their output (DOR). Whether a channel is configured in CubeMX cannot be
// read back (its mode register is the reset value): the UI also checks that
// its pin is in analog mode.
// plain: one line per channel, "DAC1 OUT1 on raw=1240 mv=999"
// json: {"outputs":[{"dac":1,"ch":1,"enabled":true,"raw":1240,"mv":999},...]}
ATO_CLI_COMMAND_FUNCTION(dac_list_command) {
  (void)user_data;
  (void)args;
  (void)argc;
  static const uint32_t channels[] = {DAC_CHANNEL_1, DAC_CHANNEL_2};
  bool json = ato_cli_mode(cli) == ATO_CLI_MODE_JSON;
  if (json) {
    ato_cli_reply_begin(cli);
    ato_cli_json_arr_begin(cli, "outputs");
  }
  for (uint32_t i = 0; i < ATO_ANALOG_NB_DAC; i++) {
    DAC_HandleTypeDef *hdac = DACs[i];
    if (hdac != NULL) {
      for (uint32_t c = 0; c < COUNT_OF(channels); c++) {
        bool enabled = LL_DAC_IsEnabled(hdac->Instance, channels[c]);
        uint32_t raw = HAL_DAC_GetValue(hdac, channels[c]);
        if (json) {
          ato_cli_json_obj_begin(cli, NULL);
          ato_cli_reply_uint(cli, "dac", i + 1);
          ato_cli_reply_uint(cli, "ch", c + 1);
          ato_cli_reply_bool(cli, "enabled", enabled);
          ato_cli_reply_uint(cli, "raw", raw);
          ato_cli_reply_uint(cli, "mv", raw_to_mv(raw));
          ato_cli_json_obj_end(cli);
        } else {
          ato_cli_printf(cli, "DAC%lu OUT%lu %-3s raw=%lu mv=%lu\r\n",
                         (unsigned long)(i + 1), (unsigned long)(c + 1),
                         enabled ? "on" : "off", (unsigned long)raw,
                         (unsigned long)raw_to_mv(raw));
        }
      }
    }
  }
  if (json) {
    ato_cli_json_arr_end(cli);
    ato_cli_reply_end(cli);
  }
}

ATO_CLI_COMMAND_FUNCTION(dac_set_command) {
  (void)user_data;
  (void)argc;
  uint32_t dac_number = args[0].i;
  uint32_t channel = args[1].i == 1 ? DAC_CHANNEL_1 : DAC_CHANNEL_2;
  uint32_t mv = args[2].i;
  DAC_HandleTypeDef *hdac = DACs[dac_number - 1];
  if (hdac == NULL) {
    ato_cli_reply_error(cli, "no DAC%lu", dac_number);
    return;
  }

  uint32_t raw = mv_to_raw(mv);
  if (HAL_DAC_SetValue(hdac, channel, DAC_ALIGN_12B_R, raw) != HAL_OK) {
    fatalError("DAC set failed");
  }
  if (HAL_DAC_Start(hdac, channel) != HAL_OK) {
    fatalError("DAC start failed");
  }

  ato_cli_reply_begin(cli);
  ato_cli_reply_uint(cli, "raw", raw);
  ato_cli_reply_uint(cli, "mv", raw_to_mv(raw));
  ato_cli_reply_end(cli);
}

static uint16_t dac_float_to_clamped(float f) {
  return f < 0.0f ? 0 : f > DAC_MAX_VAL_F ? DAC_MAX_VAL : (uint16_t)f;
}

ATO_CLI_COMMAND_FUNCTION(gen_command) {
  ato_analog_t *analog = (ato_analog_t *)user_data;
  (void)argc;
  int shape = args[0].e;
  uint32_t freq = args[1].i;
  uint32_t vpp = args[2].i;

  // currently sample freq is 20 Khz -- set in MX for TIM7
  uint32_t len = SAMPLE_FREQ / freq;

  // Stop DMA before changing the buffer
  if (HAL_DAC_Stop_DMA(&hdac1, DAC_CHANNEL_1) != HAL_OK) {
    /* DAC conversion start error */
    fatalError(("Failed to stop DAC DMA on DAC1"));
  }

  float raw_vpp = (float)vpp * DAC_MAX_VAL_F / VREF_FLOAT;
  float half = raw_vpp / 2;
  float low = DAC_CENTER_VAL_F - half;
  float high = DAC_CENTER_VAL_F + half;
  for (int i = 0; i < len; i++) {
    float flen = (float)len;
    float fi = (float)i;
    float pi = (float)M_PI;
    // shape : 0 = sine, 1 = square, 2 = saw
    if (shape == 0) {
      // align freq
      float a = sinf(pi * 2 * i / flen);
      // stretch from -1 .. 1 to center-vpp / 2 .. center+vpp/2
      analog->dac_table[i] = dac_float_to_clamped(a * half + DAC_CENTER_VAL_F);
    } else if (shape == 1) {
      analog->dac_table[i] = fi < flen / 2 ? dac_float_to_clamped(low)
                                           : dac_float_to_clamped(high);
    } else {
      float p = 2 * raw_vpp * fi / flen;
      analog->dac_table[i] =
          dac_float_to_clamped(low + (i < len / 2 ? p : 2 * raw_vpp - p));
    }
  }

  // Setup DMA
  if (HAL_DAC_Start_DMA(&hdac1, DAC_CHANNEL_1, (uint32_t *)analog->dac_table,
                        len, DAC_ALIGN_12B_R) != HAL_OK) {
    /* DAC conversion start error */
    fatalError(("Failed to start DAC DMA on DAC1"));
  }

  ato_cli_reply_begin(cli);
  ato_cli_reply_str(cli, "shape", gen_shapes[shape]);
  ato_cli_reply_uint(cli, "f", SAMPLE_FREQ / len);
  ato_cli_reply_uint(cli, "vpp", vpp);
  ato_cli_reply_end(cli);
}

ATO_CLI_COMMAND_FUNCTION(acq_command) {
  ato_analog_t *analog = (ato_analog_t *)user_data;
  (void)argc;
  // acquire

  if (ato_cli_mode(cli) == ATO_CLI_MODE_PLAIN) {
    ato_cli_printf(cli, "Switch to json mode to acquire data.\r\n");
    return;
  }

  ato_adc_t *adc = &analog->adcs[0]; // ADC 1
  ato_adc_read(adc, analog->acq_buffer, ATO_ADC_ACQ_BUFFER_LEN);

  if (ato_cli_mode(cli) == ATO_CLI_MODE_JSON) {
    // {"fs":..,"n":..,...,"in":[...],"out":[...],"ok":true}
    ato_cli_reply_begin(cli);
    ato_cli_reply_uint(cli, "fs", SAMPLE_FREQ);
    ato_cli_reply_uint(cli, "n", ATO_ADC_ACQ_BUFFER_LEN / 2);
    ato_cli_reply_uint(cli, "vref", VREF_MV);
    ato_cli_reply_uint(cli, "full", FULL_SCALE);
    ato_cli_reply_str(cli, "in_label", "ADC1 IN1");
    ato_cli_reply_str(cli, "out_label", "ADC1 IN5");
    for (uint32_t k = 0; k < 2; k++) { // k = 0: in, 1: out (interleaved)
      ato_cli_json_arr_begin(cli, k == 0 ? "in" : "out");
      for (uint32_t i = 0; i < COUNT_OF(analog->acq_buffer) / 2; i++) {
        ato_cli_reply_uint(cli, NULL, analog->acq_buffer[2 * i + k]);
      }
      ato_cli_json_arr_end(cli);
    }
    ato_cli_reply_end(cli);
    return;
  }
}

void ato_analog_init(ato_analog_t *analog, ato_cli_catalog_t *cli_catalog) {
  configASSERT(analog != NULL);

  ATO_CLI_REGISTER_TABLE(cli_catalog, analog_commands, analog->cmd_items,
                         analog);

  for (int i = 0; i < ATO_ADC_COUNT; i++) {
    if (ADCs[i])
      ato_adc_init(&analog->adcs[i], ADCs[i]);
  }

  // Start TIM7 that is used by both ADC 1 and DAC 1
  // start timer
  if (HAL_TIM_Base_Start(&htim7) != HAL_OK) {
    fatalError(("Failed to start TIM7"));
  }
}
