# pragma once
# ifndef STORAGE
# define STORAGE

# include "tbci_context.h"
# include "nodes/preprocessing/tbci_resample_node.h"
# include "nodes/preprocessing/tbci_channels_pick_node.h"
# include "nodes/preprocessing/tbci_bandpass_node.h"
# include "nodes/preprocessing/tbci_notch_node.h"
# include "nodes/features/tbci_cca_node.h"
# include "nodes/decoder/tbci_cca_model.h"
# include "nodes/decoder/tbci_label_encoder_node.h"
# include "nodes/decoder/tbci_trial_averaging_node.h"
# include "nodes/decoder/tbci_trial_cycle_node.h"
# include "tbci_build_config.h"

# define SIG_CAPACITY 1024
# define TRIG_CAPACITY 64
# ifdef TBCI_PICO
# define EPOCH_CAPACITY 2
# else
//# define EPOCH_CAPACITY 8
# endif

// ---

bool allocateDynamicStorage(uint8_t channelCount, uint32_t sampleRate);
void deallocateDynamicStorage(void);

// ---

extern size_t totalFrames;

extern float *signalStorage;
extern uint64_t *signalTimestamps;
extern uint32_t *signalIndices;

extern float *processedSignalStorage;
extern uint64_t *processedSignalTimestamps;
extern uint32_t *processedSignalIndices;

extern TBCI_Trigger *triggerStorage;

extern TBCI_Epoch *epochStorage;
extern float *epochPool;
extern TBCI_Epoch *featuresStorage;
extern float *featuresPool;
extern TBCI_Epoch *outputStorage;
extern float *outputPool;

extern TBCI_SignalBuffer signalBuffer;
extern TBCI_SignalBuffer processedSignalBuffer;

extern TBCI_TriggerQueue triggerQueue;
extern TBCI_EpochQueue epochQueue;
extern TBCI_EpochQueue featuresQueue;
extern TBCI_EpochQueue outputQueue;

extern TBCI_Input tbciInputs;
extern TBCI_Config tbciConfiguration;
extern TBCI_Context tbciContext;

// CCA constants
# ifndef N_CLASSES
#   define N_CLASSES 6
# endif
# define N_HARMONICS 3
# define N_COMPONENTS (N_HARMONICS * 2)
# if TBCI_PARADIGM_ID == TBCI_PARADIGM_P300_ID || TBCI_PARADIGM_ID == TBCI_PARADIGM_SSVEP_ID
#   define N_OUTPUTS (N_CLASSES + 1)   // stimuli, then idle (check the trial cycle's order)
# else
#   define N_OUTPUTS N_CLASSES
# endif
extern size_t referenceSignalsCapacity;
extern float *refSignals;

// Nodes
extern TBCI_ResampleNode resampleNode;
extern TBCI_ResampleConfig resampleConfig;
extern TBCI_ChanPickNode chanPickNode;
extern TBCI_ChanPickConfig chanPickConfig;
extern TBCI_NotchNode notchNode;
extern TBCI_NotchConfig notchConfiguration;
extern TBCI_BandpassNode bandpassNode;
extern TBCI_BandpassConfig bandpassConfiguration;
extern TBCI_CCANode ccaNode;
extern TBCI_CCAConfig ccaConfiguration;
extern TBCI_CCAModel ccaModel;
extern TBCI_CCAModelConfig ccaModelConfiguration;
extern TBCI_TrialAveragingNode trialAveragingNode;
extern TBCI_TrialAveragingConfig trialAveragingConfiguration;
extern TBCI_LabelEncoderNode   labelEncoderNode;
extern TBCI_LabelEncoderConfig labelEncoderConfiguration;
extern TBCI_TrialCycleNode     trialCycleNode;
extern TBCI_TrialCycleConfig   trialCycleConfiguration;
# if TBCI_WITH_ONNX
#   include "nodes/decoder/tbci_onnx_model.h"
extern TBCI_ONNXModel       onnxModel;
extern TBCI_ONNXModelConfig onnxModelConfiguration;
# endif

#endif