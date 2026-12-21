#ifndef SPARK_CONNECTION_CONTROL_H
#define SPARK_CONNECTION_CONTROL_H

#include "SparkTransport.h"

class SparkConnectionControl {
public:
    enum Preflight { CONTINUE, RUNNING, FAILED, RESTART_SCANNING, RESTART_STOPPED };

    explicit SparkConnectionControl(SparkTransport &transport) : transport_(transport) {}
    void startAmpClient() { transport_.initAmpClient(); }
    void startServer(BTMode mode) { transport_.startServer(mode); }
    void startScan() { transport_.startScan(); }
    Preflight preflight();
    bool complete(bool &requestAmpName);
    bool ampConnected() const { return transport_.isAmpConnected(); }
    bool appConnected() const { return transport_.isAppConnected(); }

private:
    SparkTransport &transport_;
    bool connectionSucceeded_ = false;
};

#endif
