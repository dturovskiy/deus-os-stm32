#include "web_dashboard_v1.h"
#include <stdio.h>
#include <string.h>
static void wipe(void *p,size_t n)
{volatile uint8_t *q=p;while(n--)*q++=0;}
static void ipv4_text(char out[16],uint32_t ip)
{
    uint8_t a[4];memcpy(a,&ip,4);
    (void)snprintf(out,16,"%u.%u.%u.%u",(unsigned)a[0],(unsigned)a[1],
                   (unsigned)a[2],(unsigned)a[3]);
}
void deus_dashboard_v1_close(deus_dashboard_v1_t *d)
{if(d)wipe(d,sizeof *d);}
int deus_dashboard_v1_init(deus_dashboard_v1_t *d,uint32_t ip,const uint8_t secret[16])
{
    static const char hex[]="0123456789abcdef";
    static const char b64[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t raw[37],any=0;size_t i,j=0;
    if(!d)return 0;
    deus_dashboard_v1_close(d);
    if(!secret||!ip||ip==UINT32_MAX)return 0;
    for(i=0;i<16;i++)any|=secret[i];
    if(!any)return 0;
    memcpy(raw,"deus:",5);
    for(i=0;i<16;i++){
        raw[5+2*i]=(uint8_t)hex[secret[i]>>4];
        raw[6+2*i]=(uint8_t)hex[secret[i]&15u];
    }
    for(i=0;i<sizeof raw;i+=3){
        uint32_t v=(uint32_t)raw[i]<<16;
        if(i+1<sizeof raw)v|=(uint32_t)raw[i+1]<<8;
        if(i+2<sizeof raw)v|=raw[i+2];
        d->expected_basic[j++]=b64[v>>18];
        d->expected_basic[j++]=b64[(v>>12)&63u];
        d->expected_basic[j++]=i+1<sizeof raw?b64[(v>>6)&63u]:'=';
        d->expected_basic[j++]=i+2<sizeof raw?b64[v&63u]:'=';
    }
    wipe(raw,sizeof raw);
    d->ipv4=ip;ipv4_text(d->host,ip);d->active=1;
    return 1;
}
static int eq(const uint8_t *p,size_t n,const char *s)
{return n==strlen(s)&&!memcmp(p,s,n);}
static int ieq(const uint8_t *p,size_t n,const char *s)
{
    size_t i;if(n!=strlen(s))return 0;
    for(i=0;i<n;i++){
        unsigned c=p[i];if(c>='A'&&c<='Z')c+=32;
        if(c!=(unsigned char)s[i])return 0;
    }
    return 1;
}
static int name(uint8_t c)
{return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-';}
int deus_dashboard_v1_frame(const uint8_t *p,size_t n)
{
    size_t i;if(!p)return -1;
    if(n>DEUS_DASHBOARD_HEADER_MAX)return -2;
    for(i=3;i<n;i++)if(!memcmp(p+i-3,"\r\n\r\n",4))return i+1==n?1:-1;
    return n==DEUS_DASHBOARD_HEADER_MAX?-2:0;
}
static deus_dashboard_response_v1_t response(unsigned code,const char *type,const char *body)
{deus_dashboard_response_v1_t r={code,type,body,strlen(body)};return r;}
static deus_dashboard_response_v1_t reject(unsigned code)
{
    return response(code,"text/plain; charset=utf-8",
        code==401?"Authentication required\n":code==403?"Forbidden\n":
        code==404?"Not found\n":code==405?"Method not allowed\n":
        code==413?"Request too large\n":code==503?"Unavailable\n":"Bad request\n");
}
static int host_eq(const uint8_t *p,size_t n,const char *host)
{
    size_t h=strlen(host);
    return (n==h&&!memcmp(p,host,h))||
        (n==h+4&&!memcmp(p,host,h)&&!memcmp(p+h,":443",4));
}
static int auth_eq(const deus_dashboard_v1_t *d,const uint8_t *p,size_t n)
{
    unsigned diff=0;size_t i;
    if(n!=58||!ieq(p,5,"basic")||p[5]!=' ')return 0;
    for(i=0;i<52;i++)diff|=(uint8_t)d->expected_basic[i]^p[6+i];
    return diff==0;
}
deus_dashboard_response_v1_t deus_dashboard_v1_request(deus_dashboard_v1_t *d,int tls,
    const uint8_t *p,size_t n,const deus_dashboard_snapshot_v1_t *s)
{
    size_t i=0,a,b,v,e,k;unsigned method,path,seen=0,authorized=0;
    char ip[16],mask[16],gw[16];int written,frame;
    if(!d||!d->active||tls!=1)return reject(403);
    wipe(d->body,sizeof d->body);
    frame=deus_dashboard_v1_frame(p,n);
    if(frame!=1)return reject(frame==-2?413:400);
    while(i<n&&name(p[i]))i++;
    if(!i||i>=n||p[i]!=' ')return reject(400);
    method=eq(p,i,"GET");
    a=++i;while(i<n&&p[i]>32&&p[i]<127)i++;
    if(i==a||i>=n||p[i++]!=' ')return reject(400);
    path=eq(p+a,i-a-1,"/")?1u:eq(p+a,i-a-1,"/api/status")?2u:0u;
    if(n-i<10||(!eq(p+i,8,"HTTP/1.0")&&!eq(p+i,8,"HTTP/1.1"))||
       p[i+8]!='\r'||p[i+9]!='\n')return reject(400);
    i+=10;
    while(i<n-2){
        unsigned bit=0;
        a=i;while(i<n&&name(p[i]))i++;
        b=i;if(a==b||i>=n||p[i++]!=':')return reject(400);
        v=i;
        while(i<n&&p[i]!='\r'){
            if(p[i]!='\t'&&(p[i]<32||p[i]>126))return reject(400);
            i++;
        }
        if(i+1>=n||p[i+1]!='\n')return reject(400);
        e=i;i+=2;
        while(v<e&&(p[v]==' '||p[v]=='\t'))v++;
        while(e>v&&(p[e-1]==' '||p[e-1]=='\t'))e--;
        k=b-a;
        if(ieq(p+a,k,"transfer-encoding")||ieq(p+a,k,"upgrade")||
           ieq(p+a,k,"expect"))return reject(400);
        if(ieq(p+a,k,"host"))bit=1;
        else if(ieq(p+a,k,"authorization"))bit=2;
        else if(ieq(p+a,k,"origin"))bit=4;
        else if(ieq(p+a,k,"content-length"))bit=8;
        else if(ieq(p+a,k,"sec-fetch-site"))bit=16;
        if(bit&&(seen&bit))return reject(400);
        seen|=bit;
        if(bit==1&&!host_eq(p+v,e-v,d->host))return reject(403);
        if(bit==2)authorized=auth_eq(d,p+v,e-v);
        if(bit==4&&(e-v<8||memcmp(p+v,"https://",8)||
                    !host_eq(p+v+8,e-v-8,d->host)))return reject(403);
        if(bit==8&&!eq(p+v,e-v,"0"))return reject(400);
        if(bit==16&&!eq(p+v,e-v,"same-origin")&&!eq(p+v,e-v,"none"))return reject(403);
    }
    if(i!=n-2||p[i]!='\r'||p[i+1]!='\n')return reject(400);
    if(!(seen&1))return reject(403);
    if(!authorized)return reject(401);
    if(!method)return reject(405);
    if(!path)return reject(404);
    if(!s||s->sta_state!=4||!s->generation||s->ipv4!=d->ipv4||
       !s->netmask||!s->gateway)return reject(503);
    ipv4_text(ip,s->ipv4);ipv4_text(mask,s->netmask);ipv4_text(gw,s->gateway);
    if(path==2){
        written=snprintf(d->body,sizeof d->body,
            "{\"service\":\"dashboard-v1\",\"control\":false,\"stm32_telemetry_available\":false,"
            "\"sta_state\":4,\"generation\":%lu,\"ipv4\":\"%s\",\"netmask\":\"%s\",\"gateway\":\"%s\","
            "\"uptime_ms\":%lu,\"min_heap_bytes\":%lu,\"min_network_stack_bytes\":%lu,"
            "\"node_frames_received\":%lu,\"node_frames_replied\":%lu,\"node_invalid_bytes\":%lu}",
            (unsigned long)s->generation,ip,mask,gw,(unsigned long)s->uptime_ms,
            (unsigned long)s->heap_min,(unsigned long)s->network_stack_min,
            (unsigned long)s->node_frames_received,(unsigned long)s->node_frames_replied,
            (unsigned long)s->node_invalid_bytes);
    }else{
        written=snprintf(d->body,sizeof d->body,
            "<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\">"
            "<title>DEUS OS Dashboard</title><style>body{font:16px system-ui;background:#10151d;color:#e6edf3;max-width:48rem;margin:2rem auto;padding:1rem}"
            "h1{color:#48dbb4}section{border:1px solid #354151;border-radius:12px;padding:1rem;margin:1rem 0}dt{color:#aab9c8}dd{margin:0 0 .8rem;font-weight:bold}a{color:#48dbb4}</style>"
            "<h1>DEUS OS</h1><p>LAN Dashboard &middot; read-only</p><section><h2>Network</h2><dl>"
            "<dt>STA</dt><dd>Connected (DHCP)</dd><dt>IPv4</dt><dd>%s</dd><dt>Netmask</dt><dd>%s</dd><dt>Gateway</dt><dd>%s</dd></dl></section>"
            "<section><h2>ESP8266</h2><dl><dt>Uptime (s)</dt><dd>%lu</dd><dt>Minimum free heap (B)</dt><dd>%lu</dd>"
            "<dt>Minimum network stack margin (B)</dt><dd>%lu</dd></dl></section>"
            "<section><h2>NodeLink observed by ESP</h2><dl><dt>Frames received / replied</dt><dd>%lu / %lu</dd><dt>Invalid bytes</dt><dd>%lu</dd></dl>"
            "<p>STM32 telemetry not yet available. Counts are not proof of current STM32 readiness.</p></section>"
            "<p><a href=/>Refresh</a> &middot; <a href=/api/status>JSON status</a></p></html>",
            ip,mask,gw,(unsigned long)(s->uptime_ms/1000u),(unsigned long)s->heap_min,
            (unsigned long)s->network_stack_min,(unsigned long)s->node_frames_received,
            (unsigned long)s->node_frames_replied,(unsigned long)s->node_invalid_bytes);
    }
    if(written<=0||(size_t)written>=sizeof d->body){wipe(d->body,sizeof d->body);return reject(503);}
    return response(200,path==2?"application/json":"text/html; charset=utf-8",d->body);
}
