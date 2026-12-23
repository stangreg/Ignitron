#ifndef SPARK_PROTOCOL_EVENT_H
#define SPARK_PROTOCOL_EVENT_H

#include "../shared/SparkTypes.h"
#include "SparkMessageType.h"
#include <cstdint>

class SparkStreamReader;

/**
 * @brief Decoded protocol event and the fields supplied by SparkStreamReader.
 *
 * SparkStatus applies the populated fields; the reader reuses the event for
 * subsequent messages.
 */
class SparkProtocolEvent {
public:
    MessageType type() const { return type_; }
    byte number() const { return number_; }

private:
    friend class SparkStreamReader;
    friend class SparkStatus;

    enum Field : uint32_t {
        PRESET = 1U << 0,
        HARDWARE_PRESET = 1U << 1,
        HARDWARE_PRESET_CHANGED = 1U << 2,
        EFFECT = 1U << 3,
        CHECKSUMS = 1U << 4,
        LOOPER_SETTINGS = 1U << 5,
        LOOPER_COMMAND = 1U << 6,
        LOOP_COUNT = 1U << 7,
        MEASURE = 1U << 8,
        TUNER = 1U << 9,
        AMP_STATUS = 1U << 10,
        AMP_NAME = 1U << 11,
        AMP_SERIAL = 1U << 12,
        INPUT_VOLUME = 1U << 13,
        MESSAGE_NUMBER = 1U << 14
    };

    void clear();
    uint32_t fields_ = 0;
    MessageType type_ = MSG_TYPE_NONE;
    byte number_ = 0;
    Preset preset_;
    Pedal effect_;
    LooperSetting looperSetting_;
    vector<byte> checksums_;
    vector<AckData> acknowledgments_;
    string ampName_;
    string ampSerial_;
    int hardwarePreset_ = 0;
    byte looperCommand_ = 0;
    int loopCount_ = 0;
    float measure_ = 0;
    byte note_ = 0;
    float noteOffset_ = 0;
    bool batteryPowered_ = false;
    int batteryLevel_ = 0;
    int chargingStatus_ = BATTERY_CHARGING_STATUS_DISCHARGING;
    float inputVolume_ = 0;
};

#endif
