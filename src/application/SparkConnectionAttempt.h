#ifndef SPARK_CONNECTION_ATTEMPT_H
#define SPARK_CONNECTION_ATTEMPT_H

#include <atomic>

/**
 * @brief Atomic handoff of one asynchronous connection attempt's result.
 *
 * begin() accepts only an idle attempt. Taking a completed result returns
 * the state to idle; taking a running result does not cancel the attempt.
 */
class SparkConnectionAttempt {
public:
    /** State shared between the connection task and its consumer. */
    enum State { IDLE, RUNNING, SUCCEEDED, FAILED };

    bool begin() {
        State expected = IDLE;
        return state_.compare_exchange_strong(expected, RUNNING);
    }

    void finish(bool success) {
        state_.store(success ? SUCCEEDED : FAILED);
    }

    State takeResult() {
        State state = state_.load();
        if (state == SUCCEEDED || state == FAILED) {
            state_.store(IDLE);
        }
        return state;
    }

private:
    std::atomic<State> state_{IDLE};
};

#endif
