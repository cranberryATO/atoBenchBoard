#ifndef ATO_GPIO_H
#define ATO_GPIO_H

#include "ato_cli.h"

#define ATO_GPIO_COMMANDS(X)                                                   \
  X("gpio show", "Show the GPIOs configuration", gshow_command)                \
  X("gpio set", "Set a GPIO output (pin in OUT mode)", gset_command,          \
    gset_params)

typedef struct ato_gpio {
  ATO_CLI_ITEMS(ATO_GPIO_COMMANDS, cmd_items);
} ato_gpio_t;


void ato_gpio_init(ato_gpio_t *ctx, ato_cli_catalog_t *cli_catalog);

void gpio_read_in(uint32_t gpio_index, uint16_t *gpio_in_mask, 
  uint16_t *gpio_in_lvl);

uint32_t gpio_get_count(void);

#endif // ATO_GPIO_H