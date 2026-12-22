#include "SparkStatus.h"
#include "../protocol/SparkProtocolEvent.h"
#include <utility>

void SparkStatus::apply(SparkProtocolEvent &event) {
    using Event = SparkProtocolEvent;
    if (event.fields_ & Event::MESSAGE_NUMBER) lastMessageNum() = event.number_;
    if (event.type_ != MSG_TYPE_NONE) lastMessageType() = event.type_;
    if (event.fields_ & Event::PRESET) {
        currentPreset_ = std::move(event.preset_);
        isPresetUpdated() = true;
    }
    if (event.fields_ & Event::HARDWARE_PRESET) {
        if (currentPresetNumber() != event.hardwarePreset_ || (event.fields_ & Event::HARDWARE_PRESET_CHANGED)) {
            isPresetNumberUpdated() = true;
        }
        currentPresetNumber() = event.hardwarePreset_;
    }
    if (event.fields_ & Event::EFFECT) {
        currentEffect().name = std::move(event.effect_.name);
        currentEffect().isOn = event.effect_.isOn;
        isEffectUpdated() = true;
    }
    if (event.fields_ & Event::CHECKSUMS) hwChecksums_ = std::move(event.checksums_);
    if (event.fields_ & Event::LOOPER_SETTINGS) {
        LooperSetting &setting = currentLooperSetting();
        setting.bpm = event.looperSetting_.bpm;
        setting.countStr = std::move(event.looperSetting_.countStr);
        setting.count = event.looperSetting_.count;
        setting.bars = event.looperSetting_.bars;
        setting.freeIndicator = event.looperSetting_.freeIndicator;
        setting.click = event.looperSetting_.click;
        setting.unknownOnOff = event.looperSetting_.unknownOnOff;
        setting.maxDuration = event.looperSetting_.maxDuration;
        setting.json = std::move(event.looperSetting_.json);
        setting.text = std::move(event.looperSetting_.text);
        setting.raw = std::move(event.looperSetting_.raw);
        isLooperSettingUpdated() = true;
    }
    if (event.fields_ & Event::LOOPER_COMMAND) lastLooperCommand() = event.looperCommand_;
    if (event.fields_ & Event::LOOP_COUNT) numberOfLoops() = event.loopCount_;
    if (event.fields_ & Event::MEASURE) measure() = event.measure_;
    if (event.fields_ & Event::TUNER) {
        note() = event.note_;
        noteOffset() = event.noteOffset_;
    }
    if (event.fields_ & Event::AMP_STATUS) {
        isAmpBatteryPowered() = event.batteryPowered_;
        ampBatteryLevel() = event.batteryLevel_;
        ampBatteryChargingStatus() = event.chargingStatus_;
    }
    if (event.fields_ & Event::AMP_NAME) ampName_ = std::move(event.ampName_);
    if (event.fields_ & Event::AMP_SERIAL) ampSerialNumber_ = std::move(event.ampSerial_);
    if (event.fields_ & Event::INPUT_VOLUME) {
        inputVolume() = event.inputVolume_;
        isVolumeChanged() = true;
    }
    event.fields_ = 0;
    event.type_ = MSG_TYPE_NONE;
}

SparkStatus::SparkStatus() {
}

SparkStatus::~SparkStatus() {
}

void SparkStatus::resetPresetNumberUpdateFlag() {
    isPresetNumberUpdated_ = false;
}

void SparkStatus::resetPresetUpdateFlag() {
    isPresetUpdated_ = false;
}

void SparkStatus::resetLooperSettingUpdateFlag() {
    isLooperSettingUpdated_ = false;
}

void SparkStatus::resetLastMessageType() {
    lastMessageType_ = MSG_TYPE_NONE;
}

void SparkStatus::resetVolumeUpdateFlag() {
    isVolumeChanged_ = false;
}

void SparkStatus::resetStatus() {
    isLooperSettingUpdated_ = false;

    lastLooperCommand_ = 0;

    ampName_ = "";
    ampSerialNumber_ = "";
    currentPreset_ = {};
    // Preset number. Can be retrieved by main program in case it has been updated by Spark Amp.
    currentPresetNumber_ = 0;
    // Flags to indicate that either preset or presetNumber have been updated
    isPresetUpdated_ = false;
    isPresetNumberUpdated_ = false;
    isEffectUpdated_ = false;

    lastMessageType_ = MSG_TYPE_NONE;
    lastMessageNum_ = 0x00;
    lastRequestedPreset = 0x00;

    ampBatteryLevel_ = 0;
    isAmpBatteryPowered_ = false;
    ampBatteryChargingStatus_ = BATTERY_CHARGING_STATUS_DISCHARGING;

    hwChecksums_.clear();
}
