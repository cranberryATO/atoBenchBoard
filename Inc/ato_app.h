#ifndef ATO_APP_H
#define ATO_APP_H

#include "ato_beacon.h"
#include "ato_cli.h"
#include "ato_uart.h"
#include "ato_analog.h"
#include "ato_gpio.h"
#include "ato_tim.h"
#include "ato_cli_test.h"
#include "ato_usb.h"
#include "ato_usb_cdc.h"
#include "ato_can.h"
#include "ato_beacon.h"

#define APP_CLI_COMMANDS(X)                                                    \
  X("ps", "Show the FreeRTOS tasks", ps_command)                               \
  X("test so", "Overflow the stack of this task (test)", so_command)                \
  X("uart1 stats", "Show the UART1 error and drop counters", stats_command)

typedef struct {
  ATO_CLI_ITEMS(APP_CLI_COMMANDS, cmd_items);
  ato_uart_t uart1;
  ato_cli_catalog_t cli_catalog;
  ato_cli_t cli_uart;
  ato_cli_t cli_usb;
  ato_analog_t analog;
  ato_gpio_t gpio;
  ato_tim_t tim;
  ato_cli_test_t cli_test;
  ato_usb_t usb;
  ato_usb_cdc_t usb_cdc;
  ato_can_t can1;
  ato_can_cli_t can_cli;
  ato_beacon_t beacon;
} ato_app_t;

void ato_app_start(ato_app_t *app);

#endif // ATO_APP_H