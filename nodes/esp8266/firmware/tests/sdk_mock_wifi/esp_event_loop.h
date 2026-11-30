#ifndef ESP_EVENT_LOOP_H
#define ESP_EVENT_LOOP_H
#include "esp_err.h"
#include <stdint.h>
typedef struct {
    int event_id;
    union {
        struct { uint32_t status; uint8_t number; uint8_t scan_id; } scan_done;
    } event_info;
} system_event_t;
#define SYSTEM_EVENT_SCAN_DONE 21
#define SYSTEM_EVENT_STA_CONNECTED 22
#define SYSTEM_EVENT_STA_GOT_IP 23
#define SYSTEM_EVENT_STA_DISCONNECTED 24
#define SYSTEM_EVENT_AP_START 25
#define SYSTEM_EVENT_AP_STOP 26
#define SYSTEM_EVENT_STA_START 27
#define SYSTEM_EVENT_STA_STOP 28
typedef esp_err_t (*system_event_handler_t)(void *,system_event_t *);
esp_err_t esp_event_loop_init(system_event_handler_t fn,void *ctx);
#endif
