#ifndef SPARK_INPUT_QUEUE_H
#define SPARK_INPUT_QUEUE_H

#include "SparkProtocolLimits.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

/**
 * @brief Bounded FIFO of incoming chunks with a latched overflow flag.
 *
 * Overflow prevents further pops and pushes until clear(). Synchronization is
 * the responsibility of the owner, such as SparkFreeRtosInput.
 */
class SparkInputQueue {
public:
    static constexpr size_t MAX_BYTES = SparkProtocolLimits::MAX_BUFFERED_BYTES;
    static constexpr size_t MAX_CHUNKS = SparkProtocolLimits::MAX_BUFFERED_CHUNKS;

    /** Enqueue a chunk or latch overflow if either bound would be exceeded. */
    bool push(const std::vector<uint8_t> &chunk) {
        if (overflowed_ || chunk.size() > MAX_BYTES - bytes_ ||
            chunks_.size() >= MAX_CHUNKS) {
            overflowed_ = true;
            return false;
        }
        bytes_ += chunk.size();
        chunks_.push_back(chunk);
        return true;
    }

    /** Move the next chunk to the caller; return false when empty or overflowed. */
    bool pop(std::vector<uint8_t> &chunk) {
        if (overflowed_ || chunks_.empty()) {
            return false;
        }
        bytes_ -= chunks_.front().size();
        chunk = std::move(chunks_.front());
        chunks_.pop_front();
        return true;
    }

    bool overflowed() const { return overflowed_; }

    void clear() {
        chunks_.clear();
        bytes_ = 0;
        overflowed_ = false;
    }

    void markOverflow() { overflowed_ = true; }

private:
    std::deque<std::vector<uint8_t>> chunks_;
    size_t bytes_ = 0;
    bool overflowed_ = false;
};

#endif
