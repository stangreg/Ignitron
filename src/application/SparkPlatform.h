#ifndef SPARK_PLATFORM_H
#define SPARK_PLATFORM_H

#include <cstdint>

/** @brief Hardware services used by application logic and replaceable in tests. */
class SparkPlatform {
public:
    virtual ~SparkPlatform() = default;
    /** Initialize the keyboard; stopAfterInit leaves advertising stopped. */
    virtual void initKeyboard(bool stopAfterInit) = 0;
    virtual void startKeyboard() = 0;
    virtual void stopKeyboard() = 0;
    virtual bool keyboardConnected() = 0;
    virtual void pressKey(uint8_t key) = 0;
    virtual void writeKey(uint8_t key) = 0;
    virtual void releaseKey(uint8_t key) = 0;
    /** Read the raw ADC value for the configured battery divider pin. */
    virtual int readBattery(int pin) = 0;
    virtual void restart() = 0;
};

#endif
