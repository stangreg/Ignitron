#include "SparkSession.h"

SparkSession::Input SparkSession::receive(ByteVector &block) {
    const auto acknowledgment = reader_.needsAck(block);
    const MessageProcessStatus result = reader_.processBlock(block);
    return {result, acknowledgment};
}

bool SparkSession::enqueue(const vector<CmdData> &command, byte reservedNumber) {
    if (!commands_.enqueue(command)) return false;
    do {
        ++nextMessageNumber_;
    } while (nextMessageNumber_ == 0 || nextMessageNumber_ == reservedNumber);
    return true;
}

bool SparkSession::takeLooperAck(byte number, byte &command) {
    bool found = false;
    for (auto it = looperAcks_.begin(); it != looperAcks_.end();) {
        if (it->msgNum == number) {
            command = it->detail;
            found = true;
            it = looperAcks_.erase(it);
        } else {
            ++it;
        }
    }
    return found;
}

void SparkSession::clearOutgoing() {
    commands_.clear();
    looperAcks_.clear();
}

void SparkSession::clearInputAndOutgoing() {
    reader_.clearMessageBuffer();
    clearOutgoing();
}

void SparkSession::reset() {
    clearInputAndOutgoing();
    nextMessageNumber_ = 1;
}
