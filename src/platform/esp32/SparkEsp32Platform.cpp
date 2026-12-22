#include "SparkEsp32Platform.h"

void SparkEsp32Platform::initKeyboard(bool stopAfterInit) {
    uint8_t macKeyboard[] = {0xB4, 0xE6, 0x2D, 0xB2, 0x1B, 0x36};
    if (esp_base_mac_addr_set(macKeyboard) != ESP_OK)
        Serial.println("Failed to set keyboard Bluetooth address.");
    keyboard_.setName("Ignitron BLE");
    keyboard_.begin();
    if (stopAfterInit) keyboard_.end();
}

bool SparkFreeRtosInput::init() {
    if (!mutex_) mutex_ = xSemaphoreCreateMutex();
    return mutex_ != nullptr;
}

void SparkFreeRtosInput::push(const std::vector<uint8_t> &chunk) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    queue_.push(chunk);
    xSemaphoreGive(mutex_);
}

void SparkFreeRtosInput::disconnect() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    queue_.clear();
    queue_.push({});
    xSemaphoreGive(mutex_);
}

SparkInputPort::Result SparkFreeRtosInput::pop(std::vector<uint8_t> &chunk) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const Result result = queue_.overflowed() ? INPUT_OVERFLOW : (queue_.pop(chunk) ? RECEIVED : EMPTY);
    xSemaphoreGive(mutex_);
    return result;
}

void SparkFreeRtosInput::clear() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    queue_.clear();
    xSemaphoreGive(mutex_);
}

void SparkFreeRtosInput::markOverflow() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    queue_.markOverflow();
    xSemaphoreGive(mutex_);
}
