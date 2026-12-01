#ifndef ATO_USB_CDC_H
#define ATO_USB_CDC_H

/*
 * CDC interface of the USB device as a byte stream. The read / write 
 * functions have the signature of the CLI callbacks.
 */
#include "FreeRTOS.h"
#include "task.h"

#include <stddef.h>
#include <stdint.h>

typedef struct ato_usb_cdc {
  uint8_t itf;
  TaskHandle_t reader; // notified on reception
  TaskHandle_t writer; // notified on transmit completion
  volatile uint32_t dropped;
} ato_usb_cdc_t;

void ato_usb_cdc_init(ato_usb_cdc_t *cdc, uint8_t itf);

/**
 * Wait until at least one byte is received, copy up to `size` bytes in
 * `buf`; returns the number of bytes copied (> 0). Only one task may read a
 * given interface.
 */
size_t ato_usb_cdc_read(void *arg, uint8_t *buf, size_t size);

/**
 * Write `len` bytes, blocking while the transmit FIFO is full. The output is
 * dropped (and counted) when no terminal has the port open (DTR off), or when
 * the host does not read for 100 ms: a writer is never blocked for good.
 */
void ato_usb_cdc_write(void *arg, const uint8_t *data, size_t len);

/** Number of bytes dropped by ato_usb_cdc_write() since the start. */
uint32_t ato_usb_cdc_dropped(const ato_usb_cdc_t *c);

#endif /* ATO_USB_CDC_H */
