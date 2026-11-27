/* OFFLINE test of exact USB40 ingress C with mocked, already-verified
 * ROM/Flash coordinator API. Tests framing and owner/USB boundaries;
 * the 22,746 real-stub/app full path has a separate native fixture.
 */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "kernel/esp016_usb40_ingress_v0.h"
#define CK(x) do{if(!(x)){fprintf(stderr,"USB40_INGRESS_FAIL_%d %s\n",__LINE__,#x);return 2;}}while(0)
static esp016_maintenance_session_v0_t s;
static esp016_usb40_ingress_v0_t g;
static esp016_session_diag_v0_t d;
static uint16_t seq,tag;
static uint32_t now,tx_count,sync_count,mem_chunks,preflight_chunks,flash_chunks,auth_count,uart_rx_calls;
static int owner_ok,tx_ok=1;
static unsigned local_retry_probe_calls;
static int local_retry_probe_result;
static uint8_t buf[64],response[ESP016_USB40_REPLY_BYTES];
static uint16_t crc16(const uint8_t *p,unsigned n)
{
 unsigned i,j;uint16_t c=0xFFFFu;
 for(i=0u;i<n;i++){
  c^=(uint16_t)p[i];
  for(j=0u;j<8u;j++)c=(c&1u)?(uint16_t)((c>>1)^0xA001u):(uint16_t)(c>>1);
 }
 return c;
}
static int qualified(void *p){(void)p;++auth_count;return owner_ok?1:0;}
static int sync(void *p,const uint8_t *b,uint8_t n)
{(void)p;if(n!=46u||b[0]!=0xC0u||b[45]!=0xC0u)return 0;++sync_count;return 1;}
static int write40(void *p,const uint8_t *b,uint8_t n)
{(void)p;if(!tx_ok||!b||n==0||n>40)return 0;++tx_count;return 1;}
static int tc(void *p){(void)p;return tx_ok?1:0;}
static const esp016_session_uart_v0_t port={0,sync,write40,tc};
static const esp016_usb40_local_proof_v0_t proof={0,qualified};
/* Stubbed coordinator enforces phase and payload data-sequence monotonicity.
 * The actual crypto protocol coordinator is separately tested in native3x. */
void esp016_maintenance_session_v0_init(esp016_maintenance_session_v0_t *x)
{memset(x,0,sizeof(*x));x->state=ESP016_SESSION_COLD;x->expected_usb_sequence=1u;}
void esp016_maintenance_session_v0_abort(esp016_maintenance_session_v0_t *x)
{x->state=ESP016_SESSION_FAULT;}
int esp016_maintenance_session_v0_begin(esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *p,const esp016_session_diag_v0_t *v,uint32_t tick)
{
 uint8_t sync_data[46]={0};sync_data[0]=0xC0u;sync_data[45]=0xC0u;
 if(x->state!=ESP016_SESSION_COLD||!p||!v||
    p->sync46(p->ctx,sync_data,46u)!=1)return -1;
 /* Test callback accepts the end byte; supply a valid exact stream instead. */
 x->state=ESP016_SESSION_SYNC_REPLY;x->session_opened=1u;x->baseline=*v;x->last_ms=tick;return 1;
}
int esp016_maintenance_session_v0_retry_silent_sync(
 esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *p,
 const esp016_session_diag_v0_t *v,uint32_t tick)
{
 (void)x;(void)p;(void)v;(void)tick;
 ++local_retry_probe_calls;
 return local_retry_probe_result; /* Real coordinator separately tested. */
}
int esp016_maintenance_session_v0_watch(esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *v,uint32_t tick)
{
 if(!v||x->state==ESP016_SESSION_FAULT||x->state==ESP016_SESSION_COLD||
 v->usb_resets!=x->baseline.usb_resets||v->usb_dropped!=x->baseline.usb_dropped||
 v->usb_errors!=x->baseline.usb_errors||v->uart_errors!=x->baseline.uart_errors||
 v->uart_dropped!=x->baseline.uart_dropped||(uint32_t)(tick-x->last_ms)>15000u)
 return -1;
 return 1;
}
int esp016_maintenance_session_v0_rom_rx(esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *v,uint32_t tick,const uint8_t *b,uint8_t n)
{
 (void)v;if(n==0||!b)return -1;++uart_rx_calls;x->last_ms=tick;
 if(x->state==ESP016_SESSION_SYNC_REPLY){x->state=ESP016_SESSION_MEM_READY;return 1;}
 if(x->state==ESP016_SESSION_MEM_REPLY){x->state=ESP016_SESSION_APP_PREFLIGHT;return 1;}
 return -1;
}
int esp016_maintenance_session_v0_mem_begin(esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *v,uint32_t tick)
{
 (void)v;if(x->state!=ESP016_SESSION_MEM_READY)return -1;
 x->state=ESP016_SESSION_MEM_STREAM;x->last_ms=tick;return 1;
}
static int sequence_accept(esp016_maintenance_session_v0_t *x,uint16_t sequence,
 const uint8_t *b,uint8_t n,uint32_t tick)
{
 if(!b||n==0||n>40||sequence!=x->expected_usb_sequence)return -1;
 ++x->expected_usb_sequence;x->last_ms=tick;return 1;
}
int esp016_maintenance_session_v0_mem_usb40(esp016_maintenance_session_v0_t *x,
 const esp016_session_uart_v0_t *p,const esp016_session_diag_v0_t *v,uint32_t tick,
 uint16_t sequence,const uint8_t *b,uint8_t n)
{
 (void)v;if(x->state!=ESP016_SESSION_MEM_STREAM||
 sequence_accept(x,sequence,b,n,tick)<0||p->send40(p->ctx,b,n)!=1)return -1;
 ++mem_chunks;
 if(mem_chunks==2){if(p->tc(p->ctx)!=1)return -1;x->state=ESP016_SESSION_MEM_REPLY;return 1;}
 return 0;
}
int esp016_maintenance_session_v0_app_preflight40(
 esp016_maintenance_session_v0_t *x,const esp016_session_diag_v0_t *v,uint32_t tick,
 uint16_t sequence,const uint8_t *b,uint8_t n)
{
 (void)v;if(x->state!=ESP016_SESSION_APP_PREFLIGHT||
 sequence_accept(x,sequence,b,n,tick)<0)return -1;
 ++preflight_chunks;
 if(preflight_chunks==2){x->state=ESP016_SESSION_FLASH_READY;return 1;}
 return 0;
}
int esp016_maintenance_session_v0_flash_usb40(
 esp016_maintenance_session_v0_t *x,const esp016_session_uart_v0_t *p,
 const esp016_session_diag_v0_t *v,uint32_t tick,uint16_t sequence,
 const uint8_t *b,uint8_t n)
{
 (void)v;if(x->state!=ESP016_SESSION_FLASH_READY||
 sequence_accept(x,sequence,b,n,tick)<0)return -1;
 ++flash_chunks;
 if(flash_chunks==2){
  if(p->send40(p->ctx,b,n)!=1||p->tc(p->ctx)!=1)return -1;
  x->state=ESP016_SESSION_FLASH_REPLY;return 1;
 }
 return 0;
}
int esp016_maintenance_session_v0_flash_rx(esp016_maintenance_session_v0_t *x,
 const esp016_session_diag_v0_t *v,uint32_t tick,const uint8_t *b,uint8_t n)
{
 (void)v;if(x->state!=ESP016_SESSION_FLASH_REPLY||!b||n==0)return -1;
 ++uart_rx_calls;x->state=ESP016_SESSION_DONE;x->last_ms=tick;return 1;
}
static void reset(void)
{
 memset(&d,0,sizeof(d));memset(buf,0,sizeof(buf));
 esp016_usb40_ingress_v0_init(&g,&s);
 seq=1u;tag=0xA617u;now=5u;tx_count=sync_count=mem_chunks=preflight_chunks=flash_chunks=0u;
 auth_count=uart_rx_calls=0u;owner_ok=1;tx_ok=1;
 local_retry_probe_calls=0u;local_retry_probe_result=0;
}
static int local_open(void)
{
 /* Actual local firmware supplies ROM-qualified proof. Host never does. */
 int r=esp016_usb40_ingress_v0_local_open(&g,&proof,&port,&d,tag,now++);
 return r;
}
static uint8_t frame(uint8_t op,uint16_t hostseq,uint16_t localtag,
 const uint8_t *p,uint8_t n)
{
 uint16_t c;
 memset(buf,0,sizeof(buf));
 buf[0]=ESP016_USB40_MAGIC0;buf[1]=ESP016_USB40_MAGIC1;
 buf[2]=ESP016_USB40_VERSION;buf[3]=op;
 buf[4]=(uint8_t)hostseq;buf[5]=(uint8_t)(hostseq>>8);
 buf[6]=n;buf[7]=0u;buf[8]=(uint8_t)localtag;buf[9]=(uint8_t)(localtag>>8);
 if(n&&p)memcpy(buf+10u,p,n);
 c=crc16(buf,(unsigned)(10u+n));
 buf[10u+n]=(uint8_t)c;buf[11u+n]=(uint8_t)(c>>8);
 return (uint8_t)(12u+n);
}
static int reply_check(uint8_t op,uint8_t status,uint16_t seq_used)
{
 const uint8_t *p;uint8_t n;
 CK(esp016_usb40_ingress_v0_reply(&g,&p,&n)==1&&n==14u);
 memcpy(response,p,14u);
 CK(response[0]==0xD5u&&response[1]==0x16u&&response[2]==2u);
 CK(response[3]==op&&response[4]==status);
 CK(((uint16_t)response[6]|((uint16_t)response[7]<<8))==seq_used);
 CK(((uint16_t)response[8]|((uint16_t)response[9]<<8))==(uint16_t)(seq_used+1u));
 CK(crc16(response,12u)==((uint16_t)response[12]|((uint16_t)response[13]<<8)));
 CK(esp016_usb40_ingress_v0_reply_queued(&g)==1);
 CK(esp016_usb40_ingress_v0_reply(&g,&p,&n)==0);
 return 0;
}
static int send_request(uint8_t op,const uint8_t *payload,uint8_t n,uint8_t pieces)
{
 const uint8_t len=frame(op,seq,tag,payload,n);
 uint16_t sent=0u;int r;
 const uint16_t use=seq;
 if(pieces==0u)pieces=40u;
 while(sent<len){
  uint8_t take=(uint8_t)((unsigned)(len-sent)<pieces?(len-sent):pieces);
  r=esp016_usb40_ingress_v0_feed(&g,&d,now++,buf+sent,take);
  sent=(uint16_t)(sent+take);
  CK(r==(sent==len?1:0));
 }
 CK(!reply_check(op,n!=0u&&
    ((op==ESP016_USB40_OP_MEM_DATA && mem_chunks==1u)||
     (op==ESP016_USB40_OP_APP_PREFLIGHT && preflight_chunks==1u)||
     (op==ESP016_USB40_OP_FLASH_DATA && flash_chunks==1u))?1u:0u,use));
 ++seq;return 0;
}
static int positive(void)
{
 const uint8_t payload[40]={0xC0u,0x08u,0x13u};
 const uint8_t uart[]={0xC0u,0x01u,0x02u,0xC0u};
 reset();
 CK(local_open()==1 && auth_count==1u && sync_count==1u);
 CK(g.state==ESP016_USB40_STATE_ACTIVE&&s.state==ESP016_SESSION_SYNC_REPLY);
 CK(!send_request(ESP016_USB40_OP_STATUS,0,0,1));
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&d,now++,uart,4u)==1);
 CK(s.state==ESP016_SESSION_MEM_READY);
 CK(!send_request(ESP016_USB40_OP_MEM_BEGIN,0,0,2));
 CK(!send_request(ESP016_USB40_OP_MEM_DATA,payload,40u,13));
 CK(!send_request(ESP016_USB40_OP_MEM_DATA,payload,40u,40));
 CK(mem_chunks==2&&tx_count==2&&s.state==ESP016_SESSION_MEM_REPLY);
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&d,now++,uart,4u)==1);
 CK(!send_request(ESP016_USB40_OP_APP_PREFLIGHT,payload,40u,7));
 CK(!send_request(ESP016_USB40_OP_APP_PREFLIGHT,payload,40u,1));
 CK(s.state==ESP016_SESSION_FLASH_READY&&tx_count==2);
 CK(!send_request(ESP016_USB40_OP_FLASH_DATA,payload,40u,9));
 CK(!send_request(ESP016_USB40_OP_FLASH_DATA,payload,40u,11));
 CK(tx_count==3&&s.state==ESP016_SESSION_FLASH_REPLY);
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&d,now++,uart,4u)==1);
 CK(g.state==ESP016_USB40_STATE_COMPLETE);
 CK(!send_request(ESP016_USB40_OP_STATUS,0,0,1));
 CK(g.state==ESP016_USB40_STATE_COMPLETE);
 CK(g.expected_host_sequence==seq&&g.expected_data_sequence==7u);
 puts("PASS USB_STREAM_SPLIT_1_2_7_13_40_GLOBAL_SEQUENCE_DATA_SEQUENCE_AND_PHASES");
 return 0;
}
static int negative(void)
{
 const uint8_t payload[40]={0xC0u,0x01u};uint8_t n;int r;
 reset();n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 CK(g.state==ESP016_USB40_STATE_FAULT&&sync_count==0);
 puts("PASS HOST_USB_NEVER_STARTS_ROM");
 reset();owner_ok=0;
 CK(local_open()<0&&g.state==ESP016_USB40_STATE_FAULT&&sync_count==0);
 owner_ok=1;CK(local_open()<0&&sync_count==0);
 puts("PASS LOCAL_QUALIFICATION_DENIAL_NO_REOPEN");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,2u,tag,0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 CK(g.state==ESP016_USB40_STATE_FAULT);
 puts("PASS GLOBAL_REQUEST_SEQUENCE_REPLAY_OR_GAP_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,(uint16_t)(tag+1u),0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS OTHER_SESSION_TAG_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 buf[n-1]^=0x40u;
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS CRC_CORRUPT_DENIED_BEFORE_COORDINATOR");
 reset();CK(local_open()==1);
 n=frame(0x10u,1u,tag,0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 CK(sync_count==1&&tx_count==0);
 puts("PASS USB_BEGIN_OR_RESET_OPCODE_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 buf[7]=1u;CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS RESERVED_NONZERO_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 buf[6]=41u;CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS OVERSIZE_DATA_LENGTH_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 buf[n]=0xD5u;CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,(uint8_t)(n+1u))<0);
 CK(g.expected_host_sequence==1u);
 puts("PASS TRAILING_SMUGGLED_USB_BYTES_PRE_DISPATCH_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)==1);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS PENDING_USB_TX_REPLY_BACKPRESSURE_NO_SECOND_REQUEST");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)==1);
 CK(esp016_usb40_ingress_v0_reply_queued(&g)==1);
 CK(esp016_usb40_ingress_v0_reply_queued(&g)<0);
 puts("PASS REPEATED_REPLY_QUEUED_STICKY");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_STATUS,1u,tag,0,0);
 ++d.usb_resets;
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS USB_RESET_STICKY_DENIED");
 reset();CK(local_open()==1);
 ++d.uart_dropped;
 CK(esp016_usb40_ingress_v0_watch(&g,&d,now++)<0);
 puts("PASS UART_RING_DROP_STICKY_DENIED");
 reset();CK(local_open()==1);
 CK(esp016_usb40_ingress_v0_watch(&g,&d,now+15001u)<0);
 puts("PASS TIMEOUT_FAIL_CLOSED");
 reset();CK(local_open()==1);
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&d,now++,payload,2u)==1);
 CK(s.state==ESP016_SESSION_MEM_READY);
 CK(esp016_usb40_ingress_v0_uart_rx(&g,&d,now++,payload,2u)<0);
 puts("PASS UART_RX_ONLY_IN_EXPECTED_ROM_OR_FLASH_PHASE");
 reset();CK(local_open()==1);
 g.expected_host_sequence=65535u;
 n=frame(ESP016_USB40_OP_STATUS,65535u,tag,0,0);
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,n)<0);
 puts("PASS HOST_SEQUENCE_16BIT_WRAP_DENIED");
 reset();CK(local_open()==1);
 n=frame(ESP016_USB40_OP_MEM_DATA,1u,tag,payload,40u);
 r=esp016_usb40_ingress_v0_feed(&g,&d,now++,buf,40u);
 CK(r==0&&tx_count==0);
 buf[51]^=1u;
 CK(esp016_usb40_ingress_v0_feed(&g,&d,now++,buf+40u,12u)<0);
 CK(tx_count==0);
 puts("PASS FRAGMENTED_DATA_CORRUPT_LAST_CRC_NO_UART");
 return 0;
}
int main(void){
 CK(!positive());CK(!negative());
 puts("ESP016_USB40_INGRESS_NATIVE=PASS_NO_DEVICE_NO_MMIO");
 return 0;
}
