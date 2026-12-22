#include "SparkAmpResponder.h"

static_assert(MSG_REQ_PRESET2 == MSG_REQ_PRESET1 + 1 &&
              MSG_REQ_PRESET3 == MSG_REQ_PRESET1 + 2 &&
              MSG_REQ_PRESET4 == MSG_REQ_PRESET1 + 3,
              "Preset request types must be consecutive");

bool SparkAmpResponder::build(MessageType type, byte sequence, const ByteVector &checksums,
                              SparkPresetControl &presets, SparkMessage &message, vector<CmdData> &response) {
    Preset preset;
    switch (type) {
    case MSG_REQ_SERIAL:
        DEBUG_PRINTLN("Found request for serial number");
        response = message.sendSerialNumber(sequence);
        break;
    case MSG_REQ_FW_VER:
        DEBUG_PRINTLN("Found request for firmware version");
        response = message.sendFirmwareVersion(sequence);
        break;
    case MSG_REQ_PRESET_CHK:
        DEBUG_PRINTLN("Found request for hw checksum");
        response = message.sendHWChecksums(sequence, checksums);
        break;
    case MSG_REQ_CURR_PRESET_NUM:
        DEBUG_PRINTLN("Found request for hw preset number");
        response = message.sendHWPresetNumber(sequence);
        break;
    case MSG_REQ_CURR_PRESET:
        DEBUG_PRINTLN("Found request for current preset");
        preset = presets.activePreset();
        if (preset.isEmpty)
            preset = presets.getAmpCompatiblePreset(presets.activeBank(), presets.activePresetNum());
        if (preset.isEmpty || preset.pedals.size() != Preset::numberOfPedals) {
            Serial.println("Cannot send current AMP preset: no valid preset is available.");
            return false;
        }
        preset.presetNumber = 127;
        response = message.changePreset(preset, DIR_FROM_SPARK, sequence);
        break;
    case MSG_REQ_PRESET1:
    case MSG_REQ_PRESET2:
    case MSG_REQ_PRESET3:
    case MSG_REQ_PRESET4: {
        const int number = static_cast<int>(type) - static_cast<int>(MSG_REQ_PRESET1);
        preset = presets.getAmpCompatiblePreset(1, number + 1);
        if (preset.isEmpty || preset.pedals.size() != Preset::numberOfPedals) {
            Serial.println("Cannot send AMP preset: no valid preset is available.");
            return false;
        }
        preset.presetNumber = number;
        response = message.changePreset(preset, DIR_FROM_SPARK, sequence);
        break;
    }
    case MSG_REQ_AMP_STATUS:
        DEBUG_PRINTLN("Found request for amp status");
        response = message.sendAmpStatus(sequence);
        break;
    case MSG_REQ_72:
        DEBUG_PRINTLN("Found request for 02 72");
        response = message.sendResponse72(sequence);
        break;
    default:
        DEBUG_PRINTF("Found invalid request: %d \n", type);
        return false;
    }
    return true;
}
