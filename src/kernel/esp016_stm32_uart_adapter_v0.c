/* ESP01-016 source-only STM32 USART2 transport adapter.
 * This module exposes real board registers and drivers ONLY through a
 * trusted local coordinator callback. The disarmed probe never calls port().
 * A separate owner admission + ESP power/GPIO qualification is required
 * before any physical image can connect this adapter to its USB parser.
 */
#include <stdint.h>
#include "kernel/esp016_stm32_uart_adapter_v0.h"
#include "drivers/usart2_node.h"
#include "drivers/usb_device.h"
#define UART_SR_TC (1u<<6)
#define UART_SR_TXE (1u<<7)
#define UART_SR_ERR 0x000Fu
#define UART_CR1_RXNEIE (1u<<5)
#define UART_CR1_READY ((1u<<13)|(1u<<3)|(1u<<2)|(1u<<5))
#ifndef DEUS_ESP016_UART_ADAPTER_HOST_MOCK
#define REG32(a) (*(volatile uint32_t *)(uintptr_t)(a))
static uint32_t read_sr(void){return REG32(0x40004400u);}
static uint32_t read_brr(void){return REG32(0x40004408u);}
static uint32_t read_cr1(void){return REG32(0x4000440Cu);}
#else
/* These are provided by the native mock only; do not compile mock flag
 * into the signed STM32 firmware, and never silently enable it. */
extern uint32_t esp016_adapter_mock_sr(void);
extern uint32_t esp016_adapter_mock_brr(void);
extern uint32_t esp016_adapter_mock_cr1(void);
static uint32_t read_sr(void){return esp016_adapter_mock_sr();}
static uint32_t read_brr(void){return esp016_adapter_mock_brr();}
static uint32_t read_cr1(void){return esp016_adapter_mock_cr1();}
#endif
static int deny(esp016_stm32_uart_adapter_v0_t *a)
{
 if(a!=(esp016_stm32_uart_adapter_v0_t *)0)a->faulted=1u;
 return 0;
}
void esp016_stm32_uart_adapter_v0_init(
 esp016_stm32_uart_adapter_v0_t *a)
{
 usart2_node_diagnostics_t d;
 if(a==(esp016_stm32_uart_adapter_v0_t *)0)return;
 usart2_node_diagnostics_get(&d);
 a->faulted=0u;
 a->rom_rx_armed_once=0u;a->sync_sent_once=0u;
 a->sync_rx_bytes_baseline=d.rx_bytes;
 a->tx_bytes_at_start=d.tx_bytes;
 a->rx_errors_at_start=d.errors;
 a->rx_dropped_at_start=d.dropped;
}
int esp016_stm32_uart_adapter_v0_preflight_disarmed(
 const esp016_stm32_uart_adapter_v0_t *a)
{
 const uint32_t base=(1u<<13)|(1u<<3)|(1u<<2);
 usart2_node_diagnostics_t d;
 if(a==(const esp016_stm32_uart_adapter_v0_t *)0 ||
    a->faulted!=0u || a->rom_rx_armed_once!=0u ||
    (read_brr()&0xFFFFu)!=ESP016_STM32_UART_115200_BRR ||
    (read_cr1()&(base|UART_CR1_RXNEIE))!=base ||
    (read_sr()&UART_SR_ERR)!=0u)return 0;
 usart2_node_diagnostics_get(&d);
 /* Abort admission when another session has a live ring or transmitted
  * bytes since adapter init. These are read-only counters. */
 if(d.depth!=0u || d.errors!=a->rx_errors_at_start ||
    d.dropped!=a->rx_dropped_at_start ||
    d.rx_bytes!=a->sync_rx_bytes_baseline ||
    d.tx_bytes!=a->tx_bytes_at_start)return 0;
 return 1;
}
static int valid_regs(esp016_stm32_uart_adapter_v0_t *a)
{
 if(a==(esp016_stm32_uart_adapter_v0_t *)0 ||
    a->faulted!=0u)return 0;
 /* 115200 baud, RXNEIE armed, UE|RE|TE and no stale frame errors. */
 if((read_brr()&0xFFFFu)!=ESP016_STM32_UART_115200_BRR ||
    (read_cr1()&UART_CR1_READY)!=UART_CR1_READY ||
    (read_sr()&UART_SR_ERR)!=0u)return deny(a);
 return 1;
}
static int valid_diagnostics(esp016_stm32_uart_adapter_v0_t *a)
{
 usart2_node_diagnostics_t d;
 if(a==(esp016_stm32_uart_adapter_v0_t *)0 ||
    a->faulted!=0u)return 0;
 usart2_node_diagnostics_get(&d);
 if(d.errors!=a->rx_errors_at_start ||
    d.dropped!=a->rx_dropped_at_start)return deny(a);
 return 1;
}
/* This is the missing handoff between ROM EN settle and first SYNC46:
 * existing DISARMED kernel_main calls usart2_node_rx_disarm(), while
 * sync46() requires RXNEIE already set. No other module owned the
 * arm-after-pad-proof transition. */
int esp016_stm32_uart_adapter_v0_arm_rom_rx_once(
 esp016_stm32_uart_adapter_v0_t *a)
{
 if(a==(esp016_stm32_uart_adapter_v0_t *)0)return 0;
 if(!esp016_stm32_uart_adapter_v0_preflight_disarmed(a))
    return deny(a);
 /* Existing task0 PRIMASK-protected helper atomically clears IRQ38
  * pending/SR/DR/ring and enables RXNEIE. No ROM/GPIO action here. */
 usart2_node_rx_arm();
 a->rom_rx_armed_once=1u;
 if(!valid_regs(a) || !valid_diagnostics(a))return deny(a);
 return 1;
}
void esp016_stm32_uart_adapter_v0_abort(
 esp016_stm32_uart_adapter_v0_t *a)
{
 if(a==(esp016_stm32_uart_adapter_v0_t *)0)return;
 /* UART belongs to this maintenance adapter only after the one-shot
  * prepare succeeded far enough to arm it. Avoid destroying an
  * unrelated NodeLink session on a pre-admission failure. */
 if(a->rom_rx_armed_once!=0u){
  usart2_node_rx_disarm();
  a->rom_rx_armed_once=0u;
 }
 a->faulted=1u;
}
static int wait_tc(esp016_stm32_uart_adapter_v0_t *a)
{
 uint32_t remain=ESP016_STM32_UART_TXE_TC_SPINS;
 if(!valid_regs(a)||!valid_diagnostics(a))return 0;
 while((read_sr()&(UART_SR_TC|UART_SR_TXE))!=
       (UART_SR_TC|UART_SR_TXE)){
  if((read_sr()&UART_SR_ERR)!=0u || remain==0u)return deny(a);
  --remain;
 }
 return valid_regs(a)&&valid_diagnostics(a);
}
static int send40(void *ctx,const uint8_t *b,uint8_t n)
{
 esp016_stm32_uart_adapter_v0_t *a=(esp016_stm32_uart_adapter_v0_t *)ctx;
 usart2_node_diagnostics_t before,after;
 if(a==(esp016_stm32_uart_adapter_v0_t *)0 ||
    b==(const uint8_t *)0 || n==0u || n>40u ||
    !valid_regs(a) || !valid_diagnostics(a))return deny(a);
 usart2_node_diagnostics_get(&before);
 if(usart2_node_write_frame(b,n)!=1)return deny(a);
 usart2_node_diagnostics_get(&after);
 if(after.tx_bytes-before.tx_bytes!=(uint32_t)n ||
    after.tx_frames-before.tx_frames!=1u ||
    after.errors!=before.errors ||
    after.dropped!=before.dropped)return deny(a);
 return 1; /* submitted to DR; caller still MUST wait TC */
}
static int sync46(void *ctx,const uint8_t *b,uint8_t n)
{
 esp016_stm32_uart_adapter_v0_t *a=(esp016_stm32_uart_adapter_v0_t *)ctx;
 usart2_node_diagnostics_t before,after;
 if(a==(esp016_stm32_uart_adapter_v0_t *)0 ||
    b==(const uint8_t *)0 || n!=46u ||
    !valid_regs(a) || !valid_diagnostics(a))return deny(a);
 usart2_node_diagnostics_get(&before);
 /* ISR might have accepted a partial ROM reply after task0 read an
  * apparently empty ring. Do not emit a second SYNC solely because
  * that ring snapshot was empty. Counters remain monotonic. */
 if(a->sync_sent_once!=0u &&
    before.rx_bytes!=a->sync_rx_bytes_baseline)return deny(a);
 if(usart2_node_write_rom_sync46(b,n)!=1)return deny(a);
 usart2_node_diagnostics_get(&after);
 if(after.tx_bytes-before.tx_bytes!=46u ||
    after.tx_frames-before.tx_frames!=1u ||
    after.errors!=before.errors ||
    after.dropped!=before.dropped ||
    !wait_tc(a))return deny(a);
 if(a->sync_sent_once==0u){
  a->sync_rx_bytes_baseline=before.rx_bytes;
  a->sync_sent_once=1u;
 }
 return 1; /* exact 46 DR bytes and TC, not ESP autobaud ACK */
}
static int check_tc(void *ctx)
{
 return wait_tc((esp016_stm32_uart_adapter_v0_t *)ctx);
}
esp016_session_uart_v0_t esp016_stm32_uart_adapter_v0_port(
 esp016_stm32_uart_adapter_v0_t *a)
{
 esp016_session_uart_v0_t p;
 p.ctx=a;p.sync46=sync46;p.send40=send40;p.tc=check_tc;
 return p;
}
int esp016_stm32_uart_adapter_v0_snapshot(
 const esp016_stm32_uart_adapter_v0_t *a,
 esp016_session_diag_v0_t *out)
{
 usart2_node_diagnostics_t d;
 if(a==(const esp016_stm32_uart_adapter_v0_t *)0 ||
    out==(esp016_session_diag_v0_t *)0 || a->faulted!=0u)return -1;
 usart2_node_diagnostics_get(&d);
 out->usb_resets=usb_device_diagnostics.bus_reset_count;
 out->usb_dropped=usb_device_diagnostics.management_rx_drop_count+
  usb_device_diagnostics.management_tx_drop_count;
 out->usb_errors=usb_device_diagnostics.error_count+
  usb_device_diagnostics.pma_overrun_count;
 out->uart_dropped=d.dropped;
 out->uart_errors=d.errors;
 return 1;
}
int esp016_stm32_uart_adapter_v0_read(
 esp016_stm32_uart_adapter_v0_t *a,uint8_t out[40])
{
 usart2_node_sample_t sample;
 uint8_t i;
 int r;
 if(a==(esp016_stm32_uart_adapter_v0_t *)0 ||
    out==(uint8_t *)0 || !valid_regs(a) || !valid_diagnostics(a))
    return deny(a)?0:-1;
 for(i=0u;i<ESP016_STM32_UART_MAX_RX_SPAN;i++){
  r=usart2_node_try_read(&sample);
  if(r<0)return deny(a)?0:-1;
  if(r==0)break;
  out[i]=sample.byte;
 }
 if(!valid_diagnostics(a))return -1;
 return (int)i;
}
