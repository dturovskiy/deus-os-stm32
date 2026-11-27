/* ESP01-016 dedicated Cortex-M3 USB40 maintenance kernel.
 * SOURCE-ONLY, NOT FOR SIGNING OR INSTALL. This runtime is distinct from
 * the historical PING/STATUS-only probe and from signed normal24.
 * All six physical board qualifiers and owner-intent source remain fixed
 * DENY. Thus no ESP GPIO/ROM/Flash action can start with actual sources.
 */
#include <stdint.h>
#include "drivers/stm32f103_clock.h"
#include "drivers/usart2_node.h"
#include "drivers/usb_device.h"
#include "kernel/esp016_maintenance_runtime_v0.h"

#ifndef DEUS_ESP016_MAINT_KERNEL_HOST_MOCK
#define MMIO32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define SYST_CSR MMIO32(0xE000E010u)
#define SYST_RVR MMIO32(0xE000E014u)
#define SYST_CVR MMIO32(0xE000E018u)
#define SCB_SHPR3 MMIO32(0xE000ED20u)
static volatile uint32_t esp016_ms_ticks;
static esp016_maintenance_runtime_v0_t owner_runtime;

void SysTick_Handler(void)
{
 ++esp016_ms_ticks; /* 32-bit atomic on Cortex-M3; wrap-safe time model */
}
void USART2_IRQHandler(void)
{
 /* The adapter owns RXNEIE only AFTER pad proof; otherwise disarmed. */
 (void)usart2_node_irq_service(esp016_ms_ticks);
}
void USART1_IRQHandler(void) { /* never a maintenance port */ }
void PendSV_Handler(void) { /* no scheduler or task switching */ }
void SVC_Handler(void) { /* no supervisor command interface */ }
void fault_capture(const uint32_t *stack,uint32_t exc_return,
                   uint32_t exception_number)
{
 (void)stack;(void)exc_return;(void)exception_number;
 __asm volatile("cpsid i" ::: "memory");
 for(;;)__asm volatile("wfi");
}
void kernel_main(void)
{
 uint32_t clock=stm32f103_clock_init_72mhz();
 if(clock!=72000000u)for(;;)__asm volatile("nop");
 usart2_node_init();
 usart2_node_rx_disarm();
 if(usb_device_init(clock)==0)for(;;)__asm volatile("nop");
 esp016_maintenance_runtime_v0_init(&owner_runtime);
 esp016_ms_ticks=0u;
 /* 72 MHz CPU clock => 1-ms tick. SysTick below USB/USART priority0x80
  * to avoid priority-0 SysTick preempting IRQ20/IRQ38. */
 SCB_SHPR3=(SCB_SHPR3&~(0xFFu<<24))|(0xE0u<<24);
 SYST_RVR=71999u;
 SYST_CVR=0u;
 SYST_CSR=7u;
 __asm volatile("cpsie i" ::: "memory");
 for(;;){
  /* In production current intent DENY => idle with RXNEIE off.
   * Untrusted early USB bytes latch a terminal fault, not ROM action. */
  (void)esp016_maintenance_runtime_v0_service(
      &owner_runtime,esp016_ms_ticks);
  __asm volatile("nop");
 }
}
#endif /* DEUS_ESP016_MAINT_KERNEL_HOST_MOCK */
