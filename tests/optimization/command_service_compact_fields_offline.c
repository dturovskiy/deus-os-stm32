/* Exact byte-attempt equivalence including transient/permanent sink failure. */
#include "kernel/command_service.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CK(x) do{if(!(x)){fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);exit(2);}}while(0)
typedef struct { unsigned n,fail,sticky; uint8_t b[128]; } sink_t;
static int sink(void *ctx,uint8_t b)
{
 sink_t *s=ctx;CK(s->n<sizeof(s->b));s->b[s->n++]=b;
 return s->n!=s->fail && (!s->sticky || s->n<s->fail);
}
int main(void)
{
 static const char *prefix[]={"SCHED_WAIT_WAKE_","CONSOLE_PROBE_"," APP_"," WIFI_","RX_","MSP_",""};
 static const char *suffix[]={"USED_T0=","UI_RESTORE=","FAULT_COUNT=","SSID_LENGTH=","DEPTH=","MARGIN=","VALUE="};
 unsigned cases=0;
 for(unsigned j=0;j<sizeof(prefix)/sizeof(prefix[0]);++j)
 for(unsigned line=0;line<2;++line)
 for(unsigned sticky=0;sticky<2;++sticky)
 for(unsigned fail=1;fail<64;++fail){
  char label[64];sink_t a={0},b={0},c={0};
  a.fail=b.fail=c.fail=fail;a.sticky=b.sticky=c.sticky=sticky;
  command_service_context_t ca={sink,&a,0,0},cb={sink,&b,0,0},cc={sink,&c,0,0};
  snprintf(label,sizeof(label),"%s%s",prefix[j],suffix[j]);
  if(line){
   command_service_write_hex_line(&ca,label,0xFEDCBA98u);
   command_service_write_prefixed_hex_line(&cb,prefix[j],suffix[j],0xFEDCBA98u);
  }else{
   (void)command_service_write(&ca,label);
   (void)command_service_write_hex32(&ca,0xFEDCBA98u);
   command_service_write_prefixed_hex_field(&cb,prefix[j],suffix[j],0xFEDCBA98u);
   command_service_write_hex_field(&cc,label,0xFEDCBA98u);
   CK(a.n==c.n&&!memcmp(a.b,c.b,a.n)&&ca.write_failed==cc.write_failed);
  }
  CK(a.n==b.n&&!memcmp(a.b,b.b,a.n)&&ca.write_failed==cb.write_failed);
  ++cases;
 }
 CK(command_service_registry_count()==41u);
 printf("PASS %u EXACT_SINK_ATTEMPT_CASES_AND_REGISTRY41\n",cases);
 return 0;
}
