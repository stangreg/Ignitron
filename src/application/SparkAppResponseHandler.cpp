#include "SparkAppResponseHandler.h"

SparkAppResponseHandler::Result SparkAppResponseHandler::handle(
    OperationMode mode, SubMode subMode, byte specialMessageNumber,
    SparkStatus &status, SparkPresetControl &presets, SparkLooperControl &looper, string &message) {
    Result result;
    const MessageType type = status.lastMessageType();
    const byte number = status.lastMessageNum();
    bool printMessage = false;

    if (mode == SPARK_MODE_APP) {
        switch (type) {
        case MSG_TYPE_AMP_NAME:
            result.action = AMP_NAME_RECEIVED;
            printMessage = true;
            break;
        case MSG_TYPE_AMP_SERIAL:
            result.action = AMP_SERIAL_RECEIVED;
            printMessage = true;
            break;
        case MSG_TYPE_HWCHECKSUM:
            presets.validateChecksums(status.hwChecksums());
            if (presets.readLastPresetFromFile(result.presetNumber))
                result.action = RESTORE_PRESET;
            else
                result.action = REQUEST_CURRENT_PRESET;
            printMessage = true;
            break;
        case MSG_TYPE_HWPRESET: {
            const int presetNumber = status.currentPresetNumber();
            const int maximum = presets.numberOfHWBanks() * PRESETS_PER_BANK;
            if (number != specialMessageNumber && presetNumber >= 1 && presetNumber <= maximum &&
                presets.updateFromSparkResponseHWPreset(presetNumber))
                result.action = REQUEST_CURRENT_PRESET;
            status.resetPresetNumberUpdateFlag();
            printMessage = true;
            break;
        }
        case MSG_TYPE_PRESET:
            presets.updateFromSparkResponsePreset(number == specialMessageNumber);
            printMessage = number != specialMessageNumber;
#if defined(DEBUG_VERBOSE_PRESET_DATA)
            printMessage = true;
#endif
            break;
        case MSG_TYPE_FX_ONOFF:
            presets.toggleFX(status.currentEffect());
            printMessage = true;
            break;
        case MSG_TYPE_AMPSTATUS:
            Serial.printf("Battery level = %d\n", status.ampBatteryLevel());
            break;
        case MSG_TYPE_LOOPER_STATUS:
            looper.applyLoopCount(status.numberOfLoops());
            printMessage = true;
            break;
        case MSG_TYPE_LOOPER_COMMAND:
            looper.applyCommand(status.lastLooperCommand());
            Serial.println(looper.getLooperStatus().c_str());
            break;
        case MSG_TYPE_TUNER_OUTPUT:
            if (subMode != SUB_MODE_TUNER) result.action = DISABLE_TUNER;
            break;
        case MSG_TYPE_TUNER_ON:
            Serial.println("Tuner on received.");
            result.action = ENABLE_TUNER_MODE;
            break;
        case MSG_TYPE_TUNER_OFF:
            Serial.println("Tuner off received.");
            result.action = DISABLE_TUNER_MODE;
            break;
        case MSG_TYPE_LOOPER_SETTING:
        case MSG_TYPE_TAP_TEMPO:
        case MSG_TYPE_INPUT_VOLUME:
        case MSG_TYPE_PRESET_INFO:
        case MSG_TYPE_FX_PARAM:
            printMessage = true;
            break;
            default:
            break;
        }
        if (!message.empty() && printMessage) {
            Serial.println("Message processed:");
            Serial.println(message.c_str());
        }
    } else if (mode == SPARK_MODE_AMP && type == MSG_TYPE_PRESET) {
        presets.updateFromSparkResponseAmpPreset(&message[0]);
        status.resetPresetUpdateFlag();
        status.resetPresetNumberUpdateFlag();
    }
    return result;
}

SparkAppResponseHandler::AckResult SparkAppResponseHandler::handleAck(
    const AckData &ack, bool matched, bool presetMatched, SparkPresetControl &presets) {
    AckResult result;
    if (ack.cmd == 0x05) {
        result.pump = matched && ack.subcmd == 0x01;
    } else if (ack.cmd == 0x04) {
        result.pump = matched;
        if (ack.subcmd == 0x01) {
            result.confirmPreset = matched && presetMatched && presets.presetChangePending();
        } else if (ack.subcmd == 0x38 && presetMatched) {
            result.requestCurrentPreset = presets.updateFromSparkResponseACK();
            result.savePreset = true;
        } else if (ack.subcmd == 0x15) {
            presets.updateActiveWithPendingPreset();
            Serial.println("OK");
        } else if (ack.subcmd == 0x75) {
            result.checkLooper = true;
        }
    }
    return result;
}
