#ifndef IGNITRON_NATIVE_ARDUINO_H
#define IGNITRON_NATIVE_ARDUINO_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using byte = uint8_t;
using boolean = bool;
using std::max;
using std::min;
#define F(value) value

struct NativeSerial {
    void print(const char *text) { std::fputs(text, stderr); }
    void println(const char *text) { std::fprintf(stderr, "%s\n", text); }
    void println() { std::fputc('\n', stderr); }
    template <typename... Args>
    void printf(const char *format, Args... args) { std::fprintf(stderr, format, args...); }
};

static NativeSerial Serial;

extern uint32_t nativeMillis;
inline uint32_t millis() { return nativeMillis; }

#endif
