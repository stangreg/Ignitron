#ifndef SPARK_PRESET_SELECTION_H
#define SPARK_PRESET_SELECTION_H

#include "../../shared/SparkTypes.h"

/** @brief Active and browsed preset/bank values, with explicit confirm/revert. */
struct SparkPresetSelection {
    Preset activePreset_;
    Preset pendingPreset_ = activePreset_;
    int activeBank_ = 0;
    int pendingBank_ = 0;
    int activePresetNum_ = 0;
    int pendingPresetNum_ = 0;
    int activeHWBank_ = 0;
    int pendingHWBank_ = 0;

    void confirm() {
        activePreset_ = pendingPreset_;
        activeBank_ = pendingBank_;
        activePresetNum_ = pendingPresetNum_;
        activeHWBank_ = pendingHWBank_;
    }

    void revert() {
        pendingPreset_ = activePreset_;
        pendingBank_ = activeBank_;
        pendingPresetNum_ = activePresetNum_;
        pendingHWBank_ = activeHWBank_;
    }
};

#endif
