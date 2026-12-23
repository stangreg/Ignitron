#include "SparkBatteryMonitor.h"

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
bool SparkBatteryMonitor::shouldPollAmp(uint32_t now) {
#if BATTERY_TYPE == BATTERY_TYPE_AMP
    if (lastAmpUpdate_ == 0 || (now - lastAmpUpdate_ > 60000)) {
        lastAmpUpdate_ = now;
        return true;
    }
#endif
    return false;
}

void SparkBatteryMonitor::update(SparkPlatform &platform, const SparkStatus &status) {
#if BATTERY_TYPE == BATTERY_TYPE_LI_ION || BATTERY_TYPE == BATTERY_TYPE_LI_FE_PO4
    const int analogReading = platform.readBattery(BATTERY_VOLTAGE_ADC_PIN);
    const float analogVoltage = (analogReading / BATTERY_MAX_LEVEL) * 3.3;
    const float batteryVoltage = analogVoltage / VOLTAGE_DIVIDER_R1 * (VOLTAGE_DIVIDER_R1 + VOLTAGE_DIVIDER_R2);
#elif BATTERY_TYPE == BATTERY_TYPE_AMP
    const float batteryVoltage = status.ampBatteryLevel();
#endif
    level_ = batteryVoltage < BATTERY_CAPACITY_VOLTAGE_THRESHOLD_10 ? BATTERY_LEVEL_0
           : batteryVoltage < BATTERY_CAPACITY_VOLTAGE_THRESHOLD_50 ? BATTERY_LEVEL_1
           : batteryVoltage < BATTERY_CAPACITY_VOLTAGE_THRESHOLD_90 ? BATTERY_LEVEL_2
           : BATTERY_LEVEL_3;
#if BATTERY_TYPE == BATTERY_TYPE_AMP
    if (status.ampBatteryChargingStatus() == BATTERY_CHARGING_STATUS_CHARGING)
        level_ = BATTERY_LEVEL_CHARGING;
#endif
}
#endif
