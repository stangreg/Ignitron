#ifndef SPARK_BATTERY_MONITOR_H
#define SPARK_BATTERY_MONITOR_H

#include "../Config_Definitions.h"
#include "SparkPlatform.h"
#include "SparkStatus.h"

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
class SparkBatteryMonitor {
public:
    void reset() { lastAmpUpdate_ = 0; }
    bool shouldPollAmp(uint32_t now);
    void update(SparkPlatform &platform, const SparkStatus &status);
    BatteryLevel level() const { return level_; }

private:
    uint32_t lastAmpUpdate_ = 0;
    BatteryLevel level_ = BATTERY_LEVEL_0;
};
#endif

#endif
