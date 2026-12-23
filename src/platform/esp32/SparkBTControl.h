#ifndef SPARKBLECONTROL_H_
#define SPARKBLECONTROL_H_

#include "SparkClassicTransport.h"
#include "../../application/SparkConnectionAttempt.h"
#include "../../application/SparkInputPort.h"
#include "../../application/SparkTransport.h"
#include "../../shared/SparkTypes.h"
#include <NimBLEDevice.h>
#include <atomic>

/**
 * @brief NimBLE client for discovering and connecting to a Spark amp.
 *
 * Connection and subscription run in a FreeRTOS task; atomic flags and
 * SparkConnectionAttempt hand results back to the application loop.
 */
class SparkBLEClient : public NimBLEScanCallbacks,
                       public NimBLEClientCallbacks {
public:
    ~SparkBLEClient();
    void init(NimBLERemoteCharacteristic::notify_callback callback);
    void startScan();
    void stopScan();
    bool isScanning() const { return NimBLEDevice::getScan()->isScanning(); }
    bool isConnectionFound() const { return isConnectionFound_; }
    bool isConnected() const { return isAmpConnected_ && connectionReady_; }
    bool takeAmpNameRequest() { return ampNameRequestPending_.exchange(false); }
    bool takeScanRestartRequest() { return scanRestartPending_.exchange(false); }
    bool startConnection();
    SparkConnectionAttempt::State takeConnectionResult() { return connectionAttempt_.takeResult(); }
    bool write(ByteVector &data, bool withDelay, bool response);
    bool hasPeer() const;
    void disconnect();
    void setMaxMessageSize(int size) {
        if (size > 0) bleMaxMsgSize_ = size;
    }

private:
    static void connectionTask(void *context);
    bool connect();
    bool subscribe();
    void onResult(const NimBLEAdvertisedDevice *device) override;
    void onScanEnd(const NimBLEScanResults &results, int reason) override;
    void onConnect(NimBLEClient *client) override;
    void onDisconnect(NimBLEClient *client, int reason) override;

    const string serviceUuid_ = "FFC0";
    const string writeUuid_ = "FFC1";
    const string notificationUuid_ = "FFC2";
    NimBLEAdvertisedDevice *advDevice_ = nullptr;
    NimBLEClient *client_ = nullptr;
    std::atomic<bool> isAmpConnected_{false};
    std::atomic<bool> connectionReady_{false};
    std::atomic<bool> isConnectionFound_{false};
    std::atomic<bool> ampNameRequestPending_{false};
    std::atomic<bool> scanRestartPending_{false};
    SparkConnectionAttempt connectionAttempt_;
    NimBLERemoteCharacteristic::notify_callback notifyCB_ = nullptr;
    const uint32_t scanTime_ = 0;
    int bleMaxMsgSize_ = 0x64;
};

/** @brief NimBLE AMP-mode server for a Spark app connection. */
class SparkBLEServer : public NimBLECharacteristicCallbacks,
                       public NimBLEServerCallbacks {
public:
    SparkBLEServer(void (*dataCallback)(ByteVector &), void (*disconnectCallback)());
    void start();
    void stop();
    void notify(const vector<CmdData> &messages);
    bool isConnected() const { return isAppConnected_; }
    bool hasPeer() const;
    void disconnect();

private:
    void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &connInfo) override;
    void onSubscribe(NimBLECharacteristic *characteristic,
                     NimBLEConnInfo &connInfo, uint16_t subValue) override;
    void onConnect(NimBLEServer *server, NimBLEConnInfo &connInfo) override;
    void onDisconnect(NimBLEServer *server, NimBLEConnInfo &connInfo, int reason) override;

    const string serviceUuid_ = "FFC0";
    const string writeUuid_ = "FFC1";
    const string notificationUuid_ = "FFC2";
    const string deviceName_ = "Spark 40 BLE";
    NimBLEServer *server_ = nullptr;
    NimBLEService *sparkService_ = nullptr;
    NimBLECharacteristic *sparkWriteCharacteristic_ = nullptr;
    NimBLECharacteristic *sparkNotificationCharacteristic_ = nullptr;
    NimBLEAdvertising *advertising_ = nullptr;
    std::atomic<bool> isAppConnected_{false};
    void (*dataCallback_)(ByteVector &);
    void (*disconnectCallback_)();
};

/**
 * @brief ESP32 SparkTransport backed by a BLE client and selectable servers.
 *
 * BLE callbacks hand input to the supplied port. AMP mode starts either the
 * BLE server or the Classic transport; the separate HID keyboard is not
 * owned by this class.
 */
class SparkBTControl : public SparkTransport {
public:
    explicit SparkBTControl(SparkInputPort &input);

    bool isConnectionFound() const { return client_.isConnectionFound(); }
    bool isAmpConnected() const { return client_.isConnected(); }
    bool isAppConnected() const { return server_.isConnected() || serial_.isConnected(); }
    bool takeAmpNameRequest() { return client_.takeAmpNameRequest(); }
    bool takeScanRestartRequest() { return client_.takeScanRestartRequest(); }
    bool startConnection() { return client_.startConnection(); }
    SparkConnectionAttempt::State takeConnectionResult() { return client_.takeConnectionResult(); }
    bool writeToAmp(ByteVector &data, bool withDelay) override {
        return client_.write(data, withDelay, false);
    }
    void initAmpClient() override { client_.init(&SparkBTControl::notificationCallback); }
    void startScan() { client_.startScan(); }
    void stopScan() { client_.stopScan(); }
    bool isScanning() const { return client_.isScanning(); }
    void startServer(BTMode mode) override {
        if (mode == BT_MODE_BLE) server_.start();
        else if (mode == BT_MODE_SERIAL) serial_.start();
        else Serial.println("Invalid Spark server transport mode");
    }
    void stopBLEServer() { server_.stop(); }
    void stopBTSerial() { serial_.stop(); }
    bool byteAvailable() { return serial_.byteAvailable(); }
    byte readByte() { return serial_.readByte(); }
    void setAmpMessageSize(int size) { client_.setMaxMessageSize(size); }
    void notifyClients(const vector<CmdData> &messages) {
        server_.notify(messages);
        serial_.notify(messages);
    }
    bool hasSparkPeer() const {
        return client_.hasPeer() || server_.hasPeer() || serial_.isConnected() || serial_.hasClient();
    }
    void disconnectSparkPeer() {
        client_.disconnect();
        server_.disconnect();
        serial_.disconnect();
    }

private:
    static void notificationCallback(NimBLERemoteCharacteristic *characteristic,
                                     uint8_t *data, size_t length, bool isNotify);
    static void queueMessage(ByteVector &data);
    static void queueDisconnect();
    static SparkInputPort *input_;
    SparkBLEClient client_;
    SparkBLEServer server_;
    SparkClassicTransport serial_;
};

#endif
