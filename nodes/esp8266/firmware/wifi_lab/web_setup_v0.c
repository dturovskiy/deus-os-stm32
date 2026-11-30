#include "web_setup_v0.h"
#include <string.h>
static const char page[]=
    "<!doctype html><html lang=en><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
    "<title>Deus OS</title><style>body{font:16px system-ui;background:#10151d;color:#e6edf3;"
    "max-width:38rem;margin:3rem auto;padding:1rem}h1{color:#48dbb4}section{background:#1b2430;"
    "padding:1rem;border-radius:12px}a{color:#9ad5ff}</style>"
    "<h1>DEUS OS</h1><section><h2>Setup interface</h2>"
    "<p>ESP Web V0: read-only setup page.</p><p>STM32 status and Wi-Fi provisioning are not available in this version.</p>"
    "<a href=/api/status>Service status</a></section></html>";
static const char status_body[]="{\"service\":\"web-v0\",\"mode\":\"setup\",\"control\":false,\"provisioning\":false}";
static const char bad[]="Bad request\n", missing[]="Not found\n", denied[]="Method not allowed\n", large[]="Request too large\n";
static deus_web_response_v0_t response(unsigned s,const char *type,const char *body)
{
    deus_web_response_v0_t r={s,type,body,strlen(body)};
    return r;
}
void deus_web_v0_init(deus_web_v0_t *w,const deus_web_ops_v0_t *ops)
{
    if(!w)return;
    memset(w,0,sizeof(*w));
    if(ops)w->ops=*ops;
}
static int cleanup(deus_web_v0_t *w)
{
    /* Never short-circuit the AP cleanup when HTTP cleanup fails. */
    int a=w->ops.stop_http(w->ops.context);
    int b=w->ops.stop_ap(w->ops.context);
    w->started_ms=0u;
    w->state=(a&&b)?DEUS_WEB_OFF:DEUS_WEB_FAULT;
    return a&&b;
}
int deus_web_v0_start(deus_web_v0_t *w,const uint8_t *key,size_t n,uint32_t now)
{
    size_t i;
    if(!w||w->state!=DEUS_WEB_OFF||!key||n<DEUS_WEB_V0_KEY_MIN||
       n>DEUS_WEB_V0_KEY_MAX||!w->ops.start_ap||!w->ops.stop_ap||
       !w->ops.start_http||!w->ops.stop_http)return 0;
    for(i=0;i<n;++i)if(key[i]<33u||key[i]>126u)return 0;
    /* Entropy is an admission precondition at the local caller, not inferred
       from syntax here. No secret is copied into this state. */
    w->state=DEUS_WEB_FAULT;
    if(!w->ops.start_ap(w->ops.context,key,n)){(void)cleanup(w);return 0;}
    w->started_ms=now;
    if(w->ops.ap_ready){w->state=DEUS_WEB_STARTING;return 1;}
    if(!w->ops.start_http(w->ops.context)){(void)cleanup(w);return 0;}
    w->state=DEUS_WEB_ACTIVE;
    return 1;
}
int deus_web_v0_stop(deus_web_v0_t *w)
{
    if(!w||!w->ops.stop_http||!w->ops.stop_ap)return 0;
    if(w->state==DEUS_WEB_OFF)return 1;
    return cleanup(w); /* explicit owner cleanup also allowed from FAULT */
}
void deus_web_v0_poll(deus_web_v0_t *w,uint32_t now)
{
    int ready;
    if(!w)return;
    if(w->state==DEUS_WEB_STARTING){
        if((uint32_t)(now-w->started_ms)>=DEUS_WEB_V0_START_MS){(void)cleanup(w);return;}
        ready=w->ops.ap_ready(w->ops.context);
        if(ready<0){(void)cleanup(w);return;}
        if(ready==1){
            if(!w->ops.start_http(w->ops.context)){(void)cleanup(w);return;}
            w->state=DEUS_WEB_ACTIVE;
        }
    }
#ifndef DEUS_WIFI_WEB_ASYNC_HANDOFF_V2_ENABLE
    else if(w->state==DEUS_WEB_ACTIVE&&
       (uint32_t)(now-w->started_ms)>=DEUS_WEB_V0_TTL_MS)(void)cleanup(w);
#endif
}
static int eq(const uint8_t *p,size_t n,const char *s)
{return n==strlen(s)&&memcmp(p,s,n)==0;}
static int namechar(uint8_t c)
{return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';}
static int ieq(const uint8_t *p,size_t n,const char *s)
{
    size_t i;
    if(n!=strlen(s))return 0;
    for(i=0;i<n;++i){uint8_t c=p[i];if(c>='A'&&c<='Z')c=(uint8_t)(c+32);if(c!=(uint8_t)s[i])return 0;}
    return 1;
}
deus_web_response_v0_t deus_web_v0_request(const uint8_t *p,size_t n)
{
    size_t i=0u,m,path,end,line,colon,j;
    const char *plain="text/plain; charset=utf-8";
    if(n>DEUS_WEB_V0_REQUEST_MAX)return response(413,plain,large);
    if(!p||n<18u)return response(400,plain,bad);
    /* Exact single complete HTTP message, CRLF-only. No request bodies,
       chunking, upgrade, pipeline, arbitrary URL/query or action route. */
    while(i<n&&p[i]!=' '&&namechar(p[i]))++i;
    m=i;if(!m||i==n||p[i++]!=' ')return response(400,plain,bad);
    path=i;while(i<n&&p[i]!=' '&&p[i]>=33u&&p[i]<=126u)++i;
    end=i;if(end==path||i==n||p[i++]!=' ')return response(400,plain,bad);
    if(n-i<10u||(!eq(p+i,8u,"HTTP/1.0")&&!eq(p+i,8u,"HTTP/1.1"))||
       p[i+8u]!='\r'||p[i+9u]!='\n')return response(400,plain,bad);
    i+=10u;
    for(;;){
        if(n-i<2u)return response(400,plain,bad);
        if(p[i]=='\r'&&p[i+1u]=='\n'){i+=2u;break;}
        line=i;while(i<n&&namechar(p[i]))++i;colon=i;
        if(colon==line||i==n||p[i++]!=':')return response(400,plain,bad);
        if(ieq(p+line,colon-line,"content-length")||
           ieq(p+line,colon-line,"transfer-encoding")||
           ieq(p+line,colon-line,"upgrade"))return response(400,plain,bad);
        for(j=i;j<n&&p[j]!='\r';++j)if(p[j]!='\t'&&(p[j]<32u||p[j]>126u))return response(400,plain,bad);
        if(n-j<2u||p[j+1u]!='\n')return response(400,plain,bad);
        i=j+2u;
    }
    if(i!=n)return response(400,plain,bad);
    if(!eq(p,m,"GET"))return response(405,plain,denied);
    if(eq(p+path,end-path,"/"))return response(200,"text/html; charset=utf-8",page);
    if(eq(p+path,end-path,"/api/status"))return response(200,"application/json",status_body);
    return response(404,plain,missing);
}
