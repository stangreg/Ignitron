/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#include "SparkDataControl.h"
#include "SparkAmpResponder.h"
#include "SparkModeConfig.h"

SparkDataControl::SparkDataControl(SparkTransport &transport, SparkPlatform &platform,
                                   SparkInputPort &input, SparkPresetStorage &storage)
    : bleControl(transport), platform_(platform), input_(input), storage_(storage) {
    // init();
    keyboardControl = new SparkKeyboardControl();
    keyboardControl->init();
}

SparkDataControl::~SparkDataControl() {
    if (keyboardControl)
        delete keyboardControl;
}

OperationMode SparkDataControl::init(OperationMode opModeInput) {
    operationMode_ = opModeInput;

    if (!input_.init()) {
        Serial.println("Failed to create Spark message queue mutex");
        abort();
    }

    looperControl_.resetTapTempo();

    readOpModeFromFile();
    presetControl_.init(operationMode_);

    switch (operationMode_) {
    case SPARK_MODE_APP:
        platform_.initKeyboard(true);
        bleControl.initAmpClient();
        DEBUG_PRINTLN("Starting regular check for empty HW presets.");

        break;
    case SPARK_MODE_AMP:
        readBTModeFromFile();
        bleControl.startServer(currentBTMode_);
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
        bool sparkModeFileExists = storage_.exists(sparkModeFileName);
        if (sparkModeFileExists && !storage_.remove(sparkModeFileName)) {
            Serial.println("Failed to remove Spark mode config; restart cancelled.");
            return;
        }
    }
    Serial.println();
    platform_.restart();
}

void SparkDataControl::readOpModeFromFile() {
    OperationMode sparkModeInput;
    Serial.println("Reading opmode file.");
    if (!storage_.exists(sparkModeFileName)) {
        Serial.println("Spark mode config file does not exist.");
        return;
    }
    string line;
    if (!storage_.read(sparkModeFileName, line)) {
        Serial.println("Error reading Spark mode file.");
        return;
    }

    Serial.printf("OPMode: %s\n", line.c_str());

    if (SparkModeConfig::parseOperationMode(line, sparkModeInput)) {
        operationMode_ = sparkModeInput;
        Serial.printf("Reading operation mode from file: %d\n", sparkModeInput);
    } else if (line.empty() || line[0] != '0') {
        Serial.println("Invalid operation mode in config; retaining boot mode.");
    }
}

void SparkDataControl::readBTModeFromFile() {
    string line;
    if (!storage_.read(btModeFileName, line)) {
        Serial.println("Bluetooth mode config not found; using BLE.");
        currentBTMode_ = BT_MODE_BLE;
        return;
    }

    Serial.printf("BTMode: %s\n", line.c_str());
    if (!SparkModeConfig::parseBTMode(line, currentBTMode_)) {
        Serial.println("Invalid Bluetooth mode in config; using BLE.");
        currentBTMode_ = BT_MODE_BLE;
    }
}

#ifdef ENABLE_BATTERY_STATUS_INDICATOR
void SparkDataControl::updateBatteryLevel() {
#if BATTERY_TYPE == BATTERY_TYPE_LI_ION || BATTERY_TYPE == BATTERY_TYPE_LI_FE_PO4
    const int analogReading = platform_.readBattery(BATTERY_VOLTAGE_ADC_PIN);
    // analogReading ranges from 0 to 4095
    // 0V = 0, 3.3V = 4095 (BATTERY_MAX_LEVEL)
    float analogVoltage = (analogReading / BATTERY_MAX_LEVEL) * 3.3;
    float batteryVoltage = analogVoltage / VOLTAGE_DIVIDER_R1 * (VOLTAGE_DIVIDER_R1 + VOLTAGE_DIVIDER_R2);
#elif BATTERY_TYPE == BATTERY_TYPE_AMP
    float batteryVoltage = statusObject.ampBatteryLevel();
#endif

    // Set battery level
    batteryLevel_ = batteryVoltage < BATTERY_CAPACITY_VOLTAGE_THRESHOLD_10
                        ? BATTERY_LEVEL_0
                    : batteryVoltage < BATTERY_CAPACITY_VOLTAGE_THRESHOLD_50
                        ? BATTERY_LEVEL_1
                    : batteryVoltage < BATTERY_CAPACITY_VOLTAGE_THRESHOLD_90
                        ? BATTERY_LEVEL_2
                        : BATTERY_LEVEL_3;

#if BATTERY_TYPE == BATTERY_TYPE_AMP
    if (statusObject.ampBatteryChargingStatus() == BATTERY_CHARGING_STATUS_CHARGING) {
        batteryLevel_ = BATTERY_LEVEL_CHARGING;
    }
#endif
}
#endif

void SparkDataControl::resetStatus() {
    Serial.println("Resetting Status");
    ampNameReceived_ = false;
    isInitBoot_ = true;
    operationMode_ = SPARK_MODE_APP;
    subMode_ = SUB_MODE_PRESET;
    customPresetNumberChangePending = false;
    sparkAmpType = AMP_TYPE_40;
    sparkAmpName = "Spark 40";
    withDelay = false;
    lastAmpBatteryUpdate = 0;
    session_.reset();
    input_.clear();
    recoveringInputOverflow_ = false;
    presetControl_.resetStatus();
    statusObject.resetStatus();
}

/////////////////////////////////////////////////////////
// SPARK COMMUNICATION CONTROL
/////////////////////////////////////////////////////////

void SparkDataControl::setAmpParameters() {

    string ampName = sparkAmpName;
    DEBUG_PRINTF("Amp name: %s\n", ampName.c_str());
    if (ampName == AMP_NAME_SPARK_40 || ampName == AMP_NAME_SPARK_GO || ampName == AMP_NAME_SPARK_NEO) {
        session_.message().maxChunkSizeToSpark() = 0x80;
        session_.message().maxBlockSizeToSpark() = 0xAD;
        session_.message().withHeader() = true;
        bleControl.setAmpMessageSize(0xAD);
        withDelay = false;
    }
    if (ampName == AMP_NAME_SPARK_MINI || ampName == AMP_NAME_SPARK_2) { // || ampName == AMP_NAME_SPARK_NEO) {
        session_.message().maxChunkSizeToSpark() = 0x80;
        session_.message().maxBlockSizeToSpark() = 0xAD;
        session_.message().withHeader() = true;
        bleControl.setAmpMessageSize(0x64);
        withDelay = true;
    }
    session_.message().maxChunkSizeFromSpark() = 0x19;
    session_.message().maxBlockSizeFromSpark() = 0x6A;

    presetControl_.setAmpParameters(ampName);
}

void SparkDataControl::readPresetChecksums() {
    SparkPresetControl &presetControl = presetControl_;
    checksums.clear();
    for (int i = 1; i <= PRESETS_PER_BANK; i++) {
        Preset preset = presetControl.getPreset(1, i);
        byte checksum = session_.message().getPresetChecksum(preset);
        checksums.push_back(checksum);
    }
}

void SparkDataControl::checkForUpdates() {

    if (serviceIncoming()) {
        return;
    }
    if (session_.timedOut(millis())) {
        Serial.println("Spark command acknowledgment timed out; disconnecting");
        session_.clearOutgoing();
        customPresetNumberChangePending = false;
        bleControl.disconnectSparkPeer();
        return;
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
    unsigned int currentTime = millis();
    if (lastAmpBatteryUpdate == 0 || (currentTime - lastAmpBatteryUpdate > updateAmpBatteryInterval)) {
        Serial.println("Reading current battery level");
        lastAmpBatteryUpdate = currentTime;
        currentMsg = session_.message().getAmpStatus(session_.nextMessageNumber());
        triggerCommand(currentMsg);
    }
#endif
#endif

    if (operationMode_ == SPARK_MODE_AMP) {

        // Read incoming (serial) Bluetooth data, if available
        while (bleControl.byteAvailable()) {
            byte inputByte = bleControl.readByte();
            if (currentBTMsg.size() >= SparkInputQueue::MAX_BYTES) {
                input_.markOverflow();
                serviceIncoming();
                break;
            }
            currentBTMsg.push_back(inputByte);
            int msgSize = currentBTMsg.size();
            if (msgSize > 0) {
                if (currentBTMsg[msgSize - 1] == 0xF7) {
                    // DEBUG_PRINTF("Free Heap size: %d\n", ESP.getFreeHeap()); DEBUG_PRINTF("Max free Heap block: %d\n",
                    //		ESP.getMaxAllocHeap());

                    DEBUG_PRINTLN("Received a message");
                    DEBUG_PRINTVECTOR(currentBTMsg);
                    DEBUG_PRINTLN();
                    // heap_caps_check_integrity_all(true) ;
                    processSparkData(currentBTMsg);

                    currentBTMsg.clear();
                }
            }
        }
    }
    if (operationMode_ == SPARK_MODE_APP) {
        const SparkPresetPoller::Action action = presetControl_.pollMissingHWPresets(millis(), processAction());
        if (action.type == SparkPresetPoller::REQUEST_CURRENT) {
            getCurrentPresetFromSpark();
        } else if (action.type == SparkPresetPoller::REQUEST_HARDWARE) {
            readHWPreset(action.preset);
        }
    }
}

void SparkDataControl::processSparkData(ByteVector &blk) {

    /*DEBUG_PRINT("Received data: ");
    DEBUG_PRINTVECTOR(blk);
    DEBUG_PRINTLN();
    */
    const SparkSession::Input input = session_.receive(blk);
    const MessageProcessStatus retCode = input.status;
    if (retCode == MSG_PROCESS_RES_INVALID) {
        Serial.println("Invalid Spark message frame");
        return;
    }
    if (retCode == MSG_PROCESS_RES_COMPLETE || retCode == MSG_PROCESS_RES_REQUEST) {
        statusObject.apply(session_.reader().event());
    }
    handleSendingAck(input.acknowledgment);
    if (retCode == MSG_PROCESS_RES_REQUEST && operationMode_ == SPARK_MODE_AMP) {
        handleAmpModeRequest();
    }
    if (retCode == MSG_PROCESS_RES_COMPLETE) {
        handleAppModeResponse();
    }

    handleIncomingAck();
}

bool SparkDataControl::processAction() {

    if (operationMode_ == SPARK_MODE_AMP) {
        return true;
    }
    return isAmpConnected();
}

bool SparkDataControl::getCurrentPresetFromSpark() {
    int hwPreset = -1;
    currentMsg = session_.message().getCurrentPreset(session_.nextMessageNumber(), hwPreset);
    Serial.println("Getting current preset from Spark");

    return triggerCommand(currentMsg);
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

    currentMsg = session_.message().changeHardwarePreset(session_.nextMessageNumber(), preset);
    return triggerCommand(currentMsg);
}

bool SparkDataControl::changePreset(Preset preset) {
    currentMsg = session_.message().changePreset(preset, DIR_TO_SPARK, session_.nextMessageNumber());
    if (triggerCommand(currentMsg)) {
        customPresetNumberChangePending = true;
        return true;
    }
    return false;
}

bool SparkDataControl::switchEffectOnOff(const string &fxName, bool enable) {

    presetControl_.switchFXOnOff(fxName, enable);
    currentMsg = session_.message().turnEffectOnOff(session_.nextMessageNumber(), fxName, enable);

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
    currentMsg = session_.message().getAmpName(session_.nextMessageNumber());
    DEBUG_PRINTLN("Getting amp name from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getCurrentPresetNum() {
    currentMsg = session_.message().getCurrentPresetNum(session_.nextMessageNumber());
    DEBUG_PRINTLN("Getting current preset num from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getSerialNumber() {
    currentMsg = session_.message().getSerialNumber(session_.nextMessageNumber());
    DEBUG_PRINTLN("Getting serial number from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getFirmwareVersion() {
    currentMsg = session_.message().getFirmwareVersion(session_.nextMessageNumber());
    DEBUG_PRINTLN("Getting firmware version from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::getHWChecksums() {
    DEBUG_PRINTLN("Getting checksums from Spark");
    if (sparkAmpName == AMP_NAME_SPARK_2) {
        currentMsg = session_.message().getHWChecksumsExtended(session_.nextMessageNumber());
    } else {
        currentMsg = session_.message().getHwChecksums(session_.nextMessageNumber());
    }
    return triggerCommand(currentMsg);
}

bool SparkDataControl::getCurrentPreset(int num) {
    currentMsg = session_.message().getCurrentPreset(session_.nextMessageNumber(), num);
    DEBUG_PRINTLN("Getting preset information from Spark");

    return triggerCommand(currentMsg);
}

bool SparkDataControl::triggerCommand(vector<CmdData> &msg) {
    if (operationMode_ == SPARK_MODE_APP && !bleControl.isAmpConnected()) {
        Serial.println("Cannot send Spark command while disconnected");
        return false;
    }
    if (!session_.enqueue(msg, specialMsgNum)) {
        Serial.println("Spark command queue full or invalid command");
        return false;
    }
    return sendNextRequest();
}

bool SparkDataControl::sendNextRequest() {
    bool droppedLooperAck = false;
    bool success = session_.pump(millis(), [this](const CmdData &request) {
        ByteVector block = request.data;
        return sendMessageToBT(block);
    }, droppedLooperAck);
    if (droppedLooperAck) {
        Serial.println("Discarding oldest unacknowledged looper request");
    }
    if (!success) {
        Serial.println("Failed to send Spark command; discarding pending commands");
        session_.clearOutgoing();
        customPresetNumberChangePending = false;
    }
    return success;
}

void SparkDataControl::handleSendingAck(const tuple<bool, byte, byte> &ack) {
    bool ackNeeded;
    byte seq, subCmd;

    // Check if ack needed. In positive case the sequence number and command
    // are also returned to send back to requester
    tie(ackNeeded, seq, subCmd) = ack;
    if (ackNeeded) {
        DEBUG_PRINTLN("ACK required");
        if (operationMode_ == SPARK_MODE_AMP) {
            ackMsg = session_.message().sendAck(seq, subCmd, DIR_FROM_SPARK);
        } else {
            ackMsg = session_.message().sendAck(seq, subCmd, DIR_TO_SPARK);
        }

        DEBUG_PRINTLN("Sending acknowledgment");
        if (operationMode_ == SPARK_MODE_APP) {
            for (const auto &block : ackMsg) {
                ByteVector data = block.data;
                if (!sendMessageToBT(data)) {
                    Serial.println("Failed to send Spark acknowledgment");
                    break;
                }
            }
        } else if (operationMode_ == SPARK_MODE_AMP) {
            bleControl.notifyClients(ackMsg);
        }
    }
}

void SparkDataControl::handleAmpModeRequest() {
    vector<CmdData> msg;
    if (SparkAmpResponder::build(statusObject.lastMessageType(), statusObject.lastMessageNum(),
                                checksums, presetControl_, session_.message(), msg)) {
        bleControl.notifyClients(msg);
    }
}

void SparkDataControl::handleAppModeResponse() {

    string msgStr = session_.reader().getJson();
    MessageType lastMessageType = statusObject.lastMessageType();
    byte lastMessageNumber = statusObject.lastMessageNum();
    // DEBUG_PRINTF("Last message number: %s\n", SparkHelper::intToHex(lastMessageNumber).c_str());

    if (operationMode_ == SPARK_MODE_APP) {
        bool printMessage = false;

        if (lastMessageType == MSG_TYPE_AMP_NAME) {
            DEBUG_PRINTLN("Last message was amp name.");
            sparkAmpName = statusObject.ampName();
            setAmpParameters();
            getHWChecksums();
            printMessage = true;
            // ampNameReceived_ = true;
        }

        if (lastMessageType == MSG_TYPE_AMP_SERIAL) {
            DEBUG_PRINTLN("Last message was serial number.");
            // reading HW checksums for cache
            getAmpName();
            printMessage = true;
        }

        if (lastMessageType == MSG_TYPE_HWCHECKSUM) {
            printMessage = true;
            SparkPresetControl &presetControl = presetControl_;
            presetControl.validateChecksums(statusObject.hwChecksums());
            // try to load last selected preset from filesystem,
            // if not available, read current preset from amp
            int presetNum = 0;
            if (!presetControl.readLastPresetFromFile(presetNum) || !switchPreset(presetNum, true)) {
                getCurrentPresetFromSpark();
            };
        }

        if (lastMessageType == MSG_TYPE_HWPRESET) {
            DEBUG_PRINTLN("Received HW Preset response");

            int sparkPresetNumber = statusObject.currentPresetNumber();

            // only change active presetNumber if new number is between 1 and max HW presets,
            // otherwise it is a custom preset number and can be ignored
            SparkPresetControl &presetControl = presetControl_;
            int numberOfHWPresets = presetControl.numberOfHWBanks() * PRESETS_PER_BANK;
            if (lastMessageNumber != specialMsgNum && sparkPresetNumber >= 1 && sparkPresetNumber <= numberOfHWPresets) {
                // check if this improves behavior, updating activePreset when new HW preset received
                if (presetControl_.updateFromSparkResponseHWPreset(sparkPresetNumber))
                    getCurrentPresetFromSpark();
            } else {
                DEBUG_PRINTLN("Received custom preset number (128), ignoring number change");
            }
            printMessage = true;
        }

        if (lastMessageType == MSG_TYPE_PRESET) {
            DEBUG_PRINTLN("Last message was a preset change.");
            printMessage = true;
            // This preset number is between 0 and 3!
            bool isSpecial = lastMessageNumber == specialMsgNum;
            presetControl_.updateFromSparkResponsePreset(isSpecial);
        }

        if (lastMessageType == MSG_TYPE_FX_ONOFF) {
            DEBUG_PRINTLN("Last message was a effect change.");
            Pedal receivedEffect = statusObject.currentEffect();
            presetControl_.toggleFX(receivedEffect);
            printMessage = true;
        }

        if (lastMessageType == MSG_TYPE_AMPSTATUS) {
            DEBUG_PRINTLN("Last message was amp status");
            int batteryLevel = statusObject.ampBatteryLevel();
            Serial.printf("Battery level = %d\n", batteryLevel);
        }

        if (lastMessageType == MSG_TYPE_LOOPER_SETTING) {
            DEBUG_PRINTLN("New Looper setting received.");
            printMessage = true;
        }

        if (lastMessageType == MSG_TYPE_LOOPER_STATUS) {
            DEBUG_PRINTLN("New Looper status received (reading only number of loops)");
            int numOfLoops = statusObject.numberOfLoops();
            looperControl_.loopCount() = numOfLoops;
            if (numOfLoops > 0) {
                looperControl_.isRecAvailable() = true;
            }
            printMessage = true;
        }

        if (lastMessageType == MSG_TYPE_LOOPER_COMMAND) {
            DEBUG_PRINTLN("New Looper command received.");
            updateLooperCommand(statusObject.lastLooperCommand());
        }

        if (lastMessageType == MSG_TYPE_TAP_TEMPO) {
            DEBUG_PRINTLN("New BPM setting received.");
            printMessage = true;
        }

        if (lastMessageType == MSG_TYPE_MEASURE) {
            DEBUG_PRINTLN("Measure info received.");
            // float currentMeasure = session_.reader().getMeasure();
            // looperControl_.setMeasure(currentMeasure);
        }

        if (lastMessageType == MSG_TYPE_TUNER_OUTPUT) {
            // Amp seems to be in tuner mode
            if (subMode_ != SUB_MODE_TUNER) {
                // Switch off tuner
                switchTuner(false);
            }
            // operationMode_ = SUB_MODE_TUNER;
        }

        // TODO: Check if this works
        if (lastMessageType == MSG_TYPE_TUNER_ON) {
            Serial.println("Tuner on received.");
            switchSubMode(SUB_MODE_TUNER);
        }

        // TODO: Check if this works
        if (lastMessageType == MSG_TYPE_TUNER_OFF) {
            Serial.println("Tuner off received.");
            switchSubMode(SUB_MODE_PRESET);
        }

        if (lastMessageType == MSG_TYPE_INPUT_VOLUME) {
            DEBUG_PRINTLN("Input volume received.");
            printMessage = true;
        }

        if (msgStr.length() > 0 && printMessage) {
            Serial.println("Message processed:");
            Serial.println(msgStr.c_str());
        }
    }

    if (operationMode_ == SPARK_MODE_AMP) {
        if (lastMessageType == MSG_TYPE_PRESET) {

            presetControl_.updateFromSparkResponseAmpPreset(&msgStr[0]);
            statusObject.resetPresetUpdateFlag();
            statusObject.resetPresetNumberUpdateFlag();
        }
    }
    statusObject.resetLastMessageType();
}

void SparkDataControl::handleIncomingAck() {

    // if last Ack was for preset change (0x01 / 0x38) or effect switch (0x15),
    // confirm pending preset into active
    SparkPresetControl &presetControl = presetControl_;

    AckData lastAck = session_.reader().getLastAckAndEmpty();
    const bool commandAck = session_.acceptAck(lastAck);
    if (lastAck.cmd == 0x05) { // 05 is intermediate ack, not last message
        DEBUG_PRINTLN("Received intermediate ACK");
        if (commandAck && lastAck.subcmd == 0x01) {
            // send next part of command on intermediate ACK
            sendNextRequest();
        }
    }
    if (lastAck.cmd == 0x04) {
        DEBUG_PRINTLN("Received final ACK");
        if (lastAck.subcmd == 0x01) {
            // only execute preset number change on last ack for preset change
            if (commandAck && customPresetNumberChangePending) {
                currentMsg = session_.message().changeHardwarePreset(session_.nextMessageNumber(), 128);
                triggerCommand(currentMsg);
                customPresetNumberChangePending = false;
                presetControl.updateActiveWithPendingPreset();
            }
        }
        if (lastAck.subcmd == 0x38) {
            DEBUG_PRINTLN("Received ACK for 0x38 command");
            // getCurrentPresetFromSpark();

            if (presetControl.updateFromSparkResponseACK()) getCurrentPresetFromSpark();
            presetControl.writeCurrentPresetToFile();
            Serial.println("OK");
        }
        if (lastAck.subcmd == 0x15) {
            presetControl_.updateActiveWithPendingPreset();
            Serial.println("OK");
        }
        if (lastAck.subcmd == 0x75) {
            byte msgNum = lastAck.msgNum;
            byte looperCommand = 0;
            const bool found = session_.takeLooperAck(msgNum, looperCommand);
            if (found) {
                updateLooperCommand(looperCommand);
                Serial.println(looperControl_.getLooperStatus().c_str());
            } else {
                Serial.println("Ignoring unmatched looper acknowledgment");
            }
        }
    }
    if (commandAck && lastAck.cmd == 0x04) {
        sendNextRequest();
    }
}

void SparkDataControl::readHWPreset(int num) {

    // in case HW presets are missing from the cache, they can be requested
    Serial.printf("Reading missing HW preset %d\n", num);
    currentMsg = session_.message().getCurrentPreset(specialMsgNum, num);
    triggerCommand(currentMsg);
}

/////////////////////////////////////////////////////////
// BLUETOOTH RELATED
/////////////////////////////////////////////////////////

void SparkDataControl::startBLEServer() {
    bleControl.startServer(BT_MODE_BLE);
}

bool SparkDataControl::checkBLEConnection() {
    const SparkConnectionAttempt::State connection = bleControl.takeConnectionResult();
    if (connection == SparkConnectionAttempt::RUNNING) {
        return false;
    }
    if (connection == SparkConnectionAttempt::FAILED) {
        Serial.println("Failed to connect, starting scan");
        resetStatus();
        bleControl.startScan();
        return false;
    }
    if (bleControl.takeScanRestartRequest()) {
        if (bleControl.isScanning()) {
            resetStatus();
        } else {
            resetStatus();
            bleControl.startScan();
        }
        if (serviceIncoming()) {
            return false;
        }
    }
    if (bleControl.isAmpConnected()) {
        if (bleControl.takeAmpNameRequest()) {
            getAmpName();
        }
        if (connection == SparkConnectionAttempt::SUCCEEDED) {
            Serial.println("BLE connection to Spark established.");
        }
        return true;
    }
    if (bleControl.isConnectionFound()) {
        bleControl.startConnection();
    }
    return false;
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
        if (!storage_.write(sparkModeFileName, to_string(SPARK_MODE_AMP)) ||
            !storage_.write(btModeFileName, to_string(newMode))) {
            Serial.println("Failed to save Bluetooth mode; restart cancelled.");
            return;
        }
        currentBTMode_ = newMode;
        Serial.println("Restarting in new BT mode");
        restartESP(false);
    }
}

bool SparkDataControl::isAmpConnected() {
    return bleControl.isAmpConnected();
}

bool SparkDataControl::isAppConnected() {
    return bleControl.isAppConnected();
}

bool SparkDataControl::serviceIncoming() {
    ByteVector incoming;
    const SparkInputPort::Result inputResult = input_.pop(incoming);
    const bool overflowed = inputResult == SparkInputPort::INPUT_OVERFLOW;
    const bool received = inputResult == SparkInputPort::RECEIVED;

    if (overflowed) {
        if (!recoveringInputOverflow_) {
            Serial.println("Spark input queue overflow; disconnecting to resynchronize");
            recoveringInputOverflow_ = true;
            session_.clearInputAndOutgoing();
            currentBTMsg.clear();
            customPresetNumberChangePending = false;
        }
        if (bleControl.hasSparkPeer()) {
            bleControl.disconnectSparkPeer();
        } else {
            input_.clear();
            recoveringInputOverflow_ = false;
        }
        return true;
    }
    if (received && incoming.empty()) {
        session_.clearInputAndOutgoing();
        currentBTMsg.clear();
        customPresetNumberChangePending = false;
        recoveringInputOverflow_ = false;
        while (bleControl.byteAvailable()) {
            bleControl.readByte();
        }
        return true;
    }
    if (received) {
        processSparkData(incoming);
    }
    return false;
}

bool SparkDataControl::sendMessageToBT(ByteVector &msg) {
    DEBUG_PRINTLN("Sending message via BT.");
    return bleControl.writeToAmp(msg, withDelay);
}

/////////////////////////////////////////////////////////
// KEYBOARD RELATED
/////////////////////////////////////////////////////////

void SparkDataControl::sendButtonPressAsKeyboard(keyboardKeyDefinition k) {
    if (platform_.keyboardConnected()) {

        Serial.printf("Sending button: %d - mod: %d - repeat: %d\n", k.key, k.modifier, k.repeat);
        if (k.modifier != 0)
            platform_.pressKey(k.modifier);
        for (uint8_t i = 0; i <= k.repeat; i++) {
            platform_.writeKey(k.key);
        }
        if (k.modifier != 0)
            platform_.releaseKey(k.modifier);
        lastKeyboardButtonPressed_ = k.keyUid;
        lastKeyboardButtonPressedString_ = k.display;
    } else {
        Serial.println("Keyboard not connected");
    }
}

void SparkDataControl::resetLastKeyboardButtonPressed() {
    lastKeyboardButtonPressed_ = 0;
    lastKeyboardButtonPressedString_ = "";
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

    currentMsg = session_.message().sparkLooperCommand(session_.nextMessageNumber(), command);
    DEBUG_PRINTF("Spark Looper: %02x\n", command);

    return triggerCommand(currentMsg);
}

void SparkDataControl::tapTempoButton() {
    looperControl_.tapTempo(millis());
}

bool SparkDataControl::switchTuner(bool on) {
    DEBUG_PRINTF("Switching Tuner %s\n", on ? "on" : "off");
    currentMsg = session_.message().switchTuner(session_.nextMessageNumber(), on);
    return triggerCommand(currentMsg);
}

bool SparkDataControl::updateLooperSettings() {
    DEBUG_PRINTF("Updating looper settings: %s\n", looperControl_.looperSetting().getJson().c_str());
    currentMsg = session_.message().updateLooperSettings(session_.nextMessageNumber(), looperControl_.looperSetting());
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
    currentMsg = session_.message().getLooperStatus(session_.nextMessageNumber());
    return triggerCommand(currentMsg);
}

bool SparkDataControl::sparkLooperGetConfig() {
    currentMsg = session_.message().getLooperConfig(session_.nextMessageNumber());
    return triggerCommand(currentMsg);
}

bool SparkDataControl::sparkLooperGetRecordStatus() {
    currentMsg = session_.message().getLooperRecordStatus(session_.nextMessageNumber());
    return triggerCommand(currentMsg);
}
