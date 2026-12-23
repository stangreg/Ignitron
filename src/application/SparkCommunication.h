#ifndef SPARK_COMMUNICATION_H
#define SPARK_COMMUNICATION_H

#include "SparkInputPort.h"
#include "SparkTransport.h"
#include "../protocol/SparkSession.h"

/**
 * @brief Bridges application control, protocol session and transport.
 *
 * Handles Classic byte framing, input overflow recovery and command timeouts;
 * the session owns protocol parsing and outgoing command state.
 */
class SparkCommunication {
public:
    /** Outcome of attempting to queue/send a command. */
    enum SendResult { SENT_OR_QUEUED, REJECTED, WRITE_FAILED };
    /** Input polling outcome, including session reset on disconnect/overflow. */
    enum InputResult { NO_INPUT, FRAME, RESET };

    SparkCommunication(SparkTransport &transport, SparkInputPort &input)
        : transport_(transport), input_(input) {}

    bool init() { return input_.init(); }
    void reset();
    void configureAmp(const string &name);
    /** Queue and pump a command; distinguish rejection from write failure. */
    SendResult send(const vector<CmdData> &command, OperationMode mode);
    bool pump();
    /** Disconnect and clear outgoing commands if an ACK has timed out. */
    bool checkTimeout();
    bool outgoingIdle() const { return session_.outgoingIdle(); }
    /** Pop a queued BLE frame, or report a disconnect/overflow reset. */
    InputResult pollInput(ByteVector &frame);
    /** Read available Classic bytes until a complete frame or overflow. */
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
