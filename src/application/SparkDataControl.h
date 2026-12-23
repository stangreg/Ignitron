/*
 * SparkDataControl.h
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#ifndef SPARKDATACONTROL_H_
#define SPARKDATACONTROL_H_

#include "../Config_Definitions.h"
#include "SparkInputPort.h"
#include "../protocol/SparkInputQueue.h"
#include "SparkPlatform.h"
#include "SparkTransport.h"
#include "SparkKeyboardControl.h"
#include "SparkLooperControl.h"
#include "SparkLooperCommands.h"

#include <Arduino.h>
#include <bitset>
#include <stdexcept>
#include <vector>

#include "preset/SparkPresetRepository.h"
#include "preset/SparkPresetControl.h"
#include "SparkCommunication.h"
#include "SparkConnectionControl.h"
#include "SparkModeSettings.h"
#include "SparkBatteryMonitor.h"
#include "SparkButtonEvent.h"

#include "../shared/SparkTypes.h"

using namespace std;
using ByteVector = vector<byte>;

/**
 * @brief Coordinates application modes, Spark communication and user actions.
 *
 * The injected ports must outlive this object. Application and protocol state
 * are serviced by the Arduino loop; Bluetooth callbacks hand input to the
 * input port rather than mutating this state directly.
 */
class SparkDataControl {
public:
    SparkDataControl(SparkTransport &transport, SparkPlatform &platform,
                     SparkInputPort &input, SparkPresetStorage &storage);
    virtual ~SparkDataControl();

    /** Initialize the application using the boot mode and persisted settings.
     *  @return The operation mode actually selected.
     */
    OperationMode init(OperationMode opMode);
    void resetStatus();
    /** Advance APP-mode connection progress without waiting for the BLE task. */
    bool checkBLEConnection();
    bool isAmpConnected();
    bool isAppConnected(); // true if ESP in AMP mode and client is connected
    void startBLEServer();
    // static void onScanEnded(NimBLEScanResults results);

    // methods to process any data from Spark (process with SparkStreamReader and send ack if required)
    /** Process a received frame, update state and send any required ACKs. */
    void processSparkData(ByteVector &blk);

    // Check if a preset has been updated (via ack or from Spark)
    /** Service incoming data, command timeouts and cooperative preset reads. */
    void checkForUpdates();
    void updateLooper();

    bool getAmpName();
    bool getCurrentPresetNum();
    bool getSerialNumber();
    bool getFirmwareVersion();
    bool getHWChecksums();
    bool getCurrentPreset(int num);
    /**
     * Request the current preset, or defer the request while another preset
     * read or outgoing command is in flight.
     * @return True if the request was sent or deferred; false on send failure.
     */
    bool getCurrentPresetFromSpark();
    bool readHWPreset(int num);

    // Switch to a selected preset of the current bank
    bool switchPreset(int pre, bool isInitial);
    bool changeHWPreset(int preset);
    bool changePreset(Preset preset);
    /** Select an APP preset or choose an AMP editing slot, depending on mode. */
    bool selectPreset(int preset);
    void changeBank(bool increase);
    bool changeLooperPreset(bool increase);
    bool deletePreset();
    /** Dispatch a translated button event to the relevant application action. */
    void handleButtonEvent(const SparkButtonEvent &event);

    // Switch effect on/off
    bool switchEffectOnOff(const string &fxName, bool enable);
    bool toggleEffect(int fxIdentifier);

    bool toggleSubMode();
    bool toggleLooperAppMode();

    uint8_t lastKeyboardButtonPressed() const { return keyboardControl_.lastPressed(); }
    const string &lastKeyboardButtonPressedString() const { return keyboardControl_.lastPressedString(); }
    const KeyboardMapping &currentKeyboard() const { return keyboardControl_.getCurrentKeyboard(); }
    void nextKeyboard() { keyboardControl_.getNextKeyboard(); }
    void previousKeyboard() { keyboardControl_.getPreviousKeyboard(); }
    void resetKeyboardChangeIndicator() { keyboardControl_.resetChanged(); }

    const bool ampNameReceived() const { return ampNameReceived_; }

    OperationMode operationMode() const { return operationMode_; }

    const SparkLooperControl &looperControl() const { return looperControl_; }
    const SparkPresetControl &presetControl() const { return presetControl_; }

    bool isInitBoot() const { return isInitBoot_; }
    void completeInitialBoot() { isInitBoot_ = false; }

    const BTMode currentBTMode() const { return currentBTMode_; }

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    BatteryLevel batteryLevel() const { return battery_.level(); }
#endif

    // Set/get button mode
    SubMode subMode() const { return subMode_; }

    bool keyboardChanged() const { return keyboardControl_.changed(); }
    void resetPresetEditResponse() { presetControl_.resetPresetEditResponse(); }
    const SparkStatus &status() const { return statusObject; }
    bool takeVolumeChanged() {
        const bool changed = statusObject.isVolumeChanged();
        if (changed) statusObject.resetVolumeUpdateFlag();
        return changed;
    }

    int getMaxChunkSize(int direction);
    int getMaxBlockSize(int direction);

    // Functions for Spark AMP (Server mode)
    // void receiveSparkWrite(const ByteVector& blk);
    void switchSubMode(SubMode subMode);
    /** In AMP mode, persist the alternate server transport and restart. */
    void toggleBTMode();

    bool sparkLooperCommand(LooperCommand command);
    bool sparkLooperStopAll();
    bool sparkLooperStopPlaying();
    bool sparkLooperPlay();

    bool sparkLooperRec();
    bool sparkLooperDub();
    bool sparkLooperRetry();
    bool sparkLooperStopRec();
    bool sparkLooperUndo();
    bool sparkLooperRedo();
    bool sparkLooperDeleteAll();
    bool sparkLooperStopRecAndPlay();

    bool sparkLooperPlayStop();
    bool sparkLooperRecDub();
    bool sparkLooperUndoRedo();

    bool sparkLooperGetStatus();
    bool sparkLooperGetConfig();
    bool sparkLooperGetRecordStatus();

    void tapTempoButton();

    bool switchTuner(bool on);

    bool processAction();
    // Functions for Looper/Keyboard mode
    void sendButtonPressAsKeyboard(keyboardKeyDefinition key);
    void resetLastKeyboardButtonPressed();

    void restartESP(bool resetSparkMode = false);

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    // Battery level
    void updateBatteryLevel();
#endif

private:
    OperationMode operationMode_ = SPARK_MODE_APP;

    SparkPlatform &platform_;
    SparkStatus statusObject;
    SparkCommunication communication_;
    SparkConnectionControl connection_;
    SparkModeSettings modeSettings_;
    SparkPresetControl presetControl_;
    SparkKeyboardControl keyboardControl_;
    SparkLooperControl looperControl_;
    SparkLooperCommands looperCommands_{looperControl_};

    // Button data
    SubMode subMode_ = SUB_MODE_PRESET;

    bool ampNameReceived_ = false;
    bool ampCacheInitialized_ = false;
    bool ampCacheValidated_ = false;
    uint32_t lastAmpCacheRequest_ = 0;
    bool currentPresetRequestPending_ = false;
    bool currentPresetRequestDeferred_ = false;
    byte currentPresetRequestNumber_ = 0;
    uint32_t currentPresetRequestStarted_ = 0;
    bool currentPresetRequestNumberValid_ = false;
    std::bitset<256> staleCurrentPresetRequests_;
    byte presetChangeNumber_ = 0;
    bool presetChangeNumberValid_ = false;

    // static LooperSetting *looperSetting_;

    // Messages to send to Spark
    vector<CmdData> currentMsg;

    // Spark AMP mode

    BTMode currentBTMode_ = BT_MODE_BLE;
    AmpType sparkAmpType = AMP_TYPE_40;
    string sparkAmpName = AMP_NAME_SPARK_40;
    ByteVector checksums;

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    // Battery level
    SparkBatteryMonitor battery_;
#endif

    // keep track which HW presets have been read so far
    bool isInitBoot_ = true;
    bool serviceIncoming();
    bool triggerCommand(vector<CmdData> &msg);
    bool sendNextRequest();
    bool executePresetAction(const SparkPresetControl::Action &action);
    bool executeLooperAction(SparkLooperCommands::Action action);

    // Retrieves the current preset from Spark (required for HW presets)
    void setAmpParameters();
    void initializeAmpCache();
    bool readPresetChecksums();

    // methods to process any data from Spark (process with SparkStreamReader and send ack if required)
    void handleAmpModeRequest();
    void handleAppModeResponse();
    void handleIncomingAck();

    // Read in all HW presets

    bool updateLooperSettings();
    void updateLooperCommand(byte lastCommand);
};

#endif /* SPARKDATACONTROL_H_ */
