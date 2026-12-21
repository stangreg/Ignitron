#ifndef SPARK_PRESET_POLLER_H
#define SPARK_PRESET_POLLER_H

#include <cstdint>

class SparkPresetPoller {
public:
    enum ActionType { NONE, REQUEST_CURRENT, REQUEST_HARDWARE, COMPLETE };

    struct Action {
        ActionType type;
        int preset;
        bool allAvailable;
    };

    template <typename IsMissing>
    Action tick(uint32_t now, bool connected, bool currentKnown,
                int presetCount, IsMissing isMissing) {
        if (!connected) {
            active_ = false;
            return {NONE, 0, false};
        }
        if (!active_) {
            if (now - lastCheck_ <= 3000) {
                return {NONE, 0, false};
            }
            lastCheck_ = now;
            if (!currentKnown) {
                return {REQUEST_CURRENT, 0, false};
            }
            active_ = true;
            waiting_ = false;
            foundMissing_ = false;
            nextPreset_ = 1;
        }
        if (waiting_ && now - lastRequest_ < 500) {
            return {NONE, 0, false};
        }
        waiting_ = false;
        while (nextPreset_ <= presetCount) {
            const int preset = nextPreset_++;
            if (isMissing(preset)) {
                foundMissing_ = true;
                waiting_ = true;
                lastRequest_ = now;
                return {REQUEST_HARDWARE, preset, false};
            }
        }
        active_ = false;
        return {COMPLETE, 0, !foundMissing_};
    }

    void cancel() { active_ = false; }

private:
    uint32_t lastCheck_ = 0;
    uint32_t lastRequest_ = 0;
    int nextPreset_ = 1;
    bool active_ = false;
    bool waiting_ = false;
    bool foundMissing_ = false;
};

#endif
