/* ESP01-016 INTEGRATED NO-DEVICE maintenance chain:
 * REAL production board-local admission -> GPIO open-drain FSM -> USART2
 * adapter -> USB40 platform/ingress -> ROM coordinator/RX gate.
 * Only GPIO/USART/USB peripherals are mocks, NO board operations.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/usart2_node.h"
#include "drivers/usb_device.h"
#include "kernel/esp016_local_rom_admission_v0.h"
#define CK(x) do{if(!(x)){fprintf(stderr,"INTEGRATED_ESP016_FAIL line=%d: %s\n",__LINE__,#x);return 2;}}while(0)
#define CR1_BASIC ((1u<<13)|(1u<<3)|(1u<<2))
#define CR1_RXNEIE (1u<<5)
volatile uint32_t esp_gpio_mock_rcc_apb2enr;
volatile uint32_t esp_gpio_mock_gpio_b_crl;
volatile uint32_t esp_gpio_mock_gpio_b_bsrr;
volatile usb_device_diagnostics_t usb_device_diagnostics;
static uint32_t uart_sr,uart_brr,uart_cr1;
static usart2_node_diagnostics_t ud;
static uint8_t rxbuf[256],usb_in[64],usb_out[14],last_sync[46];
static unsigned rx_size,rx_pos,usb_size,usb_pos,usb_replies;
static unsigned syncs,arm_irq,disarm_irq,tx40_count;
static int authorized=1,healthy=1,exclusive=1,rom_pads=1,usb_connected=1;
static esp016_local_rom_admission_v0_t a;
static esp016_usb40_platform_v0_t p;
static esp016_stm32_uart_adapter_v0_t uart;
static esp016_maintenance_session_v0_t session;
uint32_t esp016_adapter_mock_sr(void){return uart_sr;}
uint32_t esp016_adapter_mock_brr(void){return uart_brr;}
uint32_t esp016_adapter_mock_cr1(void){return uart_cr1;}
void usart2_node_diagnostics_get(usart2_node_diagnostics_t *v){*v=ud;}
void usart2_node_rx_arm(void)
{
 ++arm_irq;
 uart_cr1|=CR1_RXNEIE;
 rx_size=0u;rx_pos=0u;uart_sr&=~15u;
}
void usart2_node_rx_disarm(void)
{
 ++disarm_irq;uart_cr1&=~CR1_RXNEIE;
 rx_size=0u;rx_pos=0u;
}
int usart2_node_write_rom_sync46(const uint8_t *bytes,uint32_t n)
{
 unsigned i;
 if(bytes==0 || n!=46u)return 0;
 for(i=0u;i<46u;i++){
  uint8_t expected=0u;
  if(i==0u || i==45u)expected=0xC0u;
  else if(i==2u)expected=0x08u;
  else if(i==3u)expected=0x24u;
  else if(i==9u || i==10u)expected=7u;
  else if(i==11u)expected=0x12u;
  else if(i==12u)expected=0x20u;
  else if(i>=13u && i<=44u)expected=0x55u;
  if(bytes[i]!=expected)return 0;
 }
 if(syncs!=0u && memcmp(last_sync,bytes,46u)!=0)return 0;
 memcpy(last_sync,bytes,46u);++syncs;
 ud.tx_bytes+=46u;++ud.tx_frames;
 return 1;
}
int usart2_node_write_frame(const uint8_t *bytes,uint32_t n)
{
 if(bytes==0 || n==0u || n>40u)return 0;
 ud.tx_bytes+=n;++ud.tx_frames;++tx40_count;return 1;
}
int usart2_node_try_read(usart2_node_sample_t *sample)
{
 if(!sample)return -2;
 if(rx_pos==rx_size)return 0;
 sample->byte=rxbuf[rx_pos++];sample->arrival_ms_low=(uint16_t)rx_pos;
 return 1;
}
int usb_management_is_configured(void){return usb_connected;}
int usb_management_try_getc(uint8_t *byte)
{
 if(!byte || usb_pos==usb_size)return 0;
 *byte=usb_in[usb_pos++];return 1;
}
int usb_management_write_span_atomic(const uint8_t *bytes,uint32_t n)
{
 if(bytes==0 || n!=14u)return 0;
 memcpy(usb_out,bytes,n);++usb_replies;return 1;
}
static int yes(void *ctx){(void)ctx;return authorized;}
static int valid_rail(void *ctx){(void)ctx;return healthy;}
static int valid_exclusive(void *ctx){(void)ctx;return exclusive;}
static int valid_pads(void *ctx){(void)ctx;return rom_pads;}
static esp016_local_rom_qualifiers_v0_t qualifiers={
 0,yes,yes,valid_rail,yes,valid_exclusive,valid_pads
};
static uint16_t crc16(const uint8_t *bytes,unsigned n)
{
 uint16_t crc=0xFFFFu;unsigned i,j;
 for(i=0;i<n;i++){
  crc^=bytes[i];
  for(j=0;j<8u;j++)crc=(crc&1u)?(uint16_t)((crc>>1)^0xA001u):(uint16_t)(crc>>1);
 }
 return crc;
}
static void status_request(uint16_t seq)
{
 uint16_t c;
 memset(usb_in,0,sizeof(usb_in));
 usb_in[0]=0xD5u;usb_in[1]=0x16u;usb_in[2]=2u;
 usb_in[3]=ESP016_USB40_OP_STATUS;
 usb_in[4]=(uint8_t)seq;usb_in[5]=(uint8_t)(seq>>8);
 usb_in[8]=0x32u;usb_in[9]=0x16u;
 c=crc16(usb_in,10u);usb_in[10]=(uint8_t)c;usb_in[11]=(uint8_t)(c>>8);
 usb_size=12u;usb_pos=0u;
}
static void reset_fixture(void)
{
 memset((void*)&usb_device_diagnostics,0,sizeof(usb_device_diagnostics));
 memset(&ud,0,sizeof(ud));
 memset(rxbuf,0,sizeof(rxbuf));memset(usb_in,0,sizeof(usb_in));
 memset(last_sync,0,sizeof(last_sync));memset(usb_out,0,sizeof(usb_out));
 uart_sr=(1u<<6)|(1u<<7);uart_brr=0x0139u;uart_cr1=CR1_BASIC;
 esp_gpio_mock_rcc_apb2enr=0u;
 esp_gpio_mock_gpio_b_crl=0x12345678u;
 esp_gpio_mock_gpio_b_bsrr=0u;
 rx_size=rx_pos=usb_size=usb_pos=usb_replies=syncs=arm_irq=disarm_irq=tx40_count=0u;
 authorized=healthy=exclusive=rom_pads=usb_connected=1;
 esp016_local_rom_admission_v0_init(&a);
 esp016_usb40_platform_v0_init(&p,&session,&uart);
}
static void inject_eight_rom_acks(void)
{
 const uint8_t reply[12]={0xC0,1u,8u,2u,0u,0u,0u,0u,0u,0u,0u,0xC0};
 unsigned i;
 rx_pos=rx_size=0u;
 for(i=0u;i<8u;i++){memcpy(&rxbuf[rx_size],reply,12u);rx_size+=12u;}
 ud.rx_bytes+=rx_size; /* ISR accepted 96 genuine samples */
}
static int positive(void)
{
 uint32_t at;
 reset_fixture();
 CK(esp016_usb40_platform_v0_preflight_local(&p)==1);
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(a.state==ESP016_LOCAL_ROM_EN_LOW);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 CK(esp016_local_rom_admission_v0_service(&a,129u)==0);
 CK(syncs==0u && arm_irq==0u);
 CK(esp016_local_rom_admission_v0_service(&a,130u)==1);
 CK(syncs==1u && arm_irq==1u && (uart_cr1&CR1_RXNEIE));
 CK(session.state==ESP016_SESSION_SYNC_REPLY);
 CK(esp016_local_rom_admission_v0_service(&a,279u)==0);
 CK(syncs==1u);
 CK(esp016_local_rom_admission_v0_service(&a,280u)==1);
 CK(syncs==2u);
 inject_eight_rom_acks();
 for(at=281u;at<=283u;at++)
  CK(esp016_local_rom_admission_v0_service(&a,at)==1);
 CK(session.state==ESP016_SESSION_MEM_READY);
 CK(session.rom_rx.sync_replies==8u && session.sync_any_rx==1u);
 CK(ud.rx_bytes==96u && ud.errors==0u && ud.dropped==0u);
 status_request(1u);
 CK(esp016_local_rom_admission_v0_service(&a,284u)==1);
 CK(usb_replies==1u && usb_out[3]==ESP016_USB40_OP_STATUS);
 CK(usb_out[4]==0u && p.state==1u);
 CK(syncs==2u && tx40_count==0u);
 CK(esp016_local_rom_admission_v0_service(&a,500u)==0);
 CK(syncs==2u && p.state==1u);
 puts("PASS_REAL_CHAIN_BOARD_ADMISSION_20MS_100MS_USART2_IRQ_SYNC2_ROM_8_ACK_USB40_STATUS");
 /* An actual USB reset after ROM ACK must latch terminal and disarm
  * this adapter only once, never retrying a host command or ROM SYNC. */
 ++usb_device_diagnostics.bus_reset_count;
 CK(esp016_local_rom_admission_v0_service(&a,501u)<0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(disarm_irq==1u && (uart_cr1&CR1_RXNEIE)==0u);
 CK(esp016_local_rom_admission_v0_service(&a,502u)<0);
 CK(syncs==2u && tx40_count==0u && disarm_irq==1u);
 puts("PASS_REAL_CHAIN_USB_RESET_LATCHES_NO_ROM_REPLAY_DISARMS_OWNED_RX");
 return 0;
}
static int no_usb_or_borrowed_uart(void)
{
 reset_fixture();usb_connected=0;
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==0);
 CK(syncs==0u && arm_irq==0u && tx40_count==0u);
 CK(esp_gpio_mock_gpio_b_crl==0x12345678u);
 puts("PASS_REAL_CHAIN_USB_NOT_CONFIGURED_DENIES_GPIO");
 reset_fixture();uart_cr1|=CR1_RXNEIE; /* NodeLink owns receiver */
 CK(esp016_usb40_platform_v0_preflight_local(&p)==0);
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(syncs==0u && arm_irq==0u && disarm_irq==0u);
 CK((uart_cr1&CR1_RXNEIE)!=0u);
 CK(esp_gpio_mock_gpio_b_crl==0x12345678u);
 CK(esp_gpio_mock_gpio_b_bsrr==0u && esp_gpio_mock_rcc_apb2enr==0u);
 puts("PASS_REAL_CHAIN_BORROWED_UART_DENIED_BEFORE_GPIO_IRQ_UNTOUCHED");
 reset_fixture(); /* A foreign UART transfer after local initialization. */
 ++ud.tx_bytes;
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==0);
 CK(esp_gpio_mock_gpio_b_bsrr==0u && arm_irq==0u);
 puts("PASS_REAL_CHAIN_FOREIGN_UART_TX_DENIED_BEFORE_GPIO");
 reset_fixture();ud.depth=1u;
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==0);
 CK(esp_gpio_mock_gpio_b_bsrr==0u && arm_irq==0u);
 puts("PASS_REAL_CHAIN_STALE_RX_RING_DENIED_BEFORE_GPIO");
 reset_fixture();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==1);
 uart_cr1|=CR1_RXNEIE; /* another task takes NodeLink RX after preflight */
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(syncs==0u && arm_irq==0u && disarm_irq==0u && tx40_count==0u);
 CK((uart_cr1&CR1_RXNEIE)!=0u);
 puts("PASS_REAL_CHAIN_FOREIGN_RX_AFTER_ARM_DENIED_BEFORE_EN_PULSE");
 reset_fixture();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 ++ud.tx_bytes; /* foreign UART activity during the ROM settle */
 CK(esp016_local_rom_admission_v0_service(&a,31u)<0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT && syncs==0u);
 CK(arm_irq==0u && disarm_irq==0u && tx40_count==0u);
 puts("PASS_REAL_CHAIN_FOREIGN_TX_DURING_SETTLE_DENIED_BEFORE_SYNC");
 reset_fixture();
 CK(esp016_local_rom_admission_v0_arm(&a,&p,&qualifiers,0x1632u,0u)==1);
 CK(esp016_local_rom_admission_v0_rom_once(&a,10u)==1);
 CK(esp016_local_rom_admission_v0_service(&a,30u)==0);
 ++usb_device_diagnostics.bus_reset_count; /* configured stays true */
 CK(esp016_local_rom_admission_v0_service(&a,31u)<0);
 CK(a.state==ESP016_LOCAL_ROM_FAULT);
 CK(syncs==0u && arm_irq==0u && tx40_count==0u);
 puts("PASS_REAL_CHAIN_FAST_USB_RESET_RECONFIGURED_DURING_EN_SETTLE_DENIED");
 return 0;
}
int main(void)
{
 CK(!positive());CK(!no_usb_or_borrowed_uart());
 puts("ESP016_REAL_MODULE_CHAIN=PASS_SOURCE_ONLY_NO_DEVICE");
 return 0;
}
