#include "hf_antenna_selftest.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
typedef struct { unsigned steps,stop; } context_t;
static bool checkpoint(void *context)
{ context_t *test=context; return ++test->steps<test->stop; }
int main(void)
{
    char *buffer=malloc(HF_ANTENNA_SELFTEST_BYTES); assert(buffer);
    unsigned compared=0; context_t context={.stop=2000};
    assert(hf_antenna_selftest(buffer,HF_ANTENNA_SELFTEST_BYTES,&compared,checkpoint,&context));
    assert(compared==72 && context.steps==1512);
    const unsigned stops[]={1,360,361,721,1081,1500};
    for(unsigned i=0;i<sizeof(stops)/sizeof(stops[0]);i++) {
        context=(context_t){.stop=stops[i]};
        assert(!hf_antenna_selftest(buffer,HF_ANTENNA_SELFTEST_BYTES,&compared,checkpoint,&context));
    }
    assert(!hf_antenna_selftest(buffer,10,&compared,NULL,NULL));
    assert(!hf_antenna_selftest(NULL,HF_ANTENNA_SELFTEST_BYTES,&compared,NULL,NULL));
    assert(hf_antenna_selftest(buffer,HF_ANTENNA_SELFTEST_BYTES,&compared,NULL,NULL));
    assert(compared==72);
    free(buffer); puts("Antenna self-test: 72 gains, 1512 yielding checkpoints, cancellation/restart and bounded buffer passed.");
}
