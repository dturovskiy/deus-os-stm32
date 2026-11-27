#include "wifi_rf_trace_v1.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    deus_wifi_rf_trace_v1_t r={0};
    assert(!deus_rf_trace_valid(&r));
    assert(deus_rf_trace_status(4,&r)==UINT32_C(0xD6040000));
    assert(deus_rf_trace_metrics(&r)==0);
    for(uint32_t step=1;step<=9;++step){
        r=(deus_wifi_rf_trace_v1_t){DEUS_RF_TRACE_MAGIC,step,24576,1024,
                                    deus_rf_trace_check(step,24576,1024)};
        assert(deus_rf_trace_valid(&r));
        for(uint32_t reason=0;reason<=11;++reason)
            assert(deus_rf_trace_status(reason,&r)==(UINT32_C(0xD6000001)|(reason<<16)|(step<<8)));
        assert(deus_rf_trace_metrics(&r)==UINT32_C(0xD7600040));
        r.magic=0;assert(!deus_rf_trace_valid(&r));
        r.magic=DEUS_RF_TRACE_MAGIC;r.check^=1;assert(!deus_rf_trace_valid(&r));
        r.check^=1;r.heap_bytes^=1;assert(!deus_rf_trace_valid(&r));
        r.heap_bytes^=1;r.stack_bytes^=1;assert(!deus_rf_trace_valid(&r));
    }
    r=(deus_wifi_rf_trace_v1_t){DEUS_RF_TRACE_MAGIC,10,0,0,deus_rf_trace_check(10,0,0)};
    assert(!deus_rf_trace_valid(&r));
    r=(deus_wifi_rf_trace_v1_t){DEUS_RF_TRACE_MAGIC,1,100000,8000,deus_rf_trace_check(1,100000,8000)};
    assert(deus_rf_trace_metrics(&r)==UINT32_C(0xD7FFFFFF));
    puts("RF_TRACE_CODEC_AND_CORRUPTION_NEGATIVES_PASS");
}
