#ifndef SPARK_CONNECTION_CONTROL_H
#define SPARK_CONNECTION_CONTROL_H

#include "SparkTransport.h"

/** @brief Coordinates scanning and connection progress through SparkTransport. */
class SparkConnectionControl {
public:
    /** Connection result or scan-restart work for the application loop. */
    enum Preflight { CONTINUE, RUNNING, FAILED, RESTART_SCANNING, RESTART_STOPPED };

    explicit SparkConnectionControl(SparkTransport &transport) : transport_(transport) {}
    void startAmpClient() { transport_.initAmpClient(); }
    void startServer(BTMode mode) { transport_.startServer(mode); }
    void startScan() { transport_.startScan(); }
    /** Consume the attempt result and pending scan-restart notification. */
    Preflight preflight();
    /** Continue or start connecting; set requestAmpName when the peer is ready. */
    bool complete(bool &requestAmpName);
    bool ampConnected() const { return transport_.isAmpConnected(); }
    bool appConnected() const { return transport_.isAppConnected(); }

private:
    SparkTransport &transport_;
    bool connectionSucceeded_ = false;
};

#endif
