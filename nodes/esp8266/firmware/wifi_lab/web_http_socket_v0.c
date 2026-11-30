#include "web_http_socket_v0.h"
#include "wifi_scan_v0.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "lwip/sockets.h"
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static int nonblock(int fd)
{
    int flags=fcntl(fd,F_GETFL,0);
    return flags>=0&&fcntl(fd,F_SETFL,flags|O_NONBLOCK)==0;
}
static int wouldblock(void){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
static int release(int *fd){int old=*fd;*fd=-1;if(old<0)return 1;DEUS_V3_TRACE(DEUS_V3_HTTP_CLOSE);return close(old)==0;}
static void wipe_request(deus_web_http_socket_v0_t *s)
{
    volatile uint8_t *p=s->request;size_t n=sizeof(s->request);while(n--)*p++=0;
}
static int end_client(deus_web_http_socket_v0_t *s)
{
    int ok=release(&s->client);
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    if(!s->join_ready||!ok){deus_web_join_v1_wipe(&s->join);s->join_ready=0;}
#endif
    wipe_request(s);
    memset(s->header,0,sizeof(s->header));
    memset(&s->response,0,sizeof(s->response));
    s->used=s->header_length=s->header_sent=s->body_sent=0;
    s->accepted_ms=0;
    return ok;
}
void deus_web_http_socket_init(deus_web_http_socket_v0_t *s)
{if(s){memset(s,0,sizeof(*s));s->listener=s->client=-1;}}
int deus_web_http_socket_stop(deus_web_http_socket_v0_t *s)
{
    int a,b;if(!s)return 0;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    s->join_ready=0;
#endif
    a=end_client(s);b=release(&s->listener);s->port=0;
    return a&&b;
}
int deus_web_http_socket_start(deus_web_http_socket_v0_t *s,uint32_t ip,uint16_t port)
{
    struct sockaddr_in a; socklen_t len=sizeof(a);
    if(!s||s->listener>=0||s->client>=0||ip==0||ip==UINT32_MAX)return 0;
    memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_addr.s_addr=ip;a.sin_port=htons(port);
    DEUS_V3_TRACE(DEUS_V3_HTTP_OPEN);
    s->listener=socket(AF_INET,SOCK_STREAM,0);
    if(s->listener<0)return 0;
    DEUS_V3_TRACE(DEUS_V3_HTTP_BIND);
    if(!nonblock(s->listener)||bind(s->listener,(struct sockaddr *)&a,sizeof(a))!=0||
       listen(s->listener,1)!=0||getsockname(s->listener,(struct sockaddr *)&a,&len)!=0||
       a.sin_addr.s_addr!=ip){(void)deus_web_http_socket_stop(s);return 0;}
    s->port=ntohs(a.sin_port);
    return s->port!=0;
}
static const char *reason(unsigned code)
{
    switch(code){case 200:return "OK";case 400:return "Bad Request";case 404:return "Not Found";
    case 403:return "Forbidden";case 405:return "Method Not Allowed";case 413:return "Payload Too Large";default:return "Error";}
}
static int prepare(deus_web_http_socket_v0_t *s,int oversize)
{
    int n;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    s->response=deus_web_v1_request(s->request,oversize?DEUS_WEB_V1_REQUEST_MAX+1u:s->used,&s->join);
#else
    s->response=deus_web_v0_request(s->request,oversize?DEUS_WEB_V0_REQUEST_MAX+1u:s->used);
#endif
    n=snprintf(s->header,sizeof(s->header),
       "HTTP/1.0 %u %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n",
       s->response.status,reason(s->response.status),s->response.content_type,(unsigned long)s->response.length);
    wipe_request(s);
    if(n<=0||(size_t)n>=sizeof(s->header))return 0;
    s->header_length=(size_t)n;return 1;
}
int deus_web_http_socket_poll(deus_web_http_socket_v0_t *s,uint32_t now)
{
    int n;
#ifndef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    size_t i;
#endif
    if(!s||s->listener<0)return 0;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    if(s->join_ready)return 1; /* owner consumes before accepting another client */
#endif
    if(s->client<0){
        DEUS_V3_TRACE(DEUS_V3_HTTP_ACCEPT);
        s->client=accept(s->listener,NULL,NULL);
        if(s->client<0)return wouldblock();
        if(!nonblock(s->client))return end_client(s);
        s->accepted_ms=now;return 1;
    }
    if((uint32_t)(now-s->accepted_ms)>=DEUS_WEB_HTTP_CLIENT_MS)return end_client(s);
    if(s->header_length==0){
        DEUS_V3_TRACE(DEUS_V3_HTTP_RECV);
        n=(int)recv(s->client,s->request+s->used,sizeof(s->request)-s->used,0);
        if(n<0)return wouldblock()?1:end_client(s);
        if(n==0)return end_client(s);
        s->used+=(size_t)n;
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
        {int frame=deus_web_v1_frame(s->request,s->used);
         if(frame!=0)return prepare(s,frame==-2)?1:end_client(s);}
#else
        for(i=3;i<s->used;++i)
            if(s->request[i-3]=='\r'&&s->request[i-2]=='\n'&&s->request[i-1]=='\r'&&s->request[i]=='\n')
                return prepare(s,0)?1:end_client(s);
#endif
        if(s->used==sizeof(s->request))return prepare(s,1)?1:end_client(s);
        return 1;
    }
    if(s->header_sent<s->header_length){
        DEUS_V3_TRACE(DEUS_V3_HTTP_SEND);
        n=(int)send(s->client,s->header+s->header_sent,s->header_length-s->header_sent,MSG_NOSIGNAL);
        if(n<=0)return n<0&&wouldblock()?1:end_client(s);
        s->header_sent+=(size_t)n;return 1;
    }
    if(s->body_sent<s->response.length){
        DEUS_V3_TRACE(DEUS_V3_HTTP_SEND);
        n=(int)send(s->client,s->response.body+s->body_sent,s->response.length-s->body_sent,MSG_NOSIGNAL);
        if(n<=0)return n<0&&wouldblock()?1:end_client(s);
        s->body_sent+=(size_t)n;return 1;
    }
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
    s->join_ready=(uint8_t)(s->join.ssid_len!=0u&&s->response.status==200u);
#endif
    return end_client(s);
}
#ifdef DEUS_WIFI_WEB_PROVISION_V1_ENABLE
int deus_web_http_socket_take_join(deus_web_http_socket_v0_t *s,deus_web_join_v1_t *out)
{
    if(!s||!out||!s->join_ready||s->client>=0)return 0;
    *out=s->join;deus_web_join_v1_wipe(&s->join);s->join_ready=0;return 1;
}
#endif
