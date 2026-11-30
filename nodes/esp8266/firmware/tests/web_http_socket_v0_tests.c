#include "web_http_socket_v0.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define C(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int connect_loop(uint16_t port){
    int f=socket(AF_INET,SOCK_STREAM,0);struct sockaddr_in a={0};
    struct timeval t={1,0};
    if(f<0)return -1;
    a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(setsockopt(f,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof(t))||connect(f,(struct sockaddr*)&a,sizeof(a))){close(f);return -1;}return f;
}
int main(void){
    deus_web_http_socket_v0_t s;int f,n;size_t used=0;char out[2048]={0};
    deus_web_http_socket_init(&s);C(!deus_web_http_socket_start(&s,0,0));
    C(deus_web_http_socket_start(&s,htonl(INADDR_LOOPBACK),0));C(s.port>0);
    C(!deus_web_http_socket_start(&s,htonl(INADDR_LOOPBACK),0));
    f=connect_loop(s.port);C(f>=0);C(deus_web_http_socket_poll(&s,0));C(s.client>=0);
    const char a[]="GET / HTTP/1.1\r\nHost: localhost\r\n",b[]="\r\n";
    C(send(f,a,sizeof(a)-1,0)==sizeof(a)-1);C(deus_web_http_socket_poll(&s,1));C(s.header_length==0);
    C(send(f,b,sizeof(b)-1,0)==sizeof(b)-1);
    for(unsigned i=2;i<20&&s.client>=0;++i)C(deus_web_http_socket_poll(&s,i));
    C(s.client<0);
    while((n=(int)recv(f,out+used,sizeof(out)-used-1,0))>0)used+=(size_t)n;
    C(n==0);C(strstr(out,"HTTP/1.0 200 OK")&&strstr(out,"DEUS OS")&&strstr(out,"Connection: close"));close(f);
    f=connect_loop(s.port);C(f>=0);C(deus_web_http_socket_poll(&s,0xfffffff0u));
    C(deus_web_http_socket_poll(&s,0xfffffff0u+DEUS_WEB_HTTP_CLIENT_MS));C(s.client<0);close(f);
    C(deus_web_http_socket_stop(&s));C(s.listener<0&&s.client<0&&s.port==0);
    C(deus_web_http_socket_stop(&s));printf("WEB_V0_SOCKET %u CHECKS PASS; LOOPBACK_ONLY; DEVICE_IO=NONE\n",checks);return 0;
}
