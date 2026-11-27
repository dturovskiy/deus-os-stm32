/* STM32 exact ROM-SYNC-only bridge policy: OFFLINE mocks, never device IO.
 * The generic bridge path MUST remain fail-closed after uncertain Flash. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kernel/esp_bridge_core_v0.h"
#define CHECK(x) do { if(!(x)) {printf("FAIL line=%u: %s\n",__LINE__,#x);return 1;} }while(0)
typedef struct {
    unsigned enters,leaves,tx_calls,rx_calls,txbytes;
    int tx_ok,rx_ok;
    uint8_t transmitted[64];
} fake_t;
static int can_enter(void *p){(void)p;return 1;}
static int enter(void *p){++((fake_t*)p)->enters;return 1;}
static void leave(void *p){++((fake_t*)p)->leaves;}
static int tx(void *p,const uint8_t *data,uint8_t n){
    fake_t *f=(fake_t*)p;
    ++f->tx_calls;
    if(!f->tx_ok || (unsigned)n+f->txbytes>sizeof(f->transmitted)) return 0;
    memcpy(f->transmitted+f->txbytes,data,n);
    f->txbytes+=(unsigned)n;
    return 1;
}
static int rx(void *p,uint8_t *data,uint8_t cap){
    fake_t *f=(fake_t*)p;(void)data;(void)cap;
    ++f->rx_calls;return f->rx_ok?0:-1;
}
static uint8_t call(esp_bridge_core_v0_t *c,const esp_bridge_io_v0_t *io,
                    uint8_t op,uint32_t session,uint16_t seq,
                    const uint8_t *bytes,uint8_t n){
    uint8_t in[48]={0},out[49]={0};
    uint8_t i,result;
    if(n>40u) return 255u;
    in[0]=op;
    for(i=0u;i<4u;++i)in[1u+i]=(uint8_t)(session>>(8u*i));
    in[5]=(uint8_t)seq;in[6]=(uint8_t)(seq>>8u);in[7]=n;
    if(n!=0u && bytes!=0) memcpy(in+8u,bytes,n);
    result=esp_bridge_core_v0_handle(c,io,in,(uint8_t)(8u+n),out,49u);
    return result==9u?out[7]:255u;
}
static void init(esp_bridge_core_v0_t *c,fake_t *f,esp_bridge_io_v0_t *io){
    memset(f,0,sizeof(*f));f->tx_ok=1;f->rx_ok=1;
    io->can_enter=can_enter;io->enter=enter;io->leave=leave;
    io->tx=tx;io->rx=rx;io->context=f;
    esp_bridge_core_v0_init(c);
}
static void sync46(uint8_t b[46]){
    unsigned i;memset(b,0,46);b[0]=0xC0;b[2]=8;b[3]=36;
    b[9]=7;b[10]=7;b[11]=0x12;b[12]=0x20;
    for(i=13;i<=44;++i)b[i]=0x55;
    b[45]=0xC0;
}
static int scenario(void){
    esp_bridge_core_v0_t core;
    esp_bridge_io_v0_t io;
    fake_t f;
    uint8_t b[46],bad[46],rxone[]={0xff};
    uint32_t sid=0x14551111u;
    sync46(b);

    init(&core,&f,&io);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,1,0,0)==ESP_BRIDGE_DENIED);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(core.rom_sync_only==1 && core.rom_sync_tx_offset==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_RX,sid,1,0,0)==ESP_BRIDGE_DENIED);
    CHECK(f.rx_calls==0u && core.uart_attempted==0u);
    memcpy(bad,b,46);bad[2]=9;
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,bad,40)==ESP_BRIDGE_DENIED);
    CHECK(f.tx_calls==0u && core.rom_sync_tx_offset==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,b,40)==ESP_BRIDGE_OK);
    CHECK(core.rom_sync_tx_offset==40u && f.txbytes==0u && f.tx_calls==0u && core.uart_attempted==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_RX,sid,2,0,0)==ESP_BRIDGE_DENIED);
    CHECK(f.rx_calls==0u);
    memcpy(bad,b,46);bad[45]=0xA5;
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,2,bad+40,6)==ESP_BRIDGE_DENIED);
    CHECK(f.txbytes==0u && f.tx_calls==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,2,b+40,6)==ESP_BRIDGE_OK);
    CHECK(core.rom_sync_tx_offset==46u && f.txbytes==46u && f.tx_calls==1u);
    CHECK(memcmp(f.transmitted,b,46)==0);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,3,rxone,1)==ESP_BRIDGE_DENIED);
    CHECK(f.txbytes==46u);
    CHECK(call(&core,&io,ESP_BRIDGE_RX,sid,3,0,0)==ESP_BRIDGE_OK);
    CHECK(f.rx_calls==1u);
    CHECK(call(&core,&io,ESP_BRIDGE_CLOSE,sid,4,0,0)==ESP_BRIDGE_OK);
    CHECK(core.active==0 && core.faulted==0 && core.rom_sync_only==0);
    CHECK(f.leaves==1);
    printf("PASS EXACT_ROM46_STAGE40_6_ATOMIC_UART46_AND_CLEAN_CLOSE\n");

    /* Timeout: a validated read-only ROM request must never wedge the
     * STM32 local bridge or require human NRST. No automatic ROM retry. */
    init(&core,&f,&io);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,b,40)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,2,b+40,6)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_RX,sid,3,0,0)==ESP_BRIDGE_OK);
    esp_bridge_core_v0_abort(&core,&io);
    CHECK(core.faulted==0 && core.active==0 && f.leaves==1);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid+1,0,0,0)==ESP_BRIDGE_OK);
    CHECK(core.session==sid+1u);
    CHECK(call(&core,&io,ESP_BRIDGE_CLOSE,sid+1,1,0,0)==ESP_BRIDGE_OK);
    printf("PASS ROM_TIMEOUT_RECOVER_LOCAL_BRIDGE_NO_MCU_RESET_NO_ROM_RETRY\n");

    /* USB vanishes halfway through the safe request: partial TX is
     * still a *strict prefix* of SYNC, so no partial Flash is possible. */
    init(&core,&f,&io);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,b,40)==ESP_BRIDGE_OK);
    esp_bridge_core_v0_abort(&core,&io);
    CHECK(core.faulted==0 && f.leaves==1 && core.rom_sync_only==0 && f.tx_calls==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid+1,0,0,0)==ESP_BRIDGE_OK);
    printf("PASS SAFE_PREFIX_USB_ABORT_RECOVERS\n");

    /* A low-level UART failure may have sent part of SYNC only. Still
     * non-destructive, so after the abort it must not permanently latch. */
    init(&core,&f,&io);f.tx_ok=0;
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,b,40)==ESP_BRIDGE_OK);
    CHECK(f.tx_calls==0u && core.uart_attempted==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,2,b+40,6)==ESP_BRIDGE_UART_UNCERTAIN);
    CHECK(core.faulted==1u && core.rom_sync_only==1u && f.tx_calls==1u);
    esp_bridge_core_v0_abort(&core,&io);
    CHECK(core.faulted==0 && core.active==0 && f.leaves==1);
    printf("PASS ROM_ONLY_TX_ERROR_ABORT_RECOVERS\n");

    init(&core,&f,&io);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,b,40)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,2,b+40,6)==ESP_BRIDGE_OK);
    f.rx_ok=0;
    CHECK(call(&core,&io,ESP_BRIDGE_RX,sid,3,0,0)==ESP_BRIDGE_UART_UNCERTAIN);
    esp_bridge_core_v0_abort(&core,&io);
    CHECK(core.faulted==0 && core.active==0);
    printf("PASS ROM_ONLY_RX_ERROR_ABORT_RECOVERS\n");

    /* Generic OPEN can send arbitrary Flash bytes. Its uncertain abort
     * MUST remain sticky, and a ROM-only OPEN cannot bypass the latch. */
    init(&core,&f,&io);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(core.rom_sync_only==0u);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,rxone,1)==ESP_BRIDGE_OK);
    esp_bridge_core_v0_abort(&core,&io);
    CHECK(core.faulted==1u && core.active==0);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid+1,0,0,0)==ESP_BRIDGE_DENIED);
    CHECK(f.txbytes==1u && f.enters==1u);
    printf("PASS GENERIC_FLASH_UNCERTAINTY_STICKY_NO_ROM_BYPASS\n");

    /* A forbidden flash-like ROM-only TX cannot hit hardware even once. */
    init(&core,&f,&io);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,0,0)==ESP_BRIDGE_OK);
    CHECK(call(&core,&io,ESP_BRIDGE_TX,sid,1,rxone,1)==ESP_BRIDGE_DENIED);
    CHECK(f.tx_calls==0 && core.rom_sync_tx_offset==0u);
    esp_bridge_core_v0_abort(&core,&io);
    CHECK(core.faulted==0 && f.leaves==1);
    printf("PASS FLASH_PAYLOAD_REFUSED_BEFORE_UART\n");

    /* Existing unexpected enum/invalid argument boundaries remain strict. */
    init(&core,&f,&io);
    CHECK(call(&core,&io,99,sid,0,0,0)==ESP_BRIDGE_BAD_LENGTH);
    CHECK(call(&core,&io,ESP_BRIDGE_OPEN_ROM_SYNC_ONLY,sid,0,rxone,1)==ESP_BRIDGE_BAD_LENGTH);
    CHECK(core.active==0 && core.faulted==0);
    printf("ESP_BRIDGE_ROM_ONLY_V15_OFFLINE=PASS NO_HARDWARE_NO_BUTTONS\n");
    return 0;
}
int main(void){return scenario();}
