#ifndef SPARK_PROTOCOL_LIMITS_H
#define SPARK_PROTOCOL_LIMITS_H

#include <cstddef>

/** @file
 *  @brief Shared bounds for buffered incoming Spark data.
 */

/** @brief Limits used by the input queue and Classic frame handling. */
namespace SparkProtocolLimits {
constexpr size_t MAX_BUFFERED_BYTES = 16384;
constexpr size_t MAX_BUFFERED_CHUNKS = 256;
}

#endif
