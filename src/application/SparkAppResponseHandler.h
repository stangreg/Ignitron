#ifndef SPARK_APP_RESPONSE_HANDLER_H
#define SPARK_APP_RESPONSE_HANDLER_H

#include "SparkLooperControl.h"
#include "SparkStatus.h"
#include "preset/SparkPresetControl.h"

class SparkAppResponseHandler {
public:
    enum Action {
        NONE, AMP_NAME_RECEIVED, AMP_SERIAL_RECEIVED, RESTORE_PRESET,
        REQUEST_CURRENT_PRESET, DISABLE_TUNER, ENABLE_TUNER_MODE, DISABLE_TUNER_MODE
    };
    struct Result {
        Action action = NONE;
        int presetNumber = 0;
    };
    struct AckResult {
        bool pump = false;
        bool confirmPreset = false;
        bool requestCurrentPreset = false;
        bool savePreset = false;
        bool checkLooper = false;
    };

    static Result handle(OperationMode mode, SubMode subMode, byte specialMessageNumber,
                         SparkStatus &status, SparkPresetControl &presets,
                         SparkLooperControl &looper, string &message);
    static AckResult handleAck(const AckData &ack, bool matched, bool presetMatched,
                               SparkPresetControl &presets);
};

#endif
