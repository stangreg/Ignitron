#ifndef SPARK_PRESET_JSON_H
#define SPARK_PRESET_JSON_H

#include "../../shared/SparkTypes.h"
#include <ArduinoJson.h>

class SparkPresetJson {
public:
    static Preset decode(JsonDocument jsonPreset, const string &jsonString);
};

#endif
