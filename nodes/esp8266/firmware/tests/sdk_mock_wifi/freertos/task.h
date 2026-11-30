#ifndef DEUS_MOCK_TASK_H
#define DEUS_MOCK_TASK_H
#include "FreeRTOS.h"
int xTaskCreate(void (*fn)(void *),const char *,unsigned,void *,unsigned,void *);
TickType_t xTaskGetTickCount(void);
void vTaskDelay(TickType_t);
void vTaskDelete(void *);
#endif
