#ifndef ATO_USB_H
#define ATO_USB_H

/*
 * USB device (TinyUSB): composite device, see ato_usb_desc.c for its
 * interfaces. The USB peripheral clock and pins are set up by CubeMX
 * (MX_USB_PCD_Init); TinyUSB then drives the peripheral.
 */

#include "FreeRTOS.h"
#include "task.h"

#ifndef ATO_USB_STACK_WORDS
#define ATO_USB_STACK_WORDS 512
#endif

typedef struct ato_usb {
  // task running the TinyUSB stack (static allocation)
  StaticTask_t task_tcb;
  StackType_t task_stack[ATO_USB_STACK_WORDS];
} ato_usb_t;

/**
 * @brief  Start the USB device: create the task running the TinyUSB stack.
 *         Call once, before or after the scheduler starts.
 * @param  usb  Storage of the task, provided by the caller; must stay valid
 *              for the lifetime of the device (typically static).
 */
void ato_usb_start(ato_usb_t *usb);

#endif /* ATO_USB_H */
