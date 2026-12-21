#include "SparkLooperControl.h"
// TODO Reset bar and current beat count when switching to Looper mode
LooperSetting SparkLooperControl::looperSetting_;
int SparkLooperControl::currentBeat_ = 1;
int SparkLooperControl::currentBar_ = 1;
int SparkLooperControl::beatsPerBar_ = 4;
float SparkLooperControl::beatInterval_ = 500;
bool SparkLooperControl::beatOnOff_ = true;
bool SparkLooperControl::increaseBar_ = false;
bool SparkLooperControl::resetTrigger_ = true;
bool SparkLooperControl::looperStarted = false;
bool SparkLooperControl::isRecRunning_ = false;
bool SparkLooperControl::isRecAvailable_ = false;
bool SparkLooperControl::isPlaying_ = false;
bool SparkLooperControl::canRedo_ = false;
bool SparkLooperControl::canUndo_ = false;
int SparkLooperControl::loopCount_ = 0;
uint32_t SparkLooperControl::lastBeatTimestamp = 0;

SparkLooperControl::SparkLooperControl() {
    // looperSetting_ = new LooperSetting();
}

SparkLooperControl::~SparkLooperControl() {
}

void SparkLooperControl::init() {

    currentBar_ = 1;
    currentBeat_ = 1;
    increaseBar_ = false;
    beatInterval_ = 60000 / looperSetting_.bpm;
}

void SparkLooperControl::tick(uint32_t now) {
    if (looperSetting_.bpm > 0) {
        beatInterval_ = 60000.0f / looperSetting_.bpm;
    }
    if (resetTrigger_) {
        resetAt(now);
    }

    const uint32_t halfBeat = max(1U, static_cast<uint32_t>(ceilf(beatInterval_ / 2)));
    const uint32_t transitions = (now - lastBeatTimestamp) / halfBeat;
    if (transitions == 0) {
        return;
    }
    lastBeatTimestamp += transitions * halfBeat;
    uint32_t beats = (transitions / 2) + ((!beatOnOff_ && transitions % 2) ? 1 : 0);
    if (transitions % 2) {
        beatOnOff_ = !beatOnOff_;
    }
    if (looperStarted && beats > 0) {
        increaseBeat();
        --beats;
        if (beats > 0 && looperSetting_.bars > 0) {
            const uint32_t position = static_cast<uint32_t>(currentBeat_ - 1) + beats;
            const uint32_t completedBars = position / beatsPerBar_;
            currentBeat_ = position % beatsPerBar_ + 1;
            if (completedBars > 0) {
                currentBar_ = (currentBar_ + completedBars - 1) % looperSetting_.bars + 1;
            }
            increaseBar_ = currentBeat_ == beatsPerBar_;
        }
    }
}

void SparkLooperControl::stop() {
    looperStarted = false;
}

void SparkLooperControl::start() {
    looperStarted = true;
    lastBeatTimestamp = millis();
}

void SparkLooperControl::resetStatus() {
    isRecRunning_ = false;
    isRecAvailable_ = false;
    isPlaying_ = false;
    canUndo_ = false;
    canRedo_ = false;
    loopCount_ = 0;
    reset();
}

void SparkLooperControl::setMeasure(float measure) {
    stop();
    int totalBeat = floor(measure * beatsPerBar_ * totalBars());
    currentBar_ = (totalBeat / beatsPerBar_) + 1;
    currentBeat_ = (totalBeat % beatsPerBar_) + 1;

    // DEBUG_PRINTF("Current beat: %f, (%d) %d / %d \n", measure, totalBeat, currentBar_, currentBeat_);
}

string SparkLooperControl::getLooperStatus() {
    string str = "{ ";
    str = str + "Recording running: " + (isRecRunning_ ? "true" : "false");
    str += ", ";
    str = str + "Recording available: " + (isRecAvailable_ ? "true" : "false");
    str += ", ";
    str = str + "Is Playing: " + (isPlaying_ ? "true" : "false");
    str += ", ";
    str = str + "Redo available: " + (canRedo_ ? "true" : "false");
    str += " }";
    return str;
}

void SparkLooperControl::increaseBeat() {
    // DEBUG_PRINTLN("Beat increase");
    int totalBars = looperSetting_.bars;
    currentBeat_ = currentBeat_ % beatsPerBar_ + 1;
    if (increaseBar_) {
        currentBar_ = currentBar_ % totalBars + 1;
        increaseBar_ = false;
    }
    if (currentBeat_ == beatsPerBar_) {
        increaseBar_ = true;
    }
}

void SparkLooperControl::reset() {
    resetAt(millis());
}

void SparkLooperControl::resetAt(uint32_t now) {
    currentBeat_ = 1;
    currentBar_ = 1;
    increaseBar_ = false;
    resetTrigger_ = false;
    lastBeatTimestamp = now;
}
