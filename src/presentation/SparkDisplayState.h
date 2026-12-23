#ifndef SPARK_DISPLAY_STATE_H
#define SPARK_DISPLAY_STATE_H

#include "../shared/SparkPresetEditMode.h"
#include "../shared/SparkTypes.h"

/** @brief Preset values and references needed for display rendering. */
struct SparkPresetDisplayState {
    const Preset &activePreset;
    const Preset &pendingPreset;
    const Preset &appReceivedPreset;
    const string &responseMsg;
    int activePresetNum;
    int activeBank;
    int pendingBank;
    int activeHWBank;
    int pendingHWBank;
    int numberOfHWBanks;
    PresetEditMode editMode;
};

/** @brief Looper timing values shown by the display. */
struct SparkLooperDisplayState {
    int currentBeat;
    int currentBar;
    int totalBars;
    int bpm;
};

/** @brief Tuner, volume and battery information shown by the display. */
struct SparkStatusDisplayState {
    string note;
    int noteOffsetCents;
    float inputVolume;
    bool volumeChanged;
    int ampBatteryChargingStatus;
};

/**
 * @brief Read-only application snapshot passed to the display adapter.
 *
 * Referenced presets, strings and mappings must remain valid while rendering.
 */
struct SparkDisplayState {
    OperationMode operationMode;
    SubMode subMode;
    BTMode btMode;
    bool connected;
    bool keyboardChanged;
    const string &lastKeyboardButtonPressed;
    const KeyboardMapping &keyboard;
    SparkPresetDisplayState preset;
    SparkLooperDisplayState looper;
    SparkStatusDisplayState status;
#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    BatteryLevel batteryLevel;
#endif
};

/** @brief Display feedback that the sketch applies to application state. */
struct SparkDisplayEvents {
    bool keyboardChangeShown = false;
    bool keyboardPressExpired = false;
    bool presetResponseShown = false;
    bool volumeChangeShown = false;
};

#endif
