#ifndef SPARK_LITTLEFS_PRESET_STORAGE_H
#define SPARK_LITTLEFS_PRESET_STORAGE_H

#include "../../application/preset/SparkPresetStorage.h"

/** @brief SparkPresetStorage implementation backed by an already-mounted LittleFS. */
class SparkLittleFsPresetStorage : public SparkPresetStorage {
public:
    bool exists(const std::string &path) override;
    bool read(const std::string &path, std::string &contents) override;
    bool write(const std::string &path, const std::string &contents) override;
    bool remove(const std::string &path) override;
};

#endif
