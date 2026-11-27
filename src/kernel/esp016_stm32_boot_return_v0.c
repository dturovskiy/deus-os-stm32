/* ESP01-016 maintenance bootloader escape using exact normal24 backup
 * token. UNCONNECTED SOURCE ONLY: not called by DISARMED USB parser.
 * The only hardware mutation is execute(), which is nonreturning in STM32
 * and requires a separately qualified physical owner's explicit GO.
 */
#include <stdint.h>
#include "kernel/esp016_stm32_boot_return_v0.h"
#define BRET_TOKEN1 0xD35Au
#define BRET_TOKEN2 0x2CA5u
static int deny(esp016_stm32_boot_return_v0_t *r)
{
 if(r!=(esp016_stm32_boot_return_v0_t *)0)
  r->state=ESP016_BOOT_RETURN_FAULT;
 return -1;
}
void esp016_stm32_boot_return_v0_init(
 esp016_stm32_boot_return_v0_t *r)
{
 if(r==(esp016_stm32_boot_return_v0_t *)0)return;
 r->state=ESP016_BOOT_RETURN_IDLE;
 r->request_nonce=0u;r->baseline_tx_packets=0u;r->accepted_at_ms=0u;
}
int esp016_stm32_boot_return_v0_prepare(
 esp016_stm32_boot_return_v0_t *r,
 uint8_t owner,uint8_t en_held,uint8_t configured,uint16_t nonce,
 uint32_t tx_count,uint32_t now_ms)
{
 if(r==(esp016_stm32_boot_return_v0_t *)0)return -1;
 if(r->state!=ESP016_BOOT_RETURN_IDLE || owner!=1u ||
    en_held!=1u || configured!=1u || nonce==0u)return deny(r);
 r->baseline_tx_packets=tx_count;r->accepted_at_ms=now_ms;
 r->request_nonce=nonce;r->state=ESP016_BOOT_RETURN_WAIT_REPLY;
 return 1;
}
int esp016_stm32_boot_return_v0_response_queued(
 esp016_stm32_boot_return_v0_t *r,uint16_t nonce)
{
 if(r==(esp016_stm32_boot_return_v0_t *)0)return -1;
 if(r->state!=ESP016_BOOT_RETURN_WAIT_REPLY ||
    r->request_nonce!=nonce || nonce==0u)return deny(r);
 r->state=ESP016_BOOT_RETURN_WAIT_TX;
 return 1;
}
int esp016_stm32_boot_return_v0_poll(
 esp016_stm32_boot_return_v0_t *r,uint32_t tx_count,
 uint32_t now_ms)
{
 if(r==(esp016_stm32_boot_return_v0_t *)0)return -1;
 if(r->state!=ESP016_BOOT_RETURN_WAIT_TX)return deny(r);
 /* The accepted OK reply was queued beforehand. Match normal24: reset
  * once one USB management IN packet was actually counted or after 250ms
  * fallback to avoid indefinite lock if host fails to consume response.
  * A status packet count is NOT proof of host or ESP receipt. */
 if(tx_count!=r->baseline_tx_packets ||
    (uint32_t)(now_ms-r->accepted_at_ms)>=
     ESP016_BOOT_RETURN_ACK_TIMEOUT_MS){
  r->state=ESP016_BOOT_RETURN_RESET_READY;
  return 1;
 }
 return 0;
}
void esp016_stm32_boot_return_v0_abort(
 esp016_stm32_boot_return_v0_t *r)
{
 (void)deny(r);
}
#ifndef DEUS_ESP016_BOOT_RETURN_HOST_MOCK
#define REG32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define REG16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define BRET_RCC_APB1ENR REG32(0x4002101Cu)
#define BRET_PWR_CR REG32(0x40007000u)
#define BRET_BKP_DR1 REG16(0x40006C04u)
#define BRET_BKP_DR2 REG16(0x40006C08u)
#define BRET_AIRCR REG32(0xE000ED0Cu)
#define BRET_RCC_PWREN (1u<<28)
#define BRET_RCC_BKPEN (1u<<27)
#define BRET_PWR_DBP (1u<<8)
#define BRET_AIRCR_PRIGROUP (7u<<8)
#define BRET_AIRCR_VECTKEY (0x5FAu<<16)
#define BRET_AIRCR_RESET (1u<<2)
int esp016_stm32_boot_return_v0_execute(
 esp016_stm32_boot_return_v0_t *r)
{
 if(r==(esp016_stm32_boot_return_v0_t *)0 ||
    r->state!=ESP016_BOOT_RETURN_RESET_READY)return deny(r);
 r->state=ESP016_BOOT_RETURN_RESET_DISPATCHED;
 /* Exact verified normal24 sequence. Bootloader consumes/clears token;
  * this code does not Flash, erase or modify USB or ESP directly. */
 BRET_RCC_APB1ENR|=BRET_RCC_PWREN|BRET_RCC_BKPEN;
 BRET_PWR_CR|=BRET_PWR_DBP;
 BRET_BKP_DR1=BRET_TOKEN1;
 BRET_BKP_DR2=BRET_TOKEN2;
 __asm volatile("dsb" ::: "memory");
 BRET_PWR_CR&=~BRET_PWR_DBP;
 BRET_AIRCR=(BRET_AIRCR&BRET_AIRCR_PRIGROUP)|
    BRET_AIRCR_VECTKEY|BRET_AIRCR_RESET;
 __asm volatile("dsb" ::: "memory");
 for(;;){ __asm volatile("nop"); }
}
#else
/* Test functions explicitly bound only in the native mock build. */
extern int esp016_boot_mock_write_tokens(uint16_t,uint16_t);
extern int esp016_boot_mock_reset(void);
int esp016_stm32_boot_return_v0_execute(
 esp016_stm32_boot_return_v0_t *r)
{
 if(r==(esp016_stm32_boot_return_v0_t *)0 ||
    r->state!=ESP016_BOOT_RETURN_RESET_READY)return deny(r);
 r->state=ESP016_BOOT_RETURN_RESET_DISPATCHED;
 if(esp016_boot_mock_write_tokens(BRET_TOKEN1,BRET_TOKEN2)!=1 ||
    esp016_boot_mock_reset()!=1)return deny(r);
 return 1; /* host mock ONLY; hardware never returns normally */
}
#endif
