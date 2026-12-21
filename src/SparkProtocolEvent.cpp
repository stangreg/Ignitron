#include "SparkProtocolEvent.h"
#include <utility>

void SparkProtocolEvent::clear() {
    fields_ = 0;
    type_ = MSG_TYPE_NONE;
    acknowledgments_.clear();
    preset_ = Preset{};
}

void SparkProtocolEvent::applyTo(SparkStatus &status) {
    if (fields_ & MESSAGE_NUMBER) status.lastMessageNum() = number_;
    if (type_ != MSG_TYPE_NONE) status.lastMessageType() = type_;
    if (fields_ & PRESET) {
        status.currentPreset() = std::move(preset_);
        status.isPresetUpdated() = true;
    }
    if (fields_ & HARDWARE_PRESET) {
        if (status.currentPresetNumber() != hardwarePreset_ || (fields_ & HARDWARE_PRESET_CHANGED)) {
            status.isPresetNumberUpdated() = true;
        }
        status.currentPresetNumber() = hardwarePreset_;
    }
    if (fields_ & EFFECT) {
        status.currentEffect().name = std::move(effect_.name);
        status.currentEffect().isOn = effect_.isOn;
        status.isEffectUpdated() = true;
    }
    if (fields_ & CHECKSUMS) status.hwChecksums() = std::move(checksums_);
    if (fields_ & LOOPER_SETTINGS) {
        LooperSetting &setting = status.currentLooperSetting();
        setting.bpm = looperSetting_.bpm;
        setting.countStr = std::move(looperSetting_.countStr);
        setting.count = looperSetting_.count;
        setting.bars = looperSetting_.bars;
        setting.freeIndicator = looperSetting_.freeIndicator;
        setting.click = looperSetting_.click;
        setting.unknownOnOff = looperSetting_.unknownOnOff;
        setting.maxDuration = looperSetting_.maxDuration;
        setting.json = std::move(looperSetting_.json);
        setting.text = std::move(looperSetting_.text);
        setting.raw = std::move(looperSetting_.raw);
        status.isLooperSettingUpdated() = true;
    }
    if (fields_ & LOOPER_COMMAND) status.lastLooperCommand() = looperCommand_;
    if (fields_ & LOOP_COUNT) status.numberOfLoops() = loopCount_;
    if (fields_ & MEASURE) status.measure() = measure_;
    if (fields_ & TUNER) {
        status.note() = note_;
        status.noteOffset() = noteOffset_;
    }
    if (fields_ & AMP_STATUS) {
        status.isAmpBatteryPowered() = batteryPowered_;
        status.ampBatteryLevel() = batteryLevel_;
        status.ampBatteryChargingStatus() = chargingStatus_;
    }
    if (fields_ & AMP_NAME) status.ampName() = std::move(ampName_);
    if (fields_ & AMP_SERIAL) status.ampSerialNumber() = std::move(ampSerial_);
    if (fields_ & INPUT_VOLUME) {
        status.inputVolume() = inputVolume_;
        status.isVolumeChanged() = true;
    }
    fields_ = 0;
    type_ = MSG_TYPE_NONE;
}
