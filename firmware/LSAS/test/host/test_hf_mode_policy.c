#include "hf_mode_policy.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    hf_mode_policy_t policy;
    assert(hf_mode_policy_prepare(0,&policy));
    assert(policy.bandwidth_hz==3000 && policy.required_snr_dbhz==38);
    assert(fabs(policy.required_snr_db-3.228787452803375)<1e-12);
    assert(hf_mode_policy_prepare(1,&policy));
    assert(policy.bandwidth_hz==500 && policy.required_snr_dbhz==19);
    assert(fabs(policy.required_snr_db+7.989700043360188)<1e-12);
    hf_mode_policy_t previous=policy;
    for(unsigned mode=2;mode<8;mode++) {
        assert(!hf_mode_policy_prepare(mode,&policy));
        assert(!memcmp(&policy,&previous,sizeof(policy)));
    }
    double value=123;
    assert(!hf_snr_from_dbhz(NAN,3000,&value) && value==123);
    assert(!hf_snr_from_dbhz(38,0,&value) && value==123);
    assert(!hf_snr_from_dbhz(38,INFINITY,&value) && value==123);
    assert(!hf_snr_from_dbhz(38,3e6+1,&value) && value==123);
    assert(!hf_snr_from_dbhz(1000,3000,&value) && value==123);
    assert(!hf_snr_from_dbhz(38,3000,NULL));
    assert(!hf_mode_policy_prepare(0,NULL));
    assert(hf_snr_from_dbhz(20,1,&value) && value==20);
    assert(hf_snr_from_dbhz(20,10,&value) && value==10);
    assert(hf_snr_from_dbhz(20,100,&value) && value==0);
    puts("HF mode policy: spectral/bandwidth SNR conversion, SSB/CW planning profiles and digital rejection passed.");
}
