/* Included only by the V5 permanent-owner mock test. Real SDK mbedTLS;
 * simulated RF/USB/UART and synthetic directional KX root, no device I/O. */
#include "mbedtls/entropy.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"
static mbedtls_entropy_context dash_entropy;
static int dash_qualified;
static void dash_root(uint8_t p[32])
{unsigned i;for(i=0;i<32u;i++)p[i]=(uint8_t)(i+1u);}
static int dq(void *p){(void)p;on_worker();return dash_qualified;}
static int dr(void *p,unsigned char *b,size_t n)
{on_worker();return mbedtls_entropy_func(p,b,n);}
static int dm(void *p,deus_dashboard_snapshot_v1_t *s)
{(void)p;on_worker();s->heap_min=55040;s->network_stack_min=1504;
 s->node_frames_received=rt.frames_received;s->node_frames_replied=rt.frames_replied;s->node_invalid_bytes=rt.invalid_bytes;return 1;}
int deus_web_pair_crypto_sdk_v0_derive_with_rng(const uint8_t *peer,uint8_t *pub,uint8_t *psk,
 uint8_t *root,int (*rng)(void *,unsigned char *,size_t),void *ctx)
{
 uint8_t sample[32];on_worker();C(rng(ctx,sample,sizeof sample)==0);
 memset(sample,0,sizeof sample);dash_root(root);
 return deus_web_pair_crypto_sdk_v0_derive(peer,pub,psk);
}
static int dash_op(uint8_t sel,uint32_t word)
{
 uint8_t req[DNL_MAX_FRAME],rep[DNL_MAX_FRAME],cache[DNL_MAX_FRAME];size_t n,m,z;
 dnl_frame_t f;deus_wifi_diag_v3_t before,after;
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,word,sel,DEUS_SVC_DASHBOARD,now,req,sizeof req,&n)==DNL_OK);
 C(dnl_decode(req,n,&f)==DNL_OK&&f.payload_length==6&&f.payload[4]==sel&&f.payload[5]==4);
 deus_wifi_async_v3_diag(&a,&before);
 C(process(req,n,rep,&m)==DEUS_WIFI_DEFERRED&&!m);
 C(process(req,n,rep,&m)==DNL_DROP&&!m);
 step(now);
 C(deus_wifi_async_v3_uart_poll(&a,now,rep,sizeof rep,&m)==DNL_OK&&m);
 C(process(req,n,cache,&z)==DNL_OK&&z==m&&!memcmp(cache,rep,m));
 deus_wifi_async_v3_diag(&a,&after);C(after.submitted==before.submitted+1&&after.completed==before.completed+1);
 int rc=deus_node_wifi_client_v0_receive(&client,&ctrl,rep,m,now);
 C(rc==DNL_OK||rc==DNL_REMOTE_ERROR);
 if(rc==DNL_OK)C(client.last_reply.major==4&&client.last_reply.ap_index==sel);
 return rc==DNL_OK;
}
static uint32_t dash_rd(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void dash_wr(uint8_t *p,uint32_t v){for(unsigned i=0;i<4u;i++)p[i]=(uint8_t)(v>>(8u*i));}
static void dash_tag(const char *label,const uint8_t *offer,const uint8_t *utc,const uint8_t *fp,uint8_t *tag)
{
 uint8_t root[32],msg[100];size_t n=strlen(label);dash_root(root);
 memcpy(msg,label,n);memcpy(msg+n,offer,32);memcpy(msg+n+32,utc,8);n+=40;
 if(fp){memcpy(msg+n,fp,32);n+=32;}
 C(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),root,32,msg,n,tag)==0);
 memset(root,0,sizeof root);
}
static void dash_boot(int configure)
{
 deus_wifi_dashboard_provider_v1_t provider={&dash_entropy,dq,dr,dm};
 boot_v3(1);dash_qualified=1;dashboard_test_loopback=1;
 if(configure){C(deus_wifi_node_sdk_bridge_dashboard_configure(&provider));C(!deus_wifi_node_sdk_bridge_dashboard_configure(&provider));}
 activate();submit=1;step(300);step(301);step(1051);
 event(SYSTEM_EVENT_AP_STOP);ap_up=0;step(1052);step(1053);step(1054);
 C(joins==1&&starts==2&&stops==1);
 event(SYSTEM_EVENT_STA_CONNECTED);sta_up=1;event(SYSTEM_EVENT_STA_GOT_IP);step(1055);
 C(op(DEUS_WIFI_CMD_STA_STATUS,0,0)&&client.last_reply.state==DEUS_STA_IP_READY&&client.last_reply.sta_ipv4==0x0100007f);
}
static void dash_offer(uint8_t offer[32])
{
 C(dash_op(DEUS_DASH_SVC_OPEN,0)&&client.last_reply.state==DEUS_DASH_ENROLL_TIME);
 for(unsigned i=0;i<8u;i++){C(dash_op(DEUS_DASH_SVC_OFFER,i));dash_wr(offer+4u*i,client.last_reply.generation);}
 C(!memcmp(offer+16,(const uint8_t[]){127,0,0,1,255,0,0,0,127,0,0,1,0,0,0,1},16));
}
static void dashboard_service_tests(void)
{
 uint8_t offer[32],msg[40]={0,0,0,0,0x6b,0x0c,0xbc,0x80},proof[64],fp[32],confirm[32],der[1024],raw[DNL_MAX_FRAME];
 size_t n;uint32_t length;dnl_frame_t f;
 mbedtls_entropy_init(&dash_entropy);
 dash_boot(0);C(!dash_op(DEUS_DASH_SVC_OPEN,0));
 dash_boot(1);C(dash_op(DEUS_DASH_SVC_STATUS,0)&&client.last_reply.generation==1);
 C(deus_wifi_ext_make_request_v0(DEUS_SVC_WORD_OP,1,1,0,27,4,&f)==DEUS_WIFI_EXT_BAD_MESSAGE);
 C(deus_wifi_ext_make_request_v0(DEUS_SVC_WORD_OP,1,1,256,14,4,&f)==DEUS_WIFI_EXT_BAD_MESSAGE);
 C(deus_wifi_ext_make_request_v0(DEUS_SVC_WORD_OP,1,1,0,0,3,&f)==DEUS_WIFI_EXT_BAD_MESSAGE);
 dash_offer(offer);C(!dash_op(DEUS_DASH_SVC_TIME_FIRST+1,0));
 C(dash_op(DEUS_DASH_SVC_STATUS,0)&&client.last_reply.state==DEUS_DASH_ENROLL_OFF&&!client.last_reply.generation);
 dash_boot(1);step(300000);C(dash_op(DEUS_DASH_SVC_STATUS,0)&&!client.last_reply.generation);C(!dash_op(DEUS_DASH_SVC_OPEN,0));
 dash_boot(1);hello();step(now+1);C(!dash_op(DEUS_DASH_SVC_OPEN,0));C(joins==1&&leaves==0);ping();
 dash_boot(1);dash_offer(offer);dash_qualified=0;step(now+1);C(dash_op(DEUS_DASH_SVC_STATUS,0)&&client.last_reply.state==0);
 dash_boot(1);dash_offer(offer);
 dash_tag("DEUS-DASH-V1/time",offer,msg,NULL,msg+8);
 for(unsigned i=0;i<10;i++){C(dash_op(DEUS_DASH_SVC_TIME_FIRST+i,dash_rd(msg+4*i)));C(client.last_reply.count==i+1);}
 C(dash_op(DEUS_DASH_SVC_TIME_COMMIT,0)&&client.last_reply.state==DEUS_DASH_ENROLL_CERT);
 C(dash_op(DEUS_DASH_SVC_CERT_LENGTH,0));length=client.last_reply.generation;C(length>0&&length<=sizeof der);
 for(unsigned i=0;i<(length+3)/4;i++){C(dash_op(DEUS_DASH_SVC_CERT_WORD,i));dash_wr(der+4*i,client.last_reply.generation);}
 for(unsigned i=length;i<((length+3u)&~3u);i++)C(der[i]==0);
 for(unsigned i=0;i<16;i++){C(dash_op(DEUS_DASH_SVC_PROOF,i));dash_wr(proof+4*i,client.last_reply.generation);}
 C(mbedtls_sha256_ret(der,length,fp,0)==0&&!memcmp(fp,proof,32));
 dash_tag("DEUS-DASH-V1/device",offer,msg,fp,confirm);C(!memcmp(confirm,proof+32,32));
 dash_tag("DEUS-DASH-V1/confirm",offer,msg,fp,confirm);
 for(unsigned i=0;i<8;i++)C(dash_op(DEUS_DASH_SVC_CONFIRM_FIRST+i,dash_rd(confirm+4*i)));
 C(dash_op(DEUS_DASH_SVC_CONFIRM_COMMIT,0)&&client.last_reply.state==DEUS_DASH_ENROLL_ACTIVE);
 C(dash_op(DEUS_DASH_SVC_STATUS,0)&&client.last_reply.state==DEUS_DASH_ENROLL_ACTIVE&&!client.last_reply.generation);
 hello();step(now+1);C(dash_op(DEUS_DASH_SVC_STATUS,0)&&client.last_reply.state==0);C(joins==1&&leaves==0);ping();
 C(deus_node_wifi_client_v0_request(&client,&ctrl,DEUS_SVC_WORD_OP,1,DEUS_DASH_SVC_OPEN,4,now,raw,sizeof raw,&n)==DNL_BAD_MESSAGE&&!n);
 dashboard_test_loopback=0;mbedtls_entropy_free(&dash_entropy);
 puts("DASHBOARD_TYPED_DNL_NETWORK_OWNER_INTEGRATION_PASS DEVICE_IO=NONE");
}
