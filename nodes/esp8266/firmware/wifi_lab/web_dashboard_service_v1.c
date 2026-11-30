#include "web_dashboard_service_v1.h"
#include <string.h>
static void wipe(void *p,size_t n){volatile uint8_t *q=p;while(n--)*q++=0;}
static void put(uint8_t *p,uint32_t v)
{unsigned i;for(i=0;i<4u;i++)p[i]=(uint8_t)(v>>(8u*i));}
static uint32_t get(const uint8_t *p,size_t n)
{uint32_t v=0;unsigned i;for(i=0;i<4u&&i<n;i++)v|=(uint32_t)p[i]<<(8u*i);return v;}
void deus_dashboard_service_v1_revoke(deus_dashboard_service_v1_t *d)
{if(d){(void)deus_dashboard_enrollment_v1_stop(&d->enrollment);wipe(d,sizeof *d);}}
int deus_dashboard_service_v1_capture(deus_dashboard_service_v1_t *d,uint8_t root[32],uint32_t now)
{
    int ok=0;uint8_t diff=0;unsigned i;
    if(root){
        for(i=1;i<32u;i++)diff|=root[i]^root[0];
        if(d&&!d->root_ready&&d->enrollment.phase==DEUS_DASH_ENROLL_OFF&&diff){
            memcpy(d->root,root,32);d->root_since=now;d->root_ready=1;ok=1;
        }
        wipe(root,32);
    }
    return ok;
}
void deus_dashboard_service_v1_poll(deus_dashboard_service_v1_t *d,const deus_dashboard_snapshot_v1_t *s,uint32_t now,int qualified)
{
    if(!d||(!d->root_ready&&d->enrollment.phase==DEUS_DASH_ENROLL_OFF))return;
    if(qualified!=1||(d->root_ready&&(uint32_t)(now-d->root_since)>=DEUS_DASH_ROOT_TTL_MS)){
        deus_dashboard_service_v1_revoke(d);return;
    }
    if(d->enrollment.phase!=DEUS_DASH_ENROLL_OFF&&
       !deus_dashboard_enrollment_v1_poll(&d->enrollment,s,now,qualified))
        deus_dashboard_service_v1_revoke(d);
}
int deus_dashboard_service_v1_word(deus_dashboard_service_v1_t *d,const deus_dashboard_snapshot_v1_t *s,
    uint32_t now,int qualified,deus_dashboard_rng_v1_t rng,void *ctx,uint8_t sel,uint32_t word,
    uint8_t *state,uint8_t *count,uint32_t *value)
{
    const uint8_t *der;size_t n,off;uint8_t proof[64];int ok=0;
    if(!d||!state||!count||!value)return 0;
    *state=*count=0;*value=0;
    if(!deus_dashboard_service_word_valid(sel,word))return 0;
    if(sel==DEUS_DASH_SVC_STOP){deus_dashboard_service_v1_revoke(d);return 1;}
    deus_dashboard_service_v1_poll(d,s,now,qualified);
    if(sel==DEUS_DASH_SVC_STATUS){*value=d->root_ready;ok=1;goto done;}
    if(sel==DEUS_DASH_SVC_OPEN){
        if(!d->root_ready||d->enrollment.phase!=DEUS_DASH_ENROLL_OFF)return 0;
        d->root_ready=0;
        ok=deus_dashboard_enrollment_v1_open(&d->enrollment,s,now,qualified,rng,ctx,d->root,d->offer);
        goto done;
    }
    if(d->enrollment.phase==DEUS_DASH_ENROLL_TIME){
        if(sel==DEUS_DASH_SVC_OFFER){*value=get(d->offer+4u*word,4);ok=1;}
        else if(sel>=DEUS_DASH_SVC_TIME_FIRST&&sel<=DEUS_DASH_SVC_TIME_LAST&&
                sel==DEUS_DASH_SVC_TIME_FIRST+d->count){
            put(d->message+4u*d->count,word);++d->count;ok=1;
        }else if(sel==DEUS_DASH_SVC_TIME_COMMIT&&d->count==10u){
            ok=deus_dashboard_enrollment_v1_time(&d->enrollment,s,now,qualified,rng,ctx,d->message);
            wipe(d->message,sizeof d->message);d->count=0;
        }
    }else if(d->enrollment.phase==DEUS_DASH_ENROLL_CERT){
        if(sel==DEUS_DASH_SVC_CERT_LENGTH||sel==DEUS_DASH_SVC_CERT_WORD||sel==DEUS_DASH_SVC_PROOF){
            if(deus_dashboard_enrollment_v1_certificate(&d->enrollment,&der,&n,proof)){
                if(sel==DEUS_DASH_SVC_CERT_LENGTH){*value=(uint32_t)n;ok=1;}
                else if(sel==DEUS_DASH_SVC_PROOF){*value=get(proof+4u*word,4);ok=1;}
                else{off=4u*word;if(off<n){*value=get(der+off,n-off);ok=1;}}
            }
            wipe(proof,sizeof proof);
        }else if(sel>=DEUS_DASH_SVC_CONFIRM_FIRST&&sel<=DEUS_DASH_SVC_CONFIRM_LAST&&
                 sel==DEUS_DASH_SVC_CONFIRM_FIRST+d->count){
            put(d->message+4u*d->count,word);++d->count;ok=1;
        }else if(sel==DEUS_DASH_SVC_CONFIRM_COMMIT&&d->count==8u){
            ok=deus_dashboard_enrollment_v1_confirm(&d->enrollment,s,now,qualified,d->message);
            wipe(d->message,sizeof d->message);wipe(d->offer,sizeof d->offer);d->count=0;
        }
    }
    /* Invalid ordering or bounds consumes pending authority, never retries. */
    if(!ok&&d->enrollment.phase!=DEUS_DASH_ENROLL_ACTIVE)deus_dashboard_service_v1_revoke(d);
done:
    *state=(uint8_t)d->enrollment.phase;*count=d->count;
    return ok;
}
