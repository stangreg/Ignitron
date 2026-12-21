#include "SparkPresetJson.h"

#include <cstdlib>

Preset SparkPresetJson::decode(JsonDocument jsonPreset, const string &jsonString) {
    Preset resultPreset;

    resultPreset.presetNumber = jsonPreset["PresetNumber"].as<int>();
    resultPreset.uuid = jsonPreset["UUID"].as<string>();
    resultPreset.name = jsonPreset["Name"].as<string>();
    resultPreset.version = jsonPreset["Version"].as<string>();
    resultPreset.description = jsonPreset["Description"].as<string>();
    resultPreset.icon = jsonPreset["Icon"].as<string>();
    resultPreset.bpm = jsonPreset["BPM"].as<float>();

    JsonArray pedalArray = jsonPreset["Pedals"];
    for (JsonObject currentJsonPedal : pedalArray) {
        Pedal currentPedal;
        currentPedal.name = currentJsonPedal["Name"].as<string>();
        currentPedal.isOn = currentJsonPedal["IsOn"].as<bool>();

        JsonArray pedalParamArray = currentJsonPedal["Parameters"];
        int i = 0;
        for (float currentJsonPedalParam : pedalParamArray) {
            Parameter currentParam;
            currentParam.number = i;
            currentParam.special = 0x91;
            currentParam.value = currentJsonPedalParam;
            currentPedal.parameters.push_back(currentParam);
            i++;
        }
        resultPreset.pedals.push_back(currentPedal);
    }

    string presetChecksum = jsonPreset["Checksum"].as<string>();
    if (presetChecksum == "null") {
        Serial.println("Checksum not found, trying legacy format.");
        presetChecksum = jsonPreset["Filler"].as<string>();
    }
    if (presetChecksum == "null") {
        return {};
    }
    char *end = nullptr;
    const unsigned long checksum = std::strtoul(presetChecksum.c_str(), &end, 16);
    if (presetChecksum.empty() || end == presetChecksum.c_str() || *end != '\0' || checksum > 0xFF) {
        Serial.println("Invalid preset checksum.");
        return {};
    }
    resultPreset.checksum = static_cast<byte>(checksum);
    resultPreset.isEmpty = false;
    resultPreset.json = jsonString;
    return resultPreset;
}
