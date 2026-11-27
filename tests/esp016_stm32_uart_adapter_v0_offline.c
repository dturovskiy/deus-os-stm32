/* Genuine host-native test of STM32 USART2 maintenance adapter
 * with unchanged production public driver API and modeled USART2 regs.
 * Mock stubs are never compiled into the ARM firmware.
 */
#include "kernel/esp016_stm32_uart_adapter_v0.h"
#include "drivers/usart2_node.h"
#include "drivers/usb_device.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CK(x) do{if(!(x)){fprintf(stderr,"ESP016_UART_ADAPTER_FAIL_LINE_%d %s\n",__LINE__,#x);return 2;}}while(0)
volatile usb_device_diagnostics_t usb_device_diagnostics;
static usart2_node_diagnostics_t d;
static uint32_t sr,brr,cr1,reads,arm_calls,disarm_calls;
static uint8_t arm_fails;
static uint8_t q[75],last[48];
static unsigned head,tail,write_calls,sync_calls;
static uint8_t fail_write,partial_write,fail_sync,loss,tc_after;
uint32_t esp016_adapter_mock_sr(void){
 ++reads;
 if(tc_after && reads>tc_after)sr|=(1u<<6)|(1u<<7);
 return sr;
}
uint32_t esp016_adapter_mock_brr(void){return brr;}
uint32_t esp016_adapter_mock_cr1(void){return cr1;}
void usart2_node_diagnostics_get(usart2_node_diagnostics_t *o){*o=d;}
void usart2_node_rx_arm(void){
 ++arm_calls;
 /* Mimic the production PRIMASK + USART_SR/DR + NVIC IRQ38 + ring reset. */
 head=tail=0u;sr&=~0xFu;
 if(!arm_fails)cr1|=1u<<5;
}
void usart2_node_rx_disarm(void){
 ++disarm_calls;
 cr1&=~(1u<<5);
 head=tail=0u;sr&=~0xFu;
}
int usart2_node_write_frame(const uint8_t *p,uint32_t n)
{
 if(n>40u||n==0u||!p)return 0;
 ++write_calls;
 memcpy(last,p,n);
 if(partial_write){++d.tx_bytes;return 0;}
 if(fail_write)return 0;
 d.tx_bytes+=n;++d.tx_frames;return 1;
}
int usart2_node_write_rom_sync46(const uint8_t *p,uint32_t n)
{
 if(n!=46u||!p)return 0;
 ++sync_calls;
 if(fail_sync)return 0;
 memcpy(last,p,46u);
 d.tx_bytes+=n;++d.tx_frames;return 1;
}
int usart2_node_try_read(usart2_node_sample_t *s)
{
 if(loss){++d.dropped;return -1;}
 if(head==tail)return 0;
 s->byte=q[head++];s->arrival_ms_low=(uint16_t)head;
 ++d.rx_bytes;
 return 1;
}
static void reset(void){
 memset((void *)&usb_device_diagnostics,0,sizeof(usb_device_diagnostics));
 memset(&d,0,sizeof(d));memset(q,0,sizeof(q));memset(last,0,sizeof(last));
 head=tail=write_calls=sync_calls=0;fail_write=partial_write=fail_sync=loss=tc_after=0;
 sr=(1u<<6)|(1u<<7);brr=0x139u;cr1=(1u<<13)|(1u<<3)|(1u<<2)|(1u<<5);
 reads=0;arm_calls=0u;disarm_calls=0u;arm_fails=0u;
}
static void format_sync(uint8_t p[46]){
 memset(p,0,46u);
 p[0]=p[45]=0xC0u;p[2]=0x08u;p[3]=0x24u;
 p[9]=p[10]=0x07u;p[11]=0x12u;p[12]=0x20u;
 memset(p+13,0x55,32u);
}
static int pass(void)
{
 esp016_stm32_uart_adapter_v0_t a;
 esp016_session_diag_v0_t snap;
 uint8_t sync[46],stream[40],got[40];
 reset();format_sync(sync);
 for(unsigned i=0;i<40;i++)stream[i]=(uint8_t)i;
 esp016_stm32_uart_adapter_v0_init(&a);
 esp016_session_uart_v0_t port=esp016_stm32_uart_adapter_v0_port(&a);
 CK(a.faulted==0 && port.ctx==&a);
 CK(port.sync46(port.ctx,sync,46u)==1);
 CK(d.tx_bytes==46u && d.tx_frames==1u && sync_calls==1);
 CK(memcmp(sync,last,46u)==0);
 CK(port.send40(port.ctx,stream,40u)==1);
 CK(d.tx_bytes==86u && d.tx_frames==2u && write_calls==1);
 CK(port.tc(port.ctx)==1);
 CK(esp016_stm32_uart_adapter_v0_snapshot(&a,&snap)==1);
 CK(snap.usb_resets==0 && snap.uart_dropped==0 && snap.uart_errors==0);
 usb_device_diagnostics.bus_reset_count=7u;
 usb_device_diagnostics.management_rx_drop_count=3u;
 usb_device_diagnostics.management_tx_drop_count=2u;
 usb_device_diagnostics.error_count=11u;
 usb_device_diagnostics.pma_overrun_count=13u;
 CK(esp016_stm32_uart_adapter_v0_snapshot(&a,&snap)==1);
 CK(snap.usb_resets==7 && snap.usb_dropped==5 && snap.usb_errors==24);
 for(unsigned i=0;i<55;i++)q[tail++]=(uint8_t)(i+1u);
 CK(esp016_stm32_uart_adapter_v0_read(&a,got)==40);
 for(unsigned i=0;i<40;i++)CK(got[i]==(uint8_t)(i+1u));
 CK(esp016_stm32_uart_adapter_v0_read(&a,got)==15);
 CK(esp016_stm32_uart_adapter_v0_read(&a,got)==0);
 puts("PASS EXACT_46B_SYNC_REAL_DRIVER_API_40B_TX_TC_DIAG_RX40_DRAIN");
 return 0;
}
static int check_late_uart_rx_never_retries_sync(void)
{
 esp016_stm32_uart_adapter_v0_t a;
 esp016_session_uart_v0_t p;
 uint8_t sync[46];
 format_sync(sync);
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 CK(p.sync46(p.ctx,sync,46u)==1);
 CK(a.sync_sent_once==1u && sync_calls==1u);
 /* No ROM ACK: same-boot second SYNC is allowed, as on real normal23. */
 CK(p.sync46(p.ctx,sync,46u)==1 && sync_calls==2u);
 puts("PASS SECOND_SYNC_AFTER_VERIFIED_COMPLETE_SILENCE");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 CK(p.sync46(p.ctx,sync,46u)==1);
 ++d.rx_bytes; /* ISR accepted a late byte even if task read zero */
 CK(p.sync46(p.ctx,sync,46u)==0);
 CK(sync_calls==1u && a.faulted==1u);
 puts("PASS_LATE_UART_ISR_RX_PREVENTS_SECOND_SYNC_TX");
 return 0;
}
static int check_uart_preflight_before_gpio(void)
{
 esp016_stm32_uart_adapter_v0_t a;
 reset();cr1&=~(1u<<5);
 esp016_stm32_uart_adapter_v0_init(&a);
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==1);
 CK(arm_calls==0u && disarm_calls==0u);
 cr1|=(1u<<5);
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==0);
 CK(a.faulted==0u && disarm_calls==0u);
 cr1&=~(1u<<5);
 brr=0x1E1u;
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==0);
 brr=0x139u;
 sr|=8u;
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==0);
 sr&=~8u;
 ++d.tx_bytes;
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==0);
 --d.tx_bytes;
 d.depth=1u;
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==0);
 d.depth=0u;
 ++d.rx_bytes;
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==0);
 --d.rx_bytes;
 CK(esp016_stm32_uart_adapter_v0_preflight_disarmed(&a)==1);
 CK(a.faulted==0u && arm_calls==0u && disarm_calls==0u);
 puts("PASS_READONLY_UART_PREFLIGHT_DENIES_NODELINK_RX_BAUD_ERRORS_TX_STALE_RING");
 return 0;
}
static int check_rom_rx_arm_once(void)
{
 esp016_stm32_uart_adapter_v0_t a;
 esp016_session_uart_v0_t p;
 uint8_t sync[46];
 format_sync(sync);
 reset();cr1&=~(1u<<5);q[tail++]=0x55u;
 esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==1);
 CK(a.rom_rx_armed_once==1u && arm_calls==1u);
 CK((cr1&(1u<<5))!=0u && head==tail);
 CK(p.sync46(p.ctx,sync,46u)==1 && sync_calls==1u);
 /* A second gate call must not clear a legitimate pending ROM response. */
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==0);
 CK(a.faulted==1u && arm_calls==1u);
 puts("PASS AFTER_ROM_PAD_RXNEIE_ARM_ONCE_BEFORE_FIRST_SYNC");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==0);
 CK(a.faulted && arm_calls==0u);
 puts("PASS PREARMED_USART2_DENIED_BEFORE_RING_CLEAR");
 reset();cr1&=~(1u<<5);
 esp016_stm32_uart_adapter_v0_init(&a);brr=0x1E1u;
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==0);
 CK(a.faulted && arm_calls==0u);
 puts("PASS WRONG_BAUD_DENIED_NO_ROM_TX");
 reset();cr1&=~(1u<<5);
 esp016_stm32_uart_adapter_v0_init(&a);++d.errors;
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==0);
 CK(a.faulted && arm_calls==0u);
 puts("PASS DIAG_DRIFT_DENIED_BEFORE_ARM");
 reset();cr1&=~(1u<<5);
 esp016_stm32_uart_adapter_v0_init(&a);arm_fails=1u;
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==0);
 CK(a.faulted && arm_calls==1u);
 puts("PASS RXNEIE_READBACK_FAILURE_LATCHED");
 /* On a failed RXNEIE readback, the hardware arm was attempted; only
  * this local adapter is permitted to disarm, then remain sticky. */
 esp016_stm32_uart_adapter_v0_abort(&a);
 CK(disarm_calls==1u && arm_calls==1u && a.faulted);
 reset();cr1&=~(1u<<5);
 esp016_stm32_uart_adapter_v0_init(&a);
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==1);
 CK(arm_calls==1u && disarm_calls==0u && (cr1&(1u<<5))!=0u);
 esp016_stm32_uart_adapter_v0_abort(&a);
 CK(disarm_calls==1u && (cr1&(1u<<5))==0u && a.faulted);
 esp016_stm32_uart_adapter_v0_abort(&a);
 CK(disarm_calls==1u);
 CK(esp016_stm32_uart_adapter_v0_arm_rom_rx_once(&a)==0 &&
    arm_calls==1u && disarm_calls==1u);
 puts("PASS OWNER_RX_ARM_ABORT_DISARMS_ONCE_AND_CANNOT_REARM");
 reset(); /* previously active NodeLink RX is NOT our ownership */
 esp016_stm32_uart_adapter_v0_init(&a);
 esp016_stm32_uart_adapter_v0_abort(&a);
 CK(disarm_calls==0u && (cr1&(1u<<5))!=0u);
 puts("PASS UNOWNED_NODELINK_RX_NOT_DISARMED_BY_DENIED_ROM");
 return 0;
}
static int bad(void)
{
 esp016_stm32_uart_adapter_v0_t a;uint8_t sync[46],dat[40],got[40];
 reset();format_sync(sync);memset(dat,0xAA,sizeof(dat));
 esp016_stm32_uart_adapter_v0_init(&a);
 esp016_session_uart_v0_t p=esp016_stm32_uart_adapter_v0_port(&a);
 CK(p.sync46(p.ctx,sync,45u)==0 && a.faulted==1 && sync_calls==0);
 CK(p.send40(p.ctx,dat,40u)==0 && write_calls==0);
 puts("PASS INVALID_SYNC_SIZE_STICKY");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 brr=0x1E1u;
 CK(p.sync46(p.ctx,sync,46u)==0 && sync_calls==0 && a.faulted);
 puts("PASS BAD_USART2_BRR_DENIED_PRE_TX");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 cr1&=~(1u<<5);
 CK(p.send40(p.ctx,dat,40u)==0 && write_calls==0 && a.faulted);
 puts("PASS RXNEIE_DISARMED_DENIED_PRE_TX");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 fail_write=1;
 CK(p.send40(p.ctx,dat,40u)==0 && a.faulted);
 CK(p.send40(p.ctx,dat,40u)==0 && write_calls==1);
 puts("PASS WRITE_REJECT_LATCHES_NO_RETRY");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 partial_write=1;
 CK(p.send40(p.ctx,dat,40u)==0 && d.tx_bytes==1u && a.faulted);
 puts("PASS PARTIAL_DRIVER_TX_STICKY");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 sr=(1u<<7);reads=0;
 CK(p.tc(p.ctx)==0 && reads>10000u && a.faulted);
 puts("PASS TXE_SET_TC_MISSING_BOUND_TIMEOUT");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 sr=(1u<<7);reads=0;tc_after=13u;
 CK(p.tc(p.ctx)==1 && reads>13u && !a.faulted);
 puts("PASS DELAYED_TC_ACCEPTED");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 p=esp016_stm32_uart_adapter_v0_port(&a);
 ++d.errors;
 CK(p.send40(p.ctx,dat,40u)==0 && a.faulted && write_calls==0);
 puts("PASS ISR_UART_ERRORS_DENIED_BEFORE_WRITE");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 ++d.dropped;
 CK(esp016_stm32_uart_adapter_v0_read(&a,got)==-1 && a.faulted);
 puts("PASS_ISR_RING_DROP_DENIED");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 loss=1;
 CK(esp016_stm32_uart_adapter_v0_read(&a,got)==-1 && a.faulted);
 puts("PASS_RING_READ_LOSS_STICKY");
 reset();esp016_stm32_uart_adapter_v0_init(&a);
 sr|=0x0008u;
 CK(p.send40(p.ctx,dat,40u)==0); /* stale pointer p.ctx still &a */
 CK(a.faulted);
 puts("PASS_USART_HW_ORE_PRE_TX");
 return 0;
}
int main(void){CK(!pass());CK(!bad());
 CK(!check_rom_rx_arm_once());CK(!check_late_uart_rx_never_retries_sync());
 CK(!check_uart_preflight_before_gpio());
 puts("ESP016_STM32_UART_ADAPTER_MOCK_O0_OS_UBSAN=PASS_NO_DEVICE");
 return 0;}
