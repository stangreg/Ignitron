#ifndef SPARKCURRENTSTATUS_H
#define SPARKCURRENTSTATUS_H

#include "../shared/SparkTypes.h"
#include "../protocol/SparkMessageType.h"

class SparkProtocolEvent;

/** @brief Holds application-visible state accumulated from protocol events. */
class SparkStatus {
public:
    SparkStatus();
    ~SparkStatus();

    SparkStatus(const SparkStatus &) = delete; // Disable copy constructor
    SparkStatus &operator=(const SparkStatus &) = delete;

    /** Apply fields present in the event and set corresponding update flags. */
    void apply(SparkProtocolEvent &event);

    // Preset related methods to make information public
    const Preset &currentPreset() const { return currentPreset_; }

    const int currentPresetNumber() const { return currentPresetNumber_; }
    int &currentPresetNumber() { return currentPresetNumber_; }

    const boolean isPresetNumberUpdated() const { return isPresetNumberUpdated_; }
    boolean &isPresetNumberUpdated() { return isPresetNumberUpdated_; }

    const boolean isPresetUpdated() const { return isPresetUpdated_; }
    boolean &isPresetUpdated() { return isPresetUpdated_; }

    const boolean isLooperSettingUpdated() const { return isLooperSettingUpdated_; }
    boolean &isLooperSettingUpdated() { return isLooperSettingUpdated_; }

    const LooperSetting &currentLooperSetting() const { return looperSetting_; }
    LooperSetting &currentLooperSetting() { return looperSetting_; }

    const Pedal &currentEffect() const { return currentEffect_; }
    Pedal &currentEffect() { return currentEffect_; }

    const boolean isEffectUpdated() const { return isEffectUpdated_; }
    boolean &isEffectUpdated() { return isEffectUpdated_; }

    const byte lastLooperCommand() const { return lastLooperCommand_; }
    byte &lastLooperCommand() { return lastLooperCommand_; }

    const int numberOfLoops() const { return numberOfLoops_; }
    int &numberOfLoops() { return numberOfLoops_; }

    const MessageType lastMessageType() const { return lastMessageType_; }
    MessageType &lastMessageType() { return lastMessageType_; }

    const byte lastMessageNum() const { return lastMessageNum_; }
    byte &lastMessageNum() { return lastMessageNum_; }

    const string &ampName() const { return ampName_; }

    const string &ampSerialNumber() const { return ampSerialNumber_; }

    const int ampBatteryLevel() const { return ampBatteryLevel_; }
    int &ampBatteryLevel() { return ampBatteryLevel_; }

    const bool isAmpBatteryPowered() const { return isAmpBatteryPowered_; }
    bool &isAmpBatteryPowered() { return isAmpBatteryPowered_; }

    const int ampBatteryChargingStatus() const { return ampBatteryChargingStatus_; }
    int &ampBatteryChargingStatus() { return ampBatteryChargingStatus_; }

    const float inputVolume() const { return inputVolume_; }
    float &inputVolume() { return inputVolume_; }

    const bool isVolumeChanged() const { return isVolumeChanged_; }
    bool &isVolumeChanged() { return isVolumeChanged_; }

    const float measure() const { return measure_; }
    float &measure() { return measure_; }

    const string noteString() const {
        if (note_ == 0x0e)
            return " ";
        return notes[note_ % 12];
    }

    byte &note() { return note_; }

    const float noteOffset() const { return noteOffset_; }
    float &noteOffset() { return noteOffset_; }

    const vector<byte> &hwChecksums() const { return hwChecksums_; }

    const int noteOffsetCents() const { return (noteOffset_ * 100) - 50; }

    void resetPresetNumberUpdateFlag();
    void resetPresetUpdateFlag();
    void resetLooperSettingUpdateFlag();
    void resetLastMessageType();
    void resetVolumeUpdateFlag();

    void resetStatus();

private:
    LooperSetting looperSetting_;
    boolean isLooperSettingUpdated_ = false;

    byte lastLooperCommand_ = 0;
    int numberOfLoops_ = 0;

    string ampName_ = "";
    float measure_ = 0;

    byte note_ = 0;
    float noteOffset_ = 0;
    string notes[12] = {"C ", "C#", "D ", "D#", "E ", "F ", "F#", "G ", "G#", "A ", "A#", "B "};

    // In case a preset was received from Spark, it is saved here. Can then be read by main program
    Preset currentPreset_;
    Pedal currentEffect_;
    // Preset number. Can be retrieved by main program in case it has been updated by Spark Amp.
    int currentPresetNumber_ = 0;
    // Flags to indicate that either preset or presetNumber have been updated
    boolean isPresetUpdated_ = false;
    boolean isPresetNumberUpdated_ = false;
    boolean isEffectUpdated_ = false;

    MessageType lastMessageType_ = MSG_TYPE_NONE;
    byte lastMessageNum_ = 0x00;
    byte lastRequestedPreset = 0x00;

    int ampBatteryLevel_ = 0;
    bool isAmpBatteryPowered_ = false;
    int ampBatteryChargingStatus_ = BATTERY_CHARGING_STATUS_DISCHARGING;

    vector<byte> hwChecksums_ = {};
    string ampSerialNumber_ = "";

    float inputVolume_ = 0.0;
    bool isVolumeChanged_ = false;
};

#endif