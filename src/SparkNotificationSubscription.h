#ifndef SPARK_NOTIFICATION_SUBSCRIPTION_H
#define SPARK_NOTIFICATION_SUBSCRIPTION_H

#include <cstdint>

template <typename Characteristic, typename DescriptorId, typename Callback>
bool subscribeSparkNotifications(Characteristic *characteristic,
                                 const DescriptorId &descriptorId, Callback callback) {
    if (!characteristic || !characteristic->canNotify()) {
        return false;
    }
    auto *descriptor = characteristic->getDescriptor(descriptorId);
    const uint8_t notificationOn[] = {0x01, 0x00};
    return descriptor && descriptor->writeValue(notificationOn, sizeof(notificationOn), true) &&
           characteristic->subscribe(true, callback);
}

#endif
