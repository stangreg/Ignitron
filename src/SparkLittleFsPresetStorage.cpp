#include "SparkLittleFsPresetStorage.h"

#include <Arduino.h>
#include <LittleFS.h>

bool SparkLittleFsPresetStorage::exists(const std::string &path) {
    return LittleFS.exists(path.c_str());
}

bool SparkLittleFsPresetStorage::read(const std::string &path, std::string &contents) {
    File file = LittleFS.open(path.c_str(), FILE_READ);
    if (!file) {
        return false;
    }
    contents.clear();
    contents.reserve(file.size());
    while (file.available()) {
        contents += static_cast<char>(file.read());
    }
    file.close();
    return true;
}

bool SparkLittleFsPresetStorage::write(const std::string &path, const std::string &contents) {
    File file = LittleFS.open(path.c_str(), FILE_WRITE);
    if (!file) {
        Serial.printf("Failed to open %s for writing\n", path.c_str());
        return false;
    }
    const size_t written = file.write(reinterpret_cast<const uint8_t *>(contents.data()), contents.size());
    file.close();
    if (written != contents.size()) {
        Serial.printf("Failed to write all data to %s\n", path.c_str());
        return false;
    }
    return true;
}

bool SparkLittleFsPresetStorage::remove(const std::string &path) {
    if (!LittleFS.remove(path.c_str())) {
        Serial.printf("Failed to remove %s\n", path.c_str());
        return false;
    }
    return true;
}
