#include "refresh_schedule.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    refresh_schedule_t schedule = {0};
    const int64_t normal = 1800LL * 1000000;
    const int64_t retry = 90LL * 1000000;
    assert(refresh_schedule_try_start(&schedule, 0));
    /* UI, warm-up, and periodic callers cannot overlap the active task. */
    assert(!refresh_schedule_try_start(&schedule, 1));
    assert(!refresh_schedule_try_start(&schedule, normal));
    refresh_schedule_finish(&schedule, 1000000, normal);
    assert(!refresh_schedule_try_start(&schedule, 1000001));
    assert(!refresh_schedule_try_start(&schedule, 1000000 + normal - 1));
    assert(refresh_schedule_try_start(&schedule, 1000000 + normal));
    refresh_schedule_finish(&schedule, 1000000 + normal, retry);
    assert(!refresh_schedule_try_start(&schedule, 1000000 + normal + retry - 1));
    assert(refresh_schedule_try_start(&schedule, 1000000 + normal + retry));
    /* Task allocation failure follows the same bounded retry policy. */
    refresh_schedule_finish(&schedule, 2000000000LL, retry);
    assert(!refresh_schedule_try_start(&schedule, 2000000001LL));
    assert(refresh_schedule_try_start(&schedule, 2000000000LL + retry));
    puts("Refresh schedule tests passed: duplicate admission, cadence, retry, task failure.");
    return 0;
}
