#ifndef IGNITRON_NATIVE_ARDUINO_H
#define IGNITRON_NATIVE_ARDUINO_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using byte = uint8_t;
using boolean = bool;
using std::max;
using std::min;
#define F(value) value
#define PROGMEM
#define pgm_read_byte(address) (*(address))

extern std::string *nativeSerialOutput;

struct NativeSerial {
    void print(const char *text) { std::fputs(text, stderr); }
    void print(byte value) { std::fprintf(stderr, "%u", value); }
    void println(const char *text) {
        if (nativeSerialOutput) *nativeSerialOutput += std::string(text) + "\n";
        std::fprintf(stderr, "%s\n", text);
    }
    void println() { std::fputc('\n', stderr); }
    void println(byte value) { std::fprintf(stderr, "%u\n", value); }
    template <typename... Args>
    void printf(const char *format, Args... args) { std::fprintf(stderr, format, args...); }
};

static NativeSerial Serial;

extern uint32_t nativeMillis;
inline uint32_t millis() { return nativeMillis; }
inline void delay(uint32_t duration) { nativeMillis += duration; }

struct NativeWire {};
static NativeWire Wire;

constexpr int LOW = 0;
constexpr int HIGH = 1;
constexpr int OUTPUT = 1;
extern int nativePinValues[64];
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int value) { nativePinValues[pin] = value; }
inline int digitalRead(int pin) { return nativePinValues[pin]; }
inline int analogRead(int) { return 0; }

extern std::vector<std::string> nativeKeyboardCalls;
constexpr int ESP_OK = 0;
inline int esp_base_mac_addr_set(const uint8_t *) {
    nativeKeyboardCalls.push_back("mac");
    return ESP_OK;
}
struct NativeESP { void restart() {} };
static NativeESP ESP;

#endif
