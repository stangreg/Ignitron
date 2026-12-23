#ifndef SPARK_TRANSPORT_H
#define SPARK_TRANSPORT_H

#include "SparkConnectionAttempt.h"
#include "../shared/SparkTypes.h"

/**
 * @brief Application-facing Spark Bluetooth transport.
 *
 * Implementations select the AMP server transport at startup and expose
 * asynchronous amp-client connection results to the application loop.
 */
class SparkTransport {
public:
    virtual ~SparkTransport() = default;
    virtual bool isConnectionFound() const = 0;
    virtual bool isAmpConnected() const = 0;
    virtual bool isAppConnected() const = 0;
    /** Consume a pending request to query the connected amp's name. */
    virtual bool takeAmpNameRequest() = 0;
    /** Consume a pending scan-restart notification. */
    virtual bool takeScanRestartRequest() = 0;
    virtual bool startConnection() = 0;
    /** Consume a completed attempt result; running attempts remain running. */
    virtual SparkConnectionAttempt::State takeConnectionResult() = 0;
    virtual bool writeToAmp(ByteVector &data, bool withDelay) = 0;
    virtual void initAmpClient() = 0;
    virtual void startScan() = 0;
    virtual bool isScanning() const = 0;
    /** Start the selected AMP-mode server, not both transports. */
    virtual void startServer(BTMode mode) = 0;
    virtual bool byteAvailable() = 0;
    virtual byte readByte() = 0;
    virtual void setAmpMessageSize(int size) = 0;
    virtual void notifyClients(const vector<CmdData> &messages) = 0;
    /** Report a connected Spark peer, even if session setup is not yet ready. */
    virtual bool hasSparkPeer() const = 0;
    virtual void disconnectSparkPeer() = 0;
};

#endif
