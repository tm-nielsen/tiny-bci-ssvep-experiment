# pragma once
# ifndef PIPELINE_TRIGGERS
# define PIPELINE_TRIGGERS

# ifndef TRIAL_END_CODE
    # define TRIAL_END_CODE 10u
# endif

uint64_t pushTrigger(uint16_t value);
uint64_t pushTriggerWithTimestamp(uint16_t value, uint64_t timestamp);
uint64_t pushTrialEndCode(void);

# endif