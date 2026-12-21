/*
 * SparkDataControl.h
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#ifndef SPARKDATACONTROL_H_
#define SPARKDATACONTROL_H_

#include "CircularBuffer.h"
#include "Config_Definitions.h"
#include "SparkCommandQueue.h"
#include "SparkInputQueue.h"
#include "SparkBLEKeyboard.h"
#include "SparkBTControl.h"
#include "SparkKeyboardControl.h"
#include "SparkLooperControl.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdexcept>
#include <vector>

#include "SparkMessage.h"
#include "SparkPresetBuilder.h"
#include "SparkPresetControl.h"
#include "SparkStreamReader.h"

#include "SparkTypes.h"

using namespace std;
using ByteVector = vector<byte>;

class SparkBTControl;
class SparkDataControl {
public:
    SparkDataControl();
    virtual ~SparkDataControl();

    OperationMode init(OperationMode opMode);
    void resetStatus();
    bool checkBLEConnection();
    bool isAmpConnected();
    bool isAppConnected(); // true if ESP in AMP mode and client is connected
    void startBLEServer();
    // static void onScanEnded(NimBLEScanResults results);

    // Callback function when Spark notifies about a changed characteristic
    static void bleNotificationCallback(NimBLERemoteCharacteristic *pRemoteCharacteristic,
                                        uint8_t *pData, size_t length, bool isNotify);

    static void queueMessage(ByteVector &blk);
    static void queueDisconnect();
    // methods to process any data from Spark (process with SparkStreamReader and send ack if required)
    void processSparkData(ByteVector &blk);

    // Check if a preset has been updated (via ack or from Spark)
    void checkForUpdates();
    void updateLooper();

    bool getAmpName();
    bool getCurrentPresetNum();
    bool getSerialNumber();
    bool getFirmwareVersion();
    bool getHWChecksums();
    bool getCurrentPreset(int num);
    bool getCurrentPresetFromSpark();
    void readHWPreset(int num);

    // Switch to a selected preset of the current bank
    bool switchPreset(int pre, bool isInitial);
    bool changeHWPreset(int preset);
    bool changePreset(Preset preset);

    // Switch effect on/off
    bool switchEffectOnOff(const string &fxName, bool enable);
    bool toggleEffect(int fxIdentifier);

    bool toggleSubMode();
    bool toggleLooperAppMode();

    uint8_t lastKeyboardButtonPressed() const { return lastKeyboardButtonPressed_; }
    string lastKeyboardButtonPressedString() const { return lastKeyboardButtonPressedString_; }
    KeyboardMapping &currentKeyboard() const { return keyboardControl->getCurrentKeyboard(); }
    KeyboardMapping nextKeyboard() {
        keyboardChanged_ = true;
        return keyboardControl->getNextKeyboard();
    }

    KeyboardMapping previousKeyboard() {
        keyboardChanged_ = true;
        return keyboardControl->getPreviousKeyboard();
    }

    void resetKeyboardChangeIndicator() { keyboardChanged_ = false; }

    const bool ampNameReceived() const { return ampNameReceived_; }

    const OperationMode &operationMode() const { return operationMode_; }
    OperationMode &operationMode() { return operationMode_; }

    SparkLooperControl &looperControl() { return looperControl_; }
    SparkPresetControl &presetControl() { return presetControl_; }
    const SparkPresetControl &presetControl() const { return presetControl_; }

    bool &isInitBoot() { return isInitBoot_; }

    const BTMode currentBTMode() const { return currentBTMode_; }

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    const BatteryLevel batteryLevel() const { return batteryLevel_; }
#endif

    // Set/get button mode
    const SubMode &subMode() const { return subMode_; }
    SubMode &subMode() { return subMode_; }

    bool &keyboardChanged() { return keyboardChanged_; }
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
    const SparkStreamReader &getSSR() const { return sparkSsr; }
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

    SparkBTControl *bleControl = nullptr;
    SparkStatus statusObject;
    SparkStreamReader sparkSsr;
    SparkPresetControl presetControl_{statusObject};
    SparkMessage sparkMsg;
    SparkKeyboardControl *keyboardControl = nullptr;
    SparkLooperControl looperControl_;

    SparkBLEKeyboard bleKeyboard;

    // TODO: Put settings into proper config file
    string btModeFileName = "/config/BTMode.config";
    string sparkModeFileName = "/config/SparkMode.config";

    // Button data
    SubMode subMode_ = SUB_MODE_PRESET;
    uint8_t lastKeyboardButtonPressed_ = 0;
    string lastKeyboardButtonPressedString_ = "";
    bool keyboardChanged_ = false;

    unsigned long lastTapButtonPressed_ = 0;
    const int tapButtonThreshold_ = 2000;
    int tapEntrySize = 5;
    CircularBuffer tapEntries{tapEntrySize};
    bool recordStartFlag = false;

    bool ampNameReceived_ = false;
    const unsigned int updateAmpBatteryInterval = 60000; // Update battery status every minute
    unsigned int lastAmpBatteryUpdate = 0;               // When battery level was last updated

    // static LooperSetting *looperSetting_;

    // Messages to send to Spark
    vector<CmdData> currentMsg;
    vector<CmdData> ackMsg;
    bool customPresetNumberChangePending = false;

    // Spark AMP mode

    BTMode currentBTMode_ = BT_MODE_BLE;
    ByteVector currentBTMsg;
    AmpType sparkAmpType = AMP_TYPE_40;
    string sparkAmpName = AMP_NAME_SPARK_40;
    bool withDelay = false;
    ByteVector checksums;

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    // Battery level
    BatteryLevel batteryLevel_ = BATTERY_LEVEL_0;
#endif

    // keep track which HW presets have been read so far
    bool isInitBoot_ = true;
    byte specialMsgNum = 0xEE;

    byte nextMessageNum = 0x01;
    static SparkInputQueue msgQueue;
    static SemaphoreHandle_t msgQueueMutex;
    bool recoveringInputOverflow_ = false;
    SparkCommandQueue commandQueue;
    deque<AckData> pendingLooperAcks;

    bool sendMessageToBT(ByteVector &msg);
    bool serviceIncoming();
    bool triggerCommand(vector<CmdData> &msg);
    bool sendNextRequest();

    // Retrieves the current preset from Spark (required for HW presets)
    void setAmpParameters();
    void readPresetChecksums();

    // methods to process any data from Spark (process with SparkStreamReader and send ack if required)
    void handleSendingAck(const tuple<bool, byte, byte> &ack);
    void handleAmpModeRequest();
    void handleAppModeResponse();
    void handleIncomingAck();

    // Read in all HW presets
    void readOpModeFromFile();
    void readBTModeFromFile();

    bool updateLooperSettings();
    void updateLooperCommand(byte lastCommand);
};

#endif /* SPARKDATACONTROL_H_ */
