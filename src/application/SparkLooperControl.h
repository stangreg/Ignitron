/*
 * SparkLooperControl.h
 *
 *  Created on: 22.09.2024
 *      Author: stangreg
 */

#ifndef SPARKLOOPERCONTROL_H_
#define SPARKLOOPERCONTROL_H_

#include "../shared/CircularBuffer.h"
#include "../Config_Definitions.h"
#include "../shared/SparkTypes.h"
#include <Arduino.h>

using namespace std;

/**
 * @brief Maintains looper settings, playback state and beat timing.
 *
 * tick() advances timing from a caller-supplied millisecond clock. Command
 * sequencing is handled separately by SparkLooperCommands.
 */
class SparkLooperControl {

public:
    enum Action {
        STOP_ALL, STOP_PLAYING, PLAY, RECORD, STOP_RECORD_AND_PLAY, DUB,
        STOP_RECORD, UNDO, REDO, NO_ACTION
    };

    SparkLooperControl();
    virtual ~SparkLooperControl();

    const LooperSetting &looperSetting() const { return looperSetting_; }

    const int currentBeat() const { return currentBeat_; }
    const int currentBar() const { return currentBar_; }
    const int totalBars() const { return looperSetting_.bars; }
    const int bpm() const { return looperSetting_.bpm; }
    const int beatOnOff() const { return beatOnOff_; }
    void init();
    void tick(uint32_t now);
    void stop();
    void start();
    void reset();
    void triggerReset() { resetTrigger_ = true; }

    void changeSettingBpm(int bpm) { looperSetting_.setBpm(bpm); }
    void changeSettingBars() { looperSetting_.cycleBars(); }
    void toggleSettingClick() { looperSetting_.toggleClick(); }
    void toggleSettingCount() { looperSetting_.toggleCount(); }
    void resetSetting() { looperSetting_.reset(); }
    void resetStatus();
    void applyCommand(byte command);
    void applyLoopCount(int count) {
        loopCount_ = count;
        if (count > 0) isRecAvailable_ = true;
    }
    Action playStopAction() const;
    Action recDubAction() const;
    Action undoRedoAction() const;
    void tapTempo(uint32_t now);
    void resetTapTempo();
    void setLooperSetting(LooperSetting setting) { looperSetting_ = setting; }
    void setCurrentBar(int bar) { currentBar_ = bar; }
    void resetChangePending() { looperSetting_.changePending = false; }
    void setMeasure(float measure);
    // TODO Flags seem not to be set correctly. Check also methods in DataControl
    // First draft: Print flags when button is pressed (or when these values are changed);
    const bool &isRecRunning() const { return isRecRunning_; }
    const bool &isRecAvailable() const { return isRecAvailable_; }
    const bool &isPlaying() const { return isPlaying_; }
    const bool &canRedo() const { return canRedo_; }
    const bool canUndo() const { return loopCount_ > 1; }
    const int &loopCount() const { return loopCount_; }

    bool &isRecRunning() { return isRecRunning_; }
    bool &isRecAvailable() { return isRecAvailable_; }
    bool &isPlaying() { return isPlaying_; }
    bool &canRedo() { return canRedo_; }
    int &loopCount() { return loopCount_; }

    string getLooperStatus();

private:
    LooperSetting looperSetting_;

    bool looperStarted = false;

    int currentBeat_ = 1;
    int currentBar_ = 1;

    int beatsPerBar_ = 4;
    bool increaseBar_ = false;

    float beatInterval_ = 500;
    uint32_t lastBeatTimestamp = 0;
    bool beatOnOff_ = true;

    bool resetTrigger_ = true;

    bool isRecRunning_ = false;
    bool isRecAvailable_ = false;
    bool isPlaying_ = false;
    bool canRedo_ = false;
    bool canUndo_ = false;
    int loopCount_ = 0;
    uint32_t lastTapButtonPressed_ = 0;
    CircularBuffer tapEntries_{5};

    void increaseBeat();
    void resetAt(uint32_t now);
};

#endif /* SPARKLOOPERTIMER_H_ */