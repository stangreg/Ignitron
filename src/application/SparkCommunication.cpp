#include "SparkCommunication.h"
#include "../Config_Definitions.h"
#include "../protocol/SparkInputQueue.h"

void SparkCommunication::reset() {
    withDelay_ = false;
    session_.reset();
    input_.clear();
    classicFrame_.clear();
    recoveringOverflow_ = false;
}

void SparkCommunication::configureAmp(const string &name) {
    if (name == AMP_NAME_SPARK_40 || name == AMP_NAME_SPARK_GO || name == AMP_NAME_SPARK_NEO) {
        session_.message().maxChunkSizeToSpark() = 0x80;
        session_.message().maxBlockSizeToSpark() = 0xAD;
        session_.message().withHeader() = true;
        transport_.setAmpMessageSize(0xAD);
        withDelay_ = false;
    }
    if (name == AMP_NAME_SPARK_MINI || name == AMP_NAME_SPARK_2) {
        session_.message().maxChunkSizeToSpark() = 0x80;
        session_.message().maxBlockSizeToSpark() = 0xAD;
        session_.message().withHeader() = true;
        transport_.setAmpMessageSize(0x64);
        withDelay_ = true;
    }
    session_.message().maxChunkSizeFromSpark() = 0x19;
    session_.message().maxBlockSizeFromSpark() = 0x6A;
}

SparkCommunication::SendResult SparkCommunication::send(const vector<CmdData> &command, OperationMode mode) {
    if (mode == SPARK_MODE_APP && !transport_.isAmpConnected()) {
        Serial.println("Cannot send Spark command while disconnected");
        return REJECTED;
    }
    if (!session_.enqueue(command, SPECIAL_MESSAGE_NUMBER)) {
        Serial.println("Spark command queue full or invalid command");
        return REJECTED;
    }
    return pump() ? SENT_OR_QUEUED : WRITE_FAILED;
}

bool SparkCommunication::pump() {
    bool droppedLooperAck = false;
    const bool success = session_.pump(millis(), [this](const CmdData &request) {
        ByteVector block = request.data;
        return transport_.writeToAmp(block, withDelay_);
    }, droppedLooperAck);
    if (droppedLooperAck) Serial.println("Discarding oldest unacknowledged looper request");
    if (!success) {
        Serial.println("Failed to send Spark command; discarding pending commands");
        session_.clearOutgoing();
    }
    return success;
}

bool SparkCommunication::checkTimeout() {
    if (!session_.timedOut(millis())) return false;
    Serial.println("Spark command acknowledgment timed out; disconnecting");
    session_.clearOutgoing();
    transport_.disconnectSparkPeer();
    return true;
}

SparkCommunication::InputResult SparkCommunication::pollInput(ByteVector &frame) {
    const SparkInputPort::Result result = input_.pop(frame);
    if (result == SparkInputPort::INPUT_OVERFLOW) {
        if (!recoveringOverflow_) {
            Serial.println("Spark input queue overflow; disconnecting to resynchronize");
            recoveringOverflow_ = true;
            session_.clearInputAndOutgoing();
            classicFrame_.clear();
        }
        if (transport_.hasSparkPeer()) {
            transport_.disconnectSparkPeer();
        } else {
            input_.clear();
            recoveringOverflow_ = false;
        }
        return RESET;
    }
    if (result == SparkInputPort::RECEIVED && frame.empty()) {
        session_.clearInputAndOutgoing();
        classicFrame_.clear();
        recoveringOverflow_ = false;
        while (transport_.byteAvailable()) transport_.readByte();
        return RESET;
    }
    return result == SparkInputPort::RECEIVED ? FRAME : NO_INPUT;
}

SparkCommunication::InputResult SparkCommunication::pollClassic(ByteVector &frame) {
    while (transport_.byteAvailable()) {
        const byte inputByte = transport_.readByte();
        if (classicFrame_.size() >= SparkInputQueue::MAX_BYTES) {
            input_.markOverflow();
            return pollInput(frame);
        }
        classicFrame_.push_back(inputByte);
        if (inputByte == 0xF7) {
            frame.swap(classicFrame_);
            classicFrame_.clear();
            return FRAME;
        }
    }
    return NO_INPUT;
}

void SparkCommunication::sendAck(const tuple<bool, byte, byte> &ack, OperationMode mode) {
    bool needed;
    byte sequence, subcommand;
    tie(needed, sequence, subcommand) = ack;
    if (!needed) return;
    const vector<CmdData> messages = session_.message().sendAck(
        sequence, subcommand, mode == SPARK_MODE_AMP ? DIR_FROM_SPARK : DIR_TO_SPARK);
    if (mode == SPARK_MODE_APP) {
        for (const auto &block : messages) {
            ByteVector data = block.data;
            if (!transport_.writeToAmp(data, withDelay_)) {
                Serial.println("Failed to send Spark acknowledgment");
                break;
            }
        }
    } else if (mode == SPARK_MODE_AMP) {
        transport_.notifyClients(messages);
    }
}
