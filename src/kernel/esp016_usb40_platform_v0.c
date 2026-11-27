/* Source-only physical API binding for qualified ESP01-016 USB40 ingress.
 * Never wired into the DISARMED probe's USB parser or kernel_main.
 * Local hardware/owner qualification remains a missing dependency.
 */
#include <stdint.h>
#include "kernel/esp016_usb40_platform_v0.h"
#include "drivers/usb_device.h"
static int failure(esp016_usb40_platform_v0_t *p)
{
 if(p!=(esp016_usb40_platform_v0_t *)0){
  p->state=2u;
  if(p->uart_adapter!=(esp016_stm32_uart_adapter_v0_t *)0)
   esp016_stm32_uart_adapter_v0_abort(p->uart_adapter);
  esp016_usb40_ingress_v0_abort(&p->ingress);
 }
 return -1;
}
void esp016_usb40_platform_v0_init(
 esp016_usb40_platform_v0_t *p,
 esp016_maintenance_session_v0_t *session,
 esp016_stm32_uart_adapter_v0_t *adapter)
{
 if(p==(esp016_usb40_platform_v0_t *)0)return;
 p->state=0u;p->uart_adapter=adapter;
 esp016_usb40_ingress_v0_init(&p->ingress,session);
 if(adapter!=(esp016_stm32_uart_adapter_v0_t *)0)
  esp016_stm32_uart_adapter_v0_init(adapter);
}
int esp016_usb40_platform_v0_preflight_local(
 const esp016_usb40_platform_v0_t *p)
{
 if(p==(const esp016_usb40_platform_v0_t *)0 ||
    p->state!=0u ||
    p->uart_adapter==(esp016_stm32_uart_adapter_v0_t *)0 ||
    p->uart_adapter->faulted!=0u ||
    p->uart_adapter->rom_rx_armed_once!=0u ||
    p->ingress.state!=ESP016_USB40_STATE_LOCKED ||
    p->ingress.reply_pending!=0u ||
    p->ingress.session==(esp016_maintenance_session_v0_t *)0 ||
    p->ingress.session->state!=ESP016_SESSION_COLD ||
    esp016_stm32_uart_adapter_v0_preflight_disarmed(p->uart_adapter)!=1 ||
    usb_management_is_configured()!=1)return 0;
 return 1;
}
/* The coordinator's diagnostic argument is a snapshot taken at pump entry.
 * A complete authenticated Flash frame can take many synchronous UART spans
 * to transmit. Sample live transport state at EVERY callback boundary;
 * do not continue after a USB IRQ resets/reconfigures the bus or drops data.
 * Never claim that bytes already submitted to DR can be undone. */
static int transport_live(const esp016_usb40_platform_v0_t *p)
{
 esp016_session_diag_v0_t d;
 const esp016_session_diag_v0_t *b;
 if(p==0 || p->uart_adapter==0 || p->ingress.session==0 ||
    usb_management_is_configured()!=1 ||
    esp016_stm32_uart_adapter_v0_snapshot(p->uart_adapter,&d)!=1)
  return 0;
 b=&p->ingress.session->baseline;
 return d.usb_resets==b->usb_resets &&
        d.usb_dropped==b->usb_dropped &&
        d.usb_errors==b->usb_errors &&
        d.uart_dropped==b->uart_dropped &&
        d.uart_errors==b->uart_errors;
}
static int guarded_sync46(void *ctx,const uint8_t *b,uint8_t n)
{
 esp016_usb40_platform_v0_t *p=ctx;
 esp016_session_uart_v0_t port;
 if(!transport_live(p))return 0;
 port=esp016_stm32_uart_adapter_v0_port(p->uart_adapter);
 return port.sync46!=0 && port.sync46(port.ctx,b,n)==1 &&
        transport_live(p);
}
static int guarded_send40(void *ctx,const uint8_t *b,uint8_t n)
{
 esp016_usb40_platform_v0_t *p=ctx;
 esp016_session_uart_v0_t port;
 if(!transport_live(p))return 0;
 port=esp016_stm32_uart_adapter_v0_port(p->uart_adapter);
 return port.send40!=0 && port.send40(port.ctx,b,n)==1 &&
        transport_live(p);
}
static int guarded_tc(void *ctx)
{
 esp016_usb40_platform_v0_t *p=ctx;
 esp016_session_uart_v0_t port;
 if(!transport_live(p))return 0;
 port=esp016_stm32_uart_adapter_v0_port(p->uart_adapter);
 return port.tc!=0 && port.tc(port.ctx)==1 && transport_live(p);
}
int esp016_usb40_platform_v0_local_start(
 esp016_usb40_platform_v0_t *p,
 const esp016_usb40_local_proof_v0_t *proof,
 uint16_t tag,uint32_t now)
{
 esp016_session_uart_v0_t port;
 esp016_session_diag_v0_t d;
 if(p==(esp016_usb40_platform_v0_t *)0)return -1;
 if(p->state!=0u ||
    p->uart_adapter==(esp016_stm32_uart_adapter_v0_t *)0 ||
    p->uart_adapter->rom_rx_armed_once!=1u ||
    p->uart_adapter->faulted!=0u ||
    p->ingress.state!=ESP016_USB40_STATE_LOCKED ||
    p->ingress.session==(esp016_maintenance_session_v0_t *)0 ||
    p->ingress.session->state!=ESP016_SESSION_COLD ||
    usb_management_is_configured()!=1 ||
    esp016_stm32_uart_adapter_v0_snapshot(p->uart_adapter,&d)!=1)
   return failure(p);
 port.ctx=p;port.sync46=guarded_sync46;
 port.send40=guarded_send40;port.tc=guarded_tc;
 if(esp016_usb40_ingress_v0_local_open(&p->ingress,
   proof,&port,&d,tag,now)!=1)return failure(p);
 p->state=1u;
 return 1;
}
static int send_reply(esp016_usb40_platform_v0_t *p)
{
 const uint8_t *r=(const uint8_t *)0;
 uint8_t n=0u;
 int ready=esp016_usb40_ingress_v0_reply(&p->ingress,&r,&n);
 if(ready<0)return failure(p);
 if(ready==0)return 0;
 if(n!=ESP016_USB40_REPLY_BYTES || r==(const uint8_t *)0)
    return failure(p);
 /* The actual USB driver counts a failed atomic enqueue as a DROP,
  * including congestion. It is not a retryable backpressure signal.
  * No duplicate reply or UART replay after a transport fault. */
 if(!transport_live(p) ||
    usb_management_write_span_atomic(r,n)!=1 ||
    !transport_live(p))return failure(p);
 if(esp016_usb40_ingress_v0_reply_queued(&p->ingress)!=1)
  return failure(p);
 return 1;
}
int esp016_usb40_platform_v0_service(
 esp016_usb40_platform_v0_t *p,uint32_t now)
{
 esp016_session_diag_v0_t d;
 const uint8_t *pending=(const uint8_t *)0;
 uint8_t pending_n=0u;
 uint8_t uart_bytes[40],c;
 unsigned i;
 int r,done=0;
 if(p==(esp016_usb40_platform_v0_t *)0)return -1;
 if(p->state==0u)return 0; /* NO owner proof; USB never opens session */
 if(p->state!=1u ||
    usb_management_is_configured()!=1 ||
    p->uart_adapter==(esp016_stm32_uart_adapter_v0_t *)0 ||
    esp016_stm32_uart_adapter_v0_snapshot(p->uart_adapter,&d)!=1 ||
    esp016_usb40_ingress_v0_watch(&p->ingress,&d,now)!=1)
    return failure(p);
 r=esp016_stm32_uart_adapter_v0_read(p->uart_adapter,uart_bytes);
 if(r<0)return failure(p);
 if(r>0){
  if(r>40 || esp016_usb40_ingress_v0_uart_rx(&p->ingress,
     &d,now,uart_bytes,(uint8_t)r)!=1)return failure(p);
  done=1;
 }else{
  /* After draining the real UART ring, the trusted coordinator may
   * issue one more exact SYNC46 on 150ms of total silence. This is
   * independent of host USB STATUS or data and cannot change owner. */
  r=esp016_usb40_ingress_v0_reply(&p->ingress,&pending,&pending_n);
  if(r<0)return failure(p);
  /* A completed ROM/Flash session may keep its USB status endpoint
   * alive for final query. The retry API is valid ONLY in the initial
   * SYNC_REPLY phase; after DONE it would latch false FAULT. */
  if(r==0 &&
     p->ingress.state==ESP016_USB40_STATE_ACTIVE &&
     p->ingress.session!=(esp016_maintenance_session_v0_t *)0 &&
     p->ingress.session->state==ESP016_SESSION_SYNC_REPLY){
   r=esp016_usb40_ingress_v0_retry_silent_sync(&p->ingress,&d,now);
   if(r<0)return failure(p);
   if(r==1)done=1;
  }
 }
 /* No new host input while a reply is pending. A failed real atomic
  * enqueue is terminal, not a retryable non-dropping queue. */
 r=esp016_usb40_ingress_v0_reply(&p->ingress,&pending,&pending_n);
 if(r<0)return failure(p);
 if(r==1)return send_reply(p);
 for(i=0u;i<40u;i++){
  r=usb_management_try_getc(&c);
  if(r<0)return failure(p);
  if(r==0)break;
  done=1;
  r=esp016_usb40_ingress_v0_feed(&p->ingress,&d,now,&c,1u);
  if(r<0)return failure(p);
  if(r==1){
   r=send_reply(p);
   if(r<0)return r;
   return 1;
  }
 }
 return done;
}
void esp016_usb40_platform_v0_abort(
 esp016_usb40_platform_v0_t *p)
{
 (void)failure(p);
}
