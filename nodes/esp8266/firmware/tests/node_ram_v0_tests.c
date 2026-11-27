/* Native actual DNL+ESP dispatcher test, no hardware or secrets. */
#include "wifi_node_dispatch_v0.h"
#include "node_ram_v0.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CK(x) do{if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);exit(2);}}while(0)
static deus_wifi_node_dispatch_v0_t rt;
static uint8_t wire[40],reply[40];
static size_t wn,rn;
#ifdef DEUS_NODE_RAM_V0_ENABLE
static uint8_t cached[40],p[24];
static size_t cn;
#endif
static uint16_t seq;
static uint32_t sid=0x12345678u;
static dnl_frame_t response;
#ifdef DEUS_NODE_RAM_V0_ENABLE
static void put16(uint8_t *b,unsigned v){b[0]=(uint8_t)v;b[1]=(uint8_t)(v>>8);}
#endif
static void make(uint8_t op,uint16_t n,uint32_t session,const uint8_t *b,uint8_t len)
{
 dnl_frame_t f={0};f.type=op;f.sequence=n;f.session_id=session;f.payload_length=len;
 if(len)memcpy(f.payload,b,len);
 CK(dnl_encode(&f,wire,sizeof(wire),&wn)==DNL_OK);
}
static int process(size_t cap)
{
 int rc=deus_wifi_node_dispatch_v0_process(&rt,wire,wn,0,reply,cap,&rn);
 if(rc==DNL_OK)CK(dnl_decode(reply,rn,&response)==DNL_OK);
 return rc;
}
static void hello(uint32_t id)
{
 uint8_t challenge[4];
 for(unsigned i=0;i<4;++i)challenge[i]=(uint8_t)(id>>(8u*i));
 make(DNL_HELLO,1,0,challenge,4);CK(process(40)==DNL_OK);
 CK(response.type==DNL_HELLO_ACK);sid=id;seq=1;
}
static void send(uint8_t op,const uint8_t *b,uint8_t n)
{
 make(op,++seq,sid,b,n);CK(process(40)==DNL_OK);
 CK(response.sequence==seq&&response.session_id==sid);
}
static void success(uint8_t op,uint8_t len)
{CK(response.type==(uint8_t)(op|0x80u)&&response.payload_length==len);}
static void err(uint8_t op,uint8_t code)
{CK(response.type==DNL_ERROR&&response.payload_length==2&&response.payload[0]==code&&response.payload[1]==op);}
int main(void)
{
 deus_wifi_node_dispatch_v0_init(&rt,0);hello(sid);
 send(DEUS_RAM_CAPS,0,0);
#ifndef DEUS_NODE_RAM_V0_ENABLE
 err(DEUS_RAM_CAPS,DNL_ERR_UNSUPPORTED);
 send(DNL_PING,0,0);success(DNL_PING,0);
 puts("PASS DEFAULT_PROFILE_LEGACY_UNSUPPORTED");return 0;
#else
 success(DEUS_RAM_CAPS,6);CK(response.payload[2]==0&&response.payload[3]==4&&response.payload[4]==22&&response.payload[5]==21);
 puts("PASS CAPACITY_1024_ESP_ONLY");
 put16(p,0);p[2]=0xAB;make(DEUS_RAM_APPEND,seq+1,sid,p,3);
 CK(process(18)==DNL_OUTPUT_TOO_SMALL&&rt.ram.used==0&&rt.worker.highest_sequence==seq);
 CK(process(40)==DNL_OK);++seq;success(DEUS_RAM_APPEND,2);
 memcpy(cached,reply,rn);cn=rn;
 CK(process(40)==DNL_OK&&rn==cn&&!memcmp(cached,reply,rn)&&rt.ram.used==1);
 p[2]=0xAC;make(DEUS_RAM_APPEND,seq,sid,p,3);CK(process(40)==DNL_OK);err(DEUS_RAM_APPEND,DNL_ERR_BAD_SEQUENCE);CK(rt.ram.used==1);
 puts("PASS CAPACITY_BEFORE_MUTATION_AND_EXACT_REPLAY");
 send(DNL_PING,0,0);success(DNL_PING,0);
 make(DEUS_RAM_CLEAR,seq+2,sid,0,0);CK(process(40)==DNL_OK);err(DEUS_RAM_CLEAR,DNL_ERR_BAD_SEQUENCE);CK(rt.ram.used==1);
 make(DEUS_RAM_CLEAR,seq-1,sid,0,0);CK(process(40)==DNL_DROP&&rn==0&&rt.ram.used==1);
 make(DEUS_RAM_CLEAR,seq+1,sid+1,0,0);CK(process(40)==DNL_DROP&&rn==0&&rt.ram.used==1);
 make(DEUS_RAM_CLEAR,seq+1,sid,0,0);wire[wn-1]^=1;CK(process(40)==DNL_DROP&&rt.ram.used==1);
 puts("PASS SHARED_SEQ_STALE_SESSION_BAD_CRC_NO_MUTATION");
 send(DEUS_RAM_CLEAR,0,0);success(DEUS_RAM_CLEAR,0);
 for(unsigned i=0;i<1024;){
  unsigned n=1024-i;if(n>22)n=22;
  put16(p,i);for(unsigned j=0;j<n;++j)p[j+2]=(uint8_t)(i+j);
  send(DEUS_RAM_APPEND,p,(uint8_t)(n+2));success(DEUS_RAM_APPEND,2);
  i+=n;CK(rt.ram.used==i);
 }
 send(DEUS_RAM_CRC32,0,0);success(DEUS_RAM_CRC32,6);
 CK(!memcmp(response.payload,(uint8_t[]){0,4,0x26,0x4C,0x0B,0xB7},6));
 for(unsigned i=0;i<1024;){
  unsigned n=1024-i;if(n>21)n=21;
  put16(p,i);p[2]=(uint8_t)n;send(DEUS_RAM_READ,p,3);success(DEUS_RAM_READ,(uint8_t)(3+n));
  CK(response.payload[0]==p[0]&&response.payload[1]==p[1]&&response.payload[2]==n);
  for(unsigned j=0;j<n;++j)CK(response.payload[3+j]==(uint8_t)(i+j));
  i+=n;
 }
 puts("PASS EXACT_1024B_APPEND_READ_AND_REMOTE_CRC32_B70B4C26");
 put16(p,1024);p[2]=1;send(DEUS_RAM_APPEND,p,3);err(DEUS_RAM_APPEND,DNL_ERR_BAD_PAYLOAD);
 put16(p,0);send(DEUS_RAM_APPEND,p,3);err(DEUS_RAM_APPEND,DNL_ERR_BAD_PAYLOAD);
 put16(p,1023);p[2]=2;send(DEUS_RAM_READ,p,3);err(DEUS_RAM_READ,DNL_ERR_BAD_PAYLOAD);
 put16(p,65535);p[2]=1;send(DEUS_RAM_READ,p,3);err(DEUS_RAM_READ,DNL_ERR_BAD_PAYLOAD);
 CK(rt.ram.used==1024);
 puts("PASS CAPACITY_OFFSET_AND_READ_BOUNDS");
 send(DNL_JOB_CRC32,(uint8_t[]){1,0x41},2);success(DNL_JOB_CRC32,5);
 CK(rt.worker.completed_jobs==1);
 uint16_t prev=seq;hello(sid);seq=prev;CK(rt.ram.used==1024); /* exact HELLO retry must not clear */
 hello(sid+1);CK(rt.ram.used==0);for(unsigned i=0;i<1024;++i)CK(rt.ram.bytes[i]==0);
 send(DEUS_RAM_READ,(uint8_t[]){0,0,1},3);err(DEUS_RAM_READ,DNL_ERR_BAD_PAYLOAD);
 puts("PASS LEGACY_CRC_INTERLEAVED_FRESH_HELLO_WIPES_ONLY_NEW_SESSION");
 return 0;
#endif
}
