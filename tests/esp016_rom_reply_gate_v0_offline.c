/* ESP01-016: STM32-side ROM SYNC8 + MEM ACK/OHAI stream parser.
 * True C native offline mocks; NO UART, USB, ESP ROM, Flash, RF, GPIO.
 */
#include "kernel/esp016_rom_reply_gate_v0.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#define CK(x) do {if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 2;}}while(0)
static uint8_t wire[512];
static uint16_t append_slip(uint16_t off,const uint8_t *d,uint8_t n){
    uint8_t i;
    wire[off++]=0xC0;
    for(i=0;i<n;i++){
        if(d[i]==0xC0 || d[i]==0xDB){wire[off++]=0xDB;wire[off++]=d[i]==0xC0?0xDC:0xDD;}
        else wire[off++]=d[i];
    }
    wire[off++]=0xC0;
    return off;
}
static uint16_t sync8(uint16_t off){
    unsigned i;
    const uint8_t reply[10]={1,8,2,0,0,0,0,0,0,0};
    for(i=0;i<8;i++)off=append_slip(off,reply,10);
    return off;
}
static uint16_t ack(uint16_t off,uint8_t op){
    const uint8_t r[10]={1,0,2,0,0,0,0,0,0,0};
    uint8_t tmp[10];memcpy(tmp,r,10);tmp[1]=op;
    return append_slip(off,tmp,10);
}
static uint16_t ohai(uint16_t off){
    const uint8_t p[4]={'O','H','A','I'};
    return append_slip(off,p,4);
}
static int deliver(esp016_rom_reply_gate_v0_t *g,
                   const uint8_t *bytes,uint16_t length,uint8_t chunk){
    uint16_t i;
    int total=0;
    for(i=0;i<length;i=(uint16_t)(i+chunk)){
        const uint8_t n=(uint8_t)(length-i<chunk?length-i:chunk);
        int result=esp016_rom_reply_gate_v0_feed(g,bytes+i,n);
        if(result<0)return -1;
        total+=result;
    }
    return total;
}
static int ready(esp016_rom_reply_gate_v0_t *g){
    uint16_t n=sync8(0);
    esp016_rom_reply_gate_v0_init(g);
    CK(deliver(g,wire,n,7)==8);
    CK(g->sync_replies==8 && g->state==ESP016_ROM_RX_MEM_READY);
    return 0;
}
static uint8_t expected(uint8_t step){
    return (step==0||step==4)?5u:step==6?6u:7u;
}
static int positive(uint8_t mem_end_ack){
    esp016_rom_reply_gate_v0_t g;
    uint16_t n;
    uint8_t step;
    CK(!ready(&g));
    for(step=0;step<7;step++){
        CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,step)==1);
        n=0;
        if(step!=6 || mem_end_ack)n=ack(n,expected(step));
        if(step==6)n=ohai(n);
        CK(deliver(&g,wire,n,40)>0);
        CK(g.mem_step==step+1);
    }
    CK(g.state==ESP016_ROM_RX_DONE && !g.escape);
    CK(g.mem_end_ack_seen==mem_end_ack);
    return 0;
}
int main(void){
    esp016_rom_reply_gate_v0_t g;
    uint8_t bad[100],r[10]={1,8,2,0,0,0,0,0,0,0};
    uint16_t n;
    unsigned i;
    CK(!positive(0));puts("PASS 8_ROM_SYNC_AND_7_MEM_NO_MEMEND_ACK_OHAI");
    CK(!positive(1));puts("PASS 8_ROM_SYNC_AND_7_MEM_COALESCED_ACK_OHAI");
    esp016_rom_reply_gate_v0_init(&g);
    n=sync8(0);
    CK(deliver(&g,wire,n,40)==8 && g.state==ESP016_ROM_RX_MEM_READY);
    puts("PASS USB40_MULTIFRAME_SYNC8_COALESCING");
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    n=ack(0,5);CK(deliver(&g,wire,n,1)==1 && g.mem_step==1);
    puts("PASS SINGLE_BYTE_UART_FRAGMENT_RECEIVE");
    esp016_rom_reply_gate_v0_init(&g);
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)<0);
    CK(g.state==ESP016_ROM_RX_FAULT);
    puts("PASS MEM_BEFORE_8_SYNC_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,1)<0);
    puts("PASS MEM_STEP_SKIP_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)<0);
    puts("PASS MEM_REPLAY_BEFORE_REPLY_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    n=ack(0,7);
    CK(deliver(&g,wire,n,40)<0 && g.state==ESP016_ROM_RX_FAULT);
    puts("PASS WRONG_MEM_OPCODE_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    r[1]=5;r[8]=1;n=append_slip(0,r,10);r[8]=0;
    CK(deliver(&g,wire,n,40)<0);
    puts("PASS MEM_ROM_ERROR_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    r[1]=5;r[2]=3;n=append_slip(0,r,10);r[2]=2;
    CK(deliver(&g,wire,n,40)<0);
    puts("PASS DECLARED_LENGTH_MISMATCH_DENIED");
    esp016_rom_reply_gate_v0_init(&g);
    r[1]=8;r[4]=0xC0;r[5]=0xDB;
    n=append_slip(0,r,10);
    CK(deliver(&g,wire,n,1)==1 && g.sync_replies==1);
    puts("PASS SLIP_ESCAPED_ROM_RESPONSE_ACROSS_USB_BOUNDARIES");
    esp016_rom_reply_gate_v0_init(&g);
    bad[0]=0xC0;bad[1]=0xDB;bad[2]=0xAA;bad[3]=0xC0;
    CK(esp016_rom_reply_gate_v0_feed(&g,bad,4)<0);
    puts("PASS INVALID_SLIP_ESCAPE_STICKY");
    esp016_rom_reply_gate_v0_init(&g);
    bad[0]=0xC0;memset(bad+1,0x55,99);
    CK(esp016_rom_reply_gate_v0_feed(&g,bad,40)==0);
    CK(esp016_rom_reply_gate_v0_feed(&g,bad+40,40)==0);
    CK(esp016_rom_reply_gate_v0_feed(&g,bad+80,20)<0);
    puts("PASS RX96_OVERFLOW_DENIED");
    esp016_rom_reply_gate_v0_init(&g);
    n=append_slip(0,r,10);
    for(i=0;i<8;i++){CK(deliver(&g,wire,n,40)==1 || g.state==ESP016_ROM_RX_FAULT);if(g.state==ESP016_ROM_RX_FAULT)break;}
    CK(g.state==ESP016_ROM_RX_MEM_READY);
    CK(deliver(&g,wire,n,40)<0);
    puts("PASS NINTH_SYNC_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    esp016_rom_reply_gate_v0_abort(&g);
    CK(deliver(&g,wire,n,40)<0 && g.state==ESP016_ROM_RX_FAULT);
    puts("PASS USB_LOSS_ABORT_IS_STICKY");
    CK(!ready(&g));
    for(i=0;i<6;i++){
        CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,(uint8_t)i)==1);
        n=ack(0,expected((uint8_t)i));
        CK(deliver(&g,wire,n,40)==1);
    }
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,6)==1);
    n=ack(0,6);n=ack(n,6);
    CK(deliver(&g,wire,n,40)<0);
    puts("PASS DUPLICATE_MEMEND_ACK_DENIED");
    CK(!ready(&g));
    for(i=0;i<6;i++){
        CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,(uint8_t)i)==1);
        n=ack(0,expected((uint8_t)i));
        CK(deliver(&g,wire,n,40)==1);
    }
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,6)==1);
    n=ohai(0);n=ack(n,6);
    CK(deliver(&g,wire,n,40)<0);
    puts("PASS TRAILING_LATE_ACK_AFTER_OHAI_DENIED");
    CK(!ready(&g));
    CK(esp016_rom_reply_gate_v0_note_mem_tx(&g,0)==1);
    CK(esp016_rom_reply_gate_v0_feed(&g,wire,41)<0);
    puts("PASS USB_RX_OVER40_DENIED");
    puts("ESP016_ROM_REPLY_TARGET_STREAM_NATIVE_OFFLINE=PASS_18_CASES_NO_GPIO_UART_FLASH_RF");
    return 0;
}
