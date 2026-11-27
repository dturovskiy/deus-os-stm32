/* Exact original stock ESP8266 and app Wi-Fi offline session test.
 * Never invokes an actual STM32, USB, UART, GPIO, ESP Flash or RF device.
 */
#include "kernel/esp016_maintenance_session_v0.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define CK(x) do {if(!(x)){fprintf(stderr,"ESP016_SESSION_FAIL_LINE_%d: %s\n",__LINE__,#x);return 2;}}while(0)
static uint8_t stub[8712],app[ESP016_APPFLASH_BYTES],wire[7000];
static esp016_maintenance_session_v0_t sess;
static esp016_session_diag_v0_t diag;
static uint16_t sequence;
static uint32_t tick;
static uint32_t tx_bytes,tx_calls,sync_calls,tc_calls;
static int tx_failure,tc_failure;
static void wr32(uint8_t *p,uint32_t x)
{p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);p[2]=(uint8_t)(x>>16);p[3]=(uint8_t)(x>>24);}
static uint16_t slip(const uint8_t *p,uint16_t n,uint8_t *w)
{
 uint16_t j=0;
 w[j++]=0xC0u;
 for(uint16_t i=0;i<n;i++){
  if(p[i]==0xC0u||p[i]==0xDBu){
   w[j++]=0xDBu;w[j++]=p[i]==0xC0u?0xDCu:0xDDu;
  }else w[j++]=p[i];
 }
 w[j++]=0xC0u;return j;
}
static int io_sync(void *ctx,const uint8_t *b,uint8_t n)
{
 (void)ctx;
 if(n!=46u||b[0]!=0xC0u||b[45]!=0xC0u ||
    b[9]!=7u||b[10]!=7u||b[11]!=0x12u||b[12]!=0x20u ||
    tx_failure)return 0;
 for(uint8_t i=13u;i<=44u;i++)if(b[i]!=0x55u)return 0;
 ++sync_calls;tx_bytes+=n;return 1;
}
static int io_write(void *ctx,const uint8_t *b,uint8_t n)
{
 (void)ctx;
 if(tx_failure||b==0||n==0u||n>40u)return 0;
 /* During app FLASH there can be NO IO before full frame SHA auth.
  * During RAM TX partial stream is staging, MEM_END still SHA gated. */
 if(sess.state==ESP016_SESSION_FLASH_READY &&
    sess.flash.phase!=ESP016_APPFLASH_TX_COMPLETE)return 0;
 if(sess.state!=ESP016_SESSION_MEM_STREAM &&
    sess.state!=ESP016_SESSION_FLASH_READY)return 0;
 ++tx_calls;tx_bytes+=n;return 1;
}
static int io_tc(void *ctx){(void)ctx;++tc_calls;return tc_failure?0:1;}
static const esp016_session_uart_v0_t port={0,io_sync,io_write,io_tc};
static void reset_state(void)
{
 memset(&diag,0,sizeof(diag));sequence=1u;tick=1u;
 tx_bytes=0u;tx_calls=0u;sync_calls=0u;tc_calls=0u;
 tx_failure=0;tc_failure=0;
 esp016_maintenance_session_v0_init(&sess);
}
static uint16_t ack(uint8_t op,int bad,uint8_t *dst)
{
 uint8_t raw[10]={1u,0u,2u,0u,0u,0u,0u,0u,0u,0u};
 raw[1]=bad?0x99u:op;
 return slip(raw,10u,dst);
}
static uint16_t ohai(uint8_t *dst)
{
 const uint8_t b[4]={'O','H','A','I'};
 return slip(b,4u,dst);
}
static uint16_t build_mem(uint8_t step)
{
 uint8_t raw[3100]={0};
 uint16_t payload=16u,data=0u,offset=0u;
 uint8_t op=(step==0u||step==4u)?5u:(step==6u?6u:7u),x=0xEFu;
 raw[1]=op;
 if(step==0u||step==4u){
  wr32(raw+8,step==0u?7808u:904u);
  wr32(raw+12,step==0u?3u:1u);
  wr32(raw+16,3072u);
  wr32(raw+20,step==0u?0x4010D000u:0x3FFFACA8u);
 }else if(step==6u){
  payload=8u;
  wr32(raw+12,0x4010D004u);
 }else{
  if(step==1u||step==2u){offset=(uint16_t)((step-1u)*3072u);data=3072u;}
  else if(step==3u){offset=6144u;data=1664u;}
  else if(step==5u){offset=7808u;data=904u;}
  payload=(uint16_t)(16u+data);
  wr32(raw+8,data);wr32(raw+12,step==5u?0u:(uint32_t)(step-1u));
  memcpy(raw+24,stub+offset,data);
  for(uint16_t i=0;i<data;i++)x^=raw[24u+i];
  raw[4]=x;
 }
 raw[2]=(uint8_t)payload;raw[3]=(uint8_t)(payload>>8);
 return slip(raw,(uint16_t)(payload+8u),wire);
}
static uint16_t build_flash(uint8_t op,uint16_t block)
{
 uint8_t raw[1048]={0};
 uint16_t payload=op==3u?1040u:(op==4u?4u:16u);
 raw[1]=op;raw[2]=(uint8_t)payload;raw[3]=(uint8_t)(payload>>8);
 if(op==2u){
  wr32(raw+8,ESP016_APPFLASH_BYTES);wr32(raw+12,427u);
  wr32(raw+16,1024u);wr32(raw+20,0x10000u);
 }else if(op==3u){
  uint32_t off=(uint32_t)block*1024u;
  uint16_t n=(uint16_t)(off+1024u<=ESP016_APPFLASH_BYTES?
    1024u:ESP016_APPFLASH_BYTES-off);
  uint8_t x=0xEFu;
  wr32(raw+8,1024u);wr32(raw+12,block);
  memcpy(raw+24,app+off,n);
  if(n<1024u)memset(raw+24+n,0xFFu,(size_t)(1024u-n));
  for(uint16_t i=0;i<1024u;i++)x^=raw[24+i];
  raw[4]=x;
 }else if(op==4u)wr32(raw+8,1u);
 else{wr32(raw+8,0x10000u);wr32(raw+12,ESP016_APPFLASH_BYTES);}
 return slip(raw,(uint16_t)(8u+payload),wire);
}
static int boot_and_sync(void)
{
 uint8_t reply[32];
 reset_state();
 CK(esp016_maintenance_session_v0_begin(&sess,&port,&diag,++tick)==1);
 CK(sync_calls==1u&&sess.state==ESP016_SESSION_SYNC_REPLY);
 for(int i=0;i<8;i++){
  uint16_t n=ack(8u,0,reply);
  CK(esp016_maintenance_session_v0_rom_rx(&sess,&diag,++tick,reply,(uint8_t)n)==1);
 }
 CK(sess.state==ESP016_SESSION_MEM_READY && sess.rom_rx.sync_replies==8u);
 return 0;
}
static int mem_command(uint8_t step)
{
 uint8_t reply[50];
 uint16_t n=build_mem(step),a;
 int rc;
 CK(esp016_maintenance_session_v0_mem_begin(&sess,&diag,++tick)==1);
 for(uint16_t off=0u;off<n;off=(uint16_t)(off+40u)){
  uint8_t sz=(uint8_t)((uint16_t)(n-off)<40u?(uint16_t)(n-off):40u);
  rc=esp016_maintenance_session_v0_mem_usb40(
   &sess,&port,&diag,++tick,sequence++,wire+off,sz);
  CK(rc==(off+sz==n?1:0));
 }
 CK(sess.state==ESP016_SESSION_MEM_REPLY);
 if(step==6u){
  a=ack(6u,0,reply);
  a=(uint16_t)(a+ohai(reply+a));
 }else a=ack((step==0u||step==4u)?5u:7u,0,reply);
 CK(esp016_maintenance_session_v0_rom_rx(&sess,&diag,
   ++tick,reply,(uint8_t)a)==1);
 if(step<6u)CK(sess.state==ESP016_SESSION_MEM_READY);
 else CK(sess.state==ESP016_SESSION_APP_PREFLIGHT &&
             sess.rom_tx.sha_verified==1u);
 return 0;
}
static int into_preflight(void)
{
 CK(!boot_and_sync());
 for(uint8_t step=0u;step<7u;step++)CK(!mem_command(step));
 CK(sess.state==ESP016_SESSION_APP_PREFLIGHT && sess.flash.phase==ESP016_APPFLASH_PREFLIGHT);
 return 0;
}
static int all_preflight(void)
{
 for(uint32_t i=0u;i<ESP016_APPFLASH_BYTES;i+=40u){
  uint8_t n=(uint8_t)(ESP016_APPFLASH_BYTES-i<40u?
     ESP016_APPFLASH_BYTES-i:40u);
  int rc=esp016_maintenance_session_v0_app_preflight40(
    &sess,&diag,++tick,sequence++,app+i,n);
  CK(rc==(i+(uint32_t)n==ESP016_APPFLASH_BYTES?1:0));
 }
 CK(sess.state==ESP016_SESSION_FLASH_READY);
 return 0;
}
static int flash_command(uint8_t op,uint16_t block)
{
 static const uint8_t md5[16]={0xF4u,0x6Au,0x11u,0xEBu,
  0x5Cu,0x0Fu,0xC2u,0x82u,0xCEu,0x79u,0x72u,0xF1u,
  0xF4u,0x1Bu,0x01u,0xACu};
 uint8_t raw[26]={1u,0u,0u,0u,0u,0u,0u,0u},r[70];
 uint16_t n=build_flash(op,block),a;
 uint32_t previous_tx=tx_bytes;
 for(uint16_t off=0u;off<n;off=(uint16_t)(off+40u)){
  uint8_t sz=(uint8_t)((uint16_t)(n-off)<40u?(uint16_t)(n-off):40u);
  int rc=esp016_maintenance_session_v0_flash_usb40(
   &sess,&port,&diag,++tick,sequence++,wire+off,sz);
  CK(rc==(off+sz==n?1:0));
  if(off+sz<n)CK(tx_bytes==previous_tx);
 }
 CK(sess.state==ESP016_SESSION_FLASH_REPLY &&
    tx_bytes==previous_tx+n);
 raw[1]=op;raw[2]=op==0x13u?18u:2u;
 a=op==0x13u?26u:10u;
 if(op==0x13u)memcpy(raw+8,md5,16);
 a=slip(raw,a,r);
 CK(esp016_maintenance_session_v0_flash_rx(&sess,&diag,++tick,r,(uint8_t)a)==1);
 if(op==0x13u)CK(sess.state==ESP016_SESSION_DONE);
 else CK(sess.state==ESP016_SESSION_FLASH_READY);
 return 0;
}
static int all_good(void)
{
 CK(!into_preflight());CK(!all_preflight());
 CK(!flash_command(2u,0u));
 for(uint16_t i=0u;i<427u;i++)CK(!flash_command(3u,i));
 CK(!flash_command(4u,0u));
 CK(!flash_command(0x13u,0u));
 CK(sess.flash.block==427u && sess.flash.phase==ESP016_APPFLASH_FINISHED);
 printf("COMPLETE_SYNTHETIC_ROM_STUB_8712_APP_436448_FLASH427_SEQUENCE=%u\n",(unsigned)sequence);
 return 0;
}
static int bad_cases(void)
{
 uint8_t reply[32];uint16_t n;
 CK(!boot_and_sync());
 ++diag.usb_resets;
 CK(esp016_maintenance_session_v0_watch(&sess,&diag,19u)<0);
 CK(sess.state==ESP016_SESSION_FAULT);
 CK(esp016_maintenance_session_v0_begin(&sess,&port,&diag,20u)<0);
 puts("PASS USB_RESET_STICKY_NO_RESTART");
 CK(!boot_and_sync());
 ++diag.uart_dropped;
 CK(esp016_maintenance_session_v0_watch(&sess,&diag,19u)<0);
 puts("PASS USART2_RING256_DROP_STICKY");
 CK(!boot_and_sync());
 ++diag.uart_errors;
 CK(esp016_maintenance_session_v0_watch(&sess,&diag,19u)<0);
 puts("PASS USART2_FRAME_ERROR_STICKY");
 CK(!boot_and_sync());
 ++diag.usb_dropped;
 CK(esp016_maintenance_session_v0_watch(&sess,&diag,19u)<0);
 puts("PASS USB_RX_DROP_STICKY");
 CK(!boot_and_sync());
 ++diag.usb_errors;
 CK(esp016_maintenance_session_v0_watch(&sess,&diag,19u)<0);
 puts("PASS USB_ERROR_STICKY");
 CK(!boot_and_sync());
 CK(esp016_maintenance_session_v0_watch(&sess,&diag,16000u)<0);
 puts("PASS TIMEOUT_15000MS_FAIL_CLOSED");
 CK(!boot_and_sync());
 CK(esp016_maintenance_session_v0_mem_begin(&sess,&diag,18u)==1);
 n=build_mem(0u);
 CK(esp016_maintenance_session_v0_mem_usb40(&sess,&port,&diag,20u,2u,wire,40u)<0);
 CK(sess.state==ESP016_SESSION_FAULT);
 puts("PASS USB_OUT_OF_SEQUENCE_DENIED");
 CK(!boot_and_sync());
 CK(esp016_maintenance_session_v0_mem_begin(&sess,&diag,18u)==1);
 n=build_mem(0u);
 tx_failure=1;
 CK(esp016_maintenance_session_v0_mem_usb40(&sess,&port,&diag,20u,sequence++,wire,40u)<0);
 CK(sess.state==ESP016_SESSION_FAULT);
 puts("PASS PARTIAL_UART_WRITE_FAILS_NO_RETRY");
 CK(!boot_and_sync());
 CK(esp016_maintenance_session_v0_mem_begin(&sess,&diag,18u)==1);
 n=build_mem(0u);
 tc_failure=1;
 for(uint16_t i=0u;i<n;i=(uint16_t)(i+40u)){
  uint8_t k=(uint8_t)((uint16_t)(n-i)<40u?(uint16_t)(n-i):40u);
  int rc=esp016_maintenance_session_v0_mem_usb40(
   &sess,&port,&diag,20u,sequence++,wire+i,k);
  if(rc<0)break;
 }
 CK(sess.state==ESP016_SESSION_FAULT);
 puts("PASS UART_TC_NOT_CONFIRMED_NO_ACK_ADMISSION");
 CK(!boot_and_sync());
 CK(esp016_maintenance_session_v0_mem_begin(&sess,&diag,18u)==1);
 n=build_mem(0u);
 for(uint16_t i=0u;i<n;i=(uint16_t)(i+40u)){
  uint8_t k=(uint8_t)((uint16_t)(n-i)<40u?(uint16_t)(n-i):40u);
  int rc=esp016_maintenance_session_v0_mem_usb40(
   &sess,&port,&diag,20u,sequence++,wire+i,k);
  CK(rc==(i+k==n?1:0));
 }
 n=ack(5u,1,reply);
 CK(esp016_maintenance_session_v0_rom_rx(&sess,&diag,21u,reply,(uint8_t)n)<0);
 puts("PASS WRONG_ESP_ROM_ACK_DENIED");
 CK(!into_preflight());
 ++diag.usb_resets;
 CK(esp016_maintenance_session_v0_app_preflight40(
    &sess,&diag,201u,sequence++,app,40u)<0);
 puts("PASS PRE_ERASE_USB_RESET_DENIED");
 CK(!into_preflight());CK(!all_preflight());CK(!flash_command(2u,0u));
 n=build_flash(3u,0u);
 CK(esp016_maintenance_session_v0_flash_usb40(
   &sess,&port,&diag,++tick,sequence,wire,40u)==0);
 CK(esp016_maintenance_session_v0_flash_usb40(
   &sess,&port,&diag,++tick,sequence,wire+40u,1u)<0);
 puts("PASS FLASH_FRAME_USB_REPLAY_DENIED");
 CK(!into_preflight());CK(!all_preflight());CK(!flash_command(2u,0u));
 uint8_t saved=app[123u];app[123u]^=1u;
 n=build_flash(3u,0u);app[123u]=saved;
 uint32_t sent=tx_bytes;
 for(uint16_t i=0u;i<n;i=(uint16_t)(i+40u)){
  uint8_t k=(uint8_t)((uint16_t)(n-i)<40u?(uint16_t)(n-i):40u);
  if(esp016_maintenance_session_v0_flash_usb40(
   &sess,&port,&diag,++tick,sequence++,wire+i,k)<0)break;
 }
 CK(sess.state==ESP016_SESSION_FAULT && tx_bytes==sent);
 puts("PASS CORRECT_XOR_WRONG_BLOCK_SHA128_NEVER_HITS_UART");
 return 0;
}
int main(int argc,char **argv)
{
 FILE *f;CK(argc==3);
 f=fopen(argv[1],"rb");CK(f!=0);
 CK(fread(stub,1,sizeof(stub),f)==sizeof(stub));
 CK(fgetc(f)==EOF&&fclose(f)==0);
 f=fopen(argv[2],"rb");CK(f!=0);
 CK(fread(app,1,sizeof(app),f)==sizeof(app));
 CK(fgetc(f)==EOF&&fclose(f)==0);
 CK(!all_good());
 puts("PASS FULL_SAME_SESSION_SYNC8_RAM_STUB_SHA_OHAI_APP_SHA_427_DATA_MD5");
 CK(!bad_cases());
 puts("ESP016_STM32_MAINTENANCE_TRANSPORT_NATIVE_MOCK=PASS_NO_DEVICE_IO");
 return 0;
}
