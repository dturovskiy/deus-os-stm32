#ifndef TCPIP_ADAPTER_H
#define TCPIP_ADAPTER_H
#include <stdint.h>
#include "esp_err.h"
#define TCPIP_ADAPTER_IF_STA 0
typedef struct {uint32_t addr;} ip4_addr_t;
typedef struct {ip4_addr_t ip,netmask,gw;} tcpip_adapter_ip_info_t;
void tcpip_adapter_init(void);
esp_err_t tcpip_adapter_get_ip_info(int interface,tcpip_adapter_ip_info_t *out);
#endif
