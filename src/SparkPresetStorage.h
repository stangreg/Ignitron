#ifndef SPARK_PRESET_STORAGE_H
#define SPARK_PRESET_STORAGE_H

#include <string>

class SparkPresetStorage {
public:
    virtual ~SparkPresetStorage() = default;
    virtual bool exists(const std::string &path) = 0;
    virtual bool read(const std::string &path, std::string &contents) = 0;
    virtual bool write(const std::string &path, const std::string &contents) = 0;
    virtual bool remove(const std::string &path) = 0;
};

#endif
