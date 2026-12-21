#ifndef SPARK_TUNER_LEDS_H
#define SPARK_TUNER_LEDS_H

#include <cstdint>

namespace SparkPresentation {

inline uint8_t tunerLeds(int cents) {
    uint8_t leds = 0;
    if (cents > -50 && cents < -20) leds |= 1U << 0;
    if (cents > -50 && cents < 5) leds |= 1U << 1;
    if (cents > -5) leds |= 1U << 2;
    if (cents > 20) leds |= 1U << 3;
    return leds;
}

}

#endif
