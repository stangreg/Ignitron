#include "SparkClassicTransport.h"
#include "../../Config_Definitions.h"

std::atomic<bool> SparkClassicTransport::connected_{false};
void (*SparkClassicTransport::disconnectCallback_)() = nullptr;

SparkClassicTransport::SparkClassicTransport(void (*disconnectCallback)()) {
    disconnectCallback_ = disconnectCallback;
}

SparkClassicTransport::~SparkClassicTransport() {
    delete serial_;
}

void SparkClassicTransport::serialCallback(esp_spp_cb_event_t event, esp_spp_cb_param_t *param) {
    if (event == ESP_SPP_SRV_OPEN_EVT) {
        Serial.println("Client Connected");
        connected_ = true;
    } else if (event == ESP_SPP_CLOSE_EVT) {
        Serial.println("Client disconnected");
        connected_ = false;
        disconnectCallback_();
    }
}

void SparkClassicTransport::start() {
    serial_ = new BluetoothSerial();
    serial_->register_callback(serialCallback);
    if (serial_->begin("Spark 40 Audio", false)) {
        Serial.println("Started BT Serial with name Spark 40 Audio");
        serial_->flush();
    } else {
        Serial.println("BT Serial start failed!");
    }
}

void SparkClassicTransport::stop() {
    if (!serial_) return;
    serial_->end();
    delete serial_;
    serial_ = nullptr;
    Serial.println("BT Serial stopped");
}

bool SparkClassicTransport::hasClient() const {
    return serial_ && serial_->hasClient();
}

void SparkClassicTransport::disconnect() {
    if (hasClient() && !serial_->disconnect()) {
        Serial.println("Failed to disconnect Bluetooth Serial client");
    }
}

bool SparkClassicTransport::byteAvailable() {
    return serial_ && serial_->available();
}

byte SparkClassicTransport::readByte() {
    return serial_ ? serial_->read() : 0;
}

void SparkClassicTransport::notify(const vector<CmdData> &messages) {
    if (!hasClient()) return;
    DEBUG_PRINTLN("Sending message via BT Serial:");
    for (const auto &message : messages) {
        for (byte value : message.data) {
            if (value < 16) {
                DEBUG_PRINT("0");
            }
            DEBUG_PRINT(value, HEX);
            serial_->write(value);
        }
        DEBUG_PRINTLN();
    }
}
