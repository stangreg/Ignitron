#ifndef SPARK_INPUT_PORT_H
#define SPARK_INPUT_PORT_H

#include <cstdint>
#include <vector>

/**
 * @brief Handoff for received Spark chunks and disconnect notifications.
 *
 * Implementations used from callbacks and the main loop must synchronize
 * access. An empty received chunk signals a disconnect; overflow must remain
 * observable until cleared so the session can resynchronize.
 */
class SparkInputPort {
public:
    /** Result of attempting to pop input from the port. */
    enum Result { EMPTY, RECEIVED, INPUT_OVERFLOW };
    virtual ~SparkInputPort() = default;
    /** Initialize any synchronization resources; false indicates failure. */
    virtual bool init() = 0;
    virtual void push(const std::vector<uint8_t> &chunk) = 0;
    /** Discard queued input and signal a disconnect to the consumer. */
    virtual void disconnect() = 0;
    /** Pop a chunk, or report an empty queue or latched overflow. */
    virtual Result pop(std::vector<uint8_t> &chunk) = 0;
    virtual void clear() = 0;
    virtual void markOverflow() = 0;
};

#endif
