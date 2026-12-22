#ifndef TEST_NIMBLE_KEYBOARD_H
#define TEST_NIMBLE_KEYBOARD_H

#include "NimBLEDevice.h"
#include <cstdint>
#include <string>
#include <vector>

extern std::vector<std::string> nativeKeyboardCalls;

class BleKeyboard {
public:
    virtual ~BleKeyboard() = default;
    void setName(const std::string &name) { nativeKeyboardCalls.push_back("name:" + name); }
    void begin() {
        nativeKeyboardCalls.push_back("begin");
        if (NimBLEDevice::getServer()) {
            NimBLEDevice::getServer()->advertiseOnDisconnect(true);
            NimBLEDevice::getServer()->startAdvertising();
        }
    }
    bool isConnected() const { return false; }
    size_t press(uint8_t) { return 1; }
    size_t write(uint8_t) { return 1; }
    size_t release(uint8_t) { return 1; }
};

#endif
