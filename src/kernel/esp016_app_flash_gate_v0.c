/* STM32 ESP01-016 app-only FLASH streaming grammar, NO DEVICE I/O.
 * Mandatory whole-image SHA256 preflight precedes any FLASH_BEGIN.
 * Each full DATA packet is retained in SRAM until its 1024B SHA256
 * matches a firmware-pinned 128-bit prefix; XOR alone never authorizes
 * the UART frame. Final on-chip MD5 is still mandatory after real Flash.
 * The ROM/Flash gate here does not grant physical owner authorization.
 */
#include "kernel/esp016_app_flash_gate_v0.h"
#if defined(ESP016_APPFLASH_OPEN_STA_V1) && ESP016_APPFLASH_OPEN_STA_V1==1
#include "kernel/esp016_app_block_sha128_open_sta_v1.h"
/* Real Mac SDK3.4 Xtensa 441360B app: source-locked, no USB-selected
 * profile. Final 432nd DATA has 16 real bytes + 1008 FF padding. */
static const uint8_t pinned_app_sha256[32] = {
 0x7B,0x5E,0xED,0x0E,0xEB,0xBB,0x05,0xAA,
 0x35,0xE0,0xEC,0xCE,0x35,0x58,0x9D,0xEF,
 0x7F,0x2F,0x4F,0xDF,0x22,0x25,0x65,0x96,
 0x1F,0xBE,0xF1,0x39,0x71,0xC2,0x50,0xAF
};
static const uint8_t app_md5[16] = {
 0xCD,0xCB,0x19,0x64,0x2E,0x51,0xC7,0xE0,
 0xB1,0xBF,0x48,0x02,0x46,0x32,0xB8,0x88
};
#else
#include "kernel/esp016_app_block_sha128_v0.h"
/* SHA-256 of the ORIGINAL 436448B app. Never supplied via USB. */
static const uint8_t pinned_app_sha256[32] = {
 0x54,0x1F,0xB4,0xF3,0xA1,0x02,0x68,0x56,
 0x11,0xE8,0x39,0xA2,0x1F,0x68,0x90,0x98,
 0x39,0x2C,0x74,0x54,0x2E,0xDC,0x53,0xB8,
 0x8C,0x41,0x28,0xEB,0x2F,0xE8,0x20,0x70
};
static const uint8_t app_md5[16] = {
 0xF4,0x6A,0x11,0xEB,0x5C,0x0F,0xC2,0x82,
 0xCE,0x79,0x72,0xF1,0xF4,0x1B,0x01,0xAC
};
#endif
static int stop(esp016_app_flash_gate_v0_t *g)
{
 if(g != (esp016_app_flash_gate_v0_t *)0)
  g->phase=ESP016_APPFLASH_FAULT;
 return -1;
}
static uint8_t opcode(const esp016_app_flash_gate_v0_t *g)
{
 if(g->phase==ESP016_APPFLASH_BEGIN_READY)return 2u;
 if(g->phase==ESP016_APPFLASH_DATA_READY)return 3u;
 if(g->phase==ESP016_APPFLASH_END_READY)return 4u;
 return 0x13u;
}
static uint16_t payload_len(uint8_t op)
{
 if(op==2u || op==0x13u)return 16u;
 if(op==3u)return 1040u;
 return 4u;
}
static uint32_t u32_arg(const esp016_app_flash_gate_v0_t *g,uint8_t arg)
{
 if(g->op==2u){
  if(arg==0u)return ESP016_APPFLASH_BYTES;
  if(arg==1u)return ESP016_APPFLASH_BLOCKS;
  if(arg==2u)return ESP016_APPFLASH_BLOCK;
  return ESP016_APPFLASH_OFFSET;
 }
 if(g->op==3u){
  if(arg==0u)return ESP016_APPFLASH_BLOCK;
  if(arg==1u)return g->block;
  return 0u;
 }
 if(g->op==4u)return 1u; /* FLASH_END must not reboot ESP. */
 if(arg==0u)return ESP016_APPFLASH_OFFSET;
 if(arg==1u)return ESP016_APPFLASH_BYTES;
 return 0u;
}
static int byte_decoded(esp016_app_flash_gate_v0_t *g,uint8_t v)
{
 uint16_t pos=g->tx_decoded;
 uint8_t expected;
 if(pos>=g->tx_expected)return stop(g);
 if(pos==0u)expected=0u;
 else if(pos==1u)expected=g->op;
 else if(pos==2u)expected=(uint8_t)payload_len(g->op);
 else if(pos==3u)expected=(uint8_t)(payload_len(g->op)>>8);
 else if(pos>=4u && pos<8u){
  g->checksum_rx|=(uint32_t)v<<(8u*(pos-4u));
  ++g->tx_decoded;return 1;
 }
 else if(pos<8u+(g->op==4u?4u:16u)){
  uint16_t rel=(uint16_t)(pos-8u);
  uint32_t arg=u32_arg(g,(uint8_t)(rel/4u));
  expected=(uint8_t)(arg>>(8u*(rel&3u)));
 }
 else if(g->op==3u){
  uint16_t index=(uint16_t)(pos-24u);
  /* The chosen fixed image has one final block of real bytes followed
   * only by FF; no caller-provided length or Flash-range extension. */
  if(g->block==ESP016_APPFLASH_BLOCKS-1u &&
     index>=ESP016_APPFLASH_FINAL_BYTES && v!=0xFFu)
   return stop(g);
  /* SHA of 1024B including profile-specific final FF padding.
   * The entire SLIP frame is staged; UART has not transmitted a byte. */
  if(esp016_sha256_stream_v0_update(&g->block_sha,&v,1u)!=1)
   return stop(g);
  g->tx_xor^=v;
  ++g->tx_decoded;
  return 1;
 }
 else return stop(g);
 if(v!=expected)return stop(g);
 ++g->tx_decoded;
 return 1;
}
int esp016_app_flash_gate_v0_init(
 esp016_app_flash_gate_v0_t *g,
 const esp016_rom_reply_gate_v0_t *rom)
{
 if(g==(esp016_app_flash_gate_v0_t *)0)return -1;
 g->phase=ESP016_APPFLASH_FAULT;
 if(rom==(const esp016_rom_reply_gate_v0_t *)0 ||
    rom->state!=ESP016_ROM_RX_DONE || rom->mem_step!=7u ||
    rom->sync_replies!=8u || rom->in_frame!=0u)
  return -1;
 g->phase=ESP016_APPFLASH_PREFLIGHT;
 esp016_sha256_stream_v0_init(&g->preflight_sha);
 esp016_sha256_stream_v0_init(&g->block_sha);
 g->block=0u;
 g->tx_staged=0u;g->uart_submitted=0u;
 g->tx_decoded=0u;g->tx_expected=0u;g->tx_wire=0u;
 g->tx_started=0u;g->tx_escape=0u;g->tx_ended=0u;
 g->tx_xor=0xEFu;g->checksum_rx=0u;
 g->rx_started=0u;g->rx_escape=0u;g->rx_count=0u;g->rx_wire=0u;
 g->op=0u;
 return 1;
}
int esp016_app_flash_gate_v0_preflight(
 esp016_app_flash_gate_v0_t *g,const uint8_t *app,uint8_t n)
{
 if(g==(esp016_app_flash_gate_v0_t *)0 ||
    app==(const uint8_t *)0 || n==0u ||
    n>ESP016_APPFLASH_USB_MAX ||
    g->phase!=ESP016_APPFLASH_PREFLIGHT)return stop(g);
 if(g->preflight_sha.total > ESP016_APPFLASH_BYTES ||
    (uint32_t)n > ESP016_APPFLASH_BYTES-g->preflight_sha.total)
    return stop(g);
 if(esp016_sha256_stream_v0_update(&g->preflight_sha,app,n)!=1)
    return stop(g);
 if(g->preflight_sha.total==ESP016_APPFLASH_BYTES){
  if(esp016_sha256_stream_v0_check(&g->preflight_sha,
       pinned_app_sha256)!=1)return stop(g);
  g->phase=ESP016_APPFLASH_BEGIN_READY;
  return 1;
 }
 return 0;
}
int esp016_app_flash_gate_v0_tx(
 esp016_app_flash_gate_v0_t *g,const uint8_t *wire,uint8_t n)
{
 uint8_t i;
 if(g==(esp016_app_flash_gate_v0_t *)0 ||
    wire==(const uint8_t *)0 || n==0u ||
    n>ESP016_APPFLASH_USB_MAX)return stop(g);
 if(g->phase!=ESP016_APPFLASH_TX_STREAM){
  if(g->phase!=ESP016_APPFLASH_BEGIN_READY &&
     g->phase!=ESP016_APPFLASH_DATA_READY &&
     g->phase!=ESP016_APPFLASH_END_READY &&
     g->phase!=ESP016_APPFLASH_MD5_READY) return stop(g);
  g->op=opcode(g);
  g->tx_expected=(uint16_t)(8u+payload_len(g->op));
  g->tx_decoded=0u;g->tx_wire=0u;
  g->tx_started=0u;g->tx_escape=0u;g->tx_ended=0u;
  g->tx_xor=0xEFu;g->checksum_rx=0u;
  g->tx_staged=0u;g->uart_submitted=0u;
  if(g->op==3u)esp016_sha256_stream_v0_init(&g->block_sha);
  g->phase=ESP016_APPFLASH_TX_STREAM;
 }
 for(i=0u;i<n;++i){
  uint8_t v=wire[i];
  if(g->tx_ended!=0u || g->tx_wire==0xFFFFu) return stop(g);
  ++g->tx_wire;
  if(g->tx_staged>=ESP016_APPFLASH_WIRE_MAX)return stop(g);
  g->tx_frame[g->tx_staged++]=v;
  if(g->tx_started==0u){
   if(v!=0xC0u)return stop(g);
   g->tx_started=1u;continue;
  }
  if(g->tx_escape!=0u){
   if(v!=0xDCu && v!=0xDDu)return stop(g);
   g->tx_escape=0u;
   if(byte_decoded(g,v==0xDCu?0xC0u:0xDBu)<0)return -1;
  } else if(v==0xDBu)g->tx_escape=1u;
  else if(v==0xC0u){
   if(g->tx_decoded!=g->tx_expected ||
      g->checksum_rx!=(g->op==3u?g->tx_xor:0u))
    return stop(g);
   if(g->op==3u){
    uint8_t digest[32];
    if(g->block_sha.total!=ESP016_APPFLASH_BLOCK ||
       esp016_sha256_stream_v0_final(&g->block_sha,digest)!=1 ||
#if defined(ESP016_APPFLASH_OPEN_STA_V1) && ESP016_APPFLASH_OPEN_STA_V1==1
       esp016_app_block_sha128_open_sta_v1_match(g->block,digest)!=1)
#else
       esp016_app_block_sha128_v0_match(g->block,digest)!=1)
#endif
       return stop(g);
   }
   g->tx_ended=1u;
  } else if(byte_decoded(g,v)<0)return -1;
 }
 if(g->tx_ended!=0u){
  g->phase=ESP016_APPFLASH_TX_COMPLETE;
  return 1;
 }
 return 0;
}
int esp016_app_flash_gate_v0_uart_span(
 const esp016_app_flash_gate_v0_t *g,uint16_t offset,
 const uint8_t **p,uint8_t *n)
{
 uint16_t remain;
 if(g==(const esp016_app_flash_gate_v0_t *)0 ||
    p==(const uint8_t **)0 || n==(uint8_t *)0 ||
    g->phase!=ESP016_APPFLASH_TX_COMPLETE ||
    offset!=g->uart_submitted || offset>=g->tx_staged)return -1;
 remain=(uint16_t)(g->tx_staged-offset);
 *p=g->tx_frame+offset;
 *n=(uint8_t)(remain>40u?40u:remain);
 return 1;
}
int esp016_app_flash_gate_v0_uart_note_write(
 esp016_app_flash_gate_v0_t *g,uint8_t n)
{
 if(g==(esp016_app_flash_gate_v0_t *)0 || n==0u ||
    n>40u || g->phase!=ESP016_APPFLASH_TX_COMPLETE ||
    g->uart_submitted>g->tx_staged ||
    (uint16_t)n>g->tx_staged-g->uart_submitted)return stop(g);
 g->uart_submitted=(uint16_t)(g->uart_submitted+n);
 return 1;
}
int esp016_app_flash_gate_v0_uart_complete(
 esp016_app_flash_gate_v0_t *g)
{
 if(g==(esp016_app_flash_gate_v0_t *)0 ||
    g->phase!=ESP016_APPFLASH_TX_COMPLETE ||
    g->tx_ended!=1u ||
    g->uart_submitted!=g->tx_staged)return stop(g);
 g->phase=ESP016_APPFLASH_RX_WAIT;
 g->rx_count=0u;g->rx_wire=0u;
 g->rx_started=0u;g->rx_escape=0u;
 return 1;
}
static int finalize_reply(esp016_app_flash_gate_v0_t *g)
{
 const uint8_t *p=g->rx;
 uint8_t n=g->rx_count;
 uint8_t expected=(uint8_t)(g->op==0x13u?26u:10u);
 uint8_t i;
 if(n!=expected || p[0]!=1u || p[1]!=g->op ||
    p[2]!=(uint8_t)(n-8u) || p[3]!=0u ||
    p[4]!=0u||p[5]!=0u||p[6]!=0u||p[7]!=0u ||
    p[n-2u]!=0u || p[n-1u]!=0u)return stop(g);
 if(g->op==0x13u){
  for(i=0u;i<16u;i++)
   if(p[8u+i]!=app_md5[i])return stop(g);
  g->phase=ESP016_APPFLASH_FINISHED;
 } else if(g->op==2u)
  g->phase=ESP016_APPFLASH_DATA_READY;
 else if(g->op==3u){
  ++g->block;
  g->phase=g->block==ESP016_APPFLASH_BLOCKS?
    ESP016_APPFLASH_END_READY:ESP016_APPFLASH_DATA_READY;
 } else if(g->op==4u)
  g->phase=ESP016_APPFLASH_MD5_READY;
 else return stop(g);
 return 1;
}
int esp016_app_flash_gate_v0_rx(
 esp016_app_flash_gate_v0_t *g,const uint8_t *wire,uint8_t n)
{
 uint8_t i;
 if(g==(esp016_app_flash_gate_v0_t *)0 ||
    wire==(const uint8_t *)0 || n==0u ||
    n>ESP016_APPFLASH_USB_MAX ||
    g->phase!=ESP016_APPFLASH_RX_WAIT)return stop(g);
 for(i=0u;i<n;i++){
  uint8_t v=wire[i];
  if(g->phase!=ESP016_APPFLASH_RX_WAIT ||
     g->rx_wire==0xFFu)return stop(g);
  ++g->rx_wire;
  if(g->rx_started==0u){
   if(v!=0xC0u)return stop(g);
   g->rx_started=1u;continue;
  }
  if(g->rx_escape!=0u){
   if(v!=0xDCu && v!=0xDDu)return stop(g);
   g->rx_escape=0u;
   if(g->rx_count>=ESP016_APPFLASH_RX_MAX)return stop(g);
   g->rx[g->rx_count++]=v==0xDCu?0xC0u:0xDBu;
  } else if(v==0xDBu)g->rx_escape=1u;
  else if(v==0xC0u){
   if(finalize_reply(g)<0)return -1;
  } else {
   if(g->rx_count>=ESP016_APPFLASH_RX_MAX)return stop(g);
   g->rx[g->rx_count++]=v;
  }
 }
 return g->phase==ESP016_APPFLASH_RX_WAIT?0:1;
}
void esp016_app_flash_gate_v0_abort(
 esp016_app_flash_gate_v0_t *g){(void)stop(g);}
