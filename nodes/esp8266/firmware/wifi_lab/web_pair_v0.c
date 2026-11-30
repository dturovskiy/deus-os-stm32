#include "web_pair_v0.h"
#include <string.h>
static void wipe(void *p,size_t n){volatile uint8_t *q=p;while(n--)*q++=0;}
static void clear_keys(deus_web_pair_v0_t *p)
{wipe(p->peer,sizeof p->peer);wipe(p->pub,sizeof p->pub);wipe(p->psk,sizeof p->psk);p->words=p->read_mask=0;}
static int ops_ok(const deus_web_pair_v0_t *p)
{return p&&p->ops.prepare&&p->ops.ready&&p->ops.derive&&p->ops.start&&p->ops.stop&&p->ops.status;}
static int terminal(deus_web_pair_v0_t *p,int fault)
{
 int ok=1;
 clear_keys(p);p->ipv4=0;
 if(p->claimed){p->claimed=0;ok=p->ops.stop(p->ops.context);}
 p->state=(fault||!ok)?DEUS_PAIR_FAULT:DEUS_PAIR_CLOSED;
 return ok&&!fault;
}
void deus_web_pair_init(deus_web_pair_v0_t *p,const deus_web_pair_ops_t *ops)
{if(p){memset(p,0,sizeof *p);if(ops)p->ops=*ops;}}
int deus_web_pair_put(deus_web_pair_v0_t *p,uint8_t i,uint32_t word,uint32_t now)
{
 unsigned j;
 if(!ops_ok(p)||(p->state!=DEUS_PAIR_IDLE&&p->state!=DEUS_PAIR_COLLECT)||i>=8u||i!=p->words)return 0;
 if(!i){p->state=DEUS_PAIR_COLLECT;p->since=now;}
 if((uint32_t)(now-p->since)>=DEUS_WEB_PAIR_TIMEOUT_MS){(void)terminal(p,1);return 0;}
 for(j=0;j<4u;j++)p->peer[4u*i+j]=(uint8_t)(word>>(8u*j));
 ++p->words;return 1;
}
int deus_web_pair_prepare(deus_web_pair_v0_t *p,uint32_t now)
{
 unsigned i;uint8_t any=0;
 if(!ops_ok(p)||p->state!=DEUS_PAIR_COLLECT||p->words!=8u)return 0;
 if((uint32_t)(now-p->since)>=DEUS_WEB_PAIR_TIMEOUT_MS){(void)terminal(p,1);return 0;}
 for(i=0;i<32u;i++)any|=p->peer[i];
 if(!any){(void)terminal(p,1);return 0;}
 p->claimed=1; /* even a partial failure must attempt cleanup */
 if(!p->ops.prepare(p->ops.context,now)){(void)terminal(p,1);return 0;}
 p->state=DEUS_PAIR_PREPARING;return 1;
}
int deus_web_pair_get(deus_web_pair_v0_t *p,uint8_t i,uint32_t *word)
{
 unsigned j;uint32_t v=0;
 if(!p||!word||p->state!=DEUS_PAIR_READY||i>=8u)return 0;
 for(j=0;j<4u;j++)v|=(uint32_t)p->pub[4u*i+j]<<(8u*j);
 p->read_mask|=(uint8_t)(1u<<i);*word=v;return 1;
}
int deus_web_pair_start(deus_web_pair_v0_t *p,uint32_t now)
{
 int ok;
 if(!ops_ok(p)||p->state!=DEUS_PAIR_READY||p->read_mask!=255u)return 0;
 if((uint32_t)(now-p->since)>=DEUS_WEB_PAIR_TIMEOUT_MS){(void)terminal(p,1);return 0;}
 ok=p->ops.start(p->ops.context,p->psk,sizeof p->psk,now);
 clear_keys(p);
 if(!ok){(void)terminal(p,1);return 0;}
 p->state=DEUS_PAIR_STARTING;return 1;
}
int deus_web_pair_stop(deus_web_pair_v0_t *p)
{
 if(!ops_ok(p))return 0;
 if(p->state==DEUS_PAIR_CLOSED)return 1;
 if(p->state==DEUS_PAIR_FAULT)return 0;
 return terminal(p,0);
}
void deus_web_pair_poll(deus_web_pair_v0_t *p,uint32_t now)
{
 int rc;uint32_t ip=0;
 if(!ops_ok(p))return;
 if(p->state>=DEUS_PAIR_COLLECT&&p->state<=DEUS_PAIR_READY&&
    (uint32_t)(now-p->since)>=DEUS_WEB_PAIR_TIMEOUT_MS){(void)terminal(p,1);return;}
 if(p->state==DEUS_PAIR_PREPARING){
  rc=p->ops.ready(p->ops.context,now);
  if(rc<0){(void)terminal(p,1);return;}
  if(rc==1){
   if(!p->ops.derive(p->ops.context,p->peer,p->pub,p->psk)){(void)terminal(p,1);return;}
   wipe(p->peer,sizeof p->peer);p->state=DEUS_PAIR_READY;
  }
 }else if(p->state==DEUS_PAIR_READY){
  if(p->ops.ready(p->ops.context,now)!=1)(void)terminal(p,1);
 }else if(p->state==DEUS_PAIR_STARTING||p->state==DEUS_PAIR_ACTIVE){
  rc=p->ops.status(p->ops.context,&ip);
  if(rc<0){(void)terminal(p,1);return;}
  if(rc==2){clear_keys(p);p->claimed=0;p->ipv4=0;p->state=DEUS_PAIR_CLOSED;return;}
  if(rc==1&&ip){p->ipv4=ip;p->state=DEUS_PAIR_ACTIVE;}
  else if(p->state==DEUS_PAIR_ACTIVE){(void)terminal(p,1);}
 }
}
void deus_web_pair_session_changed(deus_web_pair_v0_t *p)
{
 if(!ops_ok(p))return;
 if(p->state==DEUS_PAIR_COLLECT){clear_keys(p);p->state=DEUS_PAIR_IDLE;}
 else if(p->state>=DEUS_PAIR_PREPARING&&p->state<=DEUS_PAIR_ACTIVE)(void)terminal(p,0);
}
