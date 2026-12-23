#ifndef SPARK_LED_STATE_H
#define SPARK_LED_STATE_H

#include "../shared/SparkTypes.h"

/**
 * @brief Read-only LED presentation snapshot.
 * The referenced preset must remain valid while the LED adapter uses it.
 */
struct SparkLedState {
    OperationMode operationMode;
    SubMode subMode;
    const Preset &activePreset;
    int activePresetNum;
    bool isInitBoot;
    bool editingPreset;
    int presetNumToEdit;
    uint8_t pressedKey;
    bool beatOn;
    bool recording;
    bool playing;
    bool recordingAvailable;
    bool canUndo;
    bool canRedo;
    int noteOffsetCents;
};

#endif
