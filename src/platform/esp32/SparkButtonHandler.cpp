/*
 * SparkButtonHandler.cpp
 *
 *  Created on: 23.08.2021
 *      Author: stangreg
 */

#include "SparkButtonHandler.h"
#include "../../input/SparkButtonMapping.h"

// Intialize buttons
BfButton SparkButtonHandler::btn_preset1_(BfButton::STANDALONE_DIGITAL, BUTTON_PRESET1_GPIO, false, HIGH);
BfButton SparkButtonHandler::btn_preset2_(BfButton::STANDALONE_DIGITAL, BUTTON_PRESET2_GPIO, false, HIGH);
BfButton SparkButtonHandler::btn_preset3_(BfButton::STANDALONE_DIGITAL, BUTTON_PRESET3_GPIO, false, HIGH);
BfButton SparkButtonHandler::btn_preset4_(BfButton::STANDALONE_DIGITAL, BUTTON_PRESET4_GPIO, false, HIGH);
BfButton SparkButtonHandler::btn_bank_down_(BfButton::STANDALONE_DIGITAL, BUTTON_BANK_DOWN_GPIO, false, HIGH);
BfButton SparkButtonHandler::btn_bank_up_(BfButton::STANDALONE_DIGITAL, BUTTON_BANK_UP_GPIO, false, HIGH);

void (*SparkButtonHandler::eventHandler_)(const SparkButtonEvent &) = nullptr;

SparkButtonHandler::SparkButtonHandler() {
}

SparkButtonHandler::~SparkButtonHandler() {}

void SparkButtonHandler::readButtons() {
    btn_preset1_.read();
    btn_preset2_.read();
    btn_preset3_.read();
    btn_preset4_.read();
    btn_bank_up_.read();
    btn_bank_down_.read();
}

OperationMode SparkButtonHandler::checkBootOperationMode() {

    OperationMode operationMode;
    // AMP mode when Preset 1 is pressed during startup
    if (digitalRead(BUTTON_PRESET1_GPIO) == HIGH) {
        operationMode = SPARK_MODE_AMP;
    } else if (digitalRead(BUTTON_PRESET3_GPIO) == HIGH) {
        operationMode = SPARK_MODE_KEYBOARD;
    } else { // default mode: APP
        operationMode = SPARK_MODE_APP;
    }

    Serial.printf("Operation mode (boot): %d\n", operationMode);
    return operationMode;
}

void SparkButtonHandler::configureButtons(OperationMode operationMode, SubMode subMode) {

    // Mode specific button config
    switch (operationMode) {
    case SPARK_MODE_APP:
        switch (subMode) {
        case SUB_MODE_PRESET:
            configureAppButtonsPreset();
            break;
        case SUB_MODE_FX:
            configureAppButtonsFX();
            break;
        case SUB_MODE_LOOPER:
            configureLooperButtons();
            break;
        case SUB_MODE_LOOP_CONFIG:
            configureSpark2LooperConfigButtons();
            break;
        case SUB_MODE_LOOP_CONTROL:
            configureSpark2LooperControlButtons();
            break;
        case SUB_MODE_TUNER:
            configureTunerButtons();
            break;
        }
        break;
    case SPARK_MODE_AMP:
        configureAmpButtons();
        break;
    case SPARK_MODE_KEYBOARD:
        configureKeyboardButtons();
        break;
    }
}

void SparkButtonHandler::configureLooperButtons() {

    // Short press preset buttons: Looper functionality
    btn_preset1_.onPress(btnKeyboardHandler);
    btn_preset2_.onPress(btnKeyboardHandler);
    btn_preset3_.onPress(btnKeyboardHandler);
    btn_preset4_.onPress(btnKeyboardHandler);
    btn_bank_down_.onPress(btnKeyboardHandler);
    btn_bank_up_.onPress(btnKeyboardHandler);

    // Long press: switch Spark presets (will move across banks)
    btn_bank_down_.onPressFor(btnLooperPresetHandler, LONG_BUTTON_PRESS_TIME);
    btn_bank_up_.onPressFor(btnLooperPresetHandler, LONG_BUTTON_PRESS_TIME);

    // Switch between APP and Looper mode
    btn_preset4_.onPressFor(btnToggleLoopHandler, LONG_BUTTON_PRESS_TIME);

    // Reset Ignitron
    btn_preset2_.onPressFor(btnResetHandler, LONG_BUTTON_PRESS_TIME);
}

void SparkButtonHandler::configureSpark2LooperControlButtons() {

    // Short press preset buttons: Looper functionality
    btn_preset1_.onPress(btnSpark2LooperHandler);
    btn_preset2_.onPress(btnSpark2LooperHandler);
    btn_preset3_.onPress(btnSpark2LooperHandler);
    btn_preset4_.onPress(btnSpark2LooperHandler);
    btn_bank_down_.onPress(btnSpark2LooperHandler);
    btn_bank_up_.onPress(btnSpark2LooperHandler);

    btn_preset3_.onPressFor(btnSpark2LooperHandler, LONG_BUTTON_PRESS_TIME);

    // Switch between APP and Looper mode
    btn_preset4_.onPressFor(btnToggleLoopHandler, LONG_BUTTON_PRESS_TIME);
    btn_bank_up_.onPressFor(btnSwitchModeHandler, LONG_BUTTON_PRESS_TIME);

    // Reset Ignitron
    btn_preset2_.onPressFor(btnResetHandler, LONG_BUTTON_PRESS_TIME);
}

void SparkButtonHandler::configureSpark2LooperConfigButtons() {

    // Short press preset buttons: Looper functionality
    btn_preset1_.onPress(btnSpark2LooperConfigHandler);
    btn_preset2_.onPress(btnSpark2LooperConfigHandler);
    btn_preset3_.onPress(btnSpark2LooperConfigHandler);
    btn_preset4_.onPress(btnSpark2LooperConfigHandler);
    btn_bank_down_.onPress(btnSpark2LooperConfigHandler);
    btn_bank_up_.onPress(btnSpark2LooperConfigHandler);
    btn_bank_down_.onPressFor(btnSpark2LooperConfigHandler, LONG_BUTTON_PRESS_TIME);

    // Switch between APP and Looper mode
    btn_preset4_.onPressFor(btnToggleLoopHandler, LONG_BUTTON_PRESS_TIME);
    btn_bank_up_.onPressFor(btnSwitchModeHandler, LONG_BUTTON_PRESS_TIME);

    // Reset Ignitron
    btn_preset2_.onPressFor(btnResetHandler, LONG_BUTTON_PRESS_TIME);
}

void SparkButtonHandler::configureAppButtonsPreset() {

    // Short press handlers
    btn_preset1_.onPress(btnPresetHandler);
    btn_preset2_.onPress(btnPresetHandler);
    btn_preset3_.onPress(btnPresetHandler);
    btn_preset4_.onPress(btnPresetHandler);

    // Setup the button event handler
    btn_bank_down_.onPress(btnBankHandler);
    btn_bank_up_.onPress(btnBankHandler);

    // Switch between FX / Preset mode
    btn_bank_up_.onPressFor(btnSwitchModeHandler, LONG_BUTTON_PRESS_TIME);
    // Switch between APP and Looper mode
    btn_preset4_.onPressFor(btnToggleLoopHandler, LONG_BUTTON_PRESS_TIME);
    btn_bank_down_.onPressFor(btnSwitchTunerModeHandler, LONG_BUTTON_PRESS_TIME);

    // Reset Ignitron
    btn_preset2_.onPressFor(btnResetHandler, LONG_BUTTON_PRESS_TIME);
}
void SparkButtonHandler::configureAppButtonsFX() {

    // Short press handlers
    btn_preset1_.onPress(btnToggleFXHandler);
    btn_preset2_.onPress(btnToggleFXHandler);
    btn_preset3_.onPress(btnToggleFXHandler);
    btn_preset4_.onPress(btnToggleFXHandler);
    btn_bank_down_.onPress(btnToggleFXHandler);
    btn_bank_up_.onPress(btnToggleFXHandler);

    // Switch between FX / Preset mode
    btn_bank_up_.onPressFor(btnSwitchModeHandler, LONG_BUTTON_PRESS_TIME);
    // Switch between APP and Looper mode
    btn_preset4_.onPressFor(btnToggleLoopHandler, LONG_BUTTON_PRESS_TIME);

    // Reset Ignitron
    btn_preset2_.onPressFor(btnResetHandler, LONG_BUTTON_PRESS_TIME);
}
void SparkButtonHandler::configureAmpButtons() {

    // Short press handlers
    btn_preset1_.onPress(btnPresetHandler);
    btn_preset2_.onPress(btnPresetHandler);
    btn_preset3_.onPress(btnPresetHandler);
    btn_preset4_.onPress(btnPresetHandler);

    // Setup the button event handler
    btn_bank_down_.onPress(btnBankHandler);
    btn_bank_up_.onPress(btnBankHandler);

    // Delete stored preset
    btn_bank_down_.onPressFor(btnDeletePresetHandler, LONG_BUTTON_PRESS_TIME);
    // Switch between BT / BLE mode (only works once, then will cause crash)
    btn_bank_up_.onPressFor(btnToggleBTModeHandler, LONG_BUTTON_PRESS_TIME);

    // Reset Ignitron
    btn_preset2_.onPressFor(btnResetHandler, LONG_BUTTON_PRESS_TIME);
}
void SparkButtonHandler::configureKeyboardButtons() {
    // Short press: Keyboard/Looper functionality
    btn_preset1_.onPress(btnKeyboardHandler);
    btn_preset2_.onPress(btnKeyboardHandler);
    btn_preset3_.onPress(btnKeyboardHandler);
    btn_preset4_.onPress(btnKeyboardHandler);
    btn_bank_down_.onPress(btnKeyboardHandler);
    btn_bank_up_.onPress(btnKeyboardHandler);

    // Long press: Keyboard/Looper functionality
    btn_preset1_.onPressFor(btnKeyboardHandler, LONG_BUTTON_PRESS_TIME);
    btn_preset2_.onPressFor(btnKeyboardHandler, LONG_BUTTON_PRESS_TIME);
    btn_preset3_.onPressFor(btnKeyboardHandler, LONG_BUTTON_PRESS_TIME);
    btn_preset4_.onPressFor(btnKeyboardHandler, LONG_BUTTON_PRESS_TIME);
    btn_bank_down_.onPressFor(btnKeyboardSwitchHandler, LONG_BUTTON_PRESS_TIME);
    btn_bank_up_.onPressFor(btnKeyboardSwitchHandler, LONG_BUTTON_PRESS_TIME);

    // btn_bank_down.onPressFor(btnKeyboardHandler, LONG_BUTTON_PRESS_TIME);
    // btn_bank_up_.onPressFor(btnKeyboardHandler, LONG_BUTTON_PRESS_TIME);
}

void SparkButtonHandler::configureTunerButtons() {
    // Toggle Tuner mode
    // Short press: Keyboard/Looper functionality
    btn_preset1_.onPress(doNothing);
    btn_preset2_.onPress(doNothing);
    btn_preset3_.onPress(doNothing);
    btn_bank_down_.onPress(doNothing);
    btn_bank_up_.onPress(doNothing);

    // Long press: Keyboard/Looper functionality
    btn_preset1_.onPressFor(doNothing, LONG_BUTTON_PRESS_TIME);
    btn_preset3_.onPressFor(doNothing, LONG_BUTTON_PRESS_TIME);
    btn_preset4_.onPressFor(doNothing, LONG_BUTTON_PRESS_TIME);
    btn_bank_down_.onPressFor(doNothing, LONG_BUTTON_PRESS_TIME);
    btn_bank_up_.onPressFor(doNothing, LONG_BUTTON_PRESS_TIME);
    btn_bank_down_.onPress(btnSwitchTunerModeHandler);
}

void SparkButtonHandler::doNothing(BfButton *, BfButton::press_pattern_t) {}

void SparkButtonHandler::dispatch(SparkButtonMapping::ButtonCategory category, BfButton *btn,
                                  BfButton::press_pattern_t pattern) {
    if (!eventHandler_) {
        Serial.println("Button event handler not configured; ignoring button press.");
        return;
    }
    if ((category == SparkButtonMapping::KEYBOARD || category == SparkButtonMapping::LOOPER_CONTROL ||
         category == SparkButtonMapping::LOOPER_CONFIG) &&
        pattern != BfButton::SINGLE_PRESS && pattern != BfButton::LONG_PRESS) {
        Serial.println("Unknown button press.");
        return;
    }
    const SparkButtonEvent event = SparkButtonMapping::buttonAction(
        category, static_cast<ButtonGpio>(btn->getID()), pattern == BfButton::LONG_PRESS);
    if (event.type != SparkButtonEvent::NONE) eventHandler_(event);
}

void SparkButtonHandler::btnKeyboardHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::KEYBOARD, btn, pattern);
}

void SparkButtonHandler::btnToggleLoopHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::LOOP_TOGGLE, btn, pattern);
}

void SparkButtonHandler::btnToggleBTModeHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::BLUETOOTH_TOGGLE, btn, pattern);
}

void SparkButtonHandler::btnSwitchTunerModeHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::TUNER_TOGGLE, btn, pattern);
}

void SparkButtonHandler::btnLooperPresetHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::LOOPER_PRESET, btn, pattern);
}

void SparkButtonHandler::btnSpark2LooperHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::LOOPER_CONTROL, btn, pattern);
}

void SparkButtonHandler::btnSpark2LooperConfigHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::LOOPER_CONFIG, btn, pattern);
}

void SparkButtonHandler::btnPresetHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::PRESET, btn, pattern);
}

void SparkButtonHandler::btnBankHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::BANK, btn, pattern);
}

void SparkButtonHandler::btnSwitchModeHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::SUBMODE_TOGGLE, btn, pattern);
}

void SparkButtonHandler::btnDeletePresetHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::PRESET_DELETE, btn, pattern);
}

void SparkButtonHandler::btnResetHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::DEVICE_RESET, btn, pattern);
}

void SparkButtonHandler::btnToggleFXHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::EFFECT, btn, pattern);
}

void SparkButtonHandler::btnKeyboardSwitchHandler(BfButton *btn, BfButton::press_pattern_t pattern) {
    dispatch(SparkButtonMapping::KEYBOARD_SWITCH, btn, pattern);
}

