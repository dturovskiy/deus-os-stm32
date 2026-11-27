/* Test-only native C bridge. No MMIO, USB devices, or production admission.
 * C# uses the actual raw USB40 codec; only UART and local test proof are mocked.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/esp016_usb40_ingress_v0.h"
typedef struct {
 esp016_usb40_ingress_v0_t g;
 esp016_maintenance_session_v0_t s;
 esp016_session_diag_v0_t diag;
 uint8_t text[7808],data[904],app[441360],md5[16];
 uint8_t wire[8192],rx[128];
 unsigned wire_n,rx_n,tick,sync,mem,flash,blocks,requests,uart_writes,
          uart_bytes,statuses,preflight,rx_frames,flash_bytes,mode,failed;
} fixture_t;
static unsigned le32(const uint8_t *b)
{return (unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);}
static int err(fixture_t *f)
{f->failed=1u;esp016_usb40_ingress_v0_abort(&f->g);return -1;}
static int owner(void *p){return p!=NULL?1:0;}
static int append_reply(fixture_t *f,const uint8_t *b,unsigned n)
{
 if(f->rx_n+2u*n+2u>sizeof(f->rx))return 0;
 f->rx[f->rx_n++]=0xc0u;
 for(unsigned i=0;i<n;i++){
  if(b[i]==0xc0u||b[i]==0xdbu){
   f->rx[f->rx_n++]=0xdbu;f->rx[f->rx_n++]=b[i]==0xc0u?0xdcu:0xddu;
  }else f->rx[f->rx_n++]=b[i];
 }
 f->rx[f->rx_n++]=0xc0u;f->rx_frames++;return 1;
}
static int sync46(void *p,const uint8_t *b,uint8_t n)
{
 fixture_t *f=p;
 if(n!=46u||f->sync!=0u||f->rx_n!=0u)return 0;
 for(unsigned i=0;i<n;i++){
  uint8_t v=0;
  if(i==0u||i==45u)v=0xc0u;
  else if(i==2u)v=8u;
  else if(i==3u)v=36u;
  else if(i==9u||i==10u)v=7u;
  else if(i==11u)v=0x12u;
  else if(i==12u)v=0x20u;
  else if(i>=13u&&i<=44u)v=0x55u;
  if(b[i]!=v)return 0;
 }
 const uint8_t ack[10]={1u,8u,2u};
 for(unsigned i=0;i<8u;i++)if(!append_reply(f,ack,10u))return 0;
 f->sync++;return 1;
}
static int send40(void *p,const uint8_t *b,uint8_t n)
{
 fixture_t *f=p;
 if(n==0u||n>40u||f->wire_n+n>sizeof(f->wire)||f->rx_n)return 0;
 memcpy(f->wire+f->wire_n,b,n);f->wire_n+=n;f->uart_writes++;f->uart_bytes+=n;
 return 1;
}
static unsigned decode(fixture_t *f,uint8_t *raw)
{
 unsigned k=0;
 if(f->wire_n<2u||f->wire[0]!=0xc0u||f->wire[f->wire_n-1u]!=0xc0u)return 0;
 for(unsigned i=1;i+1u<f->wire_n;i++){
  uint8_t b=f->wire[i];
  if(b==0xc0u)return 0;
  if(b==0xdbu){
   if(++i+1u>=f->wire_n)return 0;
   b=f->wire[i];if(b==0xdcu)b=0xc0u;else if(b==0xddu)b=0xdbu;else return 0;
  }
  if(k>=4096u)return 0;
  raw[k++]=b;
 }
 return k;
}
static int tc(void *p)
{
 fixture_t *f=p;
 uint8_t raw[4096],reply[26]={1u,0u,2u};
 unsigned n=decode(f,raw),op,body,xor=0xefu;
 if(n<8u||raw[0]!=0u||f->rx_n)return 0;
 op=raw[1];body=(unsigned)raw[2]|((unsigned)raw[3]<<8);
 if(body+8u!=n)return 0;
 reply[1]=(uint8_t)op;
 if(f->mem<7u){
  unsigned step=f->mem;
  if(step==0u||step==4u){
   if(op!=5u||body!=16u||le32(raw+8)!=(step==0u?7808u:904u)||
      le32(raw+12)!=(step==0u?3u:1u)||le32(raw+16)!=3072u||
      le32(raw+20)!=(step==0u?0x4010d000u:0x3fffaca8u)||le32(raw+4))return 0;
  }else if(step==6u){
   if(op!=6u||body!=8u||le32(raw+8)||le32(raw+12)!=0x4010d004u||le32(raw+4))return 0;
  }else{
   unsigned off=step==5u?0u:(step-1u)*3072u;
   unsigned size=step==5u?904u:step==3u?1664u:3072u;
   if(op!=7u||body!=16u+size||le32(raw+8)!=size||
      le32(raw+12)!=(step==5u?0u:step-1u)||le32(raw+16)||le32(raw+20)||
      memcmp(raw+24,(step==5u?f->data:f->text)+off,size))return 0;
   for(unsigned i=0;i<size;i++)xor^=raw[24u+i];
   if(le32(raw+4)!=xor)return 0;
  }
  if(!append_reply(f,reply,10u))return 0;
  if(step==6u){
   const uint8_t ohai[4]={'O','H','A','I'};
   if(!append_reply(f,ohai,4u))return 0;
  }
  f->mem++;
 }else{
  unsigned step=f->flash;
  if(step==0u){
   if(op!=2u||body!=16u||le32(raw+8)!=441360u||le32(raw+12)!=432u||
      le32(raw+16)!=1024u||le32(raw+20)!=0x10000u||le32(raw+4))return 0;
  }else if(step<=432u){
   unsigned block=step-1u,off=block*1024u,size=block==431u?16u:1024u;
   if(op!=3u||body!=1040u||le32(raw+8)!=1024u||le32(raw+12)!=block||
      le32(raw+16)||le32(raw+20)||memcmp(raw+24,f->app+off,size))return 0;
   for(unsigned i=size;i<1024u;i++)if(raw[24u+i]!=0xffu)return 0;
   for(unsigned i=0;i<1024u;i++)xor^=raw[24u+i];
   if(le32(raw+4)!=xor)return 0;
   f->blocks++;f->flash_bytes+=size;
  }else if(step==433u){
   if(op!=4u||body!=4u||le32(raw+8)!=1u||le32(raw+4))return 0;
  }else if(step==434u){
   if(op!=0x13u||body!=16u||le32(raw+8)!=0x10000u||
      le32(raw+12)!=441360u||le32(raw+16)||le32(raw+20)||le32(raw+4))return 0;
   reply[2]=18u;memcpy(reply+8,f->md5,16u);
   if(f->mode==1u)reply[8]^=1u;
  }else return 0;
  if(!append_reply(f,reply,op==0x13u?26u:10u))return 0;
  f->flash++;
 }
 f->wire_n=0u;return 1;
}
void *esp016_test_create(const uint8_t *text,const uint8_t *data,
 const uint8_t *app,const uint8_t *md5,unsigned mode)
{
 fixture_t *f=calloc(1,sizeof(*f));
 if(!f)return NULL;
 memcpy(f->text,text,sizeof(f->text));memcpy(f->data,data,sizeof(f->data));
 memcpy(f->app,app,sizeof(f->app));memcpy(f->md5,md5,16u);f->mode=mode;
 esp016_usb40_ingress_v0_init(&f->g,&f->s);
 esp016_usb40_local_proof_v0_t proof={f,owner};
 esp016_session_uart_v0_t uart={f,sync46,send40,tc};
 if(esp016_usb40_ingress_v0_local_open(&f->g,&proof,&uart,&f->diag,0x1632u,++f->tick)!=1){
  free(f);return NULL;
 }
 return f;
}
/* Exact C-generated reply copied before mock UART arrival; STATUS sees
 * pending phase once. Only after the status reply is queued, mock UART
 * bytes reach actual production RX gates in bounded fragments. */
int esp016_test_request(void *ptr,const uint8_t *b,unsigned n,uint8_t *out)
{
 fixture_t *f=ptr;const uint8_t *reply=NULL;uint8_t len=0;
 if(!f||!b||!out||n<12u||n>52u||f->failed)return -1;
 f->requests++;
 for(unsigned i=0;i<n;){
  unsigned k=n-i>40u?40u:n-i;
  int r=esp016_usb40_ingress_v0_feed(&f->g,&f->diag,++f->tick,b+i,(uint8_t)k);
  i+=k;if(r!=(i==n?1:0))return err(f);
 }
 if(esp016_usb40_ingress_v0_reply(&f->g,&reply,&len)!=1||len!=14u)return err(f);
 memcpy(out,reply,len);
 if(esp016_usb40_ingress_v0_reply_queued(&f->g)!=1)return err(f);
 if(b[3]==ESP016_USB40_OP_APP_PREFLIGHT)f->preflight+=b[6];
 if(b[3]==ESP016_USB40_OP_STATUS){
  f->statuses++;
  for(unsigned i=0;i<f->rx_n;){
   unsigned k=f->rx_n-i>17u?17u:f->rx_n-i;
   if(esp016_usb40_ingress_v0_uart_rx(&f->g,&f->diag,++f->tick,
        f->rx+i,(uint8_t)k)!=1)return err(f);
   i+=k;
  }
  f->rx_n=0u;
 }
 return 14;
}
unsigned esp016_test_metric(void *ptr,unsigned key)
{
 fixture_t *f=ptr;
 switch(key){
 case 0:return f->s.state;case 1:return f->g.state;case 2:return f->mem;
 case 3:return f->flash;case 4:return f->blocks;case 5:return f->preflight;
 case 6:return f->requests;case 7:return f->statuses;case 8:return f->uart_writes;
 case 9:return f->uart_bytes;case 10:return f->rx_frames;case 11:return f->flash_bytes;
 case 12:return f->s.rom_tx.sha_verified;case 13:return f->s.flash.block;
 case 14:return f->sync;case 15:return f->g.expected_host_sequence;
 default:return 0xffffffffu;
 }
}
void esp016_test_destroy(void *ptr){free(ptr);}
