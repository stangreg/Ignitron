#ifndef SPARK_BUTTON_MAPPING_H
#define SPARK_BUTTON_MAPPING_H

#include "../application/SparkButtonEvent.h"
#include "../platform/esp32/SparkGpioMapping.h"

/** @file
 *  @brief Translate configured button presses into application events.
 */

/** @brief Maps button categories and GPIOs to mode-specific actions. */
namespace SparkButtonMapping {

enum ButtonCategory {
    KEYBOARD, LOOP_TOGGLE, BLUETOOTH_TOGGLE, TUNER_TOGGLE, LOOPER_PRESET,
    LOOPER_CONTROL, LOOPER_CONFIG, PRESET, BANK, SUBMODE_TOGGLE,
    PRESET_DELETE, DEVICE_RESET, EFFECT, KEYBOARD_SWITCH
};

/** Return the looper action for a control/configuration button press. */
inline SparkButtonEvent::LooperAction looperButton(ButtonGpio button, bool longPress, bool config) {
    using Event = SparkButtonEvent;
    if (config) {
        if (longPress) return Event::RESET_SETTINGS;
        switch (button) {
        case BUTTON_PRESET1_GPIO: return Event::CHANGE_BARS;
        case BUTTON_PRESET2_GPIO: return Event::TOGGLE_COUNT;
        case BUTTON_PRESET3_GPIO: return Event::TOGGLE_CLICK;
        case BUTTON_BANK_DOWN_GPIO: return Event::TAP_TEMPO;
        default: return Event::NO_LOOPER_ACTION;
        }
    }
    if (longPress) return button == BUTTON_PRESET3_GPIO ? Event::DELETE_RECORDING : Event::NO_LOOPER_ACTION;
    switch (button) {
    case BUTTON_PRESET1_GPIO: return Event::RECORD_DUB;
    case BUTTON_PRESET2_GPIO: return Event::PLAY_STOP;
    case BUTTON_PRESET3_GPIO: return Event::UNDO_REDO;
    case BUTTON_PRESET4_GPIO: return Event::RECORD_STATUS;
    case BUTTON_BANK_DOWN_GPIO: return Event::TAP_TEMPO;
    case BUTTON_BANK_UP_GPIO: return Event::LOOPER_STATUS;
    default: return Event::NO_LOOPER_ACTION;
    }
}

/** Translate a press; unsupported combinations produce a NONE event. */
inline SparkButtonEvent buttonAction(ButtonCategory category, ButtonGpio button, bool longPress) {
    using Event = SparkButtonEvent;
    switch (category) {
    case KEYBOARD: return {Event::KEYBOARD_KEY, SparkGpioMapping::getButtonNumber(button), longPress};
    case LOOP_TOGGLE: return {Event::TOGGLE_LOOP, 0, longPress};
    case BLUETOOTH_TOGGLE: return {Event::TOGGLE_BLUETOOTH, 0, longPress};
    case TUNER_TOGGLE: return {Event::TOGGLE_TUNER, 0, longPress};
    case LOOPER_PRESET:
        if (button == BUTTON_BANK_DOWN_GPIO) return {Event::PREVIOUS_LOOPER_PRESET, 0, longPress};
        if (button == BUTTON_BANK_UP_GPIO) return {Event::NEXT_LOOPER_PRESET, 0, longPress};
        break;
    case LOOPER_CONTROL:
    case LOOPER_CONFIG: {
        const Event::LooperAction action = looperButton(button, longPress, category == LOOPER_CONFIG);
        if (action != Event::NO_LOOPER_ACTION) return {Event::LOOPER_ACTION, action, longPress};
        break;
    }
    case PRESET: return {Event::SELECT_PRESET, SparkGpioMapping::getButtonNumber(button), longPress};
    case BANK:
        if (button == BUTTON_BANK_DOWN_GPIO) return {Event::PREVIOUS_BANK, 0, longPress};
        if (button == BUTTON_BANK_UP_GPIO) return {Event::NEXT_BANK, 0, longPress};
        break;
    case SUBMODE_TOGGLE: return {Event::TOGGLE_SUBMODE, 0, longPress};
    case PRESET_DELETE: return {Event::DELETE_PRESET, 0, longPress};
    case DEVICE_RESET: return {Event::RESET_DEVICE, 0, longPress};
    case EFFECT: return {Event::TOGGLE_EFFECT, SparkGpioMapping::getFXIndexFromBtnGpio(button), longPress};
    case KEYBOARD_SWITCH:
        if (button == BUTTON_BANK_DOWN_GPIO) return {Event::PREVIOUS_KEYBOARD, 0, longPress};
        if (button == BUTTON_BANK_UP_GPIO) return {Event::NEXT_KEYBOARD, 0, longPress};
        break;
    }
    return {Event::NONE, 0, longPress};
}

}

#endif
