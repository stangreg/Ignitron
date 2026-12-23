/*
 * SparkLEDControl.h
 *
 *  Created on: 23.08.2021
 *      Author: stangreg
 */

#ifndef SPARKLEDCONTROL_H_
#define SPARKLEDCONTROL_H_

#include "../../Config_Definitions.h"
#include "../../presentation/SparkLedState.h"
#include <Arduino.h>

using namespace std;

/** @brief Drives mode-specific LED output from a SparkLedState snapshot. */
class SparkLEDControl {
public:
    SparkLEDControl();
    virtual ~SparkLEDControl();

    void updateLEDs(const SparkLedState &state);

private:
    void init();
    KeyboardMapping mapping;

    OperationMode operationMode = SPARK_MODE_APP;
    SubMode subMode = SUB_MODE_PRESET;

    // For blinking mode
    int ledState = LOW; // ledState used to set the LED
    // Generally, you should use "unsigned long" for variables that hold time
    // The value will quickly become too large for an int to store
    unsigned long previousMillis = 0; // will store last time LED was updated
    // constants won't change:
    const long blinkInterval_ms = 200; // blinkInterval_ms at which to blink (milliseconds)
    long tapBlinkInterval_ms = 250;
    bool blinkInvert = false; // Remember state of blink inversion

    void updateLedAppPresetMode(const SparkLedState &state);
    void updateLedAppFXMode(const SparkLedState &state);
    void updateLedAmp(const SparkLedState &state);
    void updateLedKeyboard(const SparkLedState &state);
    void updateLedLooperMode(const SparkLedState &state);
    void updateLedTuner(const SparkLedState &state);

    void allLedOff();
    void switchLed(int num, bool on = true, bool fxMode = false);
};

#endif /* SPARKLEDCONTROL_H_ */
