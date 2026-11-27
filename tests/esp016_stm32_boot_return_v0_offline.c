/* ESP01-016 source-only STM32 bootloader return guard: no MMIO
 * called in tests, original production BKP token values are mock checked.
 */
#include "kernel/esp016_stm32_boot_return_v0.h"
#include <stdio.h>
#define CK(x) do{if(!(x)){fprintf(stderr,"BOOT_RETURN_FAIL_%d %s\n",__LINE__,#x);return 2;}}while(0)
static unsigned writes,resets,fail_write,fail_reset;
static uint16_t token1,token2;
int esp016_boot_mock_write_tokens(uint16_t a,uint16_t b){
 ++writes;token1=a;token2=b;return fail_write?0:1;
}
int esp016_boot_mock_reset(void){++resets;return fail_reset?0:1;}
static void clean(void){writes=resets=fail_write=fail_reset=0u;token1=token2=0u;}
static int good(void)
{
 esp016_stm32_boot_return_v0_t r;clean();
 esp016_stm32_boot_return_v0_init(&r);
 CK(r.state==ESP016_BOOT_RETURN_IDLE);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,0xBEEFu,7u,100u)==1);
 CK(r.state==ESP016_BOOT_RETURN_WAIT_REPLY);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,0xBEEFu)==1);
 CK(esp016_stm32_boot_return_v0_poll(&r,7u,349u)==0);
 CK(writes==0&&resets==0);
 CK(esp016_stm32_boot_return_v0_poll(&r,8u,349u)==1);
 CK(esp016_stm32_boot_return_v0_execute(&r)==1);
 CK(r.state==ESP016_BOOT_RETURN_RESET_DISPATCHED);
 CK(writes==1&&resets==1&&token1==0xD35Au&&token2==0x2CA5u);
 puts("PASS EXACT_NORMAL24_BKP_TOKEN_AFTER_REPLY_TX_PACKET_ONLY");
 clean();esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,101u,99u,0xFFFFFFF0u)==1);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,101u)==1);
 CK(esp016_stm32_boot_return_v0_poll(&r,99u,0xFFFFFFF1u)==0);
 CK(esp016_stm32_boot_return_v0_poll(&r,99u,0x000000EAu)==1);
 CK(esp016_stm32_boot_return_v0_execute(&r)==1);
 CK(writes==1&&resets==1);
 puts("PASS 250MS_FALLBACK_WRAPAROUND_AFTER_QUEUED_REPLY");
 return 0;
}
static int bad(void)
{
 esp016_stm32_boot_return_v0_t r;clean();
 esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_execute(&r)<0);
 CK(writes==0&&resets==0);
 puts("PASS UNARMED_CANNOT_WRITE_BKP_OR_RESET");
 for(unsigned i=0;i<4;i++){
  clean();esp016_stm32_boot_return_v0_init(&r);
  CK(esp016_stm32_boot_return_v0_prepare(&r,
   (uint8_t)(i!=0), (uint8_t)(i!=1), (uint8_t)(i!=2),
   (uint16_t)(i!=3),10u,100u)<0);
  CK(r.state==ESP016_BOOT_RETURN_FAULT);
  CK(esp016_stm32_boot_return_v0_execute(&r)<0);
  CK(writes==0&&resets==0);
 }
 puts("PASS ALL_NONLOCAL_OWNER_EN_HOLD_USB_NONCE_GATES");
 clean();esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,0xABCDu,123u,1u)==1);
 CK(esp016_stm32_boot_return_v0_poll(&r,124u,1000u)<0);
 CK(r.state==ESP016_BOOT_RETURN_FAULT&&writes==0);
 puts("PASS NO_REPLY_QUEUED_NO_FALLBACK_EVEN_1000MS");
 clean();esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,0x12u,1u,1u)==1);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,0x13u)<0);
 CK(esp016_stm32_boot_return_v0_execute(&r)<0 && writes==0);
 puts("PASS WRONG_NONCE_STICKY");
 clean();esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,20u,22u,1u)==1);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,20u)==1);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,20u)<0);
 CK(esp016_stm32_boot_return_v0_execute(&r)<0&&writes==0);
 puts("PASS REPLAY_REPLY_DENIED");
 clean();esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,20u,22u,1u)==1);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,20u)==1);
 CK(esp016_stm32_boot_return_v0_poll(&r,22u,260u)==1);
 fail_write=1;
 CK(esp016_stm32_boot_return_v0_execute(&r)<0);
 CK(writes==1&&resets==0&&r.state==ESP016_BOOT_RETURN_FAULT);
 puts("PASS TOKEN_WRITE_FAILED_NO_RESET");
 clean();esp016_stm32_boot_return_v0_init(&r);
 CK(esp016_stm32_boot_return_v0_prepare(&r,1u,1u,1u,20u,22u,1u)==1);
 CK(esp016_stm32_boot_return_v0_response_queued(&r,20u)==1);
 CK(esp016_stm32_boot_return_v0_poll(&r,22u,260u)==1);
 fail_reset=1;
 CK(esp016_stm32_boot_return_v0_execute(&r)<0);
 CK(writes==1&&resets==1&&r.state==ESP016_BOOT_RETURN_FAULT);
 puts("PASS RESET_FAILURE_TEST_CLASSIFIED");
 return 0;
}
int main(void){CK(!good());CK(!bad());puts("ESP016_STM32_BOOT_RETURN_V0_NATIVE_O0_OS_UBSAN=PASS_NO_DEVICE");return 0;}
