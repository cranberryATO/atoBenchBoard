#ifndef ATO_CAN_PUBLISHER_H
#define ATO_CAN_PUBLISHER_H

#include "FreeRTOS.h"
#include "task.h"      
#include "ato_can.h"
#include "ato_adc.h"

#define ATO_CAN_PUBLISHER_STACK_WORDS 128

typedef struct {
    ato_can_t * can;
    ato_adc_t * adcs;
    int nb_adcs;
    StaticTask_t task_tcb;
    StackType_t task_stack[ATO_CAN_PUBLISHER_STACK_WORDS];
} ato_can_publisher_t;

TaskHandle_t ato_can_publisher_create_task(ato_can_publisher_t *can_publisher, ato_can_t * can, ato_adc_t * adcs, 
    int nb_adcs, const char *task_name);

#endif // ATO_CAN_PUBLISHER_H