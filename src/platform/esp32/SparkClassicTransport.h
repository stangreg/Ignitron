#ifndef SPARK_CLASSIC_TRANSPORT_H
#define SPARK_CLASSIC_TRANSPORT_H

#include "../../shared/SparkTypes.h"
#include <BluetoothSerial.h>
#include <atomic>

/** @brief AMP-mode Classic Bluetooth serial connection used by SparkBTControl. */
class SparkClassicTransport {
public:
    explicit SparkClassicTransport(void (*disconnectCallback)());
    ~SparkClassicTransport();

    void start();
    void stop();
    bool isConnected() const { return connected_; }
    bool hasClient() const;
    void disconnect();
    bool byteAvailable();
    byte readByte();
    void notify(const vector<CmdData> &messages);

private:
    static void serialCallback(esp_spp_cb_event_t event, esp_spp_cb_param_t *param);

    BluetoothSerial *serial_ = nullptr;
    static std::atomic<bool> connected_;
    static void (*disconnectCallback_)();
};

#endif
