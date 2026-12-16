#include "startup_splash_policy.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    for(unsigned setup=0;setup<2;setup++) for(unsigned wifi=0;wifi<2;wifi++)
        for(unsigned weather=0;weather<2;weather++) for(unsigned maritime=0;maritime<2;maritime++) {
            assert(!startup_splash_can_finish(0,setup,wifi,weather,maritime));
            assert(!startup_splash_can_finish(4999,setup,wifi,weather,maritime));
            bool ready=!setup || !wifi || (weather && maritime);
            assert(startup_splash_can_finish(5000,setup,wifi,weather,maritime)==ready);
            assert(startup_splash_can_finish(19999,setup,wifi,weather,maritime)==ready);
            assert(startup_splash_can_finish(20000,setup,wifi,weather,maritime));
        }
    /* lv_tick_elaps uses unsigned subtraction; retain the same rollover rule. */
    uint32_t start=UINT32_MAX-2000,now=start+4999;
    assert(!startup_splash_can_finish(now-start,true,true,true,true));
    now=start+5000;assert(startup_splash_can_finish(now-start,true,true,true,true));
    puts("Splash policy: five-second minimum, setup/offline/ready/timeout and tick rollover passed.");
}
