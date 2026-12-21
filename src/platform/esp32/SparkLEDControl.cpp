/*
 * SparkLEDControl.cpp
 *
 *  Created on: 23.08.2021
 *      Author: stangreg
 */

#include "SparkLEDControl.h"
#include "../../presentation/SparkTunerLeds.h"
#include "SparkGpioMapping.h"

SparkLEDControl::SparkLEDControl() {
    init();
}

SparkLEDControl::~SparkLEDControl() {
}

void SparkLEDControl::init() {
    // Preset LEDs
    pinMode(LED_PRESET1_GPIO, OUTPUT);
    pinMode(LED_PRESET2_GPIO, OUTPUT);
    pinMode(LED_PRESET3_GPIO, OUTPUT);
    pinMode(LED_PRESET4_GPIO, OUTPUT);
    pinMode(LED_BANK_DOWN_GPIO, OUTPUT);
    pinMode(LED_BANK_UP_GPIO, OUTPUT);

    // FX LEDS
    pinMode(LED_DRIVE_GPIO, OUTPUT);
    pinMode(LED_MOD_GPIO, OUTPUT);
    pinMode(LED_DELAY_GPIO, OUTPUT);
    pinMode(LED_REVERB_GPIO, OUTPUT);
    pinMode(LED_NOISEGATE_GPIO, OUTPUT);
    pinMode(LED_COMP_GPIO, OUTPUT);

#ifndef DEDICATED_PRESET_LEDS
    // For special corner case where the extra dedicated
    // Preset LED hardware *is* connected to the extra
    // GPIO ports, but the define that activates them is
    // undefined
    pinMode(OPTIONAL_GPIO_1, OUTPUT);
    pinMode(OPTIONAL_GPIO_2, OUTPUT);
    pinMode(OPTIONAL_GPIO_3, OUTPUT);
    pinMode(OPTIONAL_GPIO_4, OUTPUT);
#endif
    allLedOff();
}

void SparkLEDControl::updateLEDs(const SparkLedState &state) {

    operationMode = state.operationMode;
    subMode = state.subMode;

    switch (operationMode) {

    case SPARK_MODE_APP: {
        if (state.isInitBoot) {
            allLedOff();
            break;
        }
        // Show only active LEDs
        switch (subMode) {
        case SUB_MODE_LOOPER:
        case SUB_MODE_SPK_LOOPER:
        case SUB_MODE_PRESET:
            updateLedAppPresetMode(state);
#ifndef DEDICATED_PRESET_LEDS
            // Do not break if DEDICATED_PRESET_LEDS is defined
            // Will thus fall through to next case and also update FX LEDs
            break;
#endif
        case SUB_MODE_FX:
            updateLedAppFXMode(state);
            break;

        case SUB_MODE_LOOP_CONFIG:
        case SUB_MODE_LOOP_CONTROL:
            updateLedLooperMode(state);
            break;

        case SUB_MODE_TUNER:
            updateLedTuner(state);
            break;
        }

    } break;

    case SPARK_MODE_AMP:
        updateLedAmp(state);
        break;
    case SPARK_MODE_KEYBOARD:
        updateLedKeyboard(state);
        break;
    }
}

void SparkLEDControl::updateLedAppPresetMode(const SparkLedState &state) {
    allLedOff();
    switchLed(state.activePresetNum, true, false);
}

void SparkLEDControl::updateLedAppFXMode(const SparkLedState &state) {
    if (!state.activePreset.isEmpty) {
        for (int btnNumber = 1; btnNumber <= 6; btnNumber++) {
            FxLedButtonNumber fxButton = static_cast<FxLedButtonNumber>(btnNumber);
            FxType fxIndex = SparkGpioMapping::getFXIndexFromButtonNumber(fxButton);
            switchLed(btnNumber, state.activePreset.pedals[(int)fxIndex].isOn, true);
        }
    }
}

void SparkLEDControl::updateLedAmp(const SparkLedState &state) {
    unsigned long currentMillis = millis();

    const int presetNumToEdit = state.presetNumToEdit;
    if (state.editingPreset) {

        if (presetNumToEdit == 0) {
            for (int i = 1; i <= 4; i++) {
                switchLed(i, true);
            }
        } else if (currentMillis - previousMillis >= blinkInterval_ms) {
            // save the last time you blinked the LED
            previousMillis = currentMillis;

            allLedOff();
            // if the LED is off turn it on and vice-versa:
            if (ledState == LOW) {
                ledState = HIGH;
                switchLed(presetNumToEdit, true);
            } else {
                ledState = LOW;
            }
        }

    } else {
        allLedOff();
        switchLed(state.activePresetNum, true);
    }
}

void SparkLEDControl::updateLedKeyboard(const SparkLedState &state) {

    uint8_t pressedKey = state.pressedKey;
    if (pressedKey == 0) {
        allLedOff();
        return;
    }

    // Map index of pressed key from 1 to 6
    int index = mapping.indexOfKey(pressedKey);
    switchLed(index, HIGH);
}

void SparkLEDControl::updateLedLooperMode(const SparkLedState &state) {

    const bool onOff = state.beatOn;
    allLedOff();
    // if the LED is off turn it on and vice-versa:
    if (onOff) {
        ledState = HIGH;
        switchLed(SPK_LOOPER_BPM_LED_ID, true);
    } else {
        ledState = LOW;
    }

    const bool isRecRunning = state.recording;
    if (isRecRunning) {
        switchLed(SPK_LOOPER_REC_DUB_LED_ID, true);
    } else {
        switchLed(SPK_LOOPER_REC_DUB_LED_ID, false);
    }

    const bool isPlaying = state.playing;
    const bool isRecAvailable = state.recordingAvailable;

    if (isPlaying) {
        switchLed(SPK_LOOPER_PLAY_STOP_LED_ID, true);
    } else if (isRecAvailable) {
        switchLed(SPK_LOOPER_PLAY_STOP_LED_ID, onOff);
    } else {
        switchLed(SPK_LOOPER_PLAY_STOP_LED_ID, false);
    }

    // TODO: Check why LED is not on when Undo is available during Dub/Play. Seems that 0278 is ignored during play.
    const bool canUndo = state.canUndo;
    const bool canRedo = state.canRedo;
    if (canRedo) {
        switchLed(SPK_LOOPER_UNDO_REDO_LED_ID, false);
    } else if (canUndo) {
        switchLed(SPK_LOOPER_UNDO_REDO_LED_ID, true);
    } else {
        switchLed(SPK_LOOPER_UNDO_REDO_LED_ID, false);
    }
}

void SparkLEDControl::updateLedTuner(const SparkLedState &state) {
    allLedOff();

    const uint8_t leds = SparkPresentation::tunerLeds(state.noteOffsetCents);
    for (int button = PRESET1_NUM; button <= PRESET4_NUM; ++button) {
        if (leds & (1U << (button - PRESET1_NUM))) switchLed(button, true);
    }
}

void SparkLEDControl::allLedOff() {
    // Preset LEDs
    digitalWrite(LED_PRESET1_GPIO, LOW);
    digitalWrite(LED_PRESET2_GPIO, LOW);
    digitalWrite(LED_PRESET3_GPIO, LOW);
    digitalWrite(LED_PRESET4_GPIO, LOW);

    digitalWrite(LED_BANK_DOWN_GPIO, LOW);
    digitalWrite(LED_BANK_UP_GPIO, LOW);

    // FX LEDS
    digitalWrite(LED_DRIVE_GPIO, LOW);
    digitalWrite(LED_MOD_GPIO, LOW);
    digitalWrite(LED_DELAY_GPIO, LOW);
    digitalWrite(LED_REVERB_GPIO, LOW);

#ifndef DEDICATED_PRESET_LEDS
    // For special corner case where the extra dedicated
    // Preset LED hardware *is* connected to the extra
    // GPIO ports, but the define that activates them is
    // undefined.
    digitalWrite(OPTIONAL_GPIO_1, LOW);
    digitalWrite(OPTIONAL_GPIO_2, LOW);
    digitalWrite(OPTIONAL_GPIO_3, LOW);
    digitalWrite(OPTIONAL_GPIO_4, LOW);
#endif
}

void SparkLEDControl::switchLed(int num, bool on, bool fxMode) {
    unsigned long currentMillis = millis();
    int STATE;

    // Blink if enabled and in FX modification mode
    if (ENABLE_FX_BLINK && fxMode && operationMode == SPARK_MODE_APP && subMode == SUB_MODE_FX) {
        if (currentMillis - previousMillis >= blinkInterval_ms) {
            blinkInvert = !blinkInvert;
            previousMillis = currentMillis;
        }
        STATE = (on && !blinkInvert) ? HIGH : LOW;
    } else {
        STATE = (on) ? HIGH : LOW; // Normal non blink action
    }

    int ledGpio = SparkGpioMapping::getLedGpio(num, fxMode);
    if (ledGpio != LED_GPIO_INVALID) {
        // Serial.printf("Pin %d [State=%d], invert=%d, fxMode=%d\n", ledGpio, STATE, blinkInvert, fxMode);
        digitalWrite(ledGpio, STATE);
    }
}
