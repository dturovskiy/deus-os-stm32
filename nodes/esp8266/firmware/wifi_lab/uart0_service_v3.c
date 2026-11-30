/* V3 UART0 adapter for the opt-in isolated SDK build.
 * app_main exclusively owns UART framing/dispatch. The permanent RF task
 * owns SDK, HTTP, credentials and lifecycle, including all polling.
 */
#include "wifi_node_async_v3.h"
#include "wifi_node_sdk_bridge_v0.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_system.h"
#include <stdint.h>
#define NODE_UART UART_NUM_0
#define NODE_RX_RING 256
#define NODE_TX_RING 256
#define NODE_RX_CHUNK 32
#define NETWORK_STACK_BYTES 4096u
static deus_wifi_node_dispatch_v0_t g_node;
static deus_wifi_async_v3_t g_network;
static volatile uint32_t g_uart_tx_failed,g_uart_rx_failed,g_uart_progress;
static TickType_t wait_ticks(uint32_t ms)
{TickType_t t=pdMS_TO_TICKS(ms);return t?t:(TickType_t)1;}
static uint32_t now_ms(void)
{return (uint32_t)xTaskGetTickCount()*(uint32_t)portTICK_PERIOD_MS;}
static void lock(void *ctx){(void)ctx;taskENTER_CRITICAL();}
static void unlock(void *ctx){(void)ctx;taskEXIT_CRITICAL();}
static int uart0_initialize(void)
{
    uart_config_t config={.baud_rate=115200,.data_bits=UART_DATA_8_BITS,
        .parity=UART_PARITY_DISABLE,.stop_bits=UART_STOP_BITS_1,.flow_ctrl=UART_HW_FLOWCTRL_DISABLE};
    return uart_param_config(NODE_UART,&config)==ESP_OK&&
           uart_driver_install(NODE_UART,NODE_RX_RING,NODE_TX_RING,0,NULL,0)==ESP_OK;
}
static void network_task(void *ctx)
{
    deus_wifi_async_v3_t *a=ctx;
    for(;;){
        deus_wifi_async_v3_metrics(a,esp_get_minimum_free_heap_size(),
            (uint32_t)uxTaskGetStackHighWaterMark(NULL)*sizeof(StackType_t));
        deus_wifi_async_v3_worker_step(a,now_ms());
        vTaskDelay(1);
    }
}
static void transmit(const uint8_t *tx,size_t n)
{
    if(n&&uart_write_bytes(NODE_UART,(const char *)tx,n)!=(int)n&&g_uart_tx_failed!=UINT32_MAX)
        ++g_uart_tx_failed;
}
static void app_process_uart(void)
{
    uint8_t rx[NODE_RX_CHUNK],tx[DNL_MAX_FRAME];
    for(;;){
        size_t n=0;int i,count;
        if(deus_wifi_async_v3_uart_poll(&g_network,now_ms(),tx,sizeof tx,&n)==DNL_OK)transmit(tx,n);
        count=uart_read_bytes(NODE_UART,rx,sizeof rx,wait_ticks(10));
        if(count<0){
            if(g_uart_rx_failed!=UINT32_MAX)++g_uart_rx_failed;
            dnl_stream_init(&g_node.stream);vTaskDelay(wait_ticks(10));continue;
        }
        if(count>(int)sizeof rx)count=sizeof rx;
        for(i=0;i<count;i++){
            n=0;
            if(deus_wifi_async_v3_feed(&g_network,rx[i],now_ms(),tx,sizeof tx,&n)==DNL_OK)transmit(tx,n);
        }
        if(g_uart_progress!=UINT32_MAX)++g_uart_progress;
    }
}
void app_main(void)
{
    deus_wifi_node_ops_v0_t ops;
    deus_wifi_node_sdk_bridge_v0_init();
    ops=deus_wifi_node_sdk_bridge_v0_ops();
    deus_wifi_async_v3_init(&g_network,&g_node,&ops,lock,unlock,NULL);
    while(!uart0_initialize())vTaskDelay(wait_ticks(100));
    /* Fail closed on allocation: DNL remains alive, mutations rejected.
     * No dynamic task retry and no SDK calls from UART as a fallback. */
    deus_wifi_async_v3_available(&g_network,
        xTaskCreate(network_task,"deus_net",NETWORK_STACK_BYTES/sizeof(StackType_t),
            &g_network,tskIDLE_PRIORITY+1,NULL)==pdPASS);
    app_process_uart();
}
