#ifndef TCPIP_ADAPTER_H
#define TCPIP_ADAPTER_H
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#define TCPIP_ADAPTER_IF_STA 0
#define TCPIP_ADAPTER_IF_AP 1
typedef enum {TCPIP_ADAPTER_DHCP_INIT=0,TCPIP_ADAPTER_DHCP_STARTED=1,TCPIP_ADAPTER_DHCP_STOPPED=2} tcpip_adapter_dhcp_status_t;
typedef struct {uint32_t addr;} ip4_addr_t;
typedef struct {ip4_addr_t ip,netmask,gw;} tcpip_adapter_ip_info_t;
void tcpip_adapter_init(void);
bool tcpip_adapter_is_netif_up(int interface);
esp_err_t tcpip_adapter_dhcps_get_status(int interface,tcpip_adapter_dhcp_status_t *status);
esp_err_t tcpip_adapter_dhcpc_get_status(int interface,tcpip_adapter_dhcp_status_t *status);
esp_err_t tcpip_adapter_get_ip_info(int interface,tcpip_adapter_ip_info_t *out);
#endif
