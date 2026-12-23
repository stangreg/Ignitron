#ifndef SPARK_SESSION_H
#define SPARK_SESSION_H

#include "SparkCommandQueue.h"
#include "SparkMessage.h"
#include "SparkStreamReader.h"

/**
 * @brief Owns protocol reader, message builder, command queue and sequencing.
 *
 * The caller services the session from one execution context. Transport I/O
 * is supplied by SparkCommunication rather than performed here.
 */
class SparkSession {
public:
    /** Parsing outcome and any acknowledgment requested by the received block. */
    struct Input {
        MessageProcessStatus status;
        std::tuple<bool, byte, byte> acknowledgment;
    };

    SparkMessage &message() { return message_; }
    SparkStreamReader &reader() { return reader_; }
    const SparkStreamReader &reader() const { return reader_; }
    byte nextMessageNumber() const { return nextMessageNumber_; }

    /** Decode an incoming block and determine whether an ACK is needed. */
    Input receive(ByteVector &block);
    /** Enqueue a command; advance the message number only on success. */
    bool enqueue(const vector<CmdData> &command, byte reservedNumber);
    bool acceptAck(const AckData &ack) { return commands_.acceptAck(ack); }
    bool timedOut(uint32_t now) const { return commands_.timedOut(now); }
    bool outgoingIdle() const { return commands_.empty(); }
    /** Consume the recorded looper command for a matching message number. */
    bool takeLooperAck(byte number, byte &command);
    void clearOutgoing();
    void clearInputAndOutgoing();
    void reset();

    /**
     * Send ready blocks using send(CmdData).
     * @param now Current millisecond timestamp.
     * @param send Callable returning false if a block write fails.
     * @param droppedLooperAck Set if the oldest tracked looper ACK was dropped.
     * @return False on a write failure, which clears the command queue.
     */
    template <typename Sender>
    bool pump(uint32_t now, Sender send, bool &droppedLooperAck) {
        droppedLooperAck = false;
        return commands_.pump(now, [this, &send, &droppedLooperAck](const CmdData &request) {
            if (!send(request)) return false;
            if (request.cmd == 0x01 && request.subcmd == 0x75) {
                for (auto it = looperAcks_.begin(); it != looperAcks_.end();) {
                    if (it->msgNum == request.msgNum) {
                        it = looperAcks_.erase(it);
                    } else {
                        ++it;
                    }
                }
                if (looperAcks_.size() >= 32) {
                    looperAcks_.pop_front();
                    droppedLooperAck = true;
                }
                AckData entry;
                entry.msgNum = request.msgNum;
                entry.detail = request.detail;
                looperAcks_.push_back(entry);
            }
            return true;
        });
    }

private:
    SparkMessage message_;
    SparkStreamReader reader_;
    SparkCommandQueue commands_;
    std::deque<AckData> looperAcks_;
    byte nextMessageNumber_ = 1;
};

#endif
