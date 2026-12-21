#ifndef SPARK_MODE_SETTINGS_H
#define SPARK_MODE_SETTINGS_H

#include "SparkModeConfig.h"
#include "preset/SparkPresetStorage.h"

class SparkModeSettings {
public:
    explicit SparkModeSettings(SparkPresetStorage &storage) : storage_(storage) {}
    void readOperationMode(OperationMode &mode);
    void readBTMode(BTMode &mode);
    bool saveBTMode(BTMode mode);
    bool clearOperationMode();

private:
    SparkPresetStorage &storage_;
    const string sparkModeFileName_ = "/config/SparkMode.config";
    const string btModeFileName_ = "/config/BTMode.config";
};

#endif
