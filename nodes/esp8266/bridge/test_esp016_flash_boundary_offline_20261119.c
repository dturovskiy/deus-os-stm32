/* ESP01-016: source-only actual bridge C tests. NO USB, GPIO, ROM or Flash.
 * Demonstrates opcode6 denies non-SYNC/flash-like traffic BEFORE UART TX,
 * while legacy opcode1 is unsafe for unreviewed hardware Flash operations.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kernel/esp_bridge_core_v0.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL:%d:%s\n",__LINE__,#x); return 2; } } while(0)
typedef struct { unsigned entered, left, calls, bytes; uint8_t last[46]; } mock_t;
static int can(void *p) { (void)p; return 1; }
static int enter(void *p) { ++((mock_t*)p)->entered; return 1; }
static void leave(void *p) { ++((mock_t*)p)->left; }
static int tx(void *p, const uint8_t *b, uint8_t n) {
    mock_t *m=(mock_t*)p;
    if (n>sizeof(m->last)) return 0;
    ++m->calls; m->bytes+=n; memcpy(m->last,b,n); return 1;
}
static int rx(void *p, uint8_t *b, uint8_t n) {
    (void)p;(void)b;(void)n; return 0;
}
static uint8_t call(esp_bridge_core_v0_t *s,esp_bridge_io_v0_t *io,
                    uint8_t op,uint16_t seq,const uint8_t *d,uint8_t n) {
    uint8_t in[48]={0},out[49]={0},written;
    if(n>40) return 0xff;
    in[0]=op;in[1]=0xA1;in[2]=0xB2;in[3]=0xC3;in[4]=0xD4;
    in[5]=(uint8_t)seq;in[6]=(uint8_t)(seq>>8);in[7]=n;
    if(n)memcpy(in+8,d,n);
    written=esp_bridge_core_v0_handle(s,io,in,(uint8_t)(8+n),out,49);
    return written==9?out[7]:0xff;
}
static void sync46(uint8_t p[46]) {
    unsigned i;
    memset(p,0,46);p[0]=0xC0;p[2]=0x08;p[3]=0x24;
    p[9]=0x07;p[10]=0x07;p[11]=0x12;p[12]=0x20;
    for(i=13;i<45;i++)p[i]=0x55;
    p[45]=0xC0;
}
static void setup(esp_bridge_core_v0_t *s,mock_t *m,esp_bridge_io_v0_t *io) {
    memset(m,0,sizeof(*m));esp_bridge_core_v0_init(s);
    *io=(esp_bridge_io_v0_t){can,enter,leave,tx,rx,m};
}
int main(void) {
    esp_bridge_core_v0_t s;esp_bridge_io_v0_t io;mock_t m;
    uint8_t ok[46],bad[46],danger[1];unsigned i;
    const uint8_t unsafe_ops[]={0x02u,0x03u,0x05u,0x07u,0x09u,0x0Au,0x0Eu,0xD2u};
    sync46(ok);
    for(i=0;i<sizeof(unsafe_ops);i++) {
        setup(&s,&m,&io);
        CHECK(call(&s,&io,ESP_BRIDGE_OPEN_ROM_SYNC_TRAIN,0,0,0)==ESP_BRIDGE_OK);
        danger[0]=unsafe_ops[i];
        CHECK(call(&s,&io,ESP_BRIDGE_TX,1,danger,1)==ESP_BRIDGE_DENIED);
        CHECK(m.calls==0 && m.bytes==0 && s.last_sequence==0);
        CHECK(call(&s,&io,ESP_BRIDGE_CLOSE,1,0,0)==ESP_BRIDGE_OK);
        CHECK(m.left==1);
    }
    puts("ROM_OP6_DENIES_8_NON_SYNC_FLASH_REGISTER_RAM_OPCODE_PREFIXES_BEFORE_UART=PASS");
    setup(&s,&m,&io);
    CHECK(call(&s,&io,ESP_BRIDGE_OPEN_ROM_SYNC_TRAIN,0,0,0)==ESP_BRIDGE_OK);
    memcpy(bad,ok,46);bad[39]^=1u;
    CHECK(call(&s,&io,ESP_BRIDGE_TX,1,bad,40)==ESP_BRIDGE_DENIED);
    CHECK(m.calls==0 && m.bytes==0 && s.last_sequence==0);
    CHECK(call(&s,&io,ESP_BRIDGE_TX,1,ok,40)==ESP_BRIDGE_OK);
    CHECK(m.calls==0 && s.rom_sync_tx_offset==40);
    memcpy(bad,ok,46);bad[45]^=1u;
    CHECK(call(&s,&io,ESP_BRIDGE_TX,2,bad+40,6)==ESP_BRIDGE_DENIED);
    CHECK(m.calls==0 && s.last_sequence==1 && s.rom_sync_tx_offset==40);
    CHECK(call(&s,&io,ESP_BRIDGE_CLOSE,2,0,0)==ESP_BRIDGE_OK);
    CHECK(m.calls==0 && m.bytes==0);
    puts("ROM_OP6_PARTIAL_STAGING_AND_MISMATCH_NEVER_TRANSMIT=PASS");
    setup(&s,&m,&io);
    CHECK(call(&s,&io,7u,0,0,0)==ESP_BRIDGE_BAD_LENGTH);
    CHECK(m.entered==0 && m.calls==0);
    puts("UNDEFINED_OP7_NOT_ENABLED_ON_CURRENT_NORMAL23_SOURCE=PASS");
    setup(&s,&m,&io);
    CHECK(call(&s,&io,ESP_BRIDGE_OPEN_ROM_SYNC_TRAIN,0,0,0)==ESP_BRIDGE_OK);
    CHECK(call(&s,&io,ESP_BRIDGE_TX,1,ok,40)==ESP_BRIDGE_OK);
    CHECK(call(&s,&io,ESP_BRIDGE_TX,2,ok+40,6)==ESP_BRIDGE_OK);
    CHECK(m.calls==1 && m.bytes==46 && memcmp(m.last,ok,46)==0);
    CHECK(call(&s,&io,ESP_BRIDGE_CLOSE,3,0,0)==ESP_BRIDGE_OK);
    puts("EXACT_ROM_SYNC_ONLY_POSITIVE_CONTROL=PASS");
    setup(&s,&m,&io);
    CHECK(call(&s,&io,ESP_BRIDGE_OPEN,0,0,0)==ESP_BRIDGE_OK);
    danger[0]=0xD2u;
    CHECK(call(&s,&io,ESP_BRIDGE_TX,1,danger,1)==ESP_BRIDGE_OK);
    CHECK(m.calls==1 && m.bytes==1 && m.last[0]==0xD2u);
    puts("LEGACY_GENERIC_OP1_ARBITRARY_UART_CAPABILITY=CONFIRMED_UNSAFE_FOR_BLIND_FLASH");
    puts("ESP016_FLASH_READ_BOUNDARY_OFFLINE=PASS_NO_DEVICE_NO_FLASH");
    return 0;
}
