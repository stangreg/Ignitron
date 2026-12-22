/*
 * SparkBTControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#include "SparkBTControl.h"
#include "SparkNotificationSubscription.h"
#include "../../Config_Definitions.h"

SparkInputPort *SparkBTControl::input_ = nullptr;

SparkBTControl::SparkBTControl(SparkInputPort &input)
    : server_(&SparkBTControl::queueMessage, &SparkBTControl::queueDisconnect),
      serial_(&SparkBTControl::queueDisconnect) {
    input_ = &input;
}

void SparkBTControl::queueMessage(ByteVector &data) {
    if (!data.empty()) input_->push(data);
}

void SparkBTControl::queueDisconnect() {
    input_->disconnect();
}

void SparkBTControl::notificationCallback(NimBLERemoteCharacteristic *, uint8_t *data,
                                          size_t length, bool) {
    if (length == 0) return;
    ByteVector chunk(data, data + length);
    queueMessage(chunk);
}

SparkBLEClient::~SparkBLEClient() {
    Serial.println("Deleting BLE objects");
    if (advDevice_) {
        delete advDevice_;
        advDevice_ = nullptr;
    }
}

// Initializing BLE connection with NimBLE
void SparkBLEClient::init(NimBLERemoteCharacteristic::notify_callback notifyCallback) {
    if (!NimBLEDevice::isInitialized() && !NimBLEDevice::init("")) {
        Serial.println("Failed to initialize NimBLE client.");
        return;
    }
    advDevice_ = new NimBLEAdvertisedDevice();
    notifyCB_ = notifyCallback;

    /** Optional: set the transmit power, default is 3db */
    if (!NimBLEDevice::setPower(9)) Serial.println("Failed to set BLE transmit power.");

    /** create new scan */
    NimBLEScan *scan = NimBLEDevice::getScan();

    /** create a callback that gets called when advertisers are found */
    scan->setScanCallbacks(this, false);

    /** Set scan interval (how often) and window (how long) in milliseconds */
    scan->setInterval(45);
    scan->setWindow(15);

    /** Active scan will gather scan response data from advertisers
     but will use more energy from both devices
     */
    scan->setActiveScan(true);
    scan->setScanResponseTimeout(1000);
    /** Start scanning for the specified time in milliseconds; 0 = forever. */
    Serial.println("Starting scan");
    if (!scan->start(scanTime_)) Serial.println("Failed to start BLE scan.");
}

void SparkBLEClient::onScanEnd(const NimBLEScanResults &, int) {
    Serial.println("Scan ended.");
}

void SparkBLEClient::startScan() {
    scanRestartPending_ = false;
    if (NimBLEDevice::getScan()->start(scanTime_)) Serial.println("Scan initiated");
    else Serial.println("Failed to start BLE scan.");
}

bool SparkBLEClient::startConnection() {
    if (!connectionAttempt_.begin()) {
        return false;
    }
    if (xTaskCreate(connectionTask, "SparkConnect", 8192, this, 1, nullptr) != pdPASS) {
        Serial.println("Failed to create Spark connection task");
        connectionAttempt_.finish(false);
        return false;
    }
    return true;
}

void SparkBLEClient::connectionTask(void *context) {
    SparkBLEClient *self = static_cast<SparkBLEClient *>(context);
    const bool success = self->connect() && self->subscribe() && self->isAmpConnected_;
    if (!success) {
        self->disconnect();
        self->isAmpConnected_ = false;
        self->isConnectionFound_ = false;
        self->ampNameRequestPending_ = false;
    }
    self->connectionReady_ = success;
    self->connectionAttempt_.finish(success);
    vTaskDelete(nullptr);
}

bool SparkBLEClient::connect() {
    /** Check if we have a client we should reuse first **/
    if (NimBLEDevice::getCreatedClientCount()) {
        /** Special case when we already know this device, we send false as the
         second argument in connect() to prevent refreshing the service database.
         This saves considerable time and power.
         */
        client_ = NimBLEDevice::getClientByPeerAddress(advDevice_->getAddress());
        if (client_) {
            if (!client_->connect(advDevice_, false)) {
                Serial.println("Reconnect failed");
                isAmpConnected_ = false;
                return false;
            }
            Serial.println("Reconnected client");
        }
        /** We don't already have a client that knows this device,
         we will check for a client that is disconnected that we can use.
         */
        else {
            client_ = NimBLEDevice::getDisconnectedClient();
        }
    }

    /** No client to reuse? Create a new one. */
    if (!client_) {
        if (NimBLEDevice::getCreatedClientCount() >= NIMBLE_MAX_CONNECTIONS) {
            Serial.println(
                "Max clients reached - no more connections available");
            isAmpConnected_ = false;
            return false;
        }

        client_ = NimBLEDevice::createClient();
        if (!client_) {
            Serial.println("Failed to create Spark BLE client");
            return false;
        }

        client_->setClientCallbacks(this, false);
        /** Set initial connection parameters: These settings are 15ms interval, 0 latency, 120ms timout.
         These settings are safe for 3 clients to connect reliably, can go faster if you have less
         connections. Timeout should be a multiple of the interval, minimum is 100ms.
         Min interval: 12 * 1.25ms = 15, Max interval: 12 * 1.25ms = 15, 0 latency, 51 * 10ms = 510ms timeout
         */
        // client_->setConnectionParams(12, 12, 0, 51);
        client_->setConnectionParams(18, 30, 0, 600);
        /** Set how long we are willing to wait for the connection to complete (milliseconds). */
        client_->setConnectTimeout(30000);
        client_->getMTU();
        if (!client_->connect(advDevice_)) {
            /** Created a client but failed to connect, don't need to keep it as it has no data */
            NimBLEDevice::deleteClient(client_);
            client_ = nullptr;
            Serial.println("Failed to connect, deleted client");
            isAmpConnected_ = false;
            return false;
        }
    }

    if (!client_->isConnected()) {
        if (!client_->connect(advDevice_)) {
            Serial.println("Failed to connect");
            isAmpConnected_ = false;
            return false;
        }
    }

    Serial.print("Connected to: ");
    Serial.println(client_->getPeerAddress().toString().c_str());
    isAmpConnected_ = true;
    return true;
}

bool SparkBLEClient::subscribe() {

    // Subscribe to notifications from Spark
    NimBLERemoteService *service = nullptr;
    NimBLERemoteCharacteristic *characteristic = nullptr;

    if (client_) {
        service = client_->getService(serviceUuid_);
        if (service) { // make sure it's not null
            characteristic = service->getCharacteristic(notificationUuid_);

            if (!subscribeSparkNotifications(characteristic, NimBLEUUID((uint16_t)0x2902), notifyCB_)) {
                Serial.printf("Failed to subscribe to Spark notifications on %s\n",
                              notificationUuid_.c_str());
                return false;
            }
            Serial.println("Spark notifications enabled.");
            return true;
        } // pSrv
        else {
            Serial.printf("Service %s not found.\n", serviceUuid_.c_str());
            return false;
        }
    } // client_
    else {
        Serial.print("Client not found! Need reconnection");
        isAmpConnected_ = false;
        return false;
    }
}

// To send messages to Spark via Bluetooth LE
bool SparkBLEClient::write(ByteVector &cmd, bool withDelay, bool response) {
    // DEBUG_PRINTLN("Sending message:");
    // DEBUG_PRINTVECTOR(cmd);
    // DEBUG_PRINTLN();
    if (client_ && client_->isConnected()) {
        DEBUG_PRINTLN("Connection ok");
        NimBLERemoteService *service = nullptr;
        NimBLERemoteCharacteristic *characteristic = nullptr;

        service = client_->getService(serviceUuid_);
        if (service) {
            characteristic = service->getCharacteristic(writeUuid_);

            if (characteristic) {
                // if (characteristic->canWrite()) {
                // for (auto block : cmd) {

                // This it to split messages into sizes of max. max_send_size.
                // As we have chosen 173, usually no further splitting is requried.
                // SparkMessage already creates messages split into 173 byte chunks
                DEBUG_PRINT("Sending block:");
                DEBUG_PRINTVECTOR(cmd);
                DEBUG_PRINTLN();
                bool return_value = true;
                ByteVector send_cmd;
                while (cmd.size() > 0) {
                    int cmd_size = cmd.size();
                    int cut_point = min(cmd_size, bleMaxMsgSize_);
                    if (cut_point > 0) {
                        send_cmd.assign(cmd.begin(), cmd.begin() + cut_point);
                        cmd.assign(cmd.begin() + cut_point, cmd.end());
                        return_value = characteristic->writeValue(send_cmd.data(), send_cmd.size(), response);
                        if (!return_value) {
                            break;
                        }
                    }
                }
                if (return_value) {
                    // Delay seems to be required in order to not lose any packages.
                    // Seems to be more stable with a short delay
                    // also seems to be not working for Spark Mini without a delay.s
                    // TEST SPark GO
                    if (withDelay) {
                        delay(80);
                    }
                } else {
                    Serial.println("There was an error with writing!");
                    return false;
                }
                //} // For each block
                //}  // if can write
            } // if characteristic
            else {
                Serial.printf("Characteristic %s not found.\n", writeUuid_.c_str());
                return false;
            }
        } // if service
        else {
            Serial.printf("%s service not found.\n", serviceUuid_.c_str());
            return false;
        }
        DEBUG_PRINTLN("Done with this command!");
        return true;
    } else {
        isAmpConnected_ = false;
        return false;
    }
}

void SparkBLEClient::onResult(const NimBLEAdvertisedDevice *advertisedDevice) {

    if (!isConnectionFound_ && advertisedDevice->isAdvertisingService(
            NimBLEUUID(serviceUuid_))) {
        Serial.println("Found Spark, connecting.");
        *advDevice_ = *advertisedDevice;
        /** stop scan before connecting */
        // Commented as workaround, might need to get back here, is currently with DataControl;
        if (!NimBLEDevice::getScan()->stop()) {
            Serial.println("Failed to stop BLE scan before connecting.");
            return;
        }
        /** Save the device reference in a global for the client to use*/
        /** Ready to connect now */
        isConnectionFound_ = true;
        // delay(500);
    }
}

SparkBLEServer::SparkBLEServer(void (*dataCallback)(ByteVector &), void (*disconnectCallback)())
    : dataCallback_(dataCallback), disconnectCallback_(disconnectCallback) {
}

void SparkBLEServer::start() {
    Serial.println("Starting NimBLE Server");

    /** sets device name */
    if (!NimBLEDevice::init(deviceName_)) {
        Serial.println("Failed to initialize NimBLE server.");
        return;
    }

    /** Optional: set the transmit power, default is 3db */
    if (!NimBLEDevice::setPower(9)) Serial.println("Failed to set BLE transmit power.");
    NimBLEDevice::setSecurityAuth(
        /*BLE_SM_PAIR_AUTHREQ_BOND | BLE_SM_PAIR_AUTHREQ_MITM |*/ BLE_SM_PAIR_AUTHREQ_SC);

    server_ = NimBLEDevice::createServer();
    server_->setCallbacks(this, false);

    sparkService_ = server_->createService(
        serviceUuid_);
    sparkWriteCharacteristic_ =
        sparkService_->createCharacteristic(
            writeUuid_,
            NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);

    uint8_t initialWriteValue[] = {0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77,
                                   0x77, 0x77, 0x77};

    sparkWriteCharacteristic_->setValue(initialWriteValue);
    sparkWriteCharacteristic_->setCallbacks(this);

    sparkNotificationCharacteristic_ =
        sparkService_->createCharacteristic(
            notificationUuid_,
            NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    uint8_t initialNotificationValue[] = {0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88,
                                          0x88, 0x88, 0x88, 0x88};
    sparkNotificationCharacteristic_->setValue(initialNotificationValue);
    sparkNotificationCharacteristic_->setCallbacks(this);

    /** Start the services when finished creating all Characteristics and Descriptors */
    sparkService_->start();
    advertising_ = NimBLEDevice::getAdvertising();

    advertising_->addServiceUUID(sparkService_->getUUID());

    /** Add the services to the advertisment data **/
    /** If your device is battery powered you may consider setting scan response
     *  to false as it will extend battery life at the expense of less data sent.
     */
    advertising_->enableScanResponse(true);
    advertising_->start();

    Serial.println("Advertising Started");
}

void SparkBLEServer::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo &) {

    // This method will be triggered if receiving data in AMP mode.
    DEBUG_PRINT(pCharacteristic->getUUID().toString().c_str());
    DEBUG_PRINTLN(": onWrite()");
    string rxValue = pCharacteristic->getValue();
    ByteVector byteVector;
    byteVector.clear();

    if (rxValue.length() > 0) {
        for (int i = 0; i < rxValue.length(); i++) {
            byteVector.push_back((byte)(rxValue[i]));
        }
    }
    // Add message to Queue for processing
    dataCallback_(byteVector);
}

void SparkBLEServer::onSubscribe(NimBLECharacteristic *pCharacteristic,
                                 NimBLEConnInfo &connInfo, uint16_t subValue) {
    string str = "Address: ";
    str += connInfo.getAddress().toString();
    if (subValue == 0) {
        str += " Unsubscribed to ";
    } else if (subValue == 1) {
        str += " Subscribed to notifications for ";
    } else if (subValue == 2) {
        str += " Subscribed to indications for ";
    } else if (subValue == 3) {
        str += " Subscribed to notifications and indications for ";
    }
    str += string(pCharacteristic->getUUID());

    Serial.println(str.c_str());
};

void SparkBLEServer::notify(const vector<CmdData> &msg) {
    if (server_) {
        NimBLEService *service = server_->getServiceByUUID(serviceUuid_);
        if (service) {
            NimBLECharacteristic *characteristic = service->getCharacteristic(
                notificationUuid_);
            if (characteristic) {
                for (auto block : msg) {
                    /*DEBUG_PRINTLN("Sending data:");
                    DEBUG_PRINTVECTOR(block);
                    DEBUG_PRINTLN();*/
                    characteristic->setValue(&block.data.data()[0], block.data.size());
                    characteristic->notify();
                }
                DEBUG_PRINTLN("Clients notified.");
            }
        }
    }

}

// AMP Mode
void SparkBLEServer::onConnect(NimBLEServer *pServer_,
                               NimBLEConnInfo &) {
    isAppConnected_ = true;
    Serial.println("Multi-connect support: start advertising");
    //	pServer->updateConnParams(desc->conn_handle, 40, 80, 5, 51);
    NimBLEDevice::startAdvertising();
}

// APP mode
void SparkBLEClient::onConnect(NimBLEClient *pClient_) {
    NimBLEClientCallbacks::onConnect(pClient_);
    ampNameRequestPending_ = true;
}

// AMP mode when App is disconnected
void SparkBLEServer::onDisconnect(NimBLEServer *pServer_, NimBLEConnInfo &, int) {
    Serial.println("Client disconnected");
    isAppConnected_ = false;
    disconnectCallback_();
    Serial.println("Start advertising");
    NimBLEDevice::startAdvertising();
}

// APP mode when Amp is disconnected
void SparkBLEClient::onDisconnect(NimBLEClient *pClient_, int reason) {
    isAmpConnected_ = false;
    connectionReady_ = false;
    isConnectionFound_ = false;
    ampNameRequestPending_ = false;
    scanRestartPending_ = true;
    NimBLEClientCallbacks::onDisconnect(pClient_, reason);
}

void SparkBLEClient::stopScan() {
    if (isScanning()) {
        Serial.println("Scan stopped");
        NimBLEDevice::getScan()->stop();
    } else {
        Serial.print("Scan is not running");
    }
}

bool SparkBLEClient::hasPeer() const {
    return isAmpConnected_ || (client_ && client_->isConnected());
}

void SparkBLEClient::disconnect() {
    if (client_ && client_->isConnected()) {
        if (!client_->disconnect()) Serial.println("Failed to disconnect Spark amp.");
    }
}

bool SparkBLEServer::hasPeer() const {
    return isAppConnected_ || (server_ && server_->getConnectedCount() > 0);
}

void SparkBLEServer::disconnect() {
    if (server_ && server_->getConnectedCount() > 0) {
        if (!server_->disconnect(server_->getPeerInfo(0).getConnHandle()))
            Serial.println("Failed to disconnect Spark app.");
    }
}

void SparkBLEServer::stop() {

    if (server_) {
        Serial.println("Switching off BLE server");
        server_->stopAdvertising();
    }
}
