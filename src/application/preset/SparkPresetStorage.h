#ifndef SPARK_PRESET_STORAGE_H
#define SPARK_PRESET_STORAGE_H

#include <string>

/**
 * @brief File operations used by preset and mode persistence.
 *
 * Paths and their interpretation belong to the implementation. Operations
 * return false on failure; callers must not treat a failed write as durable.
 */
class SparkPresetStorage {
public:
    virtual ~SparkPresetStorage() = default;
    virtual bool exists(const std::string &path) = 0;
    /** Read the complete file into contents on success. */
    virtual bool read(const std::string &path, std::string &contents) = 0;
    /** Replace the file with the supplied contents. */
    virtual bool write(const std::string &path, const std::string &contents) = 0;
    virtual bool remove(const std::string &path) = 0;
};

#endif
