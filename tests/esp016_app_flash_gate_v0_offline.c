/* ESP01-016 on-target app-only Flash grammar native test.
 * Exact app BIN SHA256 is preflight checked independently by Mac worker.
 * All device events below are synthetic ROM/stub replies (NOT hardware).
 */
#include "kernel/esp016_app_flash_gate_v0.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CK(x) do { if(!(x)){fprintf(stderr,"APPFLASH_GATE_FAIL line %d: %s\n",__LINE__,#x);return 2;} }while(0)
static uint8_t image[ESP016_APPFLASH_BYTES];
static uint8_t wire[2300];
static const uint8_t known_md5[16] = {
 0xF4,0x6A,0x11,0xEB,0x5C,0x0F,0xC2,0x82,
 0xCE,0x79,0x72,0xF1,0xF4,0x1B,0x01,0xAC
};
static void wr32(uint8_t *p,uint32_t x){
 p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);
 p[2]=(uint8_t)(x>>16);p[3]=(uint8_t)(x>>24);
}
static uint16_t slip(const uint8_t *raw,uint16_t len,uint8_t *dst){
 uint16_t i,j=0;dst[j++]=0xC0;
 for(i=0;i<len;i++){
  if(raw[i]==0xC0u || raw[i]==0xDBu){
   dst[j++]=0xDBu;dst[j++]=raw[i]==0xC0u?0xDCu:0xDDu;
  }else dst[j++]=raw[i];
 }dst[j++]=0xC0;return j;
}
static uint16_t ack(uint8_t op,int md5,uint8_t bad,uint8_t *dst){
 uint8_t raw[26]={0};
 uint8_t n=md5?26u:10u;
 raw[0]=1u;raw[1]=op;raw[2]=md5?18u:2u;
 if(md5)memcpy(raw+8,known_md5,16);
 if(bad==1u)raw[n-2]=1u;
 if(bad==2u)raw[1]=0x99;
 if(bad==3u && md5)raw[8]^=1u;
 return slip(raw,n,dst);
}
static int rom_ready(esp016_rom_reply_gate_v0_t *r){
 uint8_t b[160],reply[16];uint16_t off=0,n;int i;
 esp016_rom_reply_gate_v0_init(r);
 for(i=0;i<8;i++){
  n=ack(8,0,0,reply);
  memcpy(b+off,reply,n);off=(uint16_t)(off+n);
 }
 for(uint16_t k=0;k<off;k+=40){
  uint8_t z=(uint8_t)(off-k<40?off-k:40);
  CK(esp016_rom_reply_gate_v0_feed(r,b+k,z)>=0);
 }
 CK(r->sync_replies==8 && r->state==ESP016_ROM_RX_MEM_READY);
 for(i=0;i<7;i++){
  CK(esp016_rom_reply_gate_v0_note_mem_tx(r,(uint8_t)i)==1);
  if(i!=6){
   n=ack((i==0||i==4)?5u:7u,0,0,reply);
  }else{
   static const uint8_t ohai[]={0xC0,'O','H','A','I',0xC0};
   memcpy(reply,ohai,sizeof(ohai));n=(uint16_t)sizeof(ohai);
  }
  CK(esp016_rom_reply_gate_v0_feed(r,reply,(uint8_t)n)==1);
 }
 CK(r->state==ESP016_ROM_RX_DONE && r->mem_step==7);
 return 0;
}
static uint16_t build(uint8_t op,uint16_t seq){
 uint8_t raw[1048]={0};
 uint16_t payload=op==3?1040u:op==4?4u:16u;
 raw[0]=0u;raw[1]=op;
 raw[2]=(uint8_t)payload;raw[3]=(uint8_t)(payload>>8);
 if(op==2){
  wr32(raw+8,ESP016_APPFLASH_BYTES);
  wr32(raw+12,ESP016_APPFLASH_BLOCKS);
  wr32(raw+16,ESP016_APPFLASH_BLOCK);
  wr32(raw+20,ESP016_APPFLASH_OFFSET);
 }else if(op==3){
  uint32_t off=(uint32_t)seq*1024u;
  uint16_t n=(uint16_t)(off+1024u<=ESP016_APPFLASH_BYTES?
   1024u:ESP016_APPFLASH_BYTES-off);
  uint8_t x=0xEFu;
  wr32(raw+8,1024u);wr32(raw+12,seq);
  memcpy(raw+24,image+off,n);
  if(n<1024u)memset(raw+24+n,0xFFu,(size_t)(1024u-n));
  for(uint16_t i=0;i<1024u;i++)x^=raw[24+i];
  raw[4]=x;
 }else if(op==4)wr32(raw+8,1u);
 else{
  wr32(raw+8,ESP016_APPFLASH_OFFSET);
  wr32(raw+12,ESP016_APPFLASH_BYTES);
 }
 return slip(raw,(uint16_t)(8u+payload),wire);
}
static int preflight(esp016_app_flash_gate_v0_t *g)
{
 uint32_t i;
 CK(g->phase==ESP016_APPFLASH_PREFLIGHT);
 for(i=0u;i<ESP016_APPFLASH_BYTES;i+=40u){
  uint8_t n=(uint8_t)(ESP016_APPFLASH_BYTES-i<40u?
     ESP016_APPFLASH_BYTES-i:40u);
  int rc=esp016_app_flash_gate_v0_preflight(g,image+i,n);
  CK(rc==(i+n==ESP016_APPFLASH_BYTES?1:0));
 }
 CK(g->phase==ESP016_APPFLASH_BEGIN_READY);
 return 0;
}
static int finish_uart(esp016_app_flash_gate_v0_t *g)
{
 uint16_t i=0u;
 CK(g->phase==ESP016_APPFLASH_TX_COMPLETE);
 while(i<g->tx_staged){
  const uint8_t *p=0;
  uint8_t n=0u;
  CK(esp016_app_flash_gate_v0_uart_span(g,i,&p,&n)==1);
  CK(n>=1u && n<=40u);
  CK(memcmp(p,g->tx_frame+i,n)==0);
  CK(esp016_app_flash_gate_v0_uart_note_write(g,n)==1);
  i=(uint16_t)(i+n);
 }
 CK(g->uart_submitted==g->tx_staged);
 CK(esp016_app_flash_gate_v0_uart_complete(g)==1);
 return 0;
}
static int send_accepted(esp016_app_flash_gate_v0_t *g,
 uint16_t wire_len,int chunk,int reply_chunk)
{
 uint16_t i;
 uint8_t r[60];
 int ended=0;
 for(i=0;i<wire_len;i=(uint16_t)(i+chunk)){
  uint8_t n=(uint8_t)(wire_len-i<(uint16_t)chunk?wire_len-i:chunk);
  int rc=esp016_app_flash_gate_v0_tx(g,wire+i,n);
  CK(rc==(i+n==wire_len?1:0));
  ended+=rc;
 }
 CK(ended==1 && g->phase==ESP016_APPFLASH_TX_COMPLETE);
 CK(g->tx_staged==wire_len);
 CK(memcmp(g->tx_frame,wire,wire_len)==0);
 CK(!finish_uart(g));
 uint16_t n=ack(g->op,g->op==0x13u,0,r);
 for(i=0;i<n;i=(uint16_t)(i+reply_chunk)){
  uint8_t take=(uint8_t)(n-i<(uint16_t)reply_chunk?
      n-i:reply_chunk);
  int rc=esp016_app_flash_gate_v0_rx(g,r+i,take);
  CK(rc==(i+take==n?1:0));
 }
 return 0;
}
static int all_good(void){
 esp016_rom_reply_gate_v0_t rom;
 esp016_app_flash_gate_v0_t g;
 uint32_t usb_chunks=0u;
 CK(!rom_ready(&rom));
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 uint16_t n=build(2,0);
 CK(!send_accepted(&g,n,40,1));
 CK(g.phase==ESP016_APPFLASH_DATA_READY && g.block==0u);
 usb_chunks+=(n+39u)/40u;
 for(uint16_t idx=0;idx<ESP016_APPFLASH_BLOCKS;idx++){
  CK(g.phase==ESP016_APPFLASH_DATA_READY && g.block==idx);
  n=build(3,idx);
  CK(!send_accepted(&g,n,(idx%7==0)?1:40,(idx%11==0)?1:40));
  usb_chunks+=idx%7==0?n:(n+39u)/40u;
 }
 CK(g.phase==ESP016_APPFLASH_END_READY && g.block==427u);
 n=build(4,0);CK(!send_accepted(&g,n,40,40));
 CK(g.phase==ESP016_APPFLASH_MD5_READY);
 n=build(0x13u,0);CK(!send_accepted(&g,n,40,1));
 CK(g.phase==ESP016_APPFLASH_FINISHED);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,1)<0);
 printf("APP_FLASH_TX_FRAGMENTATIONS_SIMULATED=%lu\n",(unsigned long)usb_chunks);
 return 0;
}
static int bad_cases(void){
 esp016_rom_reply_gate_v0_t rom;
 esp016_app_flash_gate_v0_t g;
 uint16_t n;
 uint8_t r[60];
 esp016_rom_reply_gate_v0_init(&rom); /* known not-yet-synced state */
 CK(esp016_app_flash_gate_v0_init(&g,&rom)<0);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(!rom_ready(&rom));
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);wire[21]^=1u;/* wrong ESP app-only Flash address */
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)<0);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,1)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);wire[9]^=1u;/* nonexact erase span */
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(3,0);/* data before BEGIN */
 CK(esp016_app_flash_gate_v0_tx(&g,wire,40)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);wire[2]=0x0Cu;/* erase chip opcode denied */
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);wire[n-1]=0x21u;/* missing closing delimiter */
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)(n-1u))==0);
 esp016_app_flash_gate_v0_abort(&g);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)==1);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,1)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,41)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)==1);
 CK(!finish_uart(&g));
 CK(esp016_app_flash_gate_v0_uart_complete(&g)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)==1);
 CK(!finish_uart(&g));
 n=ack(2,0,1,r);
 CK(esp016_app_flash_gate_v0_rx(&g,r,(uint8_t)n)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)==1);
 CK(!finish_uart(&g));
 n=ack(2,0,2,r);
 CK(esp016_app_flash_gate_v0_rx(&g,r,(uint8_t)n)<0);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);CK(!send_accepted(&g,n,40,40));
 /* Synthetic near-end state for end-case branch coverage only. */
 g.phase=ESP016_APPFLASH_DATA_READY;g.block=426u;
 n=build(3,426u);wire[n-5]^=1u;/* padded FF must stay FF */
 for(uint16_t i=0;i<n;i+=40){
  uint8_t z=(uint8_t)(n-i<40?n-i:40);
  if(esp016_app_flash_gate_v0_tx(&g,wire+i,z)<0)break;
 }
 CK(g.phase==ESP016_APPFLASH_FAULT);
 g.phase=ESP016_APPFLASH_DATA_READY;g.block=426u;
 n=build(3,426u);wire[5]^=1u;/* bad XOR */
 for(uint16_t i=0;i<n;i+=40){
  uint8_t z=(uint8_t)(n-i<40?n-i:40);
  if(esp016_app_flash_gate_v0_tx(&g,wire+i,z)<0)break;
 }
 CK(g.phase==ESP016_APPFLASH_FAULT);
 g.phase=ESP016_APPFLASH_MD5_READY;
 n=build(0x13u,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)==1);
 CK(!finish_uart(&g));
 n=ack(0x13u,1,3,r);
 CK(esp016_app_flash_gate_v0_rx(&g,r,(uint8_t)n)<0);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 return 0;
}
/* Distinct pre-erase and per-frame identity attack coverage. */
static int identity_negative(void)
{
 esp016_rom_reply_gate_v0_t rom;
 esp016_app_flash_gate_v0_t g;
 uint16_t n;
 uint8_t saved;
 CK(!rom_ready(&rom));
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(g.phase==ESP016_APPFLASH_PREFLIGHT);
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)<0);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 /* Mutated raw APP, even if host can stream all bytes, cannot arm erase. */
 saved=image[12345u];image[12345u]^=1u;
 int failed=0;
 for(uint32_t i=0u;i<ESP016_APPFLASH_BYTES;i+=40u){
  uint8_t take=(uint8_t)(ESP016_APPFLASH_BYTES-i<40u?
    ESP016_APPFLASH_BYTES-i:40u);
  int rc=esp016_app_flash_gate_v0_preflight(&g,image+i,take);
  if(rc<0){failed=1;break;}
 }
 image[12345u]=saved;
 CK(failed==1 && g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 CK(esp016_app_flash_gate_v0_preflight(&g,image,1u)<0);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);
 CK(esp016_app_flash_gate_v0_tx(&g,wire,(uint8_t)n)==1);
 const uint8_t *p=0;
 uint8_t take=0u;
 CK(esp016_app_flash_gate_v0_uart_span(&g,0u,&p,&take)==1);
 CK(esp016_app_flash_gate_v0_uart_complete(&g)<0);
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_init(&g,&rom)==1);
 CK(!preflight(&g));
 n=build(2,0);CK(!send_accepted(&g,n,40,40));
 CK(g.phase==ESP016_APPFLASH_DATA_READY && g.block==0u);
 /* Malicious replay changes one byte and recomputes valid XOR header.
  * The whole frame still MUST NOT be UART exposed. */
 saved=image[123u];image[123u]^=1u;
 n=build(3,0);
 image[123u]=saved;
 for(uint16_t i=0u;i<n;i+=40u){
  uint8_t z=(uint8_t)((uint16_t)(n-i)<40u?(uint16_t)(n-i):40u);
  if(esp016_app_flash_gate_v0_tx(&g,wire+i,z)<0)break;
 }
 CK(g.phase==ESP016_APPFLASH_FAULT);
 CK(esp016_app_flash_gate_v0_uart_span(&g,0u,&p,&take)<0);
 CK(esp016_app_flash_gate_v0_uart_note_write(&g,1u)<0);
 return 0;
}
int main(int argc,char **argv){
 FILE *f;
 CK(argc==2);
 f=fopen(argv[1],"rb");
 CK(f!=NULL);
 CK(fread(image,1,sizeof(image),f)==sizeof(image));
 CK(fgetc(f)==EOF);CK(fclose(f)==0);
 CK(!all_good());
 puts("APPFLASH_FULL_427_SEQUENTIAL_IMAGE_BLOCKS_AND_FINAL_ONCHIP_MD5_MOCK=PASS");
 CK(!bad_cases());
 puts("APPFLASH_ERASE_OPCODE_RANGE_PADDING_XOR_REPLY_AND_MD5_NEGATIVE_TESTS=PASS");
 CK(!identity_negative());
 puts("APPFLASH_PRE_ERASE_FULL_SHA_AND_PRE_TX_PER_BLOCK_SHA128_NEGATIVE=PASS");
 puts("ESP016_STM32_APPFLASH_GATE_NATIVE_OFFLINE=PASS_NO_PHYSICAL_FLASH_RF");
 return 0;
}
