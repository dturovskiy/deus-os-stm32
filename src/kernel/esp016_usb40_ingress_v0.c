/* Strict USB40 byte-stream envelope around existing pinned ROM/Flash
 * transaction state. No USB stack or USART MMIO dependency, no USB BEGIN,
 * owner permission, GPIO toggles, BKP writes or STM32 reset path here.
 */
#include "kernel/esp016_usb40_ingress_v0.h"
static uint16_t crc16(const uint8_t *p,uint8_t count)
{
 uint8_t i,b;
 uint16_t crc=0xFFFFu;
 for(i=0u;i<count;i++){
  crc^=(uint16_t)p[i];
  for(b=0u;b<8u;b++)
   crc=(crc&1u)!=0u?(uint16_t)((crc>>1)^0xA001u):(uint16_t)(crc>>1);
 }
 return crc;
}
void esp016_usb40_ingress_v0_abort(esp016_usb40_ingress_v0_t *g)
{
 if(g==(esp016_usb40_ingress_v0_t *)0)return;
 g->state=ESP016_USB40_STATE_FAULT;
 g->used=0u;g->expected_length=0u;g->reply_pending=0u;
 if(g->session!=(esp016_maintenance_session_v0_t *)0)
  esp016_maintenance_session_v0_abort(g->session);
}
static int fault(esp016_usb40_ingress_v0_t *g)
{esp016_usb40_ingress_v0_abort(g);return -1;}
void esp016_usb40_ingress_v0_init(
 esp016_usb40_ingress_v0_t *g,esp016_maintenance_session_v0_t *s)
{
 uint8_t i;
 if(g==(esp016_usb40_ingress_v0_t *)0)return;
 g->session=s;
 g->uart.ctx=0;g->uart.sync46=0;g->uart.send40=0;g->uart.tc=0;
 g->state=ESP016_USB40_STATE_LOCKED;g->used=0u;
 g->expected_length=0u;g->reply_pending=0u;
 g->expected_host_sequence=1u;g->expected_data_sequence=1u;
 g->local_session_tag=0u;
 for(i=0u;i<ESP016_USB40_FRAME_MAX;i++)g->frame[i]=0u;
 for(i=0u;i<ESP016_USB40_REPLY_BYTES;i++)g->reply[i]=0u;
 if(s!=(esp016_maintenance_session_v0_t *)0)
  esp016_maintenance_session_v0_init(s);
}
int esp016_usb40_ingress_v0_local_open(
 esp016_usb40_ingress_v0_t *g,
 const esp016_usb40_local_proof_v0_t *proof,
 const esp016_session_uart_v0_t *uart,
 const esp016_session_diag_v0_t *diag,
 uint16_t local_tag,uint32_t now)
{
 if(g==(esp016_usb40_ingress_v0_t *)0)return -1;
 if(g->state!=ESP016_USB40_STATE_LOCKED ||
    g->session==(esp016_maintenance_session_v0_t *)0 ||
    proof==(const esp016_usb40_local_proof_v0_t *)0 ||
    proof->qualified_local_owner_and_esp_rom==0 ||
    uart==(const esp016_session_uart_v0_t *)0 ||
    diag==(const esp016_session_diag_v0_t *)0 ||
    local_tag==0u || g->reply_pending!=0u ||
    proof->qualified_local_owner_and_esp_rom(proof->ctx)!=1)
    return fault(g);
 /* This callback attests ROM pins and owner only in a future separate
  * *board-local* admission module; USB cannot call local_open() itself.
  * Local start sends first exact SYNC46; same-ROM-session platform may
  * send up to four further SYNCs ONLY on verified UART silence. */
 g->uart=*uart;
 if(esp016_maintenance_session_v0_begin(g->session,&g->uart,diag,now)!=1)
  return fault(g);
 g->local_session_tag=local_tag;
 g->state=ESP016_USB40_STATE_ACTIVE;
 return 1;
}
int esp016_usb40_ingress_v0_retry_silent_sync(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now)
{
 int r;
 if(g==(esp016_usb40_ingress_v0_t *)0)return -1;
 if(g->state!=ESP016_USB40_STATE_ACTIVE ||
    g->reply_pending!=0u ||
    g->session==(esp016_maintenance_session_v0_t *)0 ||
    esp016_usb40_ingress_v0_watch(g,diag,now)!=1)return fault(g);
 r=esp016_maintenance_session_v0_retry_silent_sync(
     g->session,&g->uart,diag,now);
 if(r<0)return fault(g);
 return r;
}
int esp016_usb40_ingress_v0_watch(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now)
{
 if(g==(esp016_usb40_ingress_v0_t *)0)return -1;
 if((g->state!=ESP016_USB40_STATE_ACTIVE &&
     g->state!=ESP016_USB40_STATE_COMPLETE) ||
    diag==(const esp016_session_diag_v0_t *)0 ||
    g->session==(esp016_maintenance_session_v0_t *)0 ||
    esp016_maintenance_session_v0_watch(g->session,diag,now)!=1)
    return fault(g);
 return 1;
}
static void reply_build(esp016_usb40_ingress_v0_t *g,uint8_t op,
 uint16_t seq,uint8_t status)
{
 uint16_t c;
 uint8_t *r=g->reply;
 r[0]=ESP016_USB40_MAGIC0;r[1]=ESP016_USB40_MAGIC1;
 r[2]=ESP016_USB40_VERSION;r[3]=op;
 r[4]=status;r[5]=g->session->state;
 r[6]=(uint8_t)seq;r[7]=(uint8_t)(seq>>8);
 r[8]=(uint8_t)g->expected_host_sequence;
 r[9]=(uint8_t)(g->expected_host_sequence>>8);
 r[10]=(uint8_t)(g->state==ESP016_USB40_STATE_COMPLETE?0x02u:0x01u);
 r[11]=0u;
 c=crc16(r,12u);r[12]=(uint8_t)c;r[13]=(uint8_t)(c>>8);
 g->reply_pending=1u;
}
static int dispatch(esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now)
{
 uint8_t *b=g->frame;
 const uint8_t op=b[3],n=b[6];
 uint16_t seq=(uint16_t)b[4]|((uint16_t)b[5]<<8);
 uint16_t tag=(uint16_t)b[8]|((uint16_t)b[9]<<8);
 uint16_t want=crc16(b,(uint8_t)(10u+n));
 uint16_t received=(uint16_t)b[10u+n]|((uint16_t)b[11u+n]<<8);
 int r;
 if(g->reply_pending!=0u ||
    b[0]!=ESP016_USB40_MAGIC0 || b[1]!=ESP016_USB40_MAGIC1 ||
    b[2]!=ESP016_USB40_VERSION || b[7]!=0u ||
    received!=want || tag!=g->local_session_tag ||
    seq==0u || seq!=g->expected_host_sequence ||
    seq==65535u || n>ESP016_USB40_PAYLOAD_MAX)return fault(g);
 if(g->state==ESP016_USB40_STATE_COMPLETE &&
    op!=ESP016_USB40_OP_STATUS)return fault(g);
 if(op==ESP016_USB40_OP_STATUS && n==0u){
  r=1;
 }else if(op==ESP016_USB40_OP_MEM_BEGIN && n==0u){
  r=esp016_maintenance_session_v0_mem_begin(g->session,diag,now);
 }else if(op==ESP016_USB40_OP_MEM_DATA && n!=0u){
  r=esp016_maintenance_session_v0_mem_usb40(g->session,&g->uart,
       diag,now,g->expected_data_sequence,b+10u,n);
  if(r>=0)++g->expected_data_sequence;
 }else if(op==ESP016_USB40_OP_APP_PREFLIGHT && n!=0u){
  r=esp016_maintenance_session_v0_app_preflight40(g->session,
       diag,now,g->expected_data_sequence,b+10u,n);
  if(r>=0)++g->expected_data_sequence;
 }else if(op==ESP016_USB40_OP_FLASH_DATA && n!=0u){
  r=esp016_maintenance_session_v0_flash_usb40(g->session,&g->uart,
       diag,now,g->expected_data_sequence,b+10u,n);
  if(r>=0)++g->expected_data_sequence;
 }else return fault(g);
 if(r<0)return fault(g);
 ++g->expected_host_sequence;
 if(g->session->state==ESP016_SESSION_DONE)
  g->state=ESP016_USB40_STATE_COMPLETE;
 reply_build(g,op,seq,(uint8_t)(r==0?1u:0u));
 return 1;
}
int esp016_usb40_ingress_v0_feed(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now,
 const uint8_t *bytes,uint8_t n)
{
 uint8_t i,x;
 if(g==(esp016_usb40_ingress_v0_t *)0)return -1;
 if(esp016_usb40_ingress_v0_watch(g,diag,now)<0 ||
    bytes==(const uint8_t *)0 || n==0u ||
    n>ESP016_USB40_PAYLOAD_MAX || g->reply_pending!=0u)
   return fault(g);
 for(i=0u;i<n;i++){
  x=bytes[i];
  if(g->used>=ESP016_USB40_FRAME_MAX)return fault(g);
  g->frame[g->used++]=x;
  if(g->used==1u && x!=ESP016_USB40_MAGIC0)return fault(g);
  if(g->used==2u && x!=ESP016_USB40_MAGIC1)return fault(g);
  if(g->used==3u && x!=ESP016_USB40_VERSION)return fault(g);
  if(g->used==7u){
   if(x>ESP016_USB40_PAYLOAD_MAX)return fault(g);
   g->expected_length=(uint8_t)(12u+x);
  }
  if(g->expected_length!=0u &&
     g->used==g->expected_length){
   /* A single feed call must not smuggle a second USB request after
    * an already complete valid frame. Reject BEFORE any UART action. */
   if((uint8_t)(i+1u)!=n)return fault(g);
   int r=dispatch(g,diag,now);
   g->used=0u;g->expected_length=0u;
   return r;
  }
 }
 return 0;
}
int esp016_usb40_ingress_v0_reply(
 const esp016_usb40_ingress_v0_t *g,const uint8_t **bytes,uint8_t *n)
{
 if(g==(const esp016_usb40_ingress_v0_t *)0 ||
    bytes==(const uint8_t **)0 || n==(uint8_t *)0)return -1;
 if(g->state==ESP016_USB40_STATE_FAULT)return -1;
 if(g->reply_pending==0u)return 0;
 *bytes=g->reply;*n=ESP016_USB40_REPLY_BYTES;
 return 1;
}
int esp016_usb40_ingress_v0_reply_queued(
 esp016_usb40_ingress_v0_t *g)
{
 if(g==(esp016_usb40_ingress_v0_t *)0)return -1;
 if(g->reply_pending!=1u ||
    (g->state!=ESP016_USB40_STATE_ACTIVE &&
     g->state!=ESP016_USB40_STATE_COMPLETE))return fault(g);
 g->reply_pending=0u;
 return 1;
}
int esp016_usb40_ingress_v0_uart_rx(
 esp016_usb40_ingress_v0_t *g,
 const esp016_session_diag_v0_t *diag,uint32_t now,
 const uint8_t *bytes,uint8_t n)
{
 int r;
 if(g==(esp016_usb40_ingress_v0_t *)0)return -1;
 if(esp016_usb40_ingress_v0_watch(g,diag,now)<0 ||
    bytes==(const uint8_t *)0 || n==0u ||
    n>ESP016_USB40_PAYLOAD_MAX)return fault(g);
 if(g->session->state==ESP016_SESSION_SYNC_REPLY ||
    g->session->state==ESP016_SESSION_MEM_REPLY)
   r=esp016_maintenance_session_v0_rom_rx(g->session,diag,now,bytes,n);
 else if(g->session->state==ESP016_SESSION_FLASH_REPLY)
   r=esp016_maintenance_session_v0_flash_rx(g->session,diag,now,bytes,n);
 else return fault(g);
 if(r<0)return fault(g);
 if(g->session->state==ESP016_SESSION_DONE)
  g->state=ESP016_USB40_STATE_COMPLETE;
 return 1;
}
