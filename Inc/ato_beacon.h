#ifndef ATO_BEACON_H
#define ATO_BEACON_H

#include "FreeRTOS.h"
#include "task.h"      
#include "ato_can.h"
#include "ato_adc.h"

#define ATO_BEACON_STACK_WORDS 128

typedef struct {
    ato_can_t * can;
    ato_adc_t * adcs;
    int nb_adcs;
    StaticTask_t task_tcb;
    StackType_t task_stack[ATO_BEACON_STACK_WORDS];
} ato_beacon_t;

TaskHandle_t ato_beacon_create_task(ato_beacon_t *beacon, ato_can_t * can, ato_adc_t * adcs, 
    int nb_adcs, const char *task_name);

#endif // ATO_BEACON_H