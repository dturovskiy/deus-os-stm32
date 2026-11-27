#include "node_ram_v0.h"
#include <string.h>
static uint16_t rd16(const uint8_t *p)
{return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static void wr16(uint8_t *p,uint16_t n)
{p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void wr32(uint8_t *p,uint32_t n)
{for(unsigned i=0;i<4u;++i)p[i]=(uint8_t)(n>>(8u*i));}
void deus_node_ram_v0_clear(deus_node_ram_v0_t *r)
{memset(r,0,sizeof(*r));}
static void error(const dnl_frame_t *req,dnl_frame_t *out,uint8_t code)
{out->type=DNL_ERROR;out->payload_length=2u;out->payload[0]=code;out->payload[1]=req->type;}
void deus_node_ram_v0_execute(deus_node_ram_v0_t *r,
 const dnl_frame_t *req,dnl_frame_t *out)
{
 uint16_t offset,n;
 memset(out,0,sizeof(*out));
 out->session_id=req->session_id;out->sequence=req->sequence;
 out->type=(uint8_t)(req->type|0x80u);
 if(r->used>DEUS_NODE_RAM_CAPACITY){error(req,out,DNL_ERR_NOT_READY);return;}
 switch(req->type){
 case DEUS_RAM_CAPS:
  if(req->payload_length!=0u)break;
  out->payload_length=6u;out->payload[0]=1u;out->payload[1]=0u;
  wr16(out->payload+2,DEUS_NODE_RAM_CAPACITY);
  out->payload[4]=DEUS_NODE_RAM_APPEND_MAX;out->payload[5]=DEUS_NODE_RAM_READ_MAX;
  return;
 case DEUS_RAM_CLEAR:
  if(req->payload_length!=0u)break;
  deus_node_ram_v0_clear(r);return;
 case DEUS_RAM_APPEND:
  if(req->payload_length<3u||req->payload_length>DNL_MAX_PAYLOAD)break;
  offset=rd16(req->payload);n=(uint16_t)(req->payload_length-2u);
  if(offset!=r->used||n>DEUS_NODE_RAM_CAPACITY-r->used)break;
  memcpy(r->bytes+r->used,req->payload+2,n);
  r->used=(uint16_t)(r->used+n);
  out->payload_length=2u;wr16(out->payload,r->used);return;
 case DEUS_RAM_READ:
  if(req->payload_length!=3u)break;
  offset=rd16(req->payload);n=req->payload[2];
  if(n==0u||n>DEUS_NODE_RAM_READ_MAX||offset>r->used||n>r->used-offset)break;
  out->payload_length=(uint8_t)(3u+n);wr16(out->payload,offset);
  out->payload[2]=(uint8_t)n;memcpy(out->payload+3,r->bytes+offset,n);return;
 case DEUS_RAM_CRC32:
  if(req->payload_length!=0u)break;
  out->payload_length=6u;wr16(out->payload,r->used);
  wr32(out->payload+2,dnl_crc32_ieee(r->bytes,r->used));return;
 default:error(req,out,DNL_ERR_UNSUPPORTED);return;
 }
 error(req,out,DNL_ERR_BAD_PAYLOAD);
}
