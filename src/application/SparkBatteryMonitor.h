#ifndef SPARK_BATTERY_MONITOR_H
#define SPARK_BATTERY_MONITOR_H

#include "../Config_Definitions.h"
#include "SparkPlatform.h"
#include "SparkStatus.h"

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
/** @brief Schedules amp polling and classifies battery state when enabled. */
class SparkBatteryMonitor {
public:
    void reset() { lastAmpUpdate_ = 0; }
    /** Return true when an amp battery poll is due for the configured type. */
    bool shouldPollAmp(uint32_t now);
    /** Derive the indicator from the configured battery source. */
    void update(SparkPlatform &platform, const SparkStatus &status);
    BatteryLevel level() const { return level_; }

private:
    uint32_t lastAmpUpdate_ = 0;
    BatteryLevel level_ = BATTERY_LEVEL_0;
};
#endif

#endif
