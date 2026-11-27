/* ESP01-016 STM32 TX/RX joined offline contract.
 * INPUT: exact vendor esptool ESP8266 stub binary, text7808||data904.
 * A source script/worker separately checks each segment SHA-256 before
 * invoking this C program. No actual UART, USB, ESP/STM32 Flash or RF.
 */
#include "kernel/esp016_rom_tx_gate_v0.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CK(x) do { if(!(x)){fprintf(stderr,"ESP016_TX_FAIL line %d: %s\n",__LINE__,#x);return 2;} }while(0)
static uint8_t stub[ESP016_ROM_TX_STUB_BYTES];
static uint8_t wire[7000];
static int cb(void *c,uint16_t index,uint8_t *value)
{
    const uint8_t *p=(const uint8_t *)c;
    if(!p || !value || index>=ESP016_ROM_TX_STUB_BYTES)return 0;
    *value=p[index];return 1;
}
static int absent(void *c,uint16_t i,uint8_t *v){(void)c;(void)i;(void)v;return 0;}
static void wr32(uint8_t *b,uint32_t x)
{
    b[0]=(uint8_t)x;b[1]=(uint8_t)(x>>8);
    b[2]=(uint8_t)(x>>16);b[3]=(uint8_t)(x>>24);
}
static uint16_t slip(const uint8_t *data,uint16_t n,uint8_t *out)
{
    uint16_t i,j=0;
    out[j++]=0xC0;
    for(i=0;i<n;i++){
        if(data[i]==0xC0 || data[i]==0xDB){
            out[j++]=0xDB;out[j++]=data[i]==0xC0?0xDC:0xDD;
        } else out[j++]=data[i];
    }
    out[j++]=0xC0;return j;
}
static uint16_t make_cmd(uint8_t step)
{
    uint8_t raw[3100];
    uint16_t n=0, len=0, off=0;
    uint8_t op=step==0||step==4?5:step==6?6:7;
    uint8_t xor=0xEF;
    memset(raw,0,sizeof(raw));
    raw[1]=op;
    if(step==0||step==4){
        len=16;
        wr32(raw+8,step==0?7808u:904u);
        wr32(raw+12,step==0?3u:1u);
        wr32(raw+16,3072u);
        wr32(raw+20,step==0?0x4010D000u:0x3FFFACA8u);
    } else if(step==6){
        len=8;wr32(raw+12,0x4010D004u);
    } else {
        if(step==1||step==2){off=(uint16_t)((step-1)*3072u);n=3072u;}
        else if(step==3){off=6144u;n=1664u;}
        else if(step==5){off=7808u;n=904u;}
        len=(uint16_t)(16u+n);
        wr32(raw+8,n);
        wr32(raw+12,step==5?0u:(uint32_t)(step-1u));
        memcpy(raw+24,stub+off,n);
        for(uint16_t i=0;i<n;i++)xor^=stub[off+i];
        raw[4]=xor;
    }
    raw[2]=(uint8_t)len;raw[3]=(uint8_t)(len>>8);
    return slip(raw,(uint16_t)(8u+len),wire);
}
static uint16_t make_ack(uint8_t opcode,uint8_t status,uint8_t *out)
{
    const uint8_t reply[]={1,opcode,2,0,0,0,0,0,status,0};
    return slip(reply,sizeof(reply),out);
}
static uint16_t make_ohai(uint8_t *out)
{
    const uint8_t r[]={'O','H','A','I'};
    return slip(r,sizeof(r),out);
}
static int prepare(esp016_rom_tx_gate_v0_t *tx,esp016_rom_reply_gate_v0_t *rx)
{
    uint8_t data[128];uint16_t off=0;
    esp016_rom_reply_gate_v0_init(rx);
    for(int i=0;i<8;i++)off=(uint16_t)(off+make_ack(8,0,data+off));
    for(uint16_t i=0;i<off;i+=37){
        uint8_t len=(uint8_t)(off-i<37?off-i:37);
        CK(esp016_rom_reply_gate_v0_feed(rx,data+i,len)>=0);
    }
    CK(rx->state==ESP016_ROM_RX_MEM_READY && rx->sync_replies==8u);
    CK(esp016_rom_tx_gate_v0_init(tx,cb,stub)==1);
    return 0;
}
static int deliver_command(esp016_rom_tx_gate_v0_t *tx,
                           esp016_rom_reply_gate_v0_t *rx,
                           uint16_t bytes,int fragment_size)
{
    CK(esp016_rom_tx_gate_v0_begin(tx,rx)==1);
    for(uint16_t i=0;i<bytes;i+=(uint16_t)fragment_size){
        uint8_t take=(uint8_t)(bytes-i<(uint16_t)fragment_size?
                             bytes-i:(uint16_t)fragment_size);
        int res=esp016_rom_tx_gate_v0_validate_usb40(tx,wire+i,take);
        CK(res==(i+take==bytes?1:0));
    }
    CK(tx->phase==ESP016_ROM_TX_FRAME_READY);
    CK(esp016_rom_tx_gate_v0_uart_complete(tx,rx)==1);
    CK(tx->phase==ESP016_ROM_TX_ACK_PENDING);
    return 0;
}
static int success(int no_memend_ack,int stream)
{
    esp016_rom_tx_gate_v0_t tx;esp016_rom_reply_gate_v0_t rx;
    uint16_t n,off;
    uint8_t reply[48];
    CK(!prepare(&tx,&rx));
    if(stream)CK(esp016_rom_tx_gate_v0_init_sha256_stream(&tx)==1);
    for(int step=0;step<7;step++){
        n=make_cmd((uint8_t)step);
        CK(!deliver_command(&tx,&rx,n,(step%3==0)?1:(step%3==1)?7:40));
        if(step==6){
            CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==0);
            off=0;
            if(!no_memend_ack)
                off=make_ack(6,0,reply);
            off=(uint16_t)(off+make_ohai(reply+off));
            CK(esp016_rom_reply_gate_v0_feed(&rx,reply,(uint8_t)off)>0);
            CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==1);
            CK(tx.phase==ESP016_ROM_TX_STUB_STARTED && tx.step==7u);
        } else {
            off=make_ack(step==0||step==4?5:7,0,reply);
            CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==0);
            CK(esp016_rom_reply_gate_v0_feed(&rx,reply,(uint8_t)off)==1);
            CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==1);
            CK(tx.step==(uint8_t)(step+1));
            if(stream && step==5)
                CK(tx.sha_verified==1u && tx.sha.total==8712u);
        }
    }
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)<0);
    return 0;
}
static int bad_payload(void)
{
    esp016_rom_tx_gate_v0_t tx;esp016_rom_reply_gate_v0_t rx;
    uint8_t reply[32];uint16_t n;
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);
    CK(!deliver_command(&tx,&rx,n,40));
    uint8_t an= (uint8_t)make_ack(5,0,reply);
    CK(esp016_rom_reply_gate_v0_feed(&rx,reply,an)==1);
    CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==1);
    n=make_cmd(1);
    /* Alter genuine stock stub RAM payload, leave XOR header unchanged. */
    wire[28]^=1;
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    for(uint16_t i=0;i<n;i+=40){
        uint8_t take=(uint8_t)(n-i<40?n-i:40);
        if(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire+i,take)<0)break;
    }
    CK(tx.phase==ESP016_ROM_TX_FAULT);
    CK(esp016_rom_tx_gate_v0_uart_complete(&tx,&rx)<0);
    return 0;
}
static int structural_negative(void)
{
    esp016_rom_tx_gate_v0_t tx;esp016_rom_reply_gate_v0_t rx;
    uint16_t n;
    CK(esp016_rom_tx_gate_v0_init(&tx,0,0)<0);
    CK(tx.phase==ESP016_ROM_TX_FAULT);
    esp016_rom_reply_gate_v0_init(&rx);
    CK(esp016_rom_tx_gate_v0_init(&tx,cb,stub)==1);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,41)<0);
    CK(tx.phase==ESP016_ROM_TX_FAULT);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);wire[1]=3u;
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,40)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);wire[23]^=0x01;
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,40)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);wire[20]=0xC0;
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,40)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    /* Drop the closing delimiter entirely: packet remains pending and
     * MUST NOT be considered a complete UART ROM instruction. */
    for(uint16_t i=0;i<(uint16_t)(n-1u);i+=40){
        uint8_t take=(uint8_t)((n-1u)-i<40?(n-1u)-i:40);
        CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire+i,take)==0);
    }
    CK(tx.phase==ESP016_ROM_TX_STREAM);
    esp016_rom_tx_gate_v0_abort(&tx);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,(uint8_t)n)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,1)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,(uint8_t)n)==1);
    CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)<0);
    CK(!prepare(&tx,&rx));
    n=make_cmd(0);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire,(uint8_t)n)==1);
    CK(esp016_rom_tx_gate_v0_uart_complete(&tx,&rx)==1);
    CK(esp016_rom_tx_gate_v0_uart_complete(&tx,&rx)<0);
    CK(!prepare(&tx,&rx));
    CK(esp016_rom_tx_gate_v0_init(&tx,absent,0)==1);
    n=make_cmd(0);CK(!deliver_command(&tx,&rx,n,40));
    uint8_t reply[24];uint8_t len=(uint8_t)make_ack(5,0,reply);
    CK(esp016_rom_reply_gate_v0_feed(&rx,reply,len)==1);
    CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==1);
    n=make_cmd(1);
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)==1);
    for(uint16_t i=0;i<n;i+=40){
        uint8_t take=(uint8_t)(n-i<40?n-i:40);
        if(esp016_rom_tx_gate_v0_validate_usb40(&tx,wire+i,take)<0)break;
    }
    CK(tx.phase==ESP016_ROM_TX_FAULT);
    return 0;
}
static int stream_changed_stub_denied_before_memend(void)
{
    esp016_rom_tx_gate_v0_t tx;
    esp016_rom_reply_gate_v0_t rx;
    uint8_t original=stub[1234],reply[32];
    uint16_t n;
    CK(!prepare(&tx,&rx));
    CK(esp016_rom_tx_gate_v0_init_sha256_stream(&tx)==1);
    stub[1234]^=1u; /* XOR is recomputed; only SHA-256 detects this */
    for(int i=0;i<6;i++){
        n=make_cmd((uint8_t)i);
        CK(!deliver_command(&tx,&rx,n,40));
        uint8_t z=(uint8_t)make_ack(i==0||i==4?5u:7u,0,reply);
        CK(esp016_rom_reply_gate_v0_feed(&rx,reply,z)==1);
        if(i==5){
            CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)<0);
            CK(tx.phase==ESP016_ROM_TX_FAULT);
            CK(tx.sha.state==3u);
            CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)<0);
        } else CK(esp016_rom_tx_gate_v0_advance(&tx,&rx)==1);
    }
    stub[1234]=original;
    return 0;
}
static int stream_premature_execute_denied(void)
{
    esp016_rom_tx_gate_v0_t tx;
    esp016_rom_reply_gate_v0_t rx;
    CK(!prepare(&tx,&rx));
    CK(esp016_rom_tx_gate_v0_init_sha256_stream(&tx)==1);
    tx.step=6u;
    rx.mem_step=6u;
    CK(esp016_rom_tx_gate_v0_begin(&tx,&rx)<0);
    CK(tx.phase==ESP016_ROM_TX_FAULT);
    return 0;
}
int main(int argc,char **argv)
{
    FILE *f;
    CK(argc==2);
    f=fopen(argv[1],"rb");
    CK(f!=0);
    CK(fread(stub,1,sizeof(stub),f)==sizeof(stub));
    CK(fgetc(f)==EOF);
    CK(fclose(f)==0);
    CK(!success(0,0));
    puts("PASS FULL_EXACT_STOCK_STUB_7_MEM_STEPS_WITH_8_SYNC_AND_COALESCED_OHAI");
    CK(!success(1,0));
    puts("PASS MEM_END_ACK_LOST_EXACT_OHAI_REQUIRED");
    CK(!success(0,1));
    puts("PASS SHA256_STREAM_EXACT_PINNED_STUB_AND_OHAI");
    CK(!success(1,1));
    puts("PASS SHA256_STREAM_WITHOUT_MEMEND_ACK");
    CK(!stream_changed_stub_denied_before_memend());
    puts("PASS RECOMPUTED_XOR_BUT_WRONG_SHA256_STOPS_BEFORE_MEM_END");
    CK(!stream_premature_execute_denied());
    puts("PASS PREMATURE_MEM_END_SHA_NOT_VERIFIED_DENIED");
    CK(!bad_payload());
    puts("PASS STOCK_RAM_PAYLOAD_MUTATION_DENIED_BEFORE_FRAME_CLOSURE");
    CK(!structural_negative());
    puts("PASS USB40_OPCODE_ADDRESS_CHECKSUM_TRUNCATION_AND_REPLAY_FAIL_CLOSED");
    puts("ESP016_STM32_ROM_TX_GATE_NATIVE_OFFLINE=PASS_NO_UART_USB_ROM_FLASH_RF");
    return 0;
}
