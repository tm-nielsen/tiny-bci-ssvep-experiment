# include "pipeline.h"

# ifdef USE_LSL_TIMESTAMPS
#   include "lsl_c.h"
uint64_t getTimestamp(void) { return (uint64_t)(lsl_local_clock() * 1000000); }
# else
#   include "microsecond_timer.h"
uint64_t getTimestamp(void) { return getCurrentMicrosecondTimestamp(); }
# endif

uint64_t pushTriggerWithTimestamp(uint16_t value, uint64_t timestamp)
{
    //printf("%" PRIu64 " | Pushing trigger : %u\n", timestamp, value);

    TBCI_Trigger trigger = {
        .timestamp_us = timestamp,
        .code = value,
        .type = TBCI_TRIGGER_DATA
    };
    TBCI_Status qs = in_push_trigger(&tbciInputs, &trigger, &tbciContext);
    if (qs != TBCI_OK)
        fprintf(stderr, "[trig] push FAILED (status %d), dropped code=%u ts=%" PRIu64 "\n",
                (int)qs, (unsigned)value, timestamp);
    return timestamp;
}

uint64_t pushTrigger(uint16_t value)
{
    return pushTriggerWithTimestamp(value, getTimestamp());
}

uint64_t pushTrialEndCode(void)
{
    return pushTrigger(TRIAL_END_CODE);
}