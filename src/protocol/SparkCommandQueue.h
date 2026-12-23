#ifndef SPARK_COMMAND_QUEUE_H
#define SPARK_COMMAND_QUEUE_H

#include "../shared/SparkTypes.h"
#include <deque>

/**
 * @brief Bounded FIFO of outgoing Spark commands and their ACK state.
 *
 * Multi-block commands wait for matching ACKs after each block, including
 * the final block. A failed send clears all queued commands. This class is not
 * synchronized; the session owns it on the application thread.
 */
class SparkCommandQueue {
public:
    static constexpr size_t MAX_COMMANDS = 32;
    static constexpr size_t MAX_BYTES = 16384;
    static constexpr uint32_t ACK_TIMEOUT_MS = 10000;

    /** Reject empty commands or commands exceeding the byte/command limits. */
    bool enqueue(const vector<CmdData> &command) {
        if (command.empty() || commands_.size() >= MAX_COMMANDS) return false;
        size_t bytes = 0;
        for (const auto &block : command) {
            if (block.data.size() > MAX_BYTES - bytes) return false;
            bytes += block.data.size();
        }
        if (bytes > MAX_BYTES - bytes_) return false;
        commands_.push_back(command);
        bytes_ += bytes;
        return true;
    }

    /** Send ready blocks until the queue is empty, waiting for ACK, or fails. */
    template <typename Sender>
    bool pump(uint32_t now, Sender send) {
        while (!waiting_ && !commands_.empty()) {
            const auto &command = commands_.front();
            if (!send(command[nextBlock_])) {
                clear();
                return false;
            }
            ++nextBlock_;
            if (command.size() > 1) {
                waiting_ = true;
                waitingSince_ = now;
            } else {
                removeFront();
            }
        }
        return true;
    }

    /** Accept only an ACK matching the current message and expected block stage. */
    bool acceptAck(const AckData &ack) {
        if (!waiting_ || commands_.empty()) return false;
        const auto &command = commands_.front();
        if (ack.msgNum != command.front().msgNum) return false;
        const bool intermediate = nextBlock_ < command.size();
        if (intermediate ? (ack.cmd != 0x05 || ack.subcmd != 0x01)
                         : (ack.cmd != 0x04 || ack.subcmd != command.front().subcmd)) {
            return false;
        }
        waiting_ = false;
        if (!intermediate) removeFront();
        return true;
    }

    bool timedOut(uint32_t now) const {
        return waiting_ && static_cast<uint32_t>(now - waitingSince_) >= ACK_TIMEOUT_MS;
    }

    bool empty() const { return commands_.empty(); }

    void clear() {
        commands_.clear();
        bytes_ = 0;
        nextBlock_ = 0;
        waiting_ = false;
    }

private:
    void removeFront() {
        for (const auto &block : commands_.front()) bytes_ -= block.data.size();
        commands_.pop_front();
        nextBlock_ = 0;
    }

    std::deque<vector<CmdData>> commands_;
    size_t bytes_ = 0;
    size_t nextBlock_ = 0;
    bool waiting_ = false;
    uint32_t waitingSince_ = 0;
};

#endif
