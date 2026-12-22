#ifndef TEST_NIMBLE_DEVICE_H
#define TEST_NIMBLE_DEVICE_H

#include <cstdint>
#include <vector>

class NimBLEServer {
public:
    bool advertiseOnDisconnectEnabled = true;
    bool advertising = true;
    std::vector<uint16_t> peers;
    std::vector<uint16_t> disconnected;

    void advertiseOnDisconnect(bool enabled) { advertiseOnDisconnectEnabled = enabled; }
    bool stopAdvertising() { advertising = false; return true; }
    bool startAdvertising() { advertising = true; return true; }
    std::vector<uint16_t> getPeerDevices() const { return peers; }
    bool disconnect(uint16_t handle) {
        disconnected.push_back(handle);
        if (advertiseOnDisconnectEnabled) advertising = true;
        return true;
    }
};

class NimBLEDevice {
public:
    static NimBLEServer *server;
    static NimBLEServer *getServer() { return server; }
};

#endif
