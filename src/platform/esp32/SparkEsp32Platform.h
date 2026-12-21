#ifndef SPARK_ESP32_PLATFORM_H
#define SPARK_ESP32_PLATFORM_H

#include "SparkBLEKeyboard.h"
#include "../../application/SparkInputPort.h"
#include "../../protocol/SparkInputQueue.h"
#include "../../application/SparkPlatform.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

class SparkEsp32Platform : public SparkPlatform {
public:
    void initKeyboard(bool stopAfterInit) override;
    void startKeyboard() override { keyboard_.start(); }
    void stopKeyboard() override { keyboard_.end(); }
    bool keyboardConnected() override { return keyboard_.isConnected(); }
    void pressKey(uint8_t key) override { keyboard_.press(key); }
    void writeKey(uint8_t key) override { keyboard_.write(key); }
    void releaseKey(uint8_t key) override { keyboard_.release(key); }
    int readBattery(int pin) override { return analogRead(pin); }
    void restart() override { ESP.restart(); }

private:
    SparkBLEKeyboard keyboard_;
};

class SparkFreeRtosInput : public SparkInputPort {
public:
    bool init() override;
    void push(const std::vector<uint8_t> &chunk) override;
    void disconnect() override;
    Result pop(std::vector<uint8_t> &chunk) override;
    void clear() override;
    void markOverflow() override;

private:
    SparkInputQueue queue_;
    SemaphoreHandle_t mutex_ = nullptr;
};

#endif
