/* Offline native tests for disarmed STM32 maintenance USB request service.
 * Include the SAME production parser source; only ARM IRQ/kernel entry
 * are disabled by test macro. All USB events are mocked. NO DEVICE I/O.
 */
#define DEUS_ESP016_PROBE_HOST_MOCK 1
#include "esp016_maintenance_probe_v0.c"
#include <stdio.h>
#include <string.h>

#define CK(x) do { if(!(x)){fprintf(stderr,"DISARMED_USB_MOCK_FAIL:%d %s\n",__LINE__,#x);return 2;} }while(0)

volatile usb_device_diagnostics_t usb_device_diagnostics;
static uint8_t rx_mock[200];
static uint16_t rx_mock_len,rx_mock_off;
static uint8_t tx_mock[PROBE_REP];
static unsigned tx_mock_count;
static uint8_t configured_mock,allow_send=1u;

int usb_management_is_configured(void) {return configured_mock!=0u;}
int usb_management_try_getc(uint8_t *out)
{
    if(rx_mock_off>=rx_mock_len)return 0;
    *out=rx_mock[rx_mock_off++];return 1;
}
int usb_management_write_span_atomic(const uint8_t *data,uint32_t n)
{
    if(allow_send==0u)return 0;
    if(n!=PROBE_REP)return 0;
    memcpy(tx_mock,data,n);
    ++tx_mock_count;
    return 1;
}
static void reset_case(void)
{
    usb_device_diagnostics.management_rx_drop_count=0u;
    usb_device_diagnostics.error_count=0u;
    usb_device_diagnostics.bus_reset_count=0u;
    rx_mock_off=rx_mock_len=0u;
    memset(tx_mock,0,sizeof(tx_mock));
    tx_mock_count=0u;
    configured_mock=0u;allow_send=1u;
    configured_seen=0u;sticky_usb_fault=0u;
    pending_response=0u;request_index=0u;
    usb_drop_baseline=usb_error_baseline=usb_bus_reset_baseline=0u;
    maintenance_rom_rx.state=ESP016_ROM_RX_SYNC8;
    maintenance_rom_tx.phase=ESP016_ROM_TX_READY;
    maintenance_flash.phase=ESP016_APPFLASH_FAULT;
}
static void req(uint8_t op,uint16_t nonce,uint8_t corrupt_crc)
{
    uint16_t c;
    rx_mock[0]=PROBE_MAGIC0;
    rx_mock[1]=PROBE_MAGIC1;
    rx_mock[2]=PROBE_VERSION;
    rx_mock[3]=op;
    rx_mock[4]=(uint8_t)nonce;
    rx_mock[5]=(uint8_t)(nonce>>8);
    c=crc16(rx_mock,6u);
    if(corrupt_crc)c^=0x0100u;
    rx_mock[6]=(uint8_t)c;
    rx_mock[7]=(uint8_t)(c>>8);
    rx_mock_len=8u;rx_mock_off=0u;
}
static int expect_reply(uint8_t op,uint8_t status,uint16_t nonce)
{
    uint16_t c;
    CK(tx_mock_count==1u);
    CK(tx_mock[0]==PROBE_MAGIC0 && tx_mock[1]==PROBE_MAGIC1);
    CK(tx_mock[2]==PROBE_VERSION && tx_mock[3]==op);
    CK(tx_mock[4]==status && tx_mock[5]==0x01u);
    CK(tx_mock[6]==(uint8_t)nonce && tx_mock[7]==(uint8_t)(nonce>>8));
    CK(tx_mock[8]==ESP016_ROM_RX_SYNC8);
    CK(tx_mock[9]==ESP016_ROM_TX_READY);
    c=crc16(tx_mock,10u);
    CK(tx_mock[10]==(uint8_t)c && tx_mock[11]==(uint8_t)(c>>8));
    return 0;
}
int main(void)
{
    reset_case();
    req(PROBE_CMD_PING,0x1234u,0u);
    service_usb();
    CK(tx_mock_count==0u && rx_mock_off==0u);
    puts("PASS USB_NOT_CONFIGURED_DOES_NOT_CONSUME_OR_ACTUATE");

    reset_case();
    configured_mock=1u;
    usb_device_diagnostics.bus_reset_count=1u; /* ordinary enumeration */
    service_usb();
    CK(configured_seen==1u && sticky_usb_fault==0u);
    req(PROBE_CMD_PING,0x1234u,0u);
    service_usb();service_usb();
    CK(expect_reply(PROBE_CMD_PING,PROBE_OK,0x1234u)==0);
    puts("PASS INITIAL_ENUMERATION_RESET_NOT_FALSE_FAULT_AND_PING");

    reset_case();configured_mock=1u;
    req(PROBE_CMD_STATUS,0xA15Du,0u);
    service_usb();service_usb();
    CK(expect_reply(PROBE_CMD_STATUS,PROBE_OK,0xA15Du)==0);
    puts("PASS SOURCE_ONLY_STATUS_CRC_NONCE_DISARMED_FLAG");

    reset_case();configured_mock=1u;
    req(0xA5u,0xBEEFu,0u); /* hostile ROM/Flash opcode */
    service_usb();service_usb();
    CK(expect_reply(0xA5u,PROBE_DENIED,0xBEEFu)==0);
    CK(maintenance_rom_rx.state==ESP016_ROM_RX_SYNC8);
    CK(maintenance_flash.phase==ESP016_APPFLASH_FAULT);
    puts("PASS ARBITRARY_MUTATING_USB_COMMAND_HARD_DENIED");

    reset_case();configured_mock=1u;
    req(PROBE_CMD_PING,0x0001u,1u);
    service_usb();service_usb();
    CK(sticky_usb_fault==1u && tx_mock_count==0u);
    req(PROBE_CMD_STATUS,0x0002u,0u);
    service_usb();service_usb();
    CK(expect_reply(PROBE_CMD_STATUS,PROBE_DENIED,0x0002u)==0);
    puts("PASS CORRUPT_CRC_LATCHES_PERMANENT_USB_DENIAL");

    reset_case();configured_mock=1u;service_usb();
    ++usb_device_diagnostics.management_rx_drop_count;
    req(PROBE_CMD_PING,0x0101u,0u);
    service_usb();service_usb();
    CK(sticky_usb_fault!=0u);
    CK(expect_reply(PROBE_CMD_PING,PROBE_DENIED,0x0101u)==0);
    puts("PASS USB_RX_DROP_STICKY_DENIAL");

    reset_case();configured_mock=1u;service_usb();
    ++usb_device_diagnostics.error_count;
    req(PROBE_CMD_PING,0x0202u,0u);
    service_usb();service_usb();
    CK(sticky_usb_fault!=0u);
    CK(expect_reply(PROBE_CMD_PING,PROBE_DENIED,0x0202u)==0);
    puts("PASS USB_HARDWARE_ERROR_STICKY_DENIAL");

    reset_case();configured_mock=1u;
    usb_device_diagnostics.bus_reset_count=1u;service_usb();
    ++usb_device_diagnostics.bus_reset_count;
    req(PROBE_CMD_PING,0x0303u,0u);
    service_usb();service_usb();
    CK(sticky_usb_fault!=0u);
    CK(expect_reply(PROBE_CMD_PING,PROBE_DENIED,0x0303u)==0);
    puts("PASS USB_SECOND_RESET_STICKY_DENIAL");

    reset_case();configured_mock=1u;
    req(PROBE_CMD_PING,0x0404u,0u);service_usb();
    allow_send=0u;service_usb();
    CK(pending_response==1u && tx_mock_count==0u);
    allow_send=1u;service_usb();service_usb();
    CK(expect_reply(PROBE_CMD_PING,PROBE_OK,0x0404u)==0);
    puts("PASS USB_TX_BACKPRESSURE_SINGLE_REPLY_NO_REPLAY");

    reset_case();configured_mock=1u;
    rx_mock[0]=0x72u;rx_mock[1]=0x73u;rx_mock_len=2u;
    service_usb();service_usb();
    CK(tx_mock_count==0u && request_index==0u &&
       sticky_usb_fault==0u);
    puts("PASS USB_UNFRAMED_NOISE_IGNORED_NO_COMMAND");

    puts("STM32_DISARMED_MAINTENANCE_USB_NATIVE_MOCK=PASS_10_CASES_NO_DEVICE");
    return 0;
}
