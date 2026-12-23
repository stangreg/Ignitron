/*
 * SparkButtonHandler.h
 *
 *  Created on: 23.08.2021
 *      Author: stangreg
 */

#ifndef SPARKBUTTONHANDLER_H_
#define SPARKBUTTONHANDLER_H_

#include "../../Config_Definitions.h"
#include "../../shared/SparkTypes.h"
#include "../../input/SparkButtonMapping.h"
#include <BfButton.h> //https://github.com/mickey9801/ButtonFever

using namespace std;

/**
 * @brief Configures ButtonFever callbacks and emits translated button events.
 *
 * The sketch registers an event handler and polls buttons from the main loop.
 * Button bindings depend on the operation mode and submode.
 */
class SparkButtonHandler {
public:
    SparkButtonHandler();
    virtual ~SparkButtonHandler();

    /** Poll ButtonFever and dispatch any detected button events. */
    void readButtons();
    /** Determine the boot mode from buttons held during startup. */
    OperationMode checkBootOperationMode();
    /** Select mode-specific button handlers. */
    static void configureButtons(OperationMode mode, SubMode subMode);
    static void setEventHandler(void (*handler)(const SparkButtonEvent &)) { eventHandler_ = handler; }

private:
    static BfButton btn_preset1_;
    static BfButton btn_preset2_;
    static BfButton btn_preset3_;
    static BfButton btn_preset4_;
    static BfButton btn_bank_up_;
    static BfButton btn_bank_down_;

    static void (*eventHandler_)(const SparkButtonEvent &);
    static void dispatch(SparkButtonMapping::ButtonCategory category, BfButton *btn,
                         BfButton::press_pattern_t pattern);

    // BUTTON Handlers
    static void btnPresetHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnLooperPresetHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnSpark2LooperHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnSpark2LooperConfigHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnBankHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnSwitchModeHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnDeletePresetHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnToggleFXHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnResetHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnKeyboardHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnKeyboardSwitchHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnToggleLoopHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnToggleBTModeHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void btnSwitchTunerModeHandler(BfButton *btn, BfButton::press_pattern_t pattern);
    static void doNothing(BfButton *btn, BfButton::press_pattern_t pattern);

    static void configureLooperButtons();
    static void configureSpark2LooperControlButtons();
    static void configureSpark2LooperConfigButtons();
    static void configureAppButtonsPreset();
    static void configureAppButtonsFX();
    static void configureAmpButtons();
    static void configureKeyboardButtons();
    static void configureTunerButtons();
};

#endif /* SPARKBUTTONHANDLER_H_ */
