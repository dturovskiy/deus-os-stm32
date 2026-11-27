/* Offline tests: normal23 successfully ACKed second exact SYNC46.
 * REAL production maintenance session/ROM gate, mocked UART callbacks.
 * No actual STM32, ESP, GPIO, USB, Flash or RF.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kernel/esp016_maintenance_session_v0.h"
#define CK(x) do{if(!(x)){fprintf(stderr,"SYNC_TRAIN_TEST_FAIL line=%d %s\n",__LINE__,#x);return 2;}}while(0)
static esp016_maintenance_session_v0_t s;
static esp016_session_diag_v0_t d;
static uint32_t syncs;
static uint32_t tx_failure_after;
static uint8_t last_sync[46];
static int io_sync(void *ctx,const uint8_t *wire,uint8_t n)
{
 unsigned i;
 (void)ctx;
 if(!wire||n!=46u||wire[0]!=0xC0u||wire[45]!=0xC0u||
    wire[2]!=0x08u||wire[3]!=0x24u||
    wire[9]!=0x07u||wire[10]!=0x07u||
    wire[11]!=0x12u||wire[12]!=0x20u)return 0;
 for(i=13u;i<=44u;i++)if(wire[i]!=0x55u)return 0;
 if(syncs!=0u && memcmp(wire,last_sync,46)!=0)return 0;
 memcpy(last_sync,wire,46);
 ++syncs;
 if(tx_failure_after!=0u && syncs>=tx_failure_after)return 0;
 return 1;
}
static int io_tx(void *ctx,const uint8_t *p,uint8_t n)
{(void)ctx;(void)p;(void)n;return 0;}
static int io_tc(void *ctx){(void)ctx;return 1;}
static const esp016_session_uart_v0_t uart={0,io_sync,io_tx,io_tc};
static void fresh(void)
{
 memset(&d,0,sizeof(d));memset(last_sync,0,sizeof(last_sync));
 syncs=0u;tx_failure_after=0u;
 esp016_maintenance_session_v0_init(&s);
}
static int begin(uint32_t tick)
{
 CK(esp016_maintenance_session_v0_begin(&s,&uart,&d,tick)==1);
 CK(syncs==1u&&s.sync_attempts==1u&&s.sync_any_rx==0u);
 return 0;
}
static int success_after_second(void)
{
 const uint8_t reply[12]={
  0xC0u,1u,8u,2u,0u,0u,0u,0u,0u,0u,0u,0xC0u};
 unsigned i;
 fresh();CK(!begin(100u));
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,249u)==0);
 CK(syncs==1u);
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,250u)==1);
 CK(syncs==2u&&s.sync_attempts==2u);
 for(i=0u;i<8u;i++)
  CK(esp016_maintenance_session_v0_rom_rx(&s,&d,251u+i,reply,12u)==1);
 CK(s.state==ESP016_SESSION_MEM_READY&&s.rom_rx.sync_replies==8u);
 CK(s.sync_any_rx==1u && syncs==2u);
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,1000u)==0);
 CK(syncs==2u);
 puts("PASS REAL_NORMAL23_FIRST_SILENT_SECOND_SYNC8_ACK_96B");
 return 0;
}
static int max_five(void)
{
 uint32_t i;
 fresh();CK(!begin(1u));
 for(i=1u;i<5u;i++){
  CK(esp016_maintenance_session_v0_retry_silent_sync(
    &s,&uart,&d,1u+i*150u)==1);
  CK(syncs==i+1u);
 }
 CK(s.sync_attempts==5u&&syncs==5u);
 CK(esp016_maintenance_session_v0_retry_silent_sync(
    &s,&uart,&d,750u)==0);
 CK(esp016_maintenance_session_v0_retry_silent_sync(
    &s,&uart,&d,751u)<0);
 CK(s.state==ESP016_SESSION_FAULT && syncs==5u);
 CK(esp016_maintenance_session_v0_retry_silent_sync(
    &s,&uart,&d,2000u)<0 && syncs==5u);
 puts("PASS EXACT_FIVE_MAX_NO_SIXTH_STICKY_FAILURE");
 return 0;
}
static int no_retries_after_any_rx(void)
{
 const uint8_t partial=0xC0u;
 fresh();CK(!begin(0u));
 CK(esp016_maintenance_session_v0_rom_rx(&s,&d,1u,&partial,1u)==1);
 CK(s.sync_any_rx==1u);
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,150u)==0);
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,1000u)==0);
 CK(syncs==1u);
 CK(esp016_maintenance_session_v0_watch(&s,&d,16002u)<0);
 CK(s.state==ESP016_SESSION_FAULT);
 puts("PASS ONE_PARTIAL_UART_BYTE_PREVENTS_ALL_SYNC_RETRY");
 return 0;
}
static int fault_and_wrap(void)
{
 fresh();CK(!begin(0u));
 ++d.uart_errors;
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,200u)<0);
 CK(syncs==1u && s.state==ESP016_SESSION_FAULT);
 fresh();CK(!begin(0u));
 ++d.usb_resets;
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,200u)<0);
 CK(syncs==1u);
 fresh();CK(!begin(0u));
 tx_failure_after=2u;
 CK(esp016_maintenance_session_v0_retry_silent_sync(&s,&uart,&d,150u)<0);
 CK(syncs==2u&&s.state==ESP016_SESSION_FAULT);
 fresh();CK(!begin(0xFFFFFFF0u));
 CK(esp016_maintenance_session_v0_retry_silent_sync(
     &s,&uart,&d,0x00000084u)==0);
 CK(esp016_maintenance_session_v0_retry_silent_sync(
     &s,&uart,&d,0x00000086u)==1);
 CK(syncs==2u);
 puts("PASS DIAG_DRIFT_FAILED_PARTIAL_TX_U32_WRAP");
 return 0;
}
int main(void)
{
 CK(!success_after_second());
 CK(!max_five());
 CK(!no_retries_after_any_rx());
 CK(!fault_and_wrap());
 puts("ESP016_MAINT_SYNC_TRAIN_NATIVE=PASS_NO_DEVICE");
 return 0;
}
