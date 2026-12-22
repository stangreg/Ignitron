#ifndef SPARK_PRESET_POLLER_H
#define SPARK_PRESET_POLLER_H

#include <cstdint>

class SparkPresetPoller {
public:
    enum ActionType { NONE, REQUEST_CURRENT, REQUEST_HARDWARE, TIMED_OUT, COMPLETE };
    static constexpr uint32_t REQUEST_DELAY_MS = 1000;
    static constexpr uint32_t RESPONSE_TIMEOUT_MS = 5000;

    struct Action {
        ActionType type;
        int preset;
        bool allAvailable;
    };

    template <typename IsMissing>
    Action tick(uint32_t now, bool connected, bool currentKnown,
                int presetCount, bool canSend, IsMissing isMissing) {
        if (!connected) {
            cancel();
            return {NONE, 0, false};
        }
        if (waiting_) {
            const bool missing = isMissing(waitingPreset_);
            if (missing && now - lastRequest_ < RESPONSE_TIMEOUT_MS) {
                return {NONE, 0, false};
            }
            waiting_ = false;
            cooling_ = true;
            lastFinished_ = now;
            if (missing) {
                return {TIMED_OUT, waitingPreset_, false};
            }
        }
        if (cooling_) {
            if (now - lastFinished_ < REQUEST_DELAY_MS) {
                return {NONE, 0, false};
            }
            cooling_ = false;
        }
        if (!active_) {
            if (now - lastCheck_ <= 3000) {
                return {NONE, 0, false};
            }
            if (!currentKnown) {
                if (!canSend) return {NONE, 0, false};
                lastCheck_ = now;
                return {REQUEST_CURRENT, 0, false};
            }
            lastCheck_ = now;
            active_ = true;
            foundMissing_ = false;
            nextPreset_ = 1;
        }
        while (nextPreset_ <= presetCount) {
            const int preset = nextPreset_;
            if (isMissing(preset)) {
                if (!canSend) return {NONE, 0, false};
                ++nextPreset_;
                foundMissing_ = true;
                waiting_ = true;
                waitingPreset_ = preset;
                lastRequest_ = now;
                return {REQUEST_HARDWARE, preset, false};
            }
            ++nextPreset_;
        }
        active_ = false;
        return {COMPLETE, 0, !foundMissing_};
    }

    void cancel() {
        active_ = false;
        waiting_ = false;
        cooling_ = false;
    }

    bool waiting() const { return waiting_; }

private:
    uint32_t lastCheck_ = 0;
    uint32_t lastRequest_ = 0;
    uint32_t lastFinished_ = 0;
    int nextPreset_ = 1;
    int waitingPreset_ = 0;
    bool active_ = false;
    bool waiting_ = false;
    bool cooling_ = false;
    bool foundMissing_ = false;
};

#endif
