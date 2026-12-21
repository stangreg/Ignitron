#ifndef SPARK_TRANSPORT_H
#define SPARK_TRANSPORT_H

#include "SparkConnectionAttempt.h"
#include "../shared/SparkTypes.h"

class SparkTransport {
public:
    virtual ~SparkTransport() = default;
    virtual bool isConnectionFound() const = 0;
    virtual bool isAmpConnected() const = 0;
    virtual bool isAppConnected() const = 0;
    virtual bool takeAmpNameRequest() = 0;
    virtual bool takeScanRestartRequest() = 0;
    virtual bool startConnection() = 0;
    virtual SparkConnectionAttempt::State takeConnectionResult() = 0;
    virtual bool writeToAmp(ByteVector &data, bool withDelay) = 0;
    virtual void initAmpClient() = 0;
    virtual void startScan() = 0;
    virtual bool isScanning() const = 0;
    virtual void startServer(BTMode mode) = 0;
    virtual bool byteAvailable() = 0;
    virtual byte readByte() = 0;
    virtual void setAmpMessageSize(int size) = 0;
    virtual void notifyClients(const vector<CmdData> &messages) = 0;
    virtual bool hasSparkPeer() const = 0;
    virtual void disconnectSparkPeer() = 0;
};

#endif
