#include "SparkModeSettings.h"

void SparkModeSettings::readOperationMode(OperationMode &mode) {
    OperationMode storedMode;
    Serial.println("Reading opmode file.");
    if (!storage_.exists(sparkModeFileName_)) {
        Serial.println("Spark mode config file does not exist.");
        return;
    }
    string line;
    if (!storage_.read(sparkModeFileName_, line)) {
        Serial.println("Error reading Spark mode file.");
        return;
    }
    Serial.printf("OPMode: %s\n", line.c_str());
    if (SparkModeConfig::parseOperationMode(line, storedMode)) {
        mode = storedMode;
        Serial.printf("Reading operation mode from file: %d\n", storedMode);
    } else if (line.empty() || line[0] != '0') {
        Serial.println("Invalid operation mode in config; retaining boot mode.");
    }
}

void SparkModeSettings::readBTMode(BTMode &mode) {
    string line;
    if (!storage_.read(btModeFileName_, line)) {
        Serial.println("Bluetooth mode config not found; using BLE.");
        mode = BT_MODE_BLE;
        return;
    }
    Serial.printf("BTMode: %s\n", line.c_str());
    if (!SparkModeConfig::parseBTMode(line, mode)) {
        Serial.println("Invalid Bluetooth mode in config; using BLE.");
        mode = BT_MODE_BLE;
    }
}

bool SparkModeSettings::saveBTMode(BTMode mode) {
    return storage_.write(sparkModeFileName_, to_string(SPARK_MODE_AMP)) &&
           storage_.write(btModeFileName_, to_string(mode));
}

bool SparkModeSettings::clearOperationMode() {
    return !storage_.exists(sparkModeFileName_) || storage_.remove(sparkModeFileName_);
}
