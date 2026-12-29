# include "pipeline.h"
# include "program/constants.h"
# include "tbci_build_config.h"

_Static_assert(WINDOW_OVERLAP_MS < WINDOW_LENGTH_MS, "overlap must be shorter than the window");

static bool initializeTinyBCIPipelineStorage(uint8_t, uint32_t);
static void setTinyBCIPipelineConfiguration(uint8_t, float, int, int, int);
# if TBCI_PARADIGM_ID == TBCI_PARADIGM_SSVEP_ID
static bool addCCANodesToTinyBCIPipeline(const float *frequencies);
_Static_assert(sizeof((float[]){FREQUENCIES}) / sizeof(float) == N_CLASSES, "one frequency per class");
# elif TBCI_PARADIGM_ID == TBCI_PARADIGM_P300_ID
static bool addERPNodesToTinyBCIPipeline(uint8_t channelCount);
# elif TBCI_PARADIGM_ID == TBCI_PARADIGM_MI_ID
static bool addMotorImageryNodesToTinyBCIPipeline(uint8_t channelCount);
# else
#   error "Unknown TBCI_PARADIGM_ID"
# endif

int initializeTinyBCIPipeline(const float *classes, uint8_t channelCount, uint32_t sampleRate)
{
    if (!initializeTinyBCIPipelineStorage(channelCount, sampleRate)) return -1;

# if TBCI_PARADIGM_ID == TBCI_PARADIGM_SSVEP_ID
    _Static_assert(N_CLASSES <= TBCI_CCA_MAX_FREQS, "more SSVEP frequencies than TBCI_CCA_MAX_FREQS");
    setTinyBCIPipelineConfiguration(channelCount, (float)sampleRate, TBCI_PARADIGM_SSVEP, SEG_MODE_SLIDING, WINDOW_OVERLAP_MS);
    if (!addCCANodesToTinyBCIPipeline(classes)) return -1;
# elif TBCI_PARADIGM_ID == TBCI_PARADIGM_P300_ID
    (void)classes;
    setTinyBCIPipelineConfiguration(channelCount, (float)sampleRate, TBCI_PARADIGM_P300, SEG_MODE_TRIGGERED, 0);
    if (!addERPNodesToTinyBCIPipeline(channelCount)) return -1;
# elif TBCI_PARADIGM_ID == TBCI_PARADIGM_MI_ID
    (void)classes;
    setTinyBCIPipelineConfiguration(channelCount, (float)sampleRate, TBCI_PARADIGM_MI, SEG_MODE_SLIDING, WINDOW_OVERLAP_MS);
    if (!addMotorImageryNodesToTinyBCIPipeline(channelCount)) return -1;
# endif

    TBCI_Status status = tbci_context_init(
        &tbciContext, &tbciConfiguration,
        &tbciInputs, &processedSignalBuffer,
        &epochQueue, &featuresQueue, &outputQueue
    );
    return reportAndReturnPipelineStatus(status, "initialize");
}

static bool initializeTinyBCIPipelineStorage(uint8_t channelCount, uint32_t sampleRate)
{
    if (!allocateDynamicStorage(channelCount, sampleRate)) return false;

    sb_init(&signalBuffer, signalStorage, signalTimestamps, signalIndices, SIG_CAPACITY, channelCount);
    /* the processed buffer holds what the preprocessing writes: the picked channels only.
       Epochs are copied out of it frame by frame, so its width must equal the epoch width
       (TBCI_EPOCH_CHANNELS); 8 wide with 6-channel epoch slots overruns every slot by 2 x frames floats. */
    uint8_t epochChannels = TBCI_EPOCH_CHANNELS(channelCount);
    sb_init(&processedSignalBuffer, processedSignalStorage, processedSignalTimestamps, processedSignalIndices, SIG_CAPACITY, epochChannels);
    tq_init(&triggerQueue, triggerStorage, TRIG_CAPACITY);
    eq_init(&epochQueue, epochStorage, EPOCH_CAPACITY, totalFrames);
    eq_configure(&epochQueue, epochPool, epochChannels);
    eq_init(&featuresQueue, featuresStorage, EPOCH_CAPACITY, totalFrames);
    eq_configure(&featuresQueue, featuresPool, epochChannels);
    eq_init(&outputQueue, outputStorage, EPOCH_CAPACITY, totalFrames);
    eq_configure(&outputQueue, outputPool, epochChannels);

    tbciInputs.signal = &signalBuffer;
    tbciInputs.triggers = &triggerQueue;
    tbciInputs.n_channels = channelCount;

    return true;
}

static void setTinyBCIPipelineConfiguration(uint8_t channelCount, float sampleRate, int paradigm, int mode, int overlapMs)
{
    tbciConfiguration.paradigm = paradigm;
    tbciConfiguration.nominal_srate = sampleRate;
    tbciConfiguration.target_srate = (float)TBCI_EPOCH_SRATE(sampleRate);
    tbciConfiguration.n_channels = channelCount;
    tbciConfiguration.window_length_ms = WINDOW_LENGTH_MS;
    tbciConfiguration.mode = mode;
    tbciConfiguration.pre_stimulus_ms = 0;
    tbciConfiguration.post_stimulus_ms = WINDOW_LENGTH_MS;
    tbciConfiguration.overlap_ms = overlapMs;
    tbciConfiguration.trial_end_code = TRIAL_END_CODE;
    tbciConfiguration.use_preprocessing = true;
    tbciConfiguration.use_feature_extraction = true;
    tbciConfiguration.use_decoder = true;
    tbciConfiguration.log_enabled = true; /* set true to enable CSV logging */
    tbciConfiguration.log_processed = false; /* set true to enable logging of preprocessed data */
}

# if TBCI_PARADIGM_ID == TBCI_PARADIGM_SSVEP_ID
static bool addCCANodesToTinyBCIPipeline(const float *frequencies)
{
    TBCI_Status s;
    chanPickConfig.n_selected = TBCI_N_PICKED;
    static const int chs[] = { TBCI_PICK_CHANNELS };
    for (size_t i = 0; i < TBCI_N_PICKED; i++) chanPickConfig.selected_channels[i] = chs[i];
    s = chanpick_init(&chanPickNode, &chanPickConfig);
    if (s != TBCI_OK) {
        printf("chanpcik_init failed: %d\n", s);
        return false;
    }

    s = resample_init(&resampleNode, &resampleConfig);
    if (s != TBCI_OK) {
        printf("resample_init failed: %d\n", s);
        return false;
    }

    notchConfiguration.freq_hz = NOTCH_FREQ;
    notchConfiguration.q_factor = 10.0f;
    notchConfiguration.n_harmonics = 1;
    s = notch_init(&notchNode, &notchConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "notch_init failed: %d\n", s); return false; }

    bp_configure(&bandpassConfiguration, 2.0f, 45.0f, 3);
    s = bp_init(&bandpassNode, &bandpassConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "bp_init failed: %d\n", s); return false; }

    ccaConfiguration.n_freqs = N_CLASSES;
    ccaConfiguration.n_harmonics = N_HARMONICS;
    for (uint16_t i = 0; i < N_CLASSES; i++) ccaConfiguration.freqs[i] = frequencies[i];
    cca_init(&ccaNode, &ccaConfiguration, refSignals, referenceSignalsCapacity);

    ccaModelConfiguration.n_freqs     = N_CLASSES;
    ccaModelConfiguration.min_excess  = 0.2f;
    ccaModelConfiguration.excess_temp = 0.05f;
    s = cca_model_init(&ccaModel, &ccaModelConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "cca_model_init failed: %d\n", s); return false; }

    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&chanPickNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&resampleNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&notchNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&bandpassNode);
    group_add_node(&tbciContext.features.group,      (TBCI_Node *)&ccaNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&ccaModel);
    return true;
}
# endif

# if TBCI_PARADIGM_ID == TBCI_PARADIGM_P300_ID
static bool addERPNodesToTinyBCIPipeline(uint8_t channelCount)
{
    TBCI_Status s;

    _Static_assert(TBCI_N_PICKED > 0, "P300 needs TBCI_PICK_CHANNELS (the model's channels)");
    chanPickConfig.n_selected = TBCI_N_PICKED;
    static const int chs[] = { TBCI_PICK_CHANNELS };
    for (size_t i = 0; i < TBCI_N_PICKED; i++) chanPickConfig.selected_channels[i] = chs[i];
    s = chanpick_init(&chanPickNode, &chanPickConfig);
    if (s != TBCI_OK) {
        printf("chanpcik_init failed: %d\n", s);
        return false;
    }

    /* notch, bandpass, label encoder (binarize_target = true): as in the P300 version */
    /* factor = nominal_srate / target_srate, derived at init_fn time; resampleConfig needs nothing */
    s = resample_init(&resampleNode, &resampleConfig);
    if (s != TBCI_OK) {
        printf("resample_init failed: %d\n", s);
        return false;
    }

    notchConfiguration.freq_hz = NOTCH_FREQ;
    notchConfiguration.q_factor = 10.0f;
    notchConfiguration.n_harmonics = 1;
    s = notch_init(&notchNode, &notchConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "notch_init failed: %d\n", s); return false; }

    bp_configure(&bandpassConfiguration, 1.0f, 15.0f, 3);
    s = bp_init(&bandpassNode, &bandpassConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "bp_init failed: %d\n", s); return false; }

    labelEncoderConfiguration.binarize_target = true;
    s = le_init(&labelEncoderNode, &labelEncoderConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "LabelEncoder init failed: %d\n", s); return false; }

    snprintf(onnxModelConfiguration.model_path, TBCI_ONNX_MAX_PATH_LEN, "%s", TBCI_MODEL_PATH);
    onnxModelConfiguration.output_mode       = TBCI_OUTPUT_SIGMOID;
    onnxModelConfiguration.sigmoid_threshold = 0.5f;
    onnxModelConfiguration.temperature       = 1.0f;
    onnxModelConfiguration.train_trials      = NULL;   /* inference only */
    onnxModelConfiguration.train_labels      = NULL;
    onnxModelConfiguration.train_capacity    = 0;
    onnxModelConfiguration.n_folds           = 0;
    onnxModelConfiguration.scorer            = NULL;
    s = onnx_model_init(&onnxModel, &onnxModelConfiguration, &tbciContext);
    if (s != TBCI_OK) { fprintf(stderr, "OnnxModel init failed: %d\n", s); return false; }

    if (onnxModel.input_size != (size_t)TBCI_EPOCH_CHANNELS(channelCount) * totalFrames)
    {
        fprintf(stderr, "model input %zu does not match %u channels x %zu frames\n",
                onnxModel.input_size, (unsigned)TBCI_EPOCH_CHANNELS(channelCount), totalFrames);
        return false;
    }

    trialCycleConfiguration.n_stimuli  = N_CLASSES;
    trialCycleConfiguration.max_reps   = 3;
    trialCycleConfiguration.p_stop     = 0.90f;
    trialCycleConfiguration.idle_prior = 0.15f;
    trialCycleConfiguration.llr_scale  = 1.0f;
    s = tc_init(&trialCycleNode, &trialCycleConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "TrialCycle init failed: %d\n", s); return false; }

    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&chanPickNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&resampleNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&notchNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&bandpassNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&labelEncoderNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&onnxModel);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&trialCycleNode);
    return true;
}
# endif

# if TBCI_PARADIGM_ID == TBCI_PARADIGM_P300_FT_ID
# define HEAD_TRAIN_CAPACITY 600   /* calibration epochs kept for fitting: one per flash */

static bool addERPFineTuneNodesToTinyBCIPipeline(uint8_t channelCount)
{
    TBCI_Status s;

    _Static_assert(TBCI_N_PICKED > 0, "P300 needs TBCI_PICK_CHANNELS (the model's channels)");
    chanPickConfig.n_selected = TBCI_N_PICKED;
    static const int chs[] = { TBCI_PICK_CHANNELS };
    for (size_t i = 0; i < TBCI_N_PICKED; i++) chanPickConfig.selected_channels[i] = chs[i];
    s = chanpick_init(&chanPickNode, &chanPickConfig);
    if (s != TBCI_OK) {
        printf("chanpcik_init failed: %d\n", s);
        return false;
    }

    /* notch, bandpass, label encoder (binarize_target = true): as in the P300 version */
    /* factor = nominal_srate / target_srate, derived at init_fn time; resampleConfig needs nothing */
    s = resample_init(&resampleNode, &resampleConfig);
    if (s != TBCI_OK) {
        printf("resample_init failed: %d\n", s);
        return false;
    }
    notchConfiguration.freq_hz = NOTCH_FREQ;
    notchConfiguration.q_factor = 10.0f;
    notchConfiguration.n_harmonics = 1;
    s = notch_init(&notchNode, &notchConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "notch_init failed: %d\n", s); return false; }

    bp_configure(&bandpassConfiguration, 1.0f, 15.0f, 3);
    s = bp_init(&bandpassNode, &bandpassConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "bp_init failed: %d\n", s); return false; }

    labelEncoderConfiguration.binarize_target = true;
    s = le_init(&labelEncoderNode, &labelEncoderConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "LabelEncoder init failed: %d\n", s); return false; }

    /* backbone: the model exported without its classifier */
    char modelPath[TBCI_ONNX_MAX_PATH_LEN];
    if (!tbci_resolve_asset_path(TBCI_MODEL_PATH, modelPath, sizeof(modelPath)))
    { fprintf(stderr, "model not found: %s\n", modelPath); return false; }
    snprintf(onnxModelConfiguration.model_path, TBCI_ONNX_MAX_PATH_LEN, "%s", modelPath);
    snprintf(onnxModelConfiguration.output_name, sizeof(onnxModelConfiguration.output_name), "embedding");
    onnxModelConfiguration.output_mode = TBCI_OUTPUT_EMBEDDING;
    s = onnx_model_init(&onnxModel, &onnxModelConfiguration, &tbciContext);
    if (s != TBCI_OK) { fprintf(stderr, "backbone init failed: %d\n", s); return false; }

    if (onnxModel.input_size != (size_t)TBCI_EPOCH_CHANNELS(channelCount) * totalFrames)
    { fprintf(stderr, "backbone input %zu does not match %u x %zu\n", onnxModel.input_size, (unsigned)TBCI_EPOCH_CHANNELS(channelCount), totalFrames); return false; }

    size_t embedding = onnxModel.output_size;
    if (embedding > TBCI_MAX_SEQ_NEURONS)
    { fprintf(stderr, "embedding %zu > TBCI_MAX_SEQ_NEURONS %d\n", embedding, TBCI_MAX_SEQ_NEURONS); return false; }

    /* head: learns from the calibration block's embeddings */
    headTrials = malloc(HEAD_TRAIN_CAPACITY * embedding * sizeof(float));
    headLabels = malloc(HEAD_TRAIN_CAPACITY * sizeof(uint16_t));
    if (headTrials == NULL || headLabels == NULL) { fprintf(stderr, "out of memory for the head\n"); return false; }

    headConfiguration = (TBCI_SequentialConfig){
        .n_layers       = 1,
        .layer_sizes    = { embedding, 1 },
        .weight_init    = TBCI_INIT_XAVIER,
        .seed           = 1,                     /* reproducible fits */
        .output_mode    = TBCI_OUTPUT_SIGMOID,   /* P(target), like the full model */
        .learning_rate  = 0.01f,
        .grad_clip      = 1.0f,
        .weight_decay   = 1e-3f,
        .pos_weight     = 0.0f,                  /* auto: n_neg / n_pos, ~9 (1 target per 10 flashes) */
        .fit_epochs     = 30,
        .n_folds        = 5,
        .train_trials   = headTrials,
        .train_labels   = headLabels,
        .train_capacity = HEAD_TRAIN_CAPACITY,
    };
    s = seq_init(&headModel, &headConfiguration, &tbciContext);
    if (s != TBCI_OK) { fprintf(stderr, "head init failed: %d\n", s); return false; }

    /* trial cycle: as in the P300 version */
    trialCycleConfiguration.n_stimuli  = N_CLASSES;
    trialCycleConfiguration.max_reps   = 3;
    trialCycleConfiguration.p_stop     = 0.90f;
    trialCycleConfiguration.idle_prior = 0.15f;
    trialCycleConfiguration.llr_scale  = 1.0f;
    s = tc_init(&trialCycleNode, &trialCycleConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "TrialCycle init failed: %d\n", s); return false; }

    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&chanPickNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&resampleNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&notchNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&bandpassNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&labelEncoderNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&onnxModel);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&headModel);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&trialCycleNode);
    return true;
}
# endif

# if TBCI_PARADIGM_ID == TBCI_PARADIGM_MI_ID
static bool addMotorImageryNodesToTinyBCIPipeline(uint8_t channelCount)
{
    TBCI_Status s;
    notchConfiguration.freq_hz = NOTCH_FREQ;
    notchConfiguration.q_factor = 10.0f;
    notchConfiguration.n_harmonics = 1;
    s = notch_init(&notchNode, &notchConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "notch_init failed: %d\n", s); return false; }

    bp_configure(&bandpassConfiguration, 8.0f, 30.0f, 3);   // mu + beta: must match training
    s = bp_init(&bandpassNode, &bandpassConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "bp_init failed: %d\n", s); return false; }

    // Only needed if the trigger codes aren't already the class labels 1..N
    labelEncoderConfiguration.binarize_target = false;        // keep every cue class
    s = le_init(&labelEncoderNode, &labelEncoderConfiguration);
    if (s != TBCI_OK) { fprintf(stderr, "LabelEncoder init failed: %d\n", s); return false; }

    snprintf(onnxModelConfiguration.model_path, TBCI_ONNX_MAX_PATH_LEN, "%s", TBCI_MODEL_PATH);
    onnxModelConfiguration.output_mode    = TBCI_OUTPUT_SOFTMAX;   // GUESS: your multi-class output mode
    onnxModelConfiguration.temperature    = 1.0f;
    onnxModelConfiguration.train_trials   = NULL;                  // inference only
    onnxModelConfiguration.train_labels   = NULL;
    onnxModelConfiguration.train_capacity = 0;
    onnxModelConfiguration.n_folds        = 0;
    onnxModelConfiguration.scorer         = NULL;
    s = onnx_model_init(&onnxModel, &onnxModelConfiguration, &tbciContext);
    if (s != TBCI_OK) { fprintf(stderr, "OnnxModel init failed: %d\n", s); return false; }

    if (onnxModel.input_size != (size_t)channelCount * totalFrames)
    {
        fprintf(stderr, "model input %zu does not match %u channels x %zu frames\n",
                onnxModel.input_size, channelCount, totalFrames);
        return false;
    }

    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&notchNode);
    group_add_node(&tbciContext.preprocessing.group, (TBCI_Node *)&bandpassNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&labelEncoderNode);
    group_add_node(&tbciContext.decoder.group,       (TBCI_Node *)&onnxModel);
    return true;
}
# endif