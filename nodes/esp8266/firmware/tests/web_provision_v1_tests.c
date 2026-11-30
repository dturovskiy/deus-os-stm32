#include "web_http_socket_v0.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
static unsigned checks;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(2);}}while(0)
static const char body[]="ssid=Home+Test%26&psk=only%2Bsynthetic";
static size_t request(char *p,size_t cap,const char *b,const char *extra,const char *host,const char *origin)
{
 int n=snprintf(p,cap,"POST /api/join HTTP/1.1\r\nHost: %s\r\nOrigin: %s\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: %zu\r\n%s\r\n%s",host,origin,strlen(b),extra,b);C(n>0&&(size_t)n<cap);return (size_t)n;
}
static int zero(const void *p,size_t n){const uint8_t *v=p;while(n--)if(*v++)return 0;return 1;}
static void good(const deus_web_join_v1_t *j)
{C(j->ssid_len==10&&!memcmp(j->ssid,"Home Test&",10)&&j->psk_len==14&&!memcmp(j->psk,"only+synthetic",14));}
static int connect_loop(uint16_t port)
{
 int f=socket(AF_INET,SOCK_STREAM,0);struct sockaddr_in a={0};struct timeval t={1,0};C(f>=0);
 a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 C(!setsockopt(f,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t)&&!connect(f,(struct sockaddr*)&a,sizeof a));return f;
}
int main(void)
{
 char p[DEUS_WEB_V1_REQUEST_MAX+4];deus_web_join_v1_t j;
 const char *host="192.168.4.1",*origin="http://192.168.4.1";
 size_t n=request(p,sizeof p,body,"",host,origin);
 for(size_t i=0;i<n;i++){C(deus_web_v1_frame((uint8_t*)p,i)==0);C(deus_web_v1_request((uint8_t*)p,i,&j).status==400&&zero(&j,sizeof j));}
 C(deus_web_v1_frame((uint8_t*)p,n)==1);deus_web_response_v0_t r=deus_web_v1_request((uint8_t*)p,n,&j);C(r.status==200&&!strstr(r.body,"only")&&!strstr(r.body,"Home Test"));good(&j);
 C(deus_web_v1_frame((uint8_t*)p,n+1)==-1);C(deus_web_v1_request((uint8_t*)p,n+1,&j).status==400&&zero(&j,sizeof j));
 const char *bad[]={"ssid=x&psk=short","ssid=&psk=12345678","ssid=x&psk=12345678&psk=12345678","ssid=x&ssid=y&psk=12345678","ssid=x&psk=12345678&","ssid=x&psk=12345%00xx","ssid=x&psk=12345678%","ssid=x&psk=12345678%GG","ssid=x&psk=12345678%FF","ssid=x&foo=12345678","ssid=x","ssid=012345678901234567890123456789012&psk=12345678","ssid=x&psk=0123456789012345678901234567890123456789012345678901234567890123"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;i++){n=request(p,sizeof p,bad[i],"",host,origin);C(deus_web_v1_request((uint8_t*)p,n,&j).status==400&&zero(&j,sizeof j));}
 const char *extra[]={"Content-Length: 0\r\n","Transfer-Encoding: chunked\r\n","Host: 192.168.4.1\r\n","Origin: http://192.168.4.1\r\n","Content-Type: application/x-www-form-urlencoded\r\n","Expect: 100-continue\r\n"};
 for(size_t i=0;i<sizeof extra/sizeof *extra;i++){n=request(p,sizeof p,body,extra[i],host,origin);C(deus_web_v1_request((uint8_t*)p,n,&j).status==400&&zero(&j,sizeof j));}
 n=request(p,sizeof p,body,"","attacker.invalid",origin);C(deus_web_v1_request((uint8_t*)p,n,&j).status==403&&zero(&j,sizeof j));
 n=request(p,sizeof p,body,"",host,"http://attacker.invalid");C(deus_web_v1_request((uint8_t*)p,n,&j).status==403&&zero(&j,sizeof j));
 const char get[]="GET / HTTP/1.1\r\nHost: 192.168.4.1\r\n\r\n";
 r=deus_web_v1_request((const uint8_t*)get,sizeof get-1,&j);C(r.status==200&&strstr(r.body,"type=password")&&strstr(r.body,"method=post")&&zero(&j,sizeof j));
 memset(p,'x',sizeof p);C(deus_web_v1_frame((uint8_t*)p,DEUS_WEB_V1_HEADER_MAX)==-2);
 n=request(p,sizeof p,body,"",host,origin);
 deus_web_http_socket_v0_t s;deus_web_http_socket_init(&s);C(deus_web_http_socket_start(&s,htonl(INADDR_LOOPBACK),0));
 int f=connect_loop(s.port);C(deus_web_http_socket_poll(&s,1));
 size_t cut=n-strlen(body)+3;C(send(f,p,cut,0)==(ssize_t)cut);C(deus_web_http_socket_poll(&s,2)&&s.header_length==0&&!deus_web_http_socket_take_join(&s,&j));
 C(send(f,p+cut,n-cut,0)==(ssize_t)(n-cut));C(deus_web_http_socket_poll(&s,3)&&s.header_length>0&&!deus_web_http_socket_take_join(&s,&j)&&zero(s.request,sizeof s.request));
 for(unsigned i=4;i<20&&s.client>=0;i++)C(deus_web_http_socket_poll(&s,i));
 C(s.client<0&&deus_web_http_socket_take_join(&s,&j));good(&j);C(zero(&s.join,sizeof s.join)&&!deus_web_http_socket_take_join(&s,&j));deus_web_join_v1_wipe(&j);
 char out[2048]={0};int k;size_t used=0;while((k=(int)recv(f,out+used,sizeof out-used-1,0))>0)used+=(size_t)k;
 C(k==0&&strstr(out,"200 OK")&&strstr(out,"Request accepted")&&!strstr(out,"synthetic"));close(f);
 /* A parsed but unsent response must never authorize the handoff. */
 f=connect_loop(s.port);C(deus_web_http_socket_poll(&s,100));C(send(f,p,n,0)==(ssize_t)n);C(deus_web_http_socket_poll(&s,101)&&s.header_length);
 C(deus_web_http_socket_poll(&s,100+DEUS_WEB_HTTP_CLIENT_MS)&&s.client<0&&!deus_web_http_socket_take_join(&s,&j)&&zero(&s.join,sizeof s.join));close(f);
 C(deus_web_http_socket_stop(&s)&&zero(s.request,sizeof s.request)&&zero(&s.join,sizeof s.join));
 printf("WEB_V1_HTTP_FORM_SOCKET %u CHECKS PASS DEVICE_IO=NONE\n",checks);return 0;
}
