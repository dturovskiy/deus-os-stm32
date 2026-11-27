/* Offline USBFS↔USART2 platform pump using unchanged production API
 * signatures, plus the existing strict USB40 ingress native coordinator
 * stub fixture. No actual MMIO, reset, GPIO or real USB I/O.
 */
#define main esp016_usb40_ingress_mock_primary_main
#include "esp016_usb40_ingress_v0_offline.c"
#undef main
#include "kernel/esp016_usb40_platform_v0.h"
#include "drivers/usb_device.h"
static esp016_usb40_platform_v0_t platform;
static esp016_stm32_uart_adapter_v0_t adapter;
static uint8_t usb_stream[96],usb_out[14],uart_stream[40];
static uint16_t usb_len,usb_offset,uart_len;
static unsigned usb_out_calls,usb_read_calls,uart_read_calls;
static uint8_t usb_configured,usb_allow_tx,uart_fail;
static uint8_t usb_reset_during_write,usb_reset_during_tc,usb_reset_during_sync;
static unsigned uart_write_attempts,uart_tc_attempts;
static uint8_t uart_preflight_ok=1u;
int esp016_stm32_uart_adapter_v0_preflight_disarmed(
 const esp016_stm32_uart_adapter_v0_t *a)
{return a==&adapter && uart_preflight_ok==1u;}
static void mock_rx_armed(void){adapter.rom_rx_armed_once=1u;}
static unsigned uart_abort_calls;
static uint8_t uart_adapter_owned;
volatile usb_device_diagnostics_t usb_device_diagnostics;
int usb_management_is_configured(void){return usb_configured?1:0;}
int usb_management_try_getc(uint8_t *out)
{
 ++usb_read_calls;
 if(usb_offset>=usb_len)return 0;
 *out=usb_stream[usb_offset++];return 1;
}
int usb_management_write_span_atomic(const uint8_t *b,uint32_t len)
{
 if(!usb_allow_tx){
  /* Match the REAL driver's failure semantics, not a non-dropping mock. */
  usb_device_diagnostics.management_tx_drop_count+=len;
  d.usb_dropped+=len;return 0;
 }
 if(len!=14u)return 0;
 memcpy(usb_out,b,len);++usb_out_calls;return 1;
}
void esp016_stm32_uart_adapter_v0_init(esp016_stm32_uart_adapter_v0_t *a)
{memset(a,0,sizeof(*a));}
void esp016_stm32_uart_adapter_v0_abort(esp016_stm32_uart_adapter_v0_t *a)
{
 ++uart_abort_calls;
 if(a && uart_adapter_owned){
  a->rom_rx_armed_once=0u;uart_adapter_owned=0u;
 }
 if(a)a->faulted=1u;
}
static int observed_sync(void *ctx,const uint8_t *b,uint8_t n)
{
 int r=port.sync46(ctx,b,n);
 if(usb_reset_during_sync){++d.usb_resets;++usb_device_diagnostics.bus_reset_count;}
 return r;
}
static int observed_write(void *ctx,const uint8_t *b,uint8_t n)
{
 ++uart_write_attempts;int r=port.send40(ctx,b,n);
 if(usb_reset_during_write){++d.usb_resets;++usb_device_diagnostics.bus_reset_count;}
 return r;
}
static int observed_tc(void *ctx)
{
 ++uart_tc_attempts;int r=port.tc(ctx);
 if(usb_reset_during_tc){++d.usb_resets;++usb_device_diagnostics.bus_reset_count;}
 return r;
}
esp016_session_uart_v0_t esp016_stm32_uart_adapter_v0_port(
 esp016_stm32_uart_adapter_v0_t *a)
{
 (void)a;
 esp016_session_uart_v0_t p={port.ctx,observed_sync,observed_write,observed_tc};
 return p;
}
int esp016_stm32_uart_adapter_v0_snapshot(
 const esp016_stm32_uart_adapter_v0_t *a,esp016_session_diag_v0_t *dst)
{(void)a;*dst=d;return 1;}
int esp016_stm32_uart_adapter_v0_read(
 esp016_stm32_uart_adapter_v0_t *a,uint8_t out[40])
{
 (void)a;++uart_read_calls;
 if(uart_fail)return -1;
 if(uart_len==0u)return 0;
 memcpy(out,uart_stream,uart_len);
 int n=uart_len;uart_len=0u;return n;
}
static void fresh(void)
{
 reset();
 memset(&platform,0,sizeof(platform));memset(&adapter,0,sizeof(adapter));
 memset((void *)&usb_device_diagnostics,0,sizeof(usb_device_diagnostics));
 memset(usb_stream,0,sizeof(usb_stream));memset(usb_out,0,sizeof(usb_out));
 usb_len=usb_offset=uart_len=0;
 usb_out_calls=usb_read_calls=uart_read_calls=0;
 usb_configured=1u;usb_allow_tx=1u;uart_fail=0u;
 uart_preflight_ok=1u;
 uart_abort_calls=0u;uart_adapter_owned=0u;
 usb_reset_during_write=usb_reset_during_tc=usb_reset_during_sync=0u;
 uart_write_attempts=uart_tc_attempts=0u;
 esp016_usb40_platform_v0_init(&platform,&s,&adapter);
}
static void enqueue(uint8_t op,uint16_t hostseq,uint16_t localtag)
{
 uint8_t len=frame(op,hostseq,localtag,0,0);
 memcpy(usb_stream,buf,len);
 usb_len=len;usb_offset=0u;
}
static int check_local_usb_preflight(void)
{
 fresh();
 CK(esp016_usb40_platform_v0_preflight_local(&platform)==1);
 CK(platform.state==0u && adapter.rom_rx_armed_once==0u);
 usb_configured=0u;
 CK(esp016_usb40_platform_v0_preflight_local(&platform)==0);
 usb_configured=1u;adapter.faulted=1u;
 CK(esp016_usb40_platform_v0_preflight_local(&platform)==0);
 adapter.faulted=0u;mock_rx_armed();
 CK(esp016_usb40_platform_v0_preflight_local(&platform)==0);
 adapter.rom_rx_armed_once=0u;
 uart_preflight_ok=0u;
 CK(esp016_usb40_platform_v0_preflight_local(&platform)==0);
 uart_preflight_ok=1u;
 s.state=ESP016_SESSION_SYNC_REPLY;
 CK(esp016_usb40_platform_v0_preflight_local(&platform)==0);
 puts("PASS READ_ONLY_USB40_PREFLIGHT_DENIES_BUSY_UNOWNED_UNREADY");
 return 0;
}
static int check_positive(void)
{
 fresh();enqueue(ESP016_USB40_OP_STATUS,1u,tag);
 CK(esp016_usb40_platform_v0_service(&platform,now++)==0);
 CK(usb_offset==0u&&usb_read_calls==0u&&sync_count==0u);
 puts("PASS UNARMED_PLATFORM_IGNORES_HOST_USB");
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 CK(sync_count==1&&auth_count==1&&platform.state==1u);
 CK(esp016_usb40_platform_v0_service(&platform,now++)==1);
 CK(usb_offset==usb_len&&usb_out_calls==1u);
 CK(usb_out[3]==ESP016_USB40_OP_STATUS && usb_out[4]==0u);
 CK(platform.ingress.reply_pending==0u);
 puts("PASS ONE_BOUND_USB_STREAM_READ_REPLY_ATOMIC_QUEUE");
 fresh();
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 usb_allow_tx=0u;enqueue(ESP016_USB40_OP_STATUS,1u,tag);
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 CK(platform.state==2u&&platform.ingress.reply_pending==0u&&usb_out_calls==0u);
 CK(usb_device_diagnostics.management_tx_drop_count==14u);
 uint16_t old_off=usb_offset;
 usb_allow_tx=1u;
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 CK(usb_offset==old_off&&usb_out_calls==0u);
 puts("PASS REAL_USB_TX_DROP_LATCHES_FAULT_IMMEDIATELY_NO_REQUEUE");
 fresh();
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 uart_stream[0]=0xC0u;uart_len=1u;
 CK(esp016_usb40_platform_v0_service(&platform,now++)==1);
 CK(s.state==ESP016_SESSION_MEM_READY&&uart_read_calls==1u);
 enqueue(ESP016_USB40_OP_MEM_BEGIN,1u,tag);
 CK(esp016_usb40_platform_v0_service(&platform,now++)==1);
 CK(s.state==ESP016_SESSION_MEM_STREAM&&usb_out_calls==1u);
 puts("PASS UART_IRQ_RX_TO_COORDINATOR_THEN_USB_MEM_BEGIN");
 return 0;
}
static int check_negative(void)
{
 fresh();owner_ok=0;
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)<0);
 CK(platform.state==2u&&sync_count==0u);
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 puts("PASS LOCAL_AUTH_FAILURE_PLATFORM_NO_USB");
 fresh();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)<0);
 CK(sync_count==0u && platform.state==2u &&
    adapter.rom_rx_armed_once==0u);
 puts("PASS BORROWED_PREARMED_NODELINK_UART_CANNOT_START_ROM");
 fresh();usb_configured=0u;
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)<0);
 CK(sync_count==0u);
 puts("PASS UNCONFIGURED_USB_DENIES_LOCAL_START");
 fresh();mock_rx_armed();CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 usb_configured=0u;
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 puts("PASS USB_DISCONNECT_STICKY");
 fresh();mock_rx_armed();CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 ++d.usb_dropped;
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 puts("PASS USB_RX_DROP_STICKY");
 fresh();mock_rx_armed();CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 uart_fail=1u;
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 puts("PASS UART_DRIVER_READ_FAILURE_ABORT");
 fresh();mock_rx_armed();CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 enqueue(0x10u,1u,tag);
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 CK(tx_count==0u&&sync_count==1u);
 puts("PASS USB_BEGIN_OPCODE_CANNOT_START_NEW_ROM_SESSION");
 fresh();mock_rx_armed();CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 enqueue(ESP016_USB40_OP_STATUS,1u,tag);
 usb_stream[usb_len-1]^=0x10u;
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 CK(usb_out_calls==0u);
 puts("PASS CRC_CORRUPTION_DENIED_BEFORE_USB_REPLY");
 return 0;
}
static int check_idle_after_complete(void)
{
 unsigned seen;
 fresh();mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 /* A true coordinator sets both states on its terminal MD5 response. */
 s.state=ESP016_SESSION_DONE;
 platform.ingress.state=ESP016_USB40_STATE_COMPLETE;
 seen=local_retry_probe_calls;
 CK(esp016_usb40_platform_v0_service(&platform,now++)==0);
 CK(esp016_usb40_platform_v0_service(&platform,now++)==0);
 CK(platform.state==1u &&
    platform.ingress.state==ESP016_USB40_STATE_COMPLETE);
 CK(local_retry_probe_calls==seen && uart_abort_calls==0u);
 enqueue(ESP016_USB40_OP_STATUS,1u,tag);
 CK(esp016_usb40_platform_v0_service(&platform,now++)==1);
 CK(usb_out[3]==ESP016_USB40_OP_STATUS &&
    usb_out[4]==0u && usb_out_calls==1u);
 CK(platform.ingress.state==ESP016_USB40_STATE_COMPLETE);
 puts("PASS COMPLETED_SESSION_IDLE_AND_STATUS_NEVER_FALSE_SYNC_FAULT");
 return 0;
}
static int check_owner_only_uart_rx_abort(void)
{
 fresh();uart_adapter_owned=1u;
 adapter.rom_rx_armed_once=1u;
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 usb_configured=0u;
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 CK(uart_abort_calls==1u && uart_adapter_owned==0u);
 CK(adapter.faulted==1u && adapter.rom_rx_armed_once==0u);
 puts("PASS ACTIVE_UART_RX_DISARMED_ON_USB_FAULT");
 fresh(); /* prior NodeLink ownership is not maintenance RX ownership */
 owner_ok=0u;uart_adapter_owned=0u;
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)<0);
 CK(uart_abort_calls==1u && adapter.faulted==1u);
 CK(uart_adapter_owned==0u);
 puts("PASS FAILED_LOCAL_OWNER_ADMISSION_DOES_NOT_STEAL_UART");
 return 0;
}
static int check_silent_retry_pump(void)
{
 unsigned seen;
 fresh();
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 local_retry_probe_result=1;
 CK(esp016_usb40_platform_v0_service(&platform,now++)==1);
 CK(local_retry_probe_calls==1u && sync_count==1u);
 /* The platform never calls the retry helper when USART2 has
  * yielded a non-empty response from the actual UART adapter. */
 uart_stream[0]=0xC0u;uart_len=1u;
 seen=local_retry_probe_calls;
 CK(esp016_usb40_platform_v0_service(&platform,now++)==1);
 CK(local_retry_probe_calls==seen);
 /* A real TX drop must leave no reply to replay or SYNC to retry. */
 fresh();
 mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 usb_allow_tx=0u;enqueue(ESP016_USB40_OP_STATUS,1u,tag);
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 seen=local_retry_probe_calls;
 CK(platform.ingress.reply_pending==0u);
 CK(esp016_usb40_platform_v0_service(&platform,now++)<0);
 CK(local_retry_probe_calls==seen);
 puts("PASS PLATFORM_RETRY_ONLY_WHEN_RING_EMPTY_AND_NO_PENDING_USB_REPLY");
 return 0;
}
static int check_live_transport_callbacks(void)
{
 uint8_t b[40]={0};
 fresh();mock_rx_armed();
 usb_reset_during_sync=1u;
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)<0);
 CK(sync_count==1u&&platform.state==2u&&tx_count==0u);
 puts("PASS USB_RESET_DURING_SYNC_DENIES_LOCAL_START");
 fresh();mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 ++d.usb_resets;
 CK(platform.ingress.uart.send40(platform.ingress.uart.ctx,b,40u)==0);
 CK(uart_write_attempts==0u&&tx_count==0u);
 puts("PASS USB_RESET_BEFORE_UART_SPAN_NO_TX");
 fresh();mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 usb_reset_during_write=1u;
 CK(platform.ingress.uart.send40(platform.ingress.uart.ctx,b,40u)==0);
 CK(uart_write_attempts==1u&&tx_count==1u);
 CK(platform.ingress.uart.send40(platform.ingress.uart.ctx,b,40u)==0);
 CK(platform.ingress.uart.tc(platform.ingress.uart.ctx)==0);
 CK(uart_write_attempts==1u&&uart_tc_attempts==0u&&tx_count==1u);
 puts("PASS USB_RESET_DURING_UART_SPAN_DENIES_NEXT_SPAN_AND_TC");
 fresh();mock_rx_armed();
 CK(esp016_usb40_platform_v0_local_start(&platform,&proof,tag,now++)==1);
 usb_reset_during_tc=1u;
 CK(platform.ingress.uart.tc(platform.ingress.uart.ctx)==0);
 CK(uart_tc_attempts==1u);
 puts("PASS USB_RESET_DURING_TC_DENIES_COMPLETION");
 return 0;
}
int main(void)
{
 CK(!check_live_transport_callbacks());
 CK(!check_local_usb_preflight());
 CK(!check_positive());CK(!check_negative());
 CK(!check_silent_retry_pump());
 CK(!check_owner_only_uart_rx_abort());CK(!check_idle_after_complete());
 puts("ESP016_STM32_USB40_PLATFORM_NATIVE=PASS_NO_DEVICE");
 return 0;
}
