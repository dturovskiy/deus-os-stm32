/* ESP01-016 trusted-owner transaction sequencing, source-only, no device I/O.
 * All output is strictly gated by fixed ROM image/FLASH SHA primitives.
 * The transport callback is NOT an owner credential: real firmware must
 * enforce board/local owner admission and signed recovery first.
 */
#include "kernel/esp016_maintenance_session_v0.h"
static int stop(esp016_maintenance_session_v0_t *s)
{
 if(s!=(esp016_maintenance_session_v0_t *)0){
  s->state=ESP016_SESSION_FAULT;
  esp016_rom_reply_gate_v0_abort(&s->rom_rx);
  esp016_rom_tx_gate_v0_abort(&s->rom_tx);
  esp016_app_flash_gate_v0_abort(&s->flash);
 }
 return -1;
}
void esp016_maintenance_session_v0_init(
 esp016_maintenance_session_v0_t *s)
{
 if(s==(esp016_maintenance_session_v0_t *)0)return;
 s->state=ESP016_SESSION_COLD;
 s->session_opened=0u;
 s->last_ms=0u;s->sync_last_sent_ms=0u;
 s->sync_attempts=0u;s->sync_any_rx=0u;
 s->expected_usb_sequence=1u;
 esp016_rom_reply_gate_v0_init(&s->rom_rx);
 (void)esp016_rom_tx_gate_v0_init_sha256_stream(&s->rom_tx);
 esp016_app_flash_gate_v0_abort(&s->flash);
}
static int live(esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 const esp016_session_diag_v0_t *b;
 if(s==(esp016_maintenance_session_v0_t *)0)return -1;
 if(d==(const esp016_session_diag_v0_t *)0 ||
    s->state==ESP016_SESSION_COLD ||
    s->state==ESP016_SESSION_FAULT ||
    s->session_opened!=1u)return stop(s);
 b=&s->baseline;
 if(d->usb_resets!=b->usb_resets ||
    d->usb_dropped!=b->usb_dropped ||
    d->usb_errors!=b->usb_errors ||
    d->uart_dropped!=b->uart_dropped ||
    d->uart_errors!=b->uart_errors ||
    (uint32_t)(now-s->last_ms)>ESP016_SESSION_TIMEOUT_MS)
    return stop(s);
 return 1;
}
int esp016_maintenance_session_v0_watch(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 return live(s,d,now);
}
static int claim(esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t sequence,const uint8_t *p,uint8_t n)
{
 if(live(s,d,now)<0)return -1;
 if(sequence==0u || sequence!=s->expected_usb_sequence ||
    n==0u || n>40u || p==(const uint8_t *)0)return stop(s);
 /* Never wrap to zero or replay a single USB request across phases. */
 if(s->expected_usb_sequence==65535u)return stop(s);
 ++s->expected_usb_sequence;
 s->last_ms=now;
 return 1;
}
/* Normal23 real ROM ACK arrived on second SYNC; keep the successful
 * exact SYNC46 template immutable in one source-only UART callback. */
static int exact_sync46(const esp016_session_uart_v0_t *port)
{
 uint8_t sync[46],i;
 if(port==(const esp016_session_uart_v0_t *)0 ||
    port->sync46==0 || port->tc==0)return -1;
 for(i=0u;i<46u;i++){
  uint8_t v=0u;
  if(i==0u || i==45u)v=0xC0u;
  else if(i==2u)v=0x08u;
  else if(i==3u)v=0x24u;
  else if(i==9u || i==10u)v=0x07u;
  else if(i==11u)v=0x12u;
  else if(i==12u)v=0x20u;
  else if(i>=13u && i<=44u)v=0x55u;
  sync[i]=v;
 }
 return port->sync46(port->ctx,sync,46u)==1 ? 1:-1;
}
int esp016_maintenance_session_v0_begin(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_uart_v0_t *port,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 if(s==(esp016_maintenance_session_v0_t *)0)return -1;
 if(s->state!=ESP016_SESSION_COLD || s->session_opened!=0u ||
    d==(const esp016_session_diag_v0_t *)0 ||
    port==(const esp016_session_uart_v0_t *)0 ||
    port->sync46==0 || port->send40==0 || port->tc==0)
    return stop(s);
 s->session_opened=1u;
 s->baseline=*d;
 s->last_ms=now;
 s->sync_last_sent_ms=now;
 s->expected_usb_sequence=1u;
 s->sync_attempts=1u;s->sync_any_rx=0u;
 s->state=ESP016_SESSION_SYNC_REPLY;
 if(exact_sync46(port)!=1 || live(s,d,now)<0)return stop(s);
 return 1;
}
int esp016_maintenance_session_v0_retry_silent_sync(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_uart_v0_t *port,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 if(live(s,d,now)<0)return -1;
 if(s->state!=ESP016_SESSION_SYNC_REPLY)return 0;
 if(s->sync_any_rx!=0u || s->rom_rx.sync_replies!=0u ||
    s->rom_rx.in_frame!=0u || s->rom_rx.escape!=0u ||
    s->rom_rx.state!=ESP016_ROM_RX_SYNC8)return 0;
 if(s->sync_attempts==0u ||
    s->sync_attempts>ESP016_SESSION_SYNC_MAX_TX)return stop(s);
 if((uint32_t)(now-s->sync_last_sent_ms)<
       ESP016_SESSION_SYNC_SILENCE_MS)return 0;
 if(s->sync_attempts==ESP016_SESSION_SYNC_MAX_TX)
  return stop(s);
 if(exact_sync46(port)!=1 || live(s,d,now)<0)return stop(s);
 ++s->sync_attempts;
 s->sync_last_sent_ms=now;s->last_ms=now;
 return 1;
}
int esp016_maintenance_session_v0_rom_rx(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now,
 const uint8_t *b,uint8_t n)
{
 int r;
 if(live(s,d,now)<0)return -1;
 if((s->state!=ESP016_SESSION_SYNC_REPLY &&
     s->state!=ESP016_SESSION_MEM_REPLY) ||
    b==(const uint8_t *)0 || n==0u || n>40u)return stop(s);
 /* Partial RX or even one decoded ROM byte forbids all further SYNC TX. */
 if(s->state==ESP016_SESSION_SYNC_REPLY)s->sync_any_rx=1u;
 r=esp016_rom_reply_gate_v0_feed(&s->rom_rx,b,n);
 if(r<0)return stop(s);
 if(s->state==ESP016_SESSION_SYNC_REPLY){
  if(s->rom_rx.state==ESP016_ROM_RX_MEM_READY){
   if(s->rom_rx.sync_replies!=8u)return stop(s);
   s->state=ESP016_SESSION_MEM_READY;
  }
 }else{
  int adv=esp016_rom_tx_gate_v0_advance(&s->rom_tx,&s->rom_rx);
  if(adv<0)return stop(s);
  if(adv==1){
   if(s->rom_rx.state==ESP016_ROM_RX_DONE &&
      s->rom_tx.phase==ESP016_ROM_TX_STUB_STARTED){
    if(esp016_app_flash_gate_v0_init(&s->flash,&s->rom_rx)!=1)
     return stop(s);
    s->state=ESP016_SESSION_APP_PREFLIGHT;
   }else if(s->rom_rx.state==ESP016_ROM_RX_MEM_READY){
    s->state=ESP016_SESSION_MEM_READY;
   }else return stop(s);
  }
 }
 s->last_ms=now;
 return 1;
}
int esp016_maintenance_session_v0_mem_begin(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 if(live(s,d,now)<0)return -1;
 if(s->state!=ESP016_SESSION_MEM_READY ||
    esp016_rom_tx_gate_v0_begin(&s->rom_tx,&s->rom_rx)!=1)
    return stop(s);
 s->state=ESP016_SESSION_MEM_STREAM;
 s->last_ms=now;
 return 1;
}
int esp016_maintenance_session_v0_mem_usb40(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_uart_v0_t *port,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t seq,const uint8_t *p,uint8_t n)
{
 int r;
 if(claim(s,d,now,seq,p,n)<0)return -1;
 if(s->state!=ESP016_SESSION_MEM_STREAM ||
    port==(const esp016_session_uart_v0_t *)0 ||
    port->send40==0 || port->tc==0)return stop(s);
 /* These are ESP RAM staging packets. Last MEM_END cannot be validated
  * until every actual stock-stub byte passes immutable SHA256. */
 r=esp016_rom_tx_gate_v0_validate_usb40(&s->rom_tx,p,n);
 if(r<0 || port->send40(port->ctx,p,n)!=1 ||
    live(s,d,now)<0)return stop(s);
 if(r==1){
  if(port->tc(port->ctx)!=1 ||
     live(s,d,now)<0 ||
     esp016_rom_tx_gate_v0_uart_complete(&s->rom_tx,&s->rom_rx)!=1)
      return stop(s);
  s->state=ESP016_SESSION_MEM_REPLY;
 }
 return r;
}
int esp016_maintenance_session_v0_app_preflight40(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t seq,const uint8_t *p,uint8_t n)
{
 int r;
 if(claim(s,d,now,seq,p,n)<0)return -1;
 if(s->state!=ESP016_SESSION_APP_PREFLIGHT)return stop(s);
 r=esp016_app_flash_gate_v0_preflight(&s->flash,p,n);
 if(r<0)return stop(s);
 if(r==1)s->state=ESP016_SESSION_FLASH_READY;
 return r;
}
int esp016_maintenance_session_v0_flash_usb40(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_uart_v0_t *port,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t seq,const uint8_t *p,uint8_t n)
{
 uint16_t off=0u;
 int r;
 if(claim(s,d,now,seq,p,n)<0)return -1;
 if(s->state!=ESP016_SESSION_FLASH_READY ||
    port==(const esp016_session_uart_v0_t *)0 ||
    port->send40==0 || port->tc==0)return stop(s);
 r=esp016_app_flash_gate_v0_tx(&s->flash,p,n);
 if(r<0)return stop(s);
 if(r==0)return 0; /* no UART bytes until complete authenticated SLIP */
 while(off<s->flash.tx_staged){
  const uint8_t *src=(const uint8_t *)0;
  uint8_t length=0u;
  if(esp016_app_flash_gate_v0_uart_span(
       &s->flash,off,&src,&length)!=1 ||
     port->send40(port->ctx,src,length)!=1 ||
     live(s,d,now)<0 ||
     esp016_app_flash_gate_v0_uart_note_write(
       &s->flash,length)!=1)return stop(s);
  off=(uint16_t)(off+length);
 }
 if(port->tc(port->ctx)!=1 || live(s,d,now)<0 ||
    esp016_app_flash_gate_v0_uart_complete(&s->flash)!=1)
     return stop(s);
 s->state=ESP016_SESSION_FLASH_REPLY;
 return 1;
}
int esp016_maintenance_session_v0_flash_rx(
 esp016_maintenance_session_v0_t *s,
 const esp016_session_diag_v0_t *d,uint32_t now,
 const uint8_t *p,uint8_t n)
{
 int r;
 if(live(s,d,now)<0)return -1;
 if(s->state!=ESP016_SESSION_FLASH_REPLY ||
    p==(const uint8_t *)0 || n==0u || n>40u)return stop(s);
 r=esp016_app_flash_gate_v0_rx(&s->flash,p,n);
 if(r<0)return stop(s);
 if(r==1){
  s->state=s->flash.phase==ESP016_APPFLASH_FINISHED?
   ESP016_SESSION_DONE:ESP016_SESSION_FLASH_READY;
 }
 s->last_ms=now;
 return r;
}
void esp016_maintenance_session_v0_abort(
 esp016_maintenance_session_v0_t *s)
{
 (void)stop(s);
}
