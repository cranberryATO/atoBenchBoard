#ifndef ATO_BEACON_H
#define ATO_BEACON_H

#include "FreeRTOS.h"
#include "task.h"      
#include "ato_can.h"

#define ATO_BEACON_STACK_WORDS 128

typedef struct {
    ato_can_t * can;
    StaticTask_t task_tcb;
    StackType_t task_stack[ATO_BEACON_STACK_WORDS];
} ato_beacon_t;

TaskHandle_t ato_beacon_create_task(ato_beacon_t *beacon, ato_can_t * can, const char *task_name);

#endif // ATO_BEACON_H