#ifndef SPARK_SESSION_H
#define SPARK_SESSION_H

#include "SparkCommandQueue.h"
#include "SparkMessage.h"
#include "SparkStreamReader.h"

class SparkSession {
public:
    struct Input {
        MessageProcessStatus status;
        std::tuple<bool, byte, byte> acknowledgment;
    };

    SparkMessage &message() { return message_; }
    SparkStreamReader &reader() { return reader_; }
    const SparkStreamReader &reader() const { return reader_; }
    byte nextMessageNumber() const { return nextMessageNumber_; }

    Input receive(ByteVector &block);
    bool enqueue(const vector<CmdData> &command, byte reservedNumber);
    bool acceptAck(const AckData &ack) { return commands_.acceptAck(ack); }
    bool timedOut(uint32_t now) const { return commands_.timedOut(now); }
    bool outgoingIdle() const { return commands_.empty(); }
    bool takeLooperAck(byte number, byte &command);
    void clearOutgoing();
    void clearInputAndOutgoing();
    void reset();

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
