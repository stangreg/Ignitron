/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#include "SparkDataControl.h"
#include "SparkAmpResponder.h"
#include "SparkAppResponseHandler.h"

SparkDataControl::SparkDataControl(SparkTransport &transport, SparkPlatform &platform,
                                   SparkInputPort &input, SparkPresetStorage &storage)
    : platform_(platform), communication_(transport, input), connection_(transport),
      modeSettings_(storage), presetControl_(statusObject, storage) {}

SparkDataControl::~SparkDataControl() {}

OperationMode SparkDataControl::init(OperationMode opModeInput) {
    operationMode_ = opModeInput;

    if (!communication_.init()) {
        Serial.println("Failed to create Spark message queue mutex");
        abort();
    }

    looperControl_.resetTapTempo();

    modeSettings_.readOperationMode(operationMode_);
    presetControl_.init(operationMode_);

    switch (operationMode_) {
    case SPARK_MODE_APP:
        platform_.initKeyboard(true);
        connection_.startAmpClient();
        DEBUG_PRINTLN("Starting regular check for empty HW presets.");

        break;
    case SPARK_MODE_AMP:
        modeSettings_.readBTMode(currentBTMode_);
        connection_.startServer(currentBTMode_);
        readPresetChecksums();
        break;
    case SPARK_MODE_KEYBOARD:
        platform_.initKeyboard(false);
        break;
    }

    return operationMode_;
}

void SparkDataControl::switchSubMode(SubMode subMode) {
    // TODO: Check if that works fine
    if (subMode == SUB_MODE_LOOPER) {
        platform_.startKeyboard();
    } else {
        platform_.stopKeyboard();
    }
    // Switch off tuner mode at amp if was enabled before but is not matching current subMode
    if (subMode_ == SUB_MODE_TUNER && subMode_ != subMode) {
        switchTuner(false);
    }
    if (subMode == SUB_MODE_TUNER) {
        switchTuner(true);
    }
    subMode_ = subMode;
    presetControl_.updatePendingWithActive();
}

bool SparkDataControl::toggleSubMode() {

    if (!processAction() || operationMode_ == SPARK_MODE_AMP) {
        Serial.println("Spark Amp not connected or in AMP mode, doing nothing.");
        return false;
    }

    Serial.print("Switching to ");
    if (operationMode_ == SPARK_MODE_APP) {
        switch (subMode_) {
        case SUB_MODE_FX:
            Serial.println("PRESET mode");
            subMode_ = SUB_MODE_PRESET;
            break;
        case SUB_MODE_PRESET:
            Serial.println("FX mode");
            subMode_ = SUB_MODE_FX;
            presetControl_.updatePendingWithActive();
            break;
        case SUB_MODE_LOOP_CONTROL:
            Serial.println("Looper CONFIG mode");
            subMode_ = SUB_MODE_LOOP_CONFIG;
            break;
        case SUB_MODE_LOOP_CONFIG:
            Serial.println("Looper CONTROL mode");
            subMode_ = SUB_MODE_LOOP_CONTROL;
            presetControl_.updatePendingWithActive();
            break;
        default:
            Serial.println("Unexpected mode. Defaulting to PRESET mode");
            subMode_ = SUB_MODE_PRESET;
            break;
        } // SWITCH
    }
    return true;
}

bool SparkDataControl::toggleLooperAppMode() {

    if (operationMode_ == SPARK_MODE_AMP || !processAction()) {
        Serial.println("Spark Amp not connected or in AMP mode, doing nothing.");
        return false;
    }
    SubMode newSubMode;
    Serial.print("Switching to ");
    switch (subMode_) {
    case SUB_MODE_PRESET:
    case SUB_MODE_FX:
        Serial.println("LOOPER mode");
        if (sparkAmpName == AMP_NAME_SPARK_2) {
            newSubMode = SUB_MODE_LOOP_CONTROL;
            looperControl_.stop();
            looperControl_.reset();
            sparkLooperGetConfig();
            sparkLooperGetStatus();
        } else {
            newSubMode = SUB_MODE_LOOPER;
        }
        break;
    case SUB_MODE_LOOPER:
    case SUB_MODE_SPK_LOOPER:
        Serial.println("APP mode");
        newSubMode = SUB_MODE_PRESET;
        looperControl_.triggerReset();
        break;
    default:
        Serial.println("Unexpected mode. Defaulting to APP mode");
        newSubMode = SUB_MODE_PRESET;
        break;
    } // SWITCH
    switchSubMode(newSubMode);
    return true;
}

void SparkDataControl::restartESP(bool resetSparkMode) {
    // RESET Ignitron
    Serial.print("!!! Restarting !!! ");
    if (resetSparkMode) {
        Serial.print("Resetting Spark mode");
        if (!modeSettings_.clearOperationMode()) {
            Serial.println("Failed to remove Spark mode config; restart cancelled.");
            return;
        }
    }
    Serial.println();
    platform_.restart();
}

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
void SparkDataControl::updateBatteryLevel() {
    battery_.update(platform_, statusObject);
}
#endif

void SparkDataControl::resetStatus() {
    Serial.println("Resetting Status");
    ampNameReceived_ = false;
    ampCacheInitialized_ = false;
    ampCacheValidated_ = false;
    lastAmpCacheRequest_ = millis();
    isInitBoot_ = true;
    operationMode_ = SPARK_MODE_APP;
    subMode_ = SUB_MODE_PRESET;
    presetControl_.cancelPresetChange();
    sparkAmpType = AMP_TYPE_40;
    sparkAmpName = "Spark 40";
#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    battery_.reset();
#endif
    communication_.reset();
    currentPresetRequestPending_ = false;
    currentPresetRequestDeferred_ = false;
    currentPresetRequestNumberValid_ = false;
    presetChangeNumberValid_ = false;
    staleCurrentPresetRequests_.reset();
    statusObject.resetStatus();
    presetControl_.resetStatus();
}

/////////////////////////////////////////////////////////
// SPARK COMMUNICATION CONTROL
/////////////////////////////////////////////////////////

void SparkDataControl::setAmpParameters() {

    DEBUG_PRINTF("Amp name: %s\n", sparkAmpName.c_str());
    presetControl_.setAmpParameters(sparkAmpName);
}

void SparkDataControl::initializeAmpCache() {
    if (ampCacheInitialized_ || statusObject.ampName().empty() ||
        statusObject.ampSerialNumber().empty()) return;
    setAmpParameters();
    ampCacheInitialized_ = true;
    lastAmpCacheRequest_ = millis();
    if (!getHWChecksums()) {
        Serial.println("Failed to request hardware preset checksums; will retry.");
    }
}

bool SparkDataControl::readPresetChecksums() {
    SparkPresetControl &presetControl = presetControl_;
    checksums.clear();
    for (int i = 1; i <= PRESETS_PER_BANK; i++) {
        Preset preset = presetControl.getAmpCompatiblePreset(1, i);
        if (preset.isEmpty || preset.pedals.size() != Preset::numberOfPedals) {
            Serial.printf("Cannot calculate checksum for AMP preset %d: no valid preset is available.\n", i);
            checksums.clear();
            return false;
        }
        checksums.push_back(communication_.message().getPresetChecksum(preset));
    }
    return true;
}

void SparkDataControl::checkForUpdates() {

    if (serviceIncoming()) {
        return;
    }
    if (communication_.checkTimeout()) {
        presetControl_.cancelPresetChange();
        presetChangeNumberValid_ = false;
        return;
    }
    if (currentPresetRequestPending_ &&
        static_cast<uint32_t>(millis() - currentPresetRequestStarted_) >=
            SparkPresetPoller::RESPONSE_TIMEOUT_MS) {
        Serial.println("Timed out reading current preset.");
        staleCurrentPresetRequests_.set(currentPresetRequestNumber_);
        currentPresetRequestPending_ = false;
        currentPresetRequestNumberValid_ = false;
        communication_.discardPartialResponse();
    }

    if (presetControl_.checkForUpdates(operationMode_)) getCurrentPresetFromSpark();

    looperCommands_.tick([this](const SparkLooperCommands::Request &request) {
        return request.status ? sparkLooperGetStatus() : sparkLooperCommand(request.command);
    });

    if (statusObject.isLooperSettingUpdated()) {
        looperControl_.setLooperSetting(statusObject.currentLooperSetting());
        statusObject.resetLooperSettingUpdateFlag();
    }

    const LooperSetting &looperSetting = looperControl_.looperSetting();
    if (looperSetting.changePending) {
        updateLooperSettings();
        looperControl_.resetChangePending();
    }

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
#if BATTERY_TYPE == BATTERY_TYPE_AMP
    if (battery_.shouldPollAmp(millis())) {
        Serial.println("Reading current battery level");
        currentMsg = communication_.message().getAmpStatus(communication_.nextMessageNumber());
        triggerCommand(currentMsg);
    }
#endif
#endif

    if (operationMode_ == SPARK_MODE_AMP) {

        ByteVector frame;
        SparkCommunication::InputResult result;
        while ((result = communication_.pollClassic(frame)) == SparkCommunication::FRAME) {
            processSparkData(frame);
            frame.clear();
        }
        if (result == SparkCommunication::RESET) presetControl_.cancelPresetChange();
    }
    if (operationMode_ == SPARK_MODE_APP) {
        if (processAction() && !ampCacheValidated_ && communication_.outgoingIdle() &&
            static_cast<uint32_t>(millis() - lastAmpCacheRequest_) >=
                SparkPresetPoller::RESPONSE_TIMEOUT_MS) {
            lastAmpCacheRequest_ = millis();
            if (statusObject.ampSerialNumber().empty()) {
                Serial.println("Waiting for amp serial number; requesting it again.");
                getSerialNumber();
            } else if (statusObject.ampName().empty()) {
                Serial.println("Waiting for amp name; requesting it again.");
                getAmpName();
            } else if (ampCacheInitialized_) {
                Serial.println("Waiting for hardware preset checksums; requesting them again.");
                getHWChecksums();
            } else {
                initializeAmpCache();
            }
        }
        // Give foreground commands priority and never overlap current and cache reads.
        const SparkPresetPoller::Action action = presetControl_.pollMissingHWPresets(
            millis(), processAction() && ampCacheValidated_, communication_.outgoingIdle() &&
                !currentPresetRequestPending_ && !currentPresetRequestDeferred_);
        if (action.type == SparkPresetPoller::REQUEST_CURRENT) {
            getCurrentPresetFromSpark();
        } else if (action.type == SparkPresetPoller::REQUEST_HARDWARE) {
            if (!readHWPreset(action.preset)) presetControl_.cancelHWRead();
        } else if (action.type == SparkPresetPoller::TIMED_OUT) {
            Serial.printf("Timed out reading HW preset %d; will retry.\n", action.preset);
            communication_.discardPartialResponse();
        }
        if (currentPresetRequestDeferred_ && processAction() && !currentPresetRequestPending_ &&
            !presetControl_.hardwareReadPending() && communication_.outgoingIdle()) {
            currentPresetRequestDeferred_ = false;
            if (!getCurrentPresetFromSpark()) {
                Serial.println("Failed to send deferred current preset request.");
            }
        }
    }
}

void SparkDataControl::processSparkData(ByteVector &blk) {

    /*DEBUG_PRINT("Received data: ");
    DEBUG_PRINTVECTOR(blk);
    DEBUG_PRINTLN();
    */
    ByteVector pending;
    ByteVector *frame = &blk;
    while (true) {
        const SparkSession::Input input = communication_.receive(*frame);
        const MessageProcessStatus retCode = input.status;
        if (retCode == MSG_PROCESS_RES_INVALID) {
            Serial.println("Invalid Spark message frame");
            return;
        }
        const bool presetResponse = retCode == MSG_PROCESS_RES_COMPLETE &&
            communication_.event().type() == MSG_TYPE_PRESET;
        const bool currentResponse = presetResponse && currentPresetRequestNumberValid_ &&
            communication_.event().number() == currentPresetRequestNumber_;
        // A late current-preset response must not undo a newer preset selection.
        const bool staleCurrentResponse = presetResponse &&
            staleCurrentPresetRequests_.test(communication_.event().number());
        if (retCode == MSG_PROCESS_RES_COMPLETE && currentPresetRequestNumberValid_ &&
            communication_.event().type() == MSG_TYPE_HWPRESET &&
            communication_.event().number() != SparkCommunication::SPECIAL_MESSAGE_NUMBER) {
            staleCurrentPresetRequests_.set(currentPresetRequestNumber_);
        }
        if ((retCode == MSG_PROCESS_RES_COMPLETE || retCode == MSG_PROCESS_RES_REQUEST) &&
            !staleCurrentResponse) {
            statusObject.apply(communication_.event());
        }
        if (currentResponse) {
            currentPresetRequestPending_ = false;
            currentPresetRequestNumberValid_ = false;
        }
        if (staleCurrentResponse) {
            staleCurrentPresetRequests_.reset(communication_.event().number());
            Serial.println("Ignoring stale current preset response.");
        }
        communication_.sendAck(input.acknowledgment, operationMode_);
        if (retCode == MSG_PROCESS_RES_REQUEST && operationMode_ == SPARK_MODE_AMP) {
            handleAmpModeRequest();
        }
        if (retCode == MSG_PROCESS_RES_COMPLETE && !staleCurrentResponse) {
            handleAppModeResponse();
        }

        handleIncomingAck();
        if (retCode != MSG_PROCESS_RES_COMPLETE && retCode != MSG_PROCESS_RES_REQUEST) return;
        frame = &pending;
    }
}

bool SparkDataControl::processAction() {

    if (operationMode_ == SPARK_MODE_AMP) {
        return true;
    }
    return isAmpConnected();
}

bool SparkDataControl::getCurrentPresetFromSpark() {
    if (operationMode_ == SPARK_MODE_APP && processAction() &&
        (currentPresetRequestPending_ || presetControl_.hardwareReadPending() ||
         !communication_.outgoingIdle())) {
        currentPresetRequestDeferred_ = true;
        return true;
    }
    int hwPreset = -1;
    const byte number = communication_.nextMessageNumber();
    currentMsg = communication_.message().getCurrentPreset(number, hwPreset);
    Serial.println("Getting current preset from Spark");
    if (!triggerCommand(currentMsg)) return false;
    if (operationMode_ == SPARK_MODE_APP) {
        currentPresetRequestDeferred_ = false;
        currentPresetRequestPending_ = true;
        currentPresetRequestNumber_ = number;
        currentPresetRequestNumberValid_ = true;
        if (presetChangeNumberValid_) staleCurrentPresetRequests_.set(number);
        else staleCurrentPresetRequests_.reset(number);
        currentPresetRequestStarted_ = millis();
    }
    return true;
}

bool SparkDataControl::switchPreset(int pre, bool isInitial) {
    return executePresetAction(presetControl_.switchPreset(pre, isInitial, operationMode_));
}

bool SparkDataControl::executePresetAction(const SparkPresetControl::Action &action) {
    switch (action.type) {
    case SparkPresetControl::Action::TOGGLE_DRIVE: return toggleEffect(INDEX_FX_DRIVE);
    case SparkPresetControl::Action::CHANGE_HARDWARE: return changeHWPreset(action.presetNumber);
    case SparkPresetControl::Action::CHANGE_CUSTOM: return changePreset(presetControl_.pendingPreset());
    case SparkPresetControl::Action::NONE: return false;
    }
    Serial.println("Unknown preset action.");
    return false;
}

bool SparkDataControl::selectPreset(int preset) {
    if (!processAction()) {
        Serial.println("Action not meeting requirements, ignoring.");
        return false;
    }
    if (operationMode_ == SPARK_MODE_APP) {
        switchPreset(preset, false);
    } else if (operationMode_ == SPARK_MODE_AMP) {
        presetControl_.processPresetEdit(preset);
    }
    return true;
}

void SparkDataControl::changeBank(bool increase) {
    if (!processAction()) return;
    if (increase) presetControl_.increaseBank(operationMode_);
    else presetControl_.decreaseBank(operationMode_);
}

bool SparkDataControl::changeLooperPreset(bool increase) {
    const bool connected = processAction();
    return executePresetAction(increase
        ? presetControl_.increasePresetLooper(operationMode_, subMode_, connected)
        : presetControl_.decreasePresetLooper(operationMode_, subMode_, connected));
}

bool SparkDataControl::deletePreset() {
    return presetControl_.handleDeletePreset(operationMode_);
}

void SparkDataControl::handleButtonEvent(const SparkButtonEvent &event) {
    using Event = SparkButtonEvent;
    switch (event.type) {
    case Event::KEYBOARD_KEY: {
        const keyboardKeyDefinition *key =
            SparkKeyboardControl::keyboardKey(currentKeyboard(), event.value, event.longPress);
        if (key) sendButtonPressAsKeyboard(*key);
        else Serial.println("ERROR: Keyboard index out of bounds");
        break;
    }
    case Event::TOGGLE_LOOP: toggleLooperAppMode(); break;
    case Event::TOGGLE_BLUETOOTH: toggleBTMode(); break;
    case Event::TOGGLE_TUNER:
        switchSubMode(subMode_ == SUB_MODE_TUNER ? SUB_MODE_PRESET : SUB_MODE_TUNER);
        break;
    case Event::PREVIOUS_LOOPER_PRESET: changeLooperPreset(false); break;
    case Event::NEXT_LOOPER_PRESET: changeLooperPreset(true); break;
    case Event::LOOPER_ACTION:
        switch (static_cast<Event::LooperAction>(event.value)) {
        case Event::RECORD_DUB: sparkLooperRecDub(); break;
        case Event::PLAY_STOP: sparkLooperPlayStop(); break;
        case Event::UNDO_REDO: sparkLooperUndoRedo(); break;
        case Event::RECORD_STATUS: sparkLooperGetRecordStatus(); break;
        case Event::TAP_TEMPO: tapTempoButton(); break;
        case Event::LOOPER_STATUS: sparkLooperGetStatus(); break;
        case Event::DELETE_RECORDING: sparkLooperDeleteAll(); break;
        case Event::CHANGE_BARS: looperControl_.changeSettingBars(); break;
        case Event::TOGGLE_COUNT: looperControl_.toggleSettingCount(); break;
        case Event::TOGGLE_CLICK: looperControl_.toggleSettingClick(); break;
        case Event::RESET_SETTINGS: looperControl_.resetSetting(); break;
        default: Serial.println("Unknown looper button action."); break;
        }
        break;
    case Event::SELECT_PRESET: selectPreset(event.value); break;
    case Event::PREVIOUS_BANK: changeBank(false); break;
    case Event::NEXT_BANK: changeBank(true); break;
    case Event::TOGGLE_SUBMODE: toggleSubMode(); break;
    case Event::DELETE_PRESET: deletePreset(); break;
    case Event::RESET_DEVICE: restartESP(true); break;
    case Event::TOGGLE_EFFECT:
        if (event.value >= INDEX_FX_NOISEGATE && event.value <= INDEX_FX_REVERB)
            toggleEffect(event.value);
        else
            Serial.println("Invalid effect button.");
        break;
    case Event::PREVIOUS_KEYBOARD: previousKeyboard(); break;
    case Event::NEXT_KEYBOARD: nextKeyboard(); break;
    case Event::NONE: break;
    }
}

bool SparkDataControl::changeHWPreset(int preset) {

    if (!presetControl_.prepareHardwarePreset(preset)) return false;
    const byte number = communication_.nextMessageNumber();
    currentMsg = communication_.message().changeHardwarePreset(number, preset);
    if (!triggerCommand(currentMsg)) return false;
    presetControl_.beginPresetChange(false);
    presetChangeNumber_ = number;
    presetChangeNumberValid_ = true;
    if (currentPresetRequestNumberValid_) staleCurrentPresetRequests_.set(currentPresetRequestNumber_);
    return true;
}

bool SparkDataControl::changePreset(Preset preset) {
    const byte number = communication_.nextMessageNumber();
    currentMsg = communication_.message().changePreset(preset, DIR_TO_SPARK, number);
    if (triggerCommand(currentMsg)) {
        presetControl_.beginPresetChange(true);
        presetChangeNumber_ = number;
        presetChangeNumberValid_ = true;
        if (currentPresetRequestNumberValid_) staleCurrentPresetRequests_.set(currentPresetRequestNumber_);
        return true;
    }
    return false;
}

bool SparkDataControl::switchEffectOnOff(const string &fxName, bool enable) {

    presetControl_.switchFXOnOff(fxName, enable);
    currentMsg = communication_.message().turnEffectOnOff(communication_.nextMessageNumber(), fxName, enable);

    return triggerCommand(currentMsg);
}

bool SparkDataControl::toggleEffect(int fxIdentifier) {

    Preset activePreset = presetControl_.activePreset();
    if (!processAction() || operationMode_ == SPARK_MODE_AMP) {
        Serial.println("Not connected to Spark Amp or in AMP mode, doing nothing.");
        return false;
    }
    if (activePreset.isEmpty) {
        return false;
    }
    string fxName = activePreset.pedals[fxIdentifier].name;
    bool fxIsOn = activePreset.pedals[fxIdentifier].isOn;

    return switchEffectOnOff(fxName, fxIsOn ? false : true);
}

bool SparkDataControl::getAmpName() {
    currentMsg = communication_.message().getAmpName(communication_.nextMessageNumber());
    DEBUG_PRINTLN("Getting amp name from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getCurrentPresetNum() {
    currentMsg = communication_.message().getCurrentPresetNum(communication_.nextMessageNumber());
    DEBUG_PRINTLN("Getting current preset num from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getSerialNumber() {
    currentMsg = communication_.message().getSerialNumber(communication_.nextMessageNumber());
    DEBUG_PRINTLN("Getting serial number from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getFirmwareVersion() {
    currentMsg = communication_.message().getFirmwareVersion(communication_.nextMessageNumber());
    DEBUG_PRINTLN("Getting firmware version from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getHWChecksums() {
    DEBUG_PRINTLN("Getting checksums from Spark");
    if (sparkAmpName == AMP_NAME_SPARK_2) {
        currentMsg = communication_.message().getHWChecksumsExtended(communication_.nextMessageNumber());
    } else {
        currentMsg = communication_.message().getHwChecksums(communication_.nextMessageNumber());
    }
    return triggerCommand(currentMsg);
}

bool SparkDataControl::getCurrentPreset(int num) {
    currentMsg = communication_.message().getCurrentPreset(communication_.nextMessageNumber(), num);
    DEBUG_PRINTLN("Getting preset information from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::triggerCommand(vector<CmdData> &msg) {
    const SparkCommunication::SendResult result = communication_.send(msg, operationMode_);
    if (result == SparkCommunication::WRITE_FAILED) {
        presetControl_.cancelPresetChange();
        presetChangeNumberValid_ = false;
    }
    return result == SparkCommunication::SENT_OR_QUEUED;
}

bool SparkDataControl::sendNextRequest() {
    const bool success = communication_.pump();
    if (!success) {
        presetControl_.cancelPresetChange();
        presetChangeNumberValid_ = false;
    }
    return success;
}

void SparkDataControl::handleAmpModeRequest() {
    vector<CmdData> msg;
    if (statusObject.lastMessageType() == MSG_REQ_PRESET_CHK && !readPresetChecksums()) {
        Serial.println("Cannot respond to AMP checksum request.");
        return;
    }
    if (SparkAmpResponder::build(statusObject.lastMessageType(), statusObject.lastMessageNum(),
                                checksums, presetControl_, communication_.message(), msg)) {
        communication_.notifyClients(msg);
    }
}

void SparkDataControl::handleAppModeResponse() {
    if (operationMode_ == SPARK_MODE_APP && statusObject.lastMessageType() == MSG_TYPE_HWCHECKSUM) {
        if (!ampCacheInitialized_ || ampCacheValidated_) {
            Serial.println("Ignoring unexpected hardware preset checksums.");
            statusObject.resetLastMessageType();
            return;
        }
        if (statusObject.hwChecksums().size() !=
            static_cast<size_t>(presetControl_.numberOfHWBanks() * PRESETS_PER_BANK)) {
            Serial.println("Invalid hardware preset checksum count; will retry.");
            statusObject.resetLastMessageType();
            return;
        }
        ampCacheValidated_ = true;
    }
    string msgStr = communication_.json();
    const SparkAppResponseHandler::Result result = SparkAppResponseHandler::handle(
        operationMode_, subMode_, SparkCommunication::SPECIAL_MESSAGE_NUMBER,
        statusObject, presetControl_, looperControl_, msgStr);
    switch (result.action) {
    case SparkAppResponseHandler::AMP_NAME_RECEIVED:
        sparkAmpName = statusObject.ampName();
        communication_.configureAmp(sparkAmpName);
        initializeAmpCache();
        break;
    case SparkAppResponseHandler::AMP_SERIAL_RECEIVED:
        if (statusObject.ampSerialNumber().empty()) {
            Serial.println("Amp returned an empty serial number; cache remains disabled.");
        } else if (statusObject.ampName().empty()) {
            getAmpName();
        } else {
            initializeAmpCache();
        }
        break;
    case SparkAppResponseHandler::RESTORE_PRESET:
        if (!switchPreset(result.presetNumber, true)) getCurrentPresetFromSpark();
        break;
    case SparkAppResponseHandler::REQUEST_CURRENT_PRESET: getCurrentPresetFromSpark(); break;
    case SparkAppResponseHandler::DISABLE_TUNER: switchTuner(false); break;
    case SparkAppResponseHandler::ENABLE_TUNER_MODE: switchSubMode(SUB_MODE_TUNER); break;
    case SparkAppResponseHandler::DISABLE_TUNER_MODE: switchSubMode(SUB_MODE_PRESET); break;
    case SparkAppResponseHandler::NONE: break;
    }
    statusObject.resetLastMessageType();
}

void SparkDataControl::handleIncomingAck() {
    for (AckData lastAck = communication_.takeAck(); lastAck.cmd != 0;
         lastAck = communication_.takeAck()) {
        const bool commandAck = communication_.acceptAck(lastAck);
        const bool presetAck = presetChangeNumberValid_ && lastAck.msgNum == presetChangeNumber_;
        if (presetAck && lastAck.cmd == 0x04 && lastAck.subcmd == 0x38 &&
            currentPresetRequestNumberValid_) {
            staleCurrentPresetRequests_.set(currentPresetRequestNumber_);
        }
        const SparkAppResponseHandler::AckResult result =
            SparkAppResponseHandler::handleAck(lastAck, commandAck, presetAck, presetControl_);
        if (result.confirmPreset) {
            const byte number = communication_.nextMessageNumber();
            currentMsg = communication_.message().changeHardwarePreset(number, 128);
            if (triggerCommand(currentMsg)) {
                presetChangeNumber_ = number;
            } else {
                Serial.println("Failed to activate custom preset.");
                presetChangeNumberValid_ = false;
                presetControl_.cancelPresetChange();
            }
        }
        if (result.savePreset) {
            presetChangeNumberValid_ = false;
            presetControl_.cancelPresetChange();
            presetControl_.writeCurrentPresetToFile();
            Serial.println("OK");
        }
        if (result.requestCurrentPreset) getCurrentPresetFromSpark();
        if (result.checkLooper) {
            byte looperCommand = 0;
            if (communication_.takeLooperAck(lastAck.msgNum, looperCommand)) {
                updateLooperCommand(looperCommand);
                Serial.println(looperControl_.getLooperStatus().c_str());
            } else {
                Serial.println("Ignoring unmatched looper acknowledgment");
            }
        }
        if (result.pump) sendNextRequest();
    }
}

bool SparkDataControl::readHWPreset(int num) {

    // in case HW presets are missing from the cache, they can be requested
    Serial.printf("Reading missing HW preset %d\n", num);
    currentMsg = communication_.message().getCurrentPreset(SparkCommunication::SPECIAL_MESSAGE_NUMBER, num);
    return triggerCommand(currentMsg);
}

/////////////////////////////////////////////////////////
// BLUETOOTH RELATED
/////////////////////////////////////////////////////////

void SparkDataControl::startBLEServer() {
    connection_.startServer(BT_MODE_BLE);
}

bool SparkDataControl::checkBLEConnection() {
    const SparkConnectionControl::Preflight result = connection_.preflight();
    if (result == SparkConnectionControl::RUNNING) {
        return false;
    }
    if (result == SparkConnectionControl::FAILED) {
        Serial.println("Failed to connect, starting scan");
        resetStatus();
        connection_.startScan();
        return false;
    }
    if (result == SparkConnectionControl::RESTART_SCANNING ||
        result == SparkConnectionControl::RESTART_STOPPED) {
        resetStatus();
        if (result == SparkConnectionControl::RESTART_STOPPED) connection_.startScan();
        if (serviceIncoming()) {
            return false;
        }
    }
    bool requestAmpName = false;
    const bool connected = connection_.complete(requestAmpName);
    if (requestAmpName) getAmpName();
    return connected;
}

void SparkDataControl::toggleBTMode() {

    if (operationMode_ == SPARK_MODE_AMP) {
        Serial.print("Switching Bluetooth mode to ");
        BTMode newMode;
        if (currentBTMode_ == BT_MODE_BLE) {
            Serial.println("Serial");
            newMode = BT_MODE_SERIAL;
        } else if (currentBTMode_ == BT_MODE_SERIAL) {
            Serial.println("BLE");
            newMode = BT_MODE_BLE;
        } else {
            Serial.println("Invalid current Bluetooth mode.");
            return;
        }
        if (!modeSettings_.saveBTMode(newMode)) {
            Serial.println("Failed to save Bluetooth mode; restart cancelled.");
            return;
        }
        currentBTMode_ = newMode;
        Serial.println("Restarting in new BT mode");
        restartESP(false);
    }
}

bool SparkDataControl::isAmpConnected() {
    return connection_.ampConnected();
}

bool SparkDataControl::isAppConnected() {
    return connection_.appConnected();
}

bool SparkDataControl::serviceIncoming() {
    ByteVector incoming;
    const SparkCommunication::InputResult result = communication_.pollInput(incoming);
    if (result == SparkCommunication::RESET) {
        presetControl_.cancelPresetChange();
        presetControl_.cancelHWRead();
        currentPresetRequestPending_ = false;
        currentPresetRequestDeferred_ = false;
        currentPresetRequestNumberValid_ = false;
        presetChangeNumberValid_ = false;
        staleCurrentPresetRequests_.reset();
        return true;
    }
    if (result == SparkCommunication::FRAME) {
        processSparkData(incoming);
    }
    return false;
}

/////////////////////////////////////////////////////////
// KEYBOARD RELATED
/////////////////////////////////////////////////////////

void SparkDataControl::sendButtonPressAsKeyboard(keyboardKeyDefinition k) {
    keyboardControl_.sendKey(k, platform_);
}

void SparkDataControl::resetLastKeyboardButtonPressed() {
    keyboardControl_.resetLastPressed();
}

/////////////////////////////////////////////////////////
// LOOPER FUNCTIONS
/////////////////////////////////////////////////////////

/* Looper functions:
//
// 02 = RECORD count in (done)
// 04 = RECORD (done)
// 05 = STOPREC + PLAY(??)
// 06 = RETRY (followed by 02 and 04);
// 07 = RECORD finished??
// 08 = PLAY (done)
// 09 = STOP (done)
// 0b = RECORD (Dub) (done)
// 0c = STOP RECORD (done)
// 0d = UNDO (done)
// 0e = REDO (done)
// 0a = DELETE (done)
Looper commands end */

bool SparkDataControl::sparkLooperCommand(LooperCommand command) {

    currentMsg = communication_.message().sparkLooperCommand(communication_.nextMessageNumber(), command);
    DEBUG_PRINTF("Spark Looper: %02x\n", command);

    return triggerCommand(currentMsg);
}

void SparkDataControl::tapTempoButton() {
    looperControl_.tapTempo(millis());
}

bool SparkDataControl::switchTuner(bool on) {
    DEBUG_PRINTF("Switching Tuner %s\n", on ? "on" : "off");
    currentMsg = communication_.message().switchTuner(communication_.nextMessageNumber(), on);
    return triggerCommand(currentMsg);
}

bool SparkDataControl::updateLooperSettings() {
    DEBUG_PRINTF("Updating looper settings: %s\n", looperControl_.looperSetting().getJson().c_str());
    currentMsg = communication_.message().updateLooperSettings(communication_.nextMessageNumber(), looperControl_.looperSetting());
    return triggerCommand(currentMsg);
}

void SparkDataControl::updateLooper() {
    if (operationMode_ == SPARK_MODE_APP) {
        looperControl_.tick(millis());
    }
}

void SparkDataControl::updateLooperCommand(byte lastCommand) {
    DEBUG_PRINTF("Last looper command: %02x\n", lastCommand);
    looperControl_.applyCommand(lastCommand);
    Serial.println(looperControl_.getLooperStatus().c_str());
}

bool SparkDataControl::sparkLooperStopAll() {
    return executeLooperAction(SparkLooperCommands::STOP_ALL);
}

bool SparkDataControl::sparkLooperStopPlaying() {
    return executeLooperAction(SparkLooperCommands::STOP_PLAYING);
}

bool SparkDataControl::sparkLooperPlay() {
    return executeLooperAction(SparkLooperCommands::PLAY);
}

bool SparkDataControl::sparkLooperRec() {
    return executeLooperAction(SparkLooperCommands::RECORD);
}

bool SparkDataControl::sparkLooperDub() {
    return executeLooperAction(SparkLooperCommands::DUB);
}

bool SparkDataControl::sparkLooperRetry() {
    return executeLooperAction(SparkLooperCommands::RETRY);
}
// TODO: Get Looper status on startup and set flags accordingly

bool SparkDataControl::sparkLooperStopRec() {
    return executeLooperAction(SparkLooperCommands::STOP_RECORD);
}

bool SparkDataControl::sparkLooperUndo() {
    return executeLooperAction(SparkLooperCommands::UNDO);
}

bool SparkDataControl::sparkLooperRedo() {
    return executeLooperAction(SparkLooperCommands::REDO);
}

bool SparkDataControl::sparkLooperStopRecAndPlay() {
    return executeLooperAction(SparkLooperCommands::STOP_RECORD_AND_PLAY);
}

bool SparkDataControl::sparkLooperDeleteAll() {
    return executeLooperAction(SparkLooperCommands::DELETE_ALL);
}

bool SparkDataControl::sparkLooperPlayStop() {
    return executeLooperAction(SparkLooperCommands::PLAY_STOP);
}

bool SparkDataControl::sparkLooperRecDub() {
    return executeLooperAction(SparkLooperCommands::REC_DUB);
}

bool SparkDataControl::sparkLooperUndoRedo() {
    return executeLooperAction(SparkLooperCommands::UNDO_REDO);
}

bool SparkDataControl::executeLooperAction(SparkLooperCommands::Action action) {
    return looperCommands_.execute(action, [this](const SparkLooperCommands::Request &request) {
        return request.status ? sparkLooperGetStatus() : sparkLooperCommand(request.command);
    });
}

bool SparkDataControl::sparkLooperGetStatus() {
    bool retValue;
    currentMsg = communication_.message().getLooperStatus(communication_.nextMessageNumber());
    return triggerCommand(currentMsg);
}

bool SparkDataControl::sparkLooperGetConfig() {
    currentMsg = communication_.message().getLooperConfig(communication_.nextMessageNumber());
    return triggerCommand(currentMsg);
}

bool SparkDataControl::sparkLooperGetRecordStatus() {
    currentMsg = communication_.message().getLooperRecordStatus(communication_.nextMessageNumber());
    return triggerCommand(currentMsg);
}
