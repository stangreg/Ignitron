#ifndef SPARK_MODE_SETTINGS_H
#define SPARK_MODE_SETTINGS_H

#include "SparkModeConfig.h"
#include "preset/SparkPresetStorage.h"

/** @brief Loads and persists operating/Bluetooth mode settings via storage. */
class SparkModeSettings {
public:
    explicit SparkModeSettings(SparkPresetStorage &storage) : storage_(storage) {}
    /** Apply a valid stored mode; retain the supplied boot mode otherwise. */
    void readOperationMode(OperationMode &mode);
    /** Load the stored Bluetooth mode, defaulting to BLE on missing/invalid data. */
    void readBTMode(BTMode &mode);
    /** Persist AMP operation mode and the selected server transport. */
    bool saveBTMode(BTMode mode);
    /** Remove the stored operation mode, if present. */
    bool clearOperationMode();

private:
    SparkPresetStorage &storage_;
    const string sparkModeFileName_ = "/config/SparkMode.config";
    const string btModeFileName_ = "/config/BTMode.config";
};

#endif
