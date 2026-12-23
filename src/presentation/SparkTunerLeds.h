#ifndef SPARK_TUNER_LEDS_H
#define SPARK_TUNER_LEDS_H

#include <cstdint>

/** @file
 *  @brief Shared tuner LED presentation decision.
 */

/** @brief Presentation decisions independent of hardware output. */
namespace SparkPresentation {

/** Return a bit mask of tuner LEDs for the note offset in cents. */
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
