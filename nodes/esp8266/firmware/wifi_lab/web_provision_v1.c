#include "web_provision_v1.h"
#include <string.h>
static const char page[]=
 "<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\">"
 "<title>DEUS OS Wi-Fi</title><style>body{font:16px system-ui;background:#10151d;color:#e6edf3;max-width:38rem;margin:2rem auto;padding:1rem}"
 "h1{color:#48dbb4}label,input,button{display:block;margin:.8rem 0}input,button{font:inherit;padding:.6rem;max-width:95%}</style>"
 "<h1>DEUS OS</h1><h2>Wi-Fi setup</h2><p>Enter the exact name of your 2.4 GHz WPA2 network. Credentials remain in ESP RAM."
 " The setup AP will close after submission. Check the STA IP on USB.</p>"
 "<form method=post action=/api/join autocomplete=off>"
 "<label>Network name<input name=ssid required maxlength=32 autocapitalize=none></label>"
 "<label>Wi-Fi password<input name=psk type=password required minlength=8 maxlength=63 autocomplete=new-password></label>"
 "<button type=submit>Connect</button></form><a href=/api/status>Service status</a></html>";
static const char accepted[]="<!doctype html><meta charset=utf-8><meta name=viewport content=\"width=device-width,initial-scale=1\"><h1>DEUS OS</h1><p>Request accepted. Setup Wi-Fi will close; check the STA IP on USB. This is not a connection confirmation.</p>";
static const char status[]="{\"service\":\"web-v1\",\"mode\":\"setup\",\"control\":false,\"provisioning\":true}";
static deus_web_response_v0_t resp(unsigned code,const char *type,const char *s)
{deus_web_response_v0_t r={code,type,s,strlen(s)};return r;}
static deus_web_response_v0_t bad(unsigned code)
{return resp(code,"text/plain; charset=utf-8",code==413?"Request too large\n":code==403?"Forbidden\n":code==404?"Not found\n":code==405?"Method not allowed\n":"Bad request\n");}
void deus_web_join_v1_wipe(deus_web_join_v1_t *j)
{if(j){volatile uint8_t *p=(volatile uint8_t *)j;size_t n=sizeof *j;while(n--)*p++=0;}}
static int eq(const uint8_t *p,size_t n,const char *s)
{return n==strlen(s)&&!memcmp(p,s,n);}
static int ieq(const uint8_t *p,size_t n,const char *s)
{size_t i;if(n!=strlen(s))return 0;for(i=0;i<n;i++){uint8_t c=p[i];if(c>='A'&&c<='Z')c=(uint8_t)(c+32);if(c!=(uint8_t)s[i])return 0;}return 1;}
static int name(uint8_t c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-';}
typedef struct {size_t body,length;unsigned method,path,host,origin,ctype,cl;} parsed_t;
static int parse(const uint8_t *p,size_t n,parsed_t *r)
{
 size_t i=0,h=0,a,b,c,v,e,k;unsigned len=0;
 memset(r,0,sizeof *r);
 if(!p)return -1;
 if(n>DEUS_WEB_V1_REQUEST_MAX)return -2;
 for(i=3;i<n;i++)if(!memcmp(p+i-3,"\r\n\r\n",4)){h=i+1;break;}
 if(!h)return n>=DEUS_WEB_V1_HEADER_MAX?-2:0;
 if(h>DEUS_WEB_V1_HEADER_MAX)return -2;
 i=0;while(i<h&&name(p[i]))i++;
 if(i==0||i>=h||p[i]!=' ')return -1;
 r->method=eq(p,i,"GET")?1u:eq(p,i,"POST")?2u:3u;
 a=++i;while(i<h&&p[i]>32&&p[i]<127)i++;
 if(i==a||i>=h||p[i++]!=' ')return -1;
 r->path=eq(p+a,i-a-1,"/")?1u:eq(p+a,i-a-1,"/api/status")?2u:eq(p+a,i-a-1,"/api/join")?3u:0u;
 if(h-i<10||(!eq(p+i,8,"HTTP/1.1")&&!eq(p+i,8,"HTTP/1.0"))||p[i+8]!='\r'||p[i+9]!='\n')return -1;
 i+=10;
 while(i<h-2){
  a=i;while(i<h&&name(p[i]))i++;
  b=i;if(a==b||i>=h||p[i++]!=':')return -1;
  v=i;while(i<h&&p[i]!='\r'){if(p[i]!='\t'&&(p[i]<32||p[i]>126))return -1;i++;}
  if(i+1>=h||p[i+1]!='\n')return -1;
  e=i;i+=2;while(v<e&&(p[v]==' '||p[v]=='\t'))v++;while(e>v&&(p[e-1]==' '||p[e-1]=='\t'))e--;
  c=b-a;
  if(ieq(p+a,c,"transfer-encoding")||ieq(p+a,c,"upgrade")||ieq(p+a,c,"expect"))return -1;
  if(ieq(p+a,c,"content-length")){
   if(r->cl++||v==e)return -1;
   for(k=v;k<e;k++){if(p[k]<'0'||p[k]>'9')return -1;if(len>DEUS_WEB_V1_BODY_MAX)return -2;len=len*10u+(p[k]-'0');}
   if(len>DEUS_WEB_V1_BODY_MAX)return -2;
  }else if(ieq(p+a,c,"host")){
   if(r->host)return -1;
   r->host=(eq(p+v,e-v,"192.168.4.1")||eq(p+v,e-v,"192.168.4.1:80"))?1u:2u;
  }else if(ieq(p+a,c,"origin")){
   if(r->origin)return -1;
   r->origin=eq(p+v,e-v,"http://192.168.4.1")?1u:2u;
  }else if(ieq(p+a,c,"content-type")){
   if(r->ctype)return -1;
   r->ctype=ieq(p+v,e-v,"application/x-www-form-urlencoded")?1u:2u;
  }
 }
 if(i!=h-2||p[i]!='\r'||p[i+1]!='\n')return -1;
 if(r->method==2&&!r->cl)return -1;
 if(r->method!=2&&len)return -1;
 r->body=h;r->length=len;
 if(n<h+len)return 0;
 return n==h+len?1:-1;
}
int deus_web_v1_frame(const uint8_t *p,size_t n){parsed_t r;return parse(p,n,&r);}
static int hex(uint8_t c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
static int decode(const uint8_t *p,size_t n,uint8_t *d,size_t cap,uint8_t *len,int password)
{
 size_t i=0,j=0;uint8_t c;
 while(i<n){
  c=p[i++];if(c=='+')c=' ';
  else if(c=='%'){int a,b;if(n-i<2||(a=hex(p[i]))<0||(b=hex(p[i+1]))<0)return 0;i+=2;c=(uint8_t)(a*16+b);}
  if(c<32||c==127||(password&&c>126)||j==cap)return 0;
  d[j++]=c;
 }
 *len=(uint8_t)j;return j!=0;
}
static int form(const uint8_t *p,size_t n,deus_web_join_v1_t *j)
{
 size_t i=0,a,b,e;unsigned mask=0;
 while(i<n){
  a=i;while(i<n&&p[i]!='='&&p[i]!='&')i++;b=i;
  if(a==b||i==n||p[i++]!='=')return 0;
  e=i;while(i<n&&p[i]!='&')i++;
  if(eq(p+a,b-a,"ssid")){
   if((mask&1)||!decode(p+e,i-e,j->ssid,sizeof j->ssid,&j->ssid_len,0))return 0;
   mask|=1;
  }else if(eq(p+a,b-a,"psk")){
   if((mask&2)||!decode(p+e,i-e,j->psk,sizeof j->psk,&j->psk_len,1))return 0;
   mask|=2;
  }else return 0;
  if(i<n&&++i==n)return 0;
 }
 return mask==3&&j->psk_len>=8;
}
deus_web_response_v0_t deus_web_v1_request(const uint8_t *p,size_t n,deus_web_join_v1_t *j)
{
 parsed_t r;int rc;
 deus_web_join_v1_wipe(j);rc=parse(p,n,&r);
 if(rc!=1)return bad(rc==-2?413:400);
 if(r.host!=1)return bad(403);
 if(r.method==1){
  if(r.path==1)return resp(200,"text/html; charset=utf-8",page);
  if(r.path==2)return resp(200,"application/json",status);
  return bad(404);
 }
 if(r.method!=2)return bad(405);
 if(r.path!=3)return bad(404);
 if(r.origin!=1)return bad(403);
 if(r.ctype!=1||!j||!form(p+r.body,r.length,j)){deus_web_join_v1_wipe(j);return bad(400);}
 return resp(200,"text/html; charset=utf-8",accepted);
}
