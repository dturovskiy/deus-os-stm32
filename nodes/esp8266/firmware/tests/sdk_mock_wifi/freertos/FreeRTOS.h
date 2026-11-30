#ifndef DEUS_MOCK_FREERTOS_H
#define DEUS_MOCK_FREERTOS_H
#include <stdint.h>
#include <stddef.h>
typedef uint32_t StackType_t;
typedef uint32_t TickType_t;
#define portTICK_PERIOD_MS 1u
#define tskIDLE_PRIORITY 0u
#define pdPASS 1
void mock_enter_critical(void);
void mock_exit_critical(void);
#define taskENTER_CRITICAL() mock_enter_critical()
#define taskEXIT_CRITICAL() mock_exit_critical()
#endif
