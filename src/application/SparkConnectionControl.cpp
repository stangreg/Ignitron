#include "SparkConnectionControl.h"

SparkConnectionControl::Preflight SparkConnectionControl::preflight() {
    const SparkConnectionAttempt::State state = transport_.takeConnectionResult();
    connectionSucceeded_ = state == SparkConnectionAttempt::SUCCEEDED;
    if (state == SparkConnectionAttempt::RUNNING) return RUNNING;
    if (state == SparkConnectionAttempt::FAILED) return FAILED;
    if (transport_.takeScanRestartRequest())
        return transport_.isScanning() ? RESTART_SCANNING : RESTART_STOPPED;
    return CONTINUE;
}

bool SparkConnectionControl::complete(bool &requestAmpName) {
    requestAmpName = false;
    if (transport_.isAmpConnected()) {
        requestAmpName = transport_.takeAmpNameRequest();
        if (connectionSucceeded_) Serial.println("BLE connection to Spark established.");
        return true;
    }
    if (transport_.isConnectionFound()) transport_.startConnection();
    return false;
}
