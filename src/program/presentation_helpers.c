# include "program/helpers.h"
# include "program/constants.h"

# include "pipeline.h"
# include "trial_conductor.h"
# include "presentation.h"

void initializeTrialPresentation(
    void (*trialStartCallback)(uint16_t),
    void (*trialEndCallback)(uint16_t),
    void (*allTrialsCompletedCallback)(void)
)
{
    uint16_t initialTarget = initializeTrialConductor(
        N_CLASSES, TRIAL_COUNT,
        STIMULUS_DURATION, BREAK_DURATION
    );
    setTrialStartCallback(trialStartCallback);
    setTrialEndCallback(trialEndCallback);
    setAllTrialsCompletedCallback(allTrialsCompletedCallback);

    initializePresentation((float[]){FREQUENCIES}, N_CLASSES);
    setPresentationTarget(initialTarget);
}

void displayInference(TinyBCIInference inference, uint64_t timestamp)
{
    printInference(inference, timestamp);

    if (inference.confidence > SELECTION_DISPLAY_THRESHOLD)
    {
        displaySelection(inference.predictedLabel);
    }
}

void displayMessageOrExit(const char *message, void (*cleanUpMethod)(void))
{
    drawMessageScreen(message);
    closeIfPromptedTo(cleanUpMethod);
}

void closeIfPromptedTo(void (*cleanUpMethod)(void))
{
    if (shouldClosePresentation())
    {
        if (cleanUpMethod != NULL) cleanUpMethod();
        exit(EXIT_SUCCESS);
    }
}