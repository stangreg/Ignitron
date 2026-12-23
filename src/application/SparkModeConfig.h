#ifndef SPARK_MODE_CONFIG_H
#define SPARK_MODE_CONFIG_H

#include "../Config_Definitions.h"

/** @file
 *  @brief Parsing helpers for persisted operating and Bluetooth modes.
 */

/** @brief Parse persisted mode values without changing output on failure. */
namespace SparkModeConfig {

inline bool parseOperationMode(const string &value, OperationMode &mode) {
    if (value.empty() || value[0] < '1' || value[0] > '3') {
        return false;
    }
    mode = static_cast<OperationMode>(value[0] - '0');
    return true;
}

inline bool parseBTMode(const string &value, BTMode &mode) {
    if (value.empty() || (value[0] != '1' && value[0] != '2')) {
        return false;
    }
    mode = static_cast<BTMode>(value[0] - '0');
    return true;
}

}

#endif
