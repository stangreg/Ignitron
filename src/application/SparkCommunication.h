#ifndef SPARK_COMMUNICATION_H
#define SPARK_COMMUNICATION_H

#include "SparkInputPort.h"
#include "SparkTransport.h"
#include "../protocol/SparkSession.h"

class SparkCommunication {
public:
    enum SendResult { SENT_OR_QUEUED, REJECTED, WRITE_FAILED };
    enum InputResult { NO_INPUT, FRAME, RESET };

    SparkCommunication(SparkTransport &transport, SparkInputPort &input)
        : transport_(transport), input_(input) {}

    bool init() { return input_.init(); }
    void reset();
    void configureAmp(const string &name);
    SendResult send(const vector<CmdData> &command, OperationMode mode);
    bool pump();
    bool checkTimeout();
    bool outgoingIdle() const { return session_.outgoingIdle(); }
    InputResult pollInput(ByteVector &frame);
    InputResult pollClassic(ByteVector &frame);
    SparkSession::Input receive(ByteVector &frame) { return session_.receive(frame); }
    SparkProtocolEvent &event() { return session_.reader().event(); }
    string json() { return session_.reader().getJson(); }
    AckData takeAck() { return session_.reader().takeAck(); }
    void discardPartialResponse() { session_.reader().clearMessageBuffer(); }
    bool acceptAck(const AckData &ack) { return session_.acceptAck(ack); }
    bool takeLooperAck(byte number, byte &command) { return session_.takeLooperAck(number, command); }
    void sendAck(const tuple<bool, byte, byte> &ack, OperationMode mode);
    void notifyClients(const vector<CmdData> &messages) { transport_.notifyClients(messages); }
    SparkMessage &message() { return session_.message(); }
    byte nextMessageNumber() const { return session_.nextMessageNumber(); }
    static constexpr byte SPECIAL_MESSAGE_NUMBER = 0xEE;

private:
    SparkTransport &transport_;
    SparkInputPort &input_;
    SparkSession session_;
    ByteVector classicFrame_;
    bool withDelay_ = false;
    bool recoveringOverflow_ = false;
};

#endif
