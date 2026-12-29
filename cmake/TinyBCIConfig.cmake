# --- TinyBCI build parameters: cmake -DTBCI_PARADIGM=P300 -DTBCI_N_CLASSES=6 ...
# Include this BEFORE cmake/TinyBCI.cmake: the library reads TBCI_WITH_ONNX when it is configured.
set(TBCI_PARADIGM "SSVEP" CACHE STRING "Paradigm: SSVEP, P300, P300_FT, MI or MI_FT")
set_property(CACHE TBCI_PARADIGM PROPERTY STRINGS SSVEP P300 P300_FT MI MI_FT)

set(TBCI_SSVEP_FREQUENCIES "4.5;5.0;5.5;6.0;6.5;7.0" CACHE STRING "SSVEP stimulus frequencies in Hz, ;-separated")
set(TBCI_N_HARMONICS 3 CACHE STRING "SSVEP: CCA reference harmonics")
set(TBCI_N_CLASSES 6 CACHE STRING "P300/MI: number of classes (SSVEP: one per frequency)")
set(TBCI_TRIAL_END_CODE 10 CACHE STRING "Trial end code. SSVEP/MI: > the number of classes (markers are class + 1). P300: the last flash code N")
set(TBCI_WINDOW_LENGTH_MS "" CACHE STRING "Epoch length in ms (empty = paradigm default)")
set(TBCI_WINDOW_OVERLAP_MS "" CACHE STRING "Sliding-window overlap in ms (empty = paradigm default)")
set(TBCI_NOTCH_FREQ 50 CACHE STRING "Mains frequency in Hz")
set(TBCI_TARGET_SRATE "" CACHE STRING "Rate after the resample node in Hz, as in training (empty = paradigm default, 0 = no resampling)")
set(TBCI_PICK_CHANNELS "" CACHE STRING "Headset channels to keep, 0-based, ;-separated, in the model's order (empty = paradigm default, none = keep all)")
set(TBCI_EPOCH_CAPACITY "" CACHE STRING "Epochs per queue (empty = platform default)")
set(TBCI_MODEL_PATH "models/erp.onnx" CACHE FILEPATH
        "ONNX model, relative to the project root: full model (P300, MI) or backbone without classifier (P300_FT, MI_FT)")

set(TBCI_PARADIGM_SSVEP_ID 1)
set(TBCI_PARADIGM_P300_ID 2)
set(TBCI_PARADIGM_MI_ID 3)
set(TBCI_PARADIGM_P300_FT_ID 4)
set(TBCI_PARADIGM_MI_FT_ID 5)
set(TBCI_FREQUENCIES_C " 0 ")
set(TBCI_N_CLASSES_EFFECTIVE ${TBCI_N_CLASSES})
set(_tbci_needs_onnx OFF)
set(TBCI_SEED 42 CACHE STRING "Seed for head weight init and shuffling (0 = time-based)")

if(TBCI_PARADIGM STREQUAL "SSVEP")
    set(TBCI_PARADIGM_ID ${TBCI_PARADIGM_SSVEP_ID})
    set(_srate 0)
    set(_picks "1;3;4;5;6;7")
    set(_epochs 8)
    string(REPLACE "," ";" TBCI_SSVEP_FREQUENCIES "${TBCI_SSVEP_FREQUENCIES}")   # accept 4.5,5.0 as well as 4.5;5.0
    list(LENGTH TBCI_SSVEP_FREQUENCIES TBCI_N_CLASSES_EFFECTIVE)   # one class per frequency
    list(JOIN TBCI_SSVEP_FREQUENCIES ", " _joined)
    set(TBCI_FREQUENCIES_C "${_joined}")
    set(_window 2000)
    set(_overlap 1900)
elseif(TBCI_PARADIGM STREQUAL "P300")
    set(TBCI_PARADIGM_ID ${TBCI_PARADIGM_P300_ID})
    set(_tbci_needs_onnx ON)
    set(_window 800)
    set(_overlap 0)
    set(_srate 125)                 # P300MCNN trained at 125 Hz
    set(_picks "1;3;4;5;6;7")       # Unicorn -> C3, C4, Pz, PO7, Oz, PO8 (training order)
    set(_epochs 16)                 # 800 ms windows, a flash every 100 ms: ~8 open at once, plus the queue
elseif(TBCI_PARADIGM STREQUAL "P300_FT")   # ONNX backbone + sequential head trained on calibration data
    set(TBCI_PARADIGM_ID ${TBCI_PARADIGM_P300_FT_ID})
    set(_tbci_needs_onnx ON)
    set(_window 800)
    set(_overlap 0)
    set(_srate 125)
    set(_picks "1;3;4;5;6;7")
    set(_epochs 16)
elseif(TBCI_PARADIGM STREQUAL "MI")
    set(TBCI_PARADIGM_ID ${TBCI_PARADIGM_MI_ID})
    set(_tbci_needs_onnx ON)
    set(_window 2000)
    set(_overlap 1500)
    set(_srate 0)
    set(_picks "none")
    set(_epochs 8)
elseif(TBCI_PARADIGM STREQUAL "MI_FT")     # ONNX backbone + sequential head trained on calibration data
    set(TBCI_PARADIGM_ID ${TBCI_PARADIGM_MI_FT_ID})
    set(_tbci_needs_onnx ON)
    set(_window 2000)
    set(_overlap 1500)
    set(_srate 0)
    set(_picks "none")
    set(_epochs 8)
else()
    message(FATAL_ERROR "TBCI_PARADIGM must be SSVEP, P300, P300_FT, MI or MI_FT (got '${TBCI_PARADIGM}')")
endif()

# The library's CCA arrays are sized by TBCI_CCA_MAX_FREQS. Library and app must agree,
# so set it for every target (this file is included before the library is configured).
if(TBCI_PARADIGM STREQUAL "SSVEP" AND TBCI_N_CLASSES_EFFECTIVE GREATER 6)
    add_compile_definitions(TBCI_CCA_MAX_FREQS=${TBCI_N_CLASSES_EFFECTIVE})
endif()

# SSVEP/MI: markers are targets (class + 1), so the trial-end code must not be one of them.
# P300: the presenter's last flash (code N) doubles as the trial end, by design.
if(NOT TBCI_PARADIGM MATCHES "^P300" AND TBCI_TRIAL_END_CODE LESS_EQUAL TBCI_N_CLASSES_EFFECTIVE)
    message(FATAL_ERROR "TBCI_TRIAL_END_CODE (${TBCI_TRIAL_END_CODE}) collides with the class markers 1..${TBCI_N_CLASSES_EFFECTIVE}")
endif()

if(TBCI_WINDOW_LENGTH_MS STREQUAL "")
    set(TBCI_WINDOW_LENGTH_MS_EFFECTIVE ${_window})
else()
    set(TBCI_WINDOW_LENGTH_MS_EFFECTIVE ${TBCI_WINDOW_LENGTH_MS})
endif()
if(TBCI_WINDOW_OVERLAP_MS STREQUAL "")
    set(TBCI_WINDOW_OVERLAP_MS_EFFECTIVE ${_overlap})
else()
    set(TBCI_WINDOW_OVERLAP_MS_EFFECTIVE ${TBCI_WINDOW_OVERLAP_MS})
endif()

if(TBCI_EPOCH_CAPACITY STREQUAL "")
    if(TBCI_PICO)
        set(TBCI_EPOCH_CAPACITY_EFFECTIVE 2)
    else()
        set(TBCI_EPOCH_CAPACITY_EFFECTIVE ${_epochs})
    endif()
else()
    set(TBCI_EPOCH_CAPACITY_EFFECTIVE ${TBCI_EPOCH_CAPACITY})
endif()

# Resampling: the rate the epochs (and the model) see. 0 = the headset's own rate.
if(TBCI_TARGET_SRATE STREQUAL "")
    set(TBCI_TARGET_SRATE_EFFECTIVE ${_srate})
else()
    set(TBCI_TARGET_SRATE_EFFECTIVE ${TBCI_TARGET_SRATE})
endif()
if(TBCI_TARGET_SRATE_EFFECTIVE GREATER 0)
    math(EXPR _frames_x1000 "${TBCI_WINDOW_LENGTH_MS_EFFECTIVE} * ${TBCI_TARGET_SRATE_EFFECTIVE}")
    math(EXPR _frames_rem "${_frames_x1000} % 1000")
    if(NOT _frames_rem EQUAL 0)
        message(FATAL_ERROR "Window ${TBCI_WINDOW_LENGTH_MS_EFFECTIVE} ms at ${TBCI_TARGET_SRATE_EFFECTIVE} Hz is not a whole number of frames")
    endif()
endif()

# Channel pick: indices into the headset's channels, in the order the model was trained with.
if(TBCI_PICK_CHANNELS STREQUAL "")
    set(TBCI_PICK_CHANNELS_EFFECTIVE "${_picks}")
else()
    set(TBCI_PICK_CHANNELS_EFFECTIVE "${TBCI_PICK_CHANNELS}")
endif()
if(TBCI_PICK_CHANNELS_EFFECTIVE STREQUAL "none")
    set(TBCI_N_PICKED 0)              # keep every headset channel
    set(TBCI_PICK_CHANNELS_C " 0 ")
else()
    string(REPLACE "," ";" TBCI_PICK_CHANNELS_EFFECTIVE "${TBCI_PICK_CHANNELS_EFFECTIVE}")
    list(LENGTH TBCI_PICK_CHANNELS_EFFECTIVE TBCI_N_PICKED)
    list(JOIN TBCI_PICK_CHANNELS_EFFECTIVE ", " TBCI_PICK_CHANNELS_C)
endif()

# The paradigm decides. FORCE also overrides a stale -DTBCI_WITH_ONNX from an IDE profile;
# the library's option(TBCI_WITH_ONNX) keeps this cache value.
set(TBCI_WITH_ONNX ${_tbci_needs_onnx} CACHE BOOL "Build with ONNX Runtime support (set from TBCI_PARADIGM)" FORCE)

if(TBCI_PICO AND TBCI_WITH_ONNX)
    message(FATAL_ERROR "${TBCI_PARADIGM} needs a model backend; ONNX Runtime doesn't run on the Pico (see the MCU model backend)")
endif()

# The model ships next to the executables: <runtime dir>/models/<file>. The program finds it
# relative to its own location (tbci_resolve_asset_path), so the bin folder can be copied as a whole.
get_filename_component(TBCI_MODEL_SOURCE "${TBCI_MODEL_PATH}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
get_filename_component(_tbci_model_name "${TBCI_MODEL_SOURCE}" NAME)
set(TBCI_MODEL_RELATIVE "models/${_tbci_model_name}")
if(CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(_tbci_runtime_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
else()
    set(_tbci_runtime_dir "${CMAKE_BINARY_DIR}")
endif()
if(TBCI_WITH_ONNX)
    if(EXISTS "${TBCI_MODEL_SOURCE}")
        configure_file("${TBCI_MODEL_SOURCE}" "${_tbci_runtime_dir}/${TBCI_MODEL_RELATIVE}" COPYONLY)   # re-copied when it changes
    else()
        message(WARNING "TinyBCI: model not found at ${TBCI_MODEL_SOURCE} (set -DTBCI_MODEL_PATH=...)")
    endif()
endif()

configure_file(${CMAKE_CURRENT_LIST_DIR}/../include/config/tbci_build_config.h.in
        ${CMAKE_BINARY_DIR}/generated/tbci_build_config.h @ONLY)
message(STATUS "TinyBCI: ${TBCI_PARADIGM}, ${TBCI_N_CLASSES_EFFECTIVE} classes, "
        "window ${TBCI_WINDOW_LENGTH_MS_EFFECTIVE} ms, overlap ${TBCI_WINDOW_OVERLAP_MS_EFFECTIVE} ms, "
        "epochs ${TBCI_EPOCH_CAPACITY_EFFECTIVE}, onnx ${TBCI_WITH_ONNX}, "
        "target rate ${TBCI_TARGET_SRATE_EFFECTIVE} Hz (0 = headset rate), channels {${TBCI_PICK_CHANNELS_C}} (${TBCI_N_PICKED}, 0 = all)")
if(TBCI_WITH_ONNX)
    message(STATUS "TinyBCI: model ${TBCI_MODEL_SOURCE} -> ${_tbci_runtime_dir}/${TBCI_MODEL_RELATIVE}")
endif()