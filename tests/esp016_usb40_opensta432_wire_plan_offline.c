/* ESP01-016 exact Host-shaped 7 ROM / 441360-byte preflight /
 * 432 FLASH_DATA USB40 wire stress against production C ingress.
 * The coordinator is SYNTHETIC: this is not a source SHA/ROM ACK/MD5,
 * actual STM32 connected E2E, Windows .NET, electrical, or physical test.
 * No MMIO, UART, GPIO, USB device, signer, Flash or RF.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kernel/esp016_usb40_ingress_v0.h"
#define CK(cond) do { if(!(cond)) { \
 fprintf(stderr,"USB40_FULL_PLAN_FAIL:%d:%s\n",__LINE__,#cond);return 2;} \
 } while(0)

static esp016_maintenance_session_v0_t s;
static esp016_usb40_ingress_v0_t g;
static esp016_session_diag_v0_t diag;
static uint16_t host_seq;
static uint32_t tick, mem_steps, mem_chunks, preflight_bytes, flash_commands;
static uint32_t flash_chunks, status_count, usb_frames, uart_synthetic_rx;
static uint16_t expected_data_seq;
static uint8_t packet[6300];
static uint8_t mem_text[7808],mem_data[904];
static uint8_t raw[3100],pre[40],cmd[3090];
static int qualified(void *p) {(void)p;return 1;}
static int uart_sync(void *p,const uint8_t *b,uint8_t n)
{(void)p;return b&&n==46u&&b[0]==0xc0u&&b[45]==0xc0u;}
static int uart_send(void *p,const uint8_t *b,uint8_t n)
{(void)p;return b&&n>=1u&&n<=40u;}
static int uart_tc(void *p){(void)p;return 1;}
static const esp016_usb40_local_proof_v0_t proof={0,qualified};
static const esp016_session_uart_v0_t port={0,uart_sync,uart_send,uart_tc};

void esp016_maintenance_session_v0_init(esp016_maintenance_session_v0_t *x)
{memset(x,0,sizeof(*x));x->state=ESP016_SESSION_COLD;x->expected_usb_sequence=1u;}
void esp016_maintenance_session_v0_abort(esp016_maintenance_session_v0_t *x)
{x->state=ESP016_SESSION_FAULT;}
int esp016_maintenance_session_v0_watch(esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 if(!d||x->state==ESP016_SESSION_COLD||x->state==ESP016_SESSION_FAULT||
 d->usb_resets!=x->baseline.usb_resets||
 d->usb_errors!=x->baseline.usb_errors||
 d->uart_errors!=x->baseline.uart_errors||
 (uint32_t)(now-x->last_ms)>15000u)return -1;
 return 1;
}
int esp016_maintenance_session_v0_begin(esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *uart,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 uint8_t b[46]={0xc0u};b[45]=0xc0u;
 if(!uart||!d||x->state!=ESP016_SESSION_COLD||
 uart->sync46(uart->ctx,b,46u)!=1)return -1;
 x->state=ESP016_SESSION_SYNC_REPLY;x->session_opened=1u;
 x->last_ms=now;x->baseline=*d;return 1;
}
int esp016_maintenance_session_v0_retry_silent_sync(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *u,
 const esp016_session_diag_v0_t *d,uint32_t now)
{(void)x;(void)u;(void)d;(void)now;return 0;}
int esp016_maintenance_session_v0_rom_rx(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *d,uint32_t now,
 const uint8_t *b,uint8_t n)
{
 (void)d;
 if(!b||!n)return -1;
 ++uart_synthetic_rx;x->last_ms=now;
 if(x->state==ESP016_SESSION_SYNC_REPLY){
  x->state=ESP016_SESSION_MEM_READY;return 1;
 }
 if(x->state==ESP016_SESSION_MEM_REPLY){
  ++mem_steps;
  x->state=mem_steps==7u?ESP016_SESSION_APP_PREFLIGHT:
   ESP016_SESSION_MEM_READY;
  return 1;
 }
 return -1;
}
int esp016_maintenance_session_v0_mem_begin(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *d,uint32_t now)
{
 (void)d;
 if(x->state!=ESP016_SESSION_MEM_READY||mem_steps>=7u)return -1;
 x->state=ESP016_SESSION_MEM_STREAM;x->last_ms=now;return 1;
}
static int count_data(esp016_maintenance_session_v0_t *x,
 uint16_t sequence,const uint8_t *b,uint8_t n,uint32_t now)
{
 if(!b||!n||n>40u||sequence!=x->expected_usb_sequence)return -1;
 ++x->expected_usb_sequence;x->last_ms=now;return 1;
}
int esp016_maintenance_session_v0_mem_usb40(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *u,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t seq,const uint8_t *b,uint8_t n)
{
 (void)d;
 if(x->state!=ESP016_SESSION_MEM_STREAM||
 count_data(x,seq,b,n,now)!=1||
 u->send40(u->ctx,b,n)!=1)return -1;
 ++mem_chunks;
 if(b[n-1]!=0xc0u)return 0; /* only encoded SLIP end is unescaped */
 if(u->tc(u->ctx)!=1)return -1;
 x->state=ESP016_SESSION_MEM_REPLY;return 1;
}
int esp016_maintenance_session_v0_app_preflight40(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t seq,const uint8_t *b,uint8_t n)
{
 (void)d;
 if(x->state!=ESP016_SESSION_APP_PREFLIGHT||
 count_data(x,seq,b,n,now)!=1||
 preflight_bytes+n>441360u)return -1;
 preflight_bytes+=n;
 if(preflight_bytes!=441360u)return 0;
 x->state=ESP016_SESSION_FLASH_READY;return 1;
}
int esp016_maintenance_session_v0_flash_usb40(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *u,
 const esp016_session_diag_v0_t *d,uint32_t now,
 uint16_t seq,const uint8_t *b,uint8_t n)
{
 (void)d;
 if(x->state!=ESP016_SESSION_FLASH_READY||
 count_data(x,seq,b,n,now)!=1)return -1;
 ++flash_chunks;
 if(b[n-1]!=0xc0u)return 0;
 if(u->send40(u->ctx,b,n)!=1||u->tc(u->ctx)!=1)return -1;
 ++flash_commands;
 x->state=ESP016_SESSION_FLASH_REPLY;return 1;
}
int esp016_maintenance_session_v0_flash_rx(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *d,uint32_t now,
 const uint8_t *b,uint8_t n)
{
 (void)d;
 if(!b||!n||x->state!=ESP016_SESSION_FLASH_REPLY)return -1;
 ++uart_synthetic_rx;
 x->last_ms=now;
 x->state=flash_commands==435u?ESP016_SESSION_DONE:
  ESP016_SESSION_FLASH_READY;
 return 1;
}
static uint16_t crc16(const uint8_t *b,uint8_t n)
{
 uint16_t c=0xffffu;
 for(uint8_t i=0u;i<n;i++){
  c^=b[i];
  for(uint8_t j=0u;j<8u;j++)
   c=(c&1u)?(uint16_t)((c>>1u)^0xa001u):(uint16_t)(c>>1u);
 }
 return c;
}
static void wr16(uint8_t *p,uint16_t n)
{p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8u);}
static void wr32(uint8_t *p,uint32_t n)
{wr16(p,(uint16_t)n);wr16(p+2u,(uint16_t)(n>>16u));}
static uint32_t rd16(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8u);}
static int send(uint8_t op,const uint8_t *payload,uint8_t n,
 uint8_t status,uint8_t expected_phase,uint8_t expected_flags)
{
 uint8_t buf[52]={0},used=0;
 const uint8_t *reply=0;
 uint8_t reply_n=0;
 uint16_t seq=host_seq++;
 buf[0]=0xd5u;buf[1]=0x16u;buf[2]=2u;buf[3]=op;
 wr16(buf+4u,seq);buf[6]=n;wr16(buf+8u,0x1632u);
 if(payload&&n)memcpy(buf+10u,payload,n);
 wr16(buf+10u+n,crc16(buf,(uint8_t)(10u+n)));
 uint8_t total=(uint8_t)(12u+n);
 while(used<total){
  uint8_t remaining=(uint8_t)(total-used);
  uint8_t part=remaining<40u?remaining:40u;
  int r=esp016_usb40_ingress_v0_feed(
   &g,&diag,tick++,buf+used,part);
  used=(uint8_t)(used+part);
  if(r!=(used==total?1:0))return 2;
 }
 if(esp016_usb40_ingress_v0_reply(&g,&reply,&reply_n)!=1 ||
    reply_n!=14u||!reply||reply[0]!=0xd5u||
    reply[1]!=0x16u||reply[2]!=2u||reply[3]!=op||
    reply[4]!=status||reply[5]!=expected_phase||
    reply[10]!=expected_flags||reply[11]!=0u||
    rd16(reply+6u)!=seq||rd16(reply+8u)!=(uint16_t)(seq+1u)||
    rd16(reply+12u)!=crc16(reply,12u))return 2;
 if(esp016_usb40_ingress_v0_reply_queued(&g)!=1)return 2;
 ++usb_frames;
 if(op==ESP016_USB40_OP_STATUS)++status_count;
 return 0;
}
static int stream(uint8_t op,const uint8_t *wire,uint32_t n,
 uint8_t stream_phase,uint8_t done_phase)
{
 CK(wire&&n!=0u);
 for(uint32_t off=0u;off<n;off+=40u){
  uint8_t k=(uint8_t)(n-off<40u?n-off:40u);
  uint8_t last=(uint8_t)(off+k==n);
  CK(!send(op,wire+off,k,last?0u:1u,
    last?done_phase:stream_phase,1u));
 }
 return 0;
}
static int cmd_slip(uint8_t op,const uint8_t *body,
 uint16_t n,uint32_t checksum,uint16_t *wirelen)
{
 uint32_t off=0u;
 if(n>3088u||n+8u>sizeof(raw))return 2;
 memset(raw,0,n+8u);raw[1]=op;wr16(raw+2u,n);
 wr32(raw+4u,checksum);
 if(n&&body)memcpy(raw+8u,body,n);
 packet[off++]=0xc0u;
 for(uint16_t i=0u;i<n+8u;i++){
  if(raw[i]==0xc0u||raw[i]==0xdbu){
   packet[off++]=0xdbu;
   packet[off++]=raw[i]==0xc0u?0xdcu:0xddu;
  }else packet[off++]=raw[i];
 }
 packet[off++]=0xc0u;
 if(off>sizeof(packet))return 2;
 *wirelen=(uint16_t)off;return 0;
}
static uint32_t xor32(const uint8_t *p,uint32_t n)
{
 uint32_t x=0xefu;
 for(uint32_t i=0u;i<n;i++)x^=p[i];
 return x;
}
static int mem_cmd(uint8_t step)
{
 uint16_t n;
 memset(cmd,0,sizeof(cmd));
 uint8_t op=step==0u||step==4u?5u:step==6u?6u:7u;
 uint16_t bytes=16u;
 uint32_t xor=0u;
 if(step==0u||step==4u){
  wr32(cmd,step==0u?7808u:904u);
  wr32(cmd+4u,step==0u?3u:1u);
  wr32(cmd+8u,3072u);
  wr32(cmd+12u,step==0u?0x4010d000u:0x3fffaca8u);
 }else if(step==6u){
  wr32(cmd+4u,0x4010d004u);bytes=8u;
 }else{
  uint8_t isdata=step==5u;
  uint32_t off=isdata?0u:(uint32_t)(step-1u)*3072u;
  uint16_t count=(uint16_t)(isdata?904u:
   7808u-off>=3072u?3072u:7808u-off);
  wr32(cmd,count);
  wr32(cmd+4u,isdata?0u:(uint32_t)(step-1u));
  memcpy(cmd+16u,(isdata?mem_data:mem_text)+off,count);
  bytes=(uint16_t)(16u+count);
  xor=xor32(cmd+16u,count);
 }
 CK(!cmd_slip(op,cmd,bytes,xor,&n));
 CK(!send(ESP016_USB40_OP_MEM_BEGIN,0,0u,0u,
    ESP016_SESSION_MEM_STREAM,1u));
 CK(!stream(ESP016_USB40_OP_MEM_DATA,packet,n,
    ESP016_SESSION_MEM_STREAM,ESP016_SESSION_MEM_REPLY));
 uint8_t sample=0x62u;
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&diag,tick++,
    &sample,1u)==1);
 CK(!send(ESP016_USB40_OP_STATUS,0,0u,0u,
    step==6u?ESP016_SESSION_APP_PREFLIGHT:ESP016_SESSION_MEM_READY,
    1u));
 return 0;
}
static uint8_t appbyte(uint32_t x)
{return (uint8_t)((x*17u+31u)&255u);}
static int flash_cmd(uint8_t op,uint16_t block)
{
 uint16_t bytes,n;
 uint32_t checksum=0u;
 memset(cmd,0,sizeof(cmd));
 if(op==2u){
  bytes=16u;
  wr32(cmd,441360u);wr32(cmd+4u,432u);
  wr32(cmd+8u,1024u);wr32(cmd+12u,0x10000u);
 }else if(op==3u){
  uint32_t off=(uint32_t)block*1024u;
  uint16_t actual=(uint16_t)(441360u-off<1024u?
   441360u-off:1024u);
  bytes=1040u;
  wr32(cmd,1024u);wr32(cmd+4u,block);
  for(uint16_t i=0u;i<1024u;i++)
   cmd[16u+i]=i<actual?appbyte(off+i):0xffu;
  checksum=xor32(cmd+16u,1024u);
 }else if(op==4u){
  bytes=4u;wr32(cmd,1u);
 }else if(op==0x13u){
  bytes=16u;wr32(cmd,0x10000u);wr32(cmd+4u,441360u);
 }else return 2;
 CK(!cmd_slip(op,cmd,bytes,checksum,&n));
 CK(!stream(ESP016_USB40_OP_FLASH_DATA,packet,n,
     ESP016_SESSION_FLASH_READY,ESP016_SESSION_FLASH_REPLY));
 uint8_t ack=0x66u;
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&diag,tick++,
   &ack,1u)==1);
 CK(!send(ESP016_USB40_OP_STATUS,0,0u,0u,
    op==0x13u?ESP016_SESSION_DONE:ESP016_SESSION_FLASH_READY,
    op==0x13u?2u:1u));
 return 0;
}
int main(void)
{
 uint8_t sample=0x68u;
 memset(&diag,0,sizeof(diag));
 esp016_usb40_ingress_v0_init(&g,&s);
 host_seq=1u;expected_data_seq=1u;tick=1u;
 /* Must reject any Host frame before local autonomous owner admission. */
 uint8_t bogus[12]={0xd5u,0x16u,2u,1u,1u,0u,0u,0u,
                    0x32u,0x16u,0u,0u};
 wr16(bogus+10u,crc16(bogus,10u));
 CK(esp016_usb40_ingress_v0_feed(&g,&diag,tick++,
    bogus,12u)<0);
 CK(g.state==ESP016_USB40_STATE_FAULT);
 esp016_usb40_ingress_v0_init(&g,&s);
 CK(esp016_usb40_ingress_v0_local_open(
   &g,&proof,&port,&diag,0x1632u,tick++)==1);
 CK(!send(ESP016_USB40_OP_STATUS,0,0u,0u,
    ESP016_SESSION_SYNC_REPLY,1u));
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&diag,tick++,
    &sample,1u)==1);
 CK(!send(ESP016_USB40_OP_STATUS,0,0u,0u,
    ESP016_SESSION_MEM_READY,1u));
 for(uint32_t i=0;i<sizeof(mem_text);i++)
  mem_text[i]=(uint8_t)(i*19u+7u);
 for(uint32_t i=0;i<sizeof(mem_data);i++)
  mem_data[i]=(uint8_t)(i*23u+11u);
 for(uint8_t step=0u;step<7u;step++)CK(!mem_cmd(step));
 CK(mem_steps==7u&&s.state==ESP016_SESSION_APP_PREFLIGHT);
 for(uint32_t off=0u;off<441360u;off+=40u){
  uint8_t k=(uint8_t)(441360u-off<40u?441360u-off:40u);
  for(uint8_t j=0u;j<k;j++)pre[j]=appbyte(off+j);
  CK(!send(ESP016_USB40_OP_APP_PREFLIGHT,pre,k,
   (uint8_t)(off+k==441360u?0u:1u),
   (uint8_t)(off+k==441360u?
    ESP016_SESSION_FLASH_READY:ESP016_SESSION_APP_PREFLIGHT),1u));
 }
 CK(preflight_bytes==441360u);
 CK(!flash_cmd(2u,0u));
 for(uint16_t block=0u;block<432u;block++)
  CK(!flash_cmd(3u,block));
 CK(!flash_cmd(4u,0u));
 CK(!flash_cmd(0x13u,0u));
 CK(g.state==ESP016_USB40_STATE_COMPLETE&&
    s.state==ESP016_SESSION_DONE&&flash_commands==435u);
 CK(g.expected_host_sequence==host_seq&&
    g.expected_data_sequence==s.expected_usb_sequence&&
    g.expected_host_sequence<65535u);
 CK(preflight_bytes==441360u&&mem_steps==7u&&
   usb_frames>23000u&&usb_frames<65534u);
 printf("PASS_REAL_STM32_C_USB40_INGRESS_SYNTHETIC_7_ROM_11034_PREFLIGHT_432_FLASH_NO_DEVICE frames=%u mem_chunks=%u preflight=%u flash_commands=%u flash_chunks=%u status=%u UART_MOCK_ACK=%u\n",
  (unsigned)usb_frames,(unsigned)mem_chunks,(unsigned)preflight_bytes,
  (unsigned)flash_commands,(unsigned)flash_chunks,
  (unsigned)status_count,(unsigned)uart_synthetic_rx);
 puts("NO_NATIVE_DOTNET_NO_ACTUAL_CRYPTO_STUB_NO_BOARD_NO_PHY_GO");
 return 0;
}
