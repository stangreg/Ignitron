#ifndef SPARK_BUTTON_EVENT_H
#define SPARK_BUTTON_EVENT_H

/** @brief Application action translated from a hardware button press. */
struct SparkButtonEvent {
    enum LooperAction {
        NO_LOOPER_ACTION, RECORD_DUB, PLAY_STOP, UNDO_REDO, RECORD_STATUS,
        TAP_TEMPO, LOOPER_STATUS, DELETE_RECORDING, CHANGE_BARS, TOGGLE_COUNT,
        TOGGLE_CLICK, RESET_SETTINGS
    };

    enum Type {
        NONE, KEYBOARD_KEY, TOGGLE_LOOP, TOGGLE_BLUETOOTH, TOGGLE_TUNER,
        PREVIOUS_LOOPER_PRESET, NEXT_LOOPER_PRESET, LOOPER_ACTION,
        SELECT_PRESET, PREVIOUS_BANK, NEXT_BANK, TOGGLE_SUBMODE,
        DELETE_PRESET, RESET_DEVICE, TOGGLE_EFFECT, PREVIOUS_KEYBOARD,
        NEXT_KEYBOARD
    } type;
    int value;       ///< Action-specific button, effect or looper value.
    bool longPress;  ///< Whether the triggering press was long.
};

#endif
