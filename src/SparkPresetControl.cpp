#include "SparkPresetControl.h"
#include "SparkBankNavigation.h"
#include "SparkDataControl.h"

SparkPresetControl::SparkPresetControl(SparkStatus &status)
    : statusObject(status), presetBuilder(presetStorage, statusObject.ampSerialNumber()) {
}

SparkPresetControl::~SparkPresetControl() {
}

void SparkPresetControl::init(SparkDataControl &dataControl) {

    sparkDC = &dataControl;
    OperationMode operationMode = sparkDC->operationMode();
    presetBuilder.init();
    if (operationMode == SPARK_MODE_APP) {
        Serial.print("Initializing APP mode");
    }
    if (operationMode == SPARK_MODE_AMP) {
        Serial.print("Initializing AMP mode");
        selection_.pendingBank_ = 1;
        selection_.activeBank_ = 1;
        selection_.activePresetNum_ = 1;
        selection_.pendingPresetNum_ = 1;

        selection_.activePreset_ = presetBuilder.getPreset(selection_.activePresetNum_, selection_.activeBank_);
        selection_.pendingPreset_ = presetBuilder.getPreset(selection_.activePresetNum_,
                                                 selection_.pendingBank_);
    }
}

/////////////////////////////////////////////////////////
// PRESET RELATED
/////////////////////////////////////////////////////////

Preset SparkPresetControl::getPreset(int bank, int pre) {
    return presetBuilder.getPreset(bank, pre);
}

void SparkPresetControl::getMissingHWPresets() {
    const SparkPresetPoller::Action action = presetPoller.tick(
        millis(), sparkDC->processAction(), !selection_.activePreset_.isEmpty,
        presetBuilder.numberOfHWPresets(),
        [this](int preset) { return presetBuilder.isHWPresetMissing(preset); });
    switch (action.type) {
    case SparkPresetPoller::REQUEST_CURRENT:
        sparkDC->getCurrentPresetFromSpark();
        break;
    case SparkPresetPoller::REQUEST_HARDWARE:
        sparkDC->readHWPreset(action.preset);
        break;
    case SparkPresetPoller::COMPLETE:
        allHWPresetsAvailable_ = action.allAvailable;
        break;
    case SparkPresetPoller::NONE:
        break;
    }
}

void SparkPresetControl::resetStatus() {

    presetPoller.cancel();
    presetBuilder.initHWPresets();
    presetBuilder.numberOfHWBanks() = 1;
    selection_.activePresetNum_ = selection_.pendingPresetNum_ = 1;
    selection_.activeHWBank_ = selection_.activeBank_ = selection_.pendingHWBank_ = selection_.pendingBank_ = 0;
}

void SparkPresetControl::checkForUpdates(int operationMode) {

    if (statusObject.isPresetNumberUpdated() &&
        (operationMode == SPARK_MODE_APP)) {
        if (selection_.pendingBank_ == 0) {
            DEBUG_PRINTLN("Preset number has changed, updating active preset");
            setActiveHWPreset();
        }
        statusObject.resetPresetNumberUpdateFlag();
    }

    // Check if active preset has been updated
    // If so, update the preset variables

    if (statusObject.isPresetUpdated() &&
        (operationMode == SPARK_MODE_APP)) {

        DEBUG_PRINTLN("Preset has changed, updating active with current preset");
        selection_.activePreset_ = statusObject.currentPreset();
        updatePendingWithActive();
        /*
        selection_.pendingPreset_ = statusObject.currentPreset();
        updateActiveWithPendingPreset();
        */
        statusObject.resetPresetUpdateFlag();
    }
}

void SparkPresetControl::updateActiveWithPendingPreset() {
    selection_.confirm();
}

void SparkPresetControl::setAmpParameters(string ampName) {
    if (ampName == AMP_NAME_SPARK_2) {
        presetBuilder.numberOfHWBanks() = 2;
    } else {
        presetBuilder.numberOfHWBanks() = 1;
    }
    presetBuilder.initHWPresets();
}

void SparkPresetControl::setBank(int i) {
    if (i > presetBuilder.getNumberOfBanks() || i < 0)
        return;
    selection_.activeBank_ = selection_.pendingBank_ = i;
}

void SparkPresetControl::increaseBank() {

    OperationMode operationMode = sparkDC->operationMode();
    if (!sparkDC->processAction()) {
        return;
    }

    SparkBankNavigation::increase(selection_.pendingBank_, selection_.pendingHWBank_, numberOfBanks(),
                                  presetBuilder.numberOfHWBanks(), operationMode);
    updatePendingBankStatus();
}

void SparkPresetControl::decreaseBank() {

    OperationMode operationMode = sparkDC->operationMode();

    if (!sparkDC->processAction()) {
        return;
    }

    SparkBankNavigation::decrease(selection_.pendingBank_, selection_.pendingHWBank_, numberOfBanks(),
                                  presetBuilder.numberOfHWBanks(), operationMode);
    updatePendingBankStatus();
}

void SparkPresetControl::updatePendingBankStatus() {
    // Mark selected bank as the pending Bank to mark in display.
    // The device is configured so that it does not immediately
    // switch presets when a bank is changed, it does so only when
    // the preset button is pushed afterwards

    OperationMode operationMode = sparkDC->operationMode();

    // if (selection_.pendingBank_ != 0) {
    updatePendingPreset(selection_.pendingBank_);
    //}
    if (operationMode == SPARK_MODE_AMP) {
        selection_.activeBank_ = selection_.pendingBank_;
        updateActiveWithPendingPreset();
        if (presetEditMode_ == PRESET_EDIT_DELETE) {
            resetPresetEdit(true, true);
        } else if (presetEditMode_ == PRESET_EDIT_STORE) {
            resetPresetEdit(false, false);
        }
    }
}

void SparkPresetControl::validateChecksums(vector<byte> checksums) {
    presetBuilder.validateChecksums(checksums);
}

void SparkPresetControl::updatePendingPreset(int bnk) {
    int presetNum = selection_.activePresetNum_ == 0 ? 1 : selection_.activePresetNum_;
    selection_.pendingPreset_ = getPreset(bnk, presetNum);
    selection_.pendingPresetNum_ = presetNum;
}

void SparkPresetControl::updatePendingWithActive() {
    selection_.revert();
}

void SparkPresetControl::setActiveHWPreset() {

    selection_.activePreset_ = presetBuilder.getPreset(selection_.pendingBank_, selection_.pendingPresetNum_);
    selection_.activePresetNum_ = selection_.pendingPresetNum_;
    selection_.activeHWBank_ = selection_.pendingHWBank_;
    if (selection_.activePreset_.isEmpty) {
        DEBUG_PRINTLN("Cache not filled, getting preset from Spark");
        sparkDC->getCurrentPresetFromSpark();
    }
}

bool SparkPresetControl::switchPreset(int pre, bool isInitial) {

    OperationMode operationMode = sparkDC->operationMode();
    DEBUG_PRINTLN("Entering switchPreset()");
    bool retValue = false;

    int bnk = selection_.pendingBank_;
    selection_.pendingPresetNum_ = pre;

    if (operationMode == SPARK_MODE_APP) {
        // Check if selected preset is equal to active preset.
        // In this case toggle the drive pedal only
        if (pre == selection_.activePresetNum_ &&
            selection_.activeBank_ == selection_.pendingBank_ &&
            selection_.pendingHWBank_ == selection_.activeHWBank_ &&
            !(selection_.activePreset_.isEmpty) &&
            !isInitial) {

            retValue = sparkDC->toggleEffect(INDEX_FX_DRIVE);

        }
        // Preset is actually changing
        else {
            // Switch HW preset
            if (bnk == 0) {
                int presetNum = pre + selection_.pendingHWBank_ * PRESETS_PER_BANK;
                Serial.printf("Changing to HW preset %d...", presetNum);
                selection_.pendingPreset_ = presetBuilder.getPreset(bnk, presetNum);
                if (selection_.pendingPreset_.isEmpty) {
                    DEBUG_PRINTLN("Pending preset empty");
                }
                retValue = sparkDC->changeHWPreset(presetNum);
            }
            // Switch to custom preset
            else {
                Serial.printf("Changing to preset %02d-%d...", bnk, pre);
                selection_.pendingPreset_ = presetBuilder.getPreset(bnk, pre);
                if (selection_.activePreset_.isEmpty) {
                    Serial.println("Active preset empty, initializing.");
                    selection_.activePreset_ = selection_.pendingPreset_;
                }
                if (selection_.pendingPreset_.isEmpty) {
                    Serial.println("Empty preset, skipping further processing");
                    return false;
                }

                retValue = sparkDC->changePreset(selection_.pendingPreset_);

            } // Else (custom preset)
        } // else (preset changing)
    } // if APP / LOOPER mode
    /*if (retValue == true) {
        selection_.activeBank_ = bnk;
        selection_.activePresetNum_ = pre;
    }*/

    return retValue;
}

void SparkPresetControl::updateFromSparkResponseHWPreset(int presetNum) {

    // selection_.activePreset_ = statusObject.currentPreset();
    Preset newPreset = presetBuilder.getPreset(selection_.activeBank_, presetNum);
    if (newPreset.isEmpty) {
        Serial.println("Preset number changed, preset not cached, getting current preset from Spark");
        sparkDC->getCurrentPresetFromSpark();
    }
    // In case there are more than (PRESETS_PER_BANK) HW Presets, we have to calculate modulo (for internal display);
    selection_.activePresetNum_ = ((presetNum - 1) % PRESETS_PER_BANK) + 1;
    selection_.activeBank_ = selection_.pendingBank_ = 0;
    // calculate current HW bank
    selection_.activeHWBank_ = (presetNum - 1) / PRESETS_PER_BANK;
    selection_.activePreset_ = newPreset;

    selection_.pendingPresetNum_ = selection_.activePresetNum_;
    selection_.pendingHWBank_ = selection_.activeHWBank_;
    /* TODO: IMPORTANT: When preset is changed at AMP (0338), we need to read the current preset and update the bank/preset.
                If preset number was requested by us (0310), we need to compare if the current preset is the same as the number of the current HW preset number.
                In case it is the same, we need to update the bank/preset number, otherwise stay as is.
    */
}

void SparkPresetControl::toggleFX(Pedal receivedEffect) {
    DEBUG_PRINTF("Received FX: %s, Status: %s\n", receivedEffect.name, receivedEffect.isOn ? "on" : "off");
    for (Pedal &pdl : selection_.activePreset_.pedals) {
        if (pdl.name == receivedEffect.name) {
            DEBUG_PRINTF("activePreset before: %s, Status: %s\n", pdl.name, pdl.isOn ? "on" : "off");
        }
    }
    for (Pedal &pdl : selection_.activePreset_.pedals) {
        if (pdl.name == receivedEffect.name) {
            pdl.isOn = receivedEffect.isOn;
        }
    }
    for (Pedal &pdl : selection_.activePreset_.pedals) {
        if (pdl.name == receivedEffect.name) {
            DEBUG_PRINTF("activePreset after: %s, Status: %s\n", pdl.name, pdl.isOn ? "on" : "off");
        }
    }
    updatePendingWithActive();
}

void SparkPresetControl::switchFXOnOff(const string fxName, bool onOff) {
    Serial.printf("Switching %s effect %s...", onOff ? "On" : "Off",
                  fxName.c_str());
    for (Pedal &pdl : selection_.pendingPreset_.pedals) {
        //    for (int i = 0; i < pendingPreset.pedals.size(); i++) {
        if (pdl.name == fxName) {
            pdl.isOn = onOff;
            break;
        }
    }
}

void SparkPresetControl::updateFromSparkResponsePreset(bool isSpecial) {

    Preset receivedPreset = statusObject.currentPreset();
    int presetNumber = receivedPreset.presetNumber;

    // in case the preset is a HW preset and the current selected one,
    // (or not coming from the background process to retrieve missing presets)
    // if ((selection_.activePresetNum_ == presetNumber && selection_.pendingBank_ == 0) || !isSpecial) {
    if (!isSpecial) {
        DEBUG_PRINTLN("Updating activePreset...");
        selection_.activePreset_ = statusObject.currentPreset();
        updatePendingWithActive();
    }
    if (isSpecial) {
        DEBUG_PRINTF("Storing preset %d into cache.\n", presetNumber + 1);
        presetBuilder.insertHWPreset(presetNumber, receivedPreset);
        statusObject.resetPresetUpdateFlag();
        // TODO: Check if everything works without backward searching presets in non-special mode
        string uuid = selection_.activePreset_.uuid;
        pair<int, int> bankPreset = presetBuilder.getBankPresetNumFromUUID(uuid);
        int checkPresetNum = std::get<1>(bankPreset);
        if (checkPresetNum != 0) {
            selection_.activeBank_ = std::get<0>(bankPreset);
            selection_.activePresetNum_ = ((checkPresetNum - 1) % PRESETS_PER_BANK) + 1;
            if (selection_.activeBank_ == 0) {
                selection_.activeHWBank_ = (checkPresetNum - 1) / PRESETS_PER_BANK;
            }
        } else {
            Serial.println("Preset not found, not changing.");
        }
    }
}

void SparkPresetControl::updateFromSparkResponseAmpPreset(char *presetJson) {
    presetEditMode_ = PRESET_EDIT_STORE;
    appReceivedPreset_ = presetBuilder.getPresetFromJson(presetJson);
    DEBUG_PRINTLN("received from app:");
    DEBUG_PRINTLN(appReceivedPreset_.json.c_str());
    presetNumToEdit_ = 0;
}

void SparkPresetControl::updateFromSparkResponseACK() {
    if (selection_.pendingBank_ == 0) {
        setActiveHWPreset();
        // updatePendingWithActive();
    } // else {
    updateActiveWithPendingPreset();
    //}
}

bool SparkPresetControl::increasePresetLooper() {

    SubMode subMode = sparkDC->subMode();
    if (!sparkDC->processAction() ||
        (subMode != SUB_MODE_LOOPER && subMode != SUB_MODE_LOOP_CONTROL)) {
        Serial.println("Looper preset change: Spark Amp not connected or not in Looper mode, doing nothing");
        return false;
    }

    int selectedPresetNum;
    if (selection_.activePresetNum_ == 4) {
        selectedPresetNum = 1;
        if (selection_.pendingBank_ == numberOfBanks()) {
            selection_.pendingBank_ = 0;
            selection_.activeHWBank_ = 0;
        }
        // Check if to increase bank or if to switch between HW banks, cycle through HW banks first
        else if (selection_.activeHWBank_ < presetBuilder.numberOfHWBanks() - 1) {
            selection_.activeHWBank_++;
        } else {
            selection_.pendingBank_++;
        }
    } else {
        selectedPresetNum = selection_.activePresetNum_ + 1;
    }
    return switchPreset(selectedPresetNum, false);
}

bool SparkPresetControl::decreasePresetLooper() {

    SubMode subMode = sparkDC->subMode();
    if (!sparkDC->processAction() ||
        (subMode != SUB_MODE_LOOPER && subMode != SUB_MODE_LOOP_CONTROL)) {
        Serial.println("Looper preset change: Spark Amp not connected or not in Looper mode, doing nothing");
        return false;
    }

    int selectedPresetNum;
    if (selection_.activePresetNum_ == 1) {
        selectedPresetNum = 4;
        if (selection_.pendingBank_ == 0 && selection_.activeHWBank_ == 0) {
            selection_.pendingBank_ = numberOfBanks();
            selection_.activeHWBank_ = presetBuilder.numberOfHWBanks() - 1;
        } else if (selection_.pendingBank_ == 0) {
            selection_.activeHWBank_--;
        } else {
            selection_.pendingBank_--;
        }
    } else {
        selectedPresetNum = selection_.activePresetNum_ - 1;
    }
    return switchPreset(selectedPresetNum, false);
}

/////////////////////////////////////////////////////////
// AMP PRESET MANAGER
/////////////////////////////////////////////////////////

void SparkPresetControl::processPresetEdit(int presetNum) {
    if (presetNum == 0) {
        processDeletePresetRequest();
    } else if (presetEditMode_ == PRESET_EDIT_STORE) {
        processStorePresetRequest(presetNum);
    } else {
        resetPresetEdit(true, true);
        selection_.activePresetNum_ = presetNum;
        DEBUG_PRINTF("Reading presetEdit %d - %02d\n", selection_.activeBank_, selection_.activePresetNum_);
        selection_.activePreset_ = presetBuilder.getPreset(selection_.activeBank_, selection_.activePresetNum_);
        selection_.pendingPreset_ = selection_.activePreset_;
    }
}

void SparkPresetControl::processStorePresetRequest(int presetNum) {

    responseMsg_ = "";
    if (presetEditMode_ == PRESET_EDIT_STORE) {
        if (presetNumToEdit_ == presetNum && presetBankToEdit_ == selection_.pendingBank_) {
            PresetStoreResult responseCode;
            responseCode = presetBuilder.storePreset(appReceivedPreset_,
                                                     selection_.pendingBank_, presetNum);
            if (responseCode == STORE_PRESET_OK) {
                Serial.println("Successfully stored preset");
                resetPresetEdit(true, true);
                appReceivedPreset_ = {};
                selection_.activePresetNum_ = presetNum;
                selection_.activePreset_ = presetBuilder.getPreset(selection_.activeBank_,
                                                        selection_.activePresetNum_);
                selection_.pendingPreset_ = selection_.activePreset_;
                responseMsg_ = "SAVE OK";
            }
            if (responseCode == STORE_PRESET_FILE_EXISTS) {
                responseMsg_ = "PRST EXIST";
            }
            if (responseCode == STORE_PRESET_ERROR_OPEN || responseCode == STORE_PRESET_UNKNOWN_ERROR) {
                responseMsg_ = "SAVE ERROR";
            }
        } else {
            selection_.activePresetNum_ = presetNum;
            selection_.activePreset_ = presetBuilder.getPreset(selection_.activeBank_,
                                                    selection_.activePresetNum_);
            selection_.pendingPreset_ = selection_.activePreset_;
            presetNumToEdit_ = presetNum;
            presetBankToEdit_ = selection_.pendingBank_;
        }
    }
}

bool SparkPresetControl::readLastPresetFromFile() {

    string fileName = lastPresetFileNamePrefix + "_" + statusObject.ampSerialNumber() + ".txt";
    DEBUG_PRINTF("Reading last preset from file %s\n", fileName.c_str());
    string fileContent;
    if (!presetStorage.read(fileName, fileContent)) {
        Serial.println("Last preset file not found.");
        return false;
    }

    DEBUG_PRINTF("Cached preset read: %s\n", fileContent.c_str());
    stringstream fileStream(fileContent);

    int bank;
    int presetNum;
    if (!(fileStream >> bank >> presetNum) || bank < 0 || presetNum < 1) {
        Serial.println("Invalid last preset file.");
        return false;
    }
    selection_.pendingBank_ = bank;
    // In case there are more than (PRESETS_PER_BANK) HW Presets, we have to calculate modulo (for internal display);
    selection_.pendingPresetNum_ = ((presetNum - 1) % PRESETS_PER_BANK) + 1;
    // calculate current HW bank
    selection_.activeHWBank_ = (presetNum - 1) / PRESETS_PER_BANK;
    return switchPreset(selection_.pendingPresetNum_, true);
}

bool SparkPresetControl::writeCurrentPresetToFile() {
    // Save currentPreset to file
    // Serial.println("Saving preset to last preset file.");

    // in case of multiple HW banks, calculate "real" preset number
    int currentPresetNum = selection_.activeHWBank_ * PRESETS_PER_BANK + selection_.activePresetNum_;
    string currentPresetString = to_string(selection_.activeBank_) + " " + to_string(currentPresetNum);
    DEBUG_PRINTF("Preset cached: %s\n", currentPresetString.c_str());

    // Seperate cache file per amp type
    sparkPresetFileName = lastPresetFileNamePrefix + "_" + statusObject.ampSerialNumber() + ".txt";
    DEBUG_PRINTF("Storing current preset in file %s\n", sparkPresetFileName.c_str());
    if (!presetStorage.write(sparkPresetFileName, currentPresetString)) {
        Serial.println("Failed to save last preset.");
        return false;
    }
    return true;
}

void SparkPresetControl::resetPresetEdit(bool resetEditMode, bool resetPreset) {
    presetNumToEdit_ = 0;
    presetBankToEdit_ = 0;

    if (resetPreset) {
        appReceivedPreset_ = {};
    }
    if (resetEditMode) {
        presetEditMode_ = PRESET_EDIT_NONE;
    }
}

void SparkPresetControl::resetPresetEditResponse() {
    responseMsg_ = "";
}

void SparkPresetControl::processDeletePresetRequest() {
    responseMsg_ = "";
    if (presetEditMode_ == PRESET_EDIT_DELETE && selection_.activeBank_ > 0) {
        PresetDeleteResult responseCode;
        responseCode = presetBuilder.deletePreset(selection_.activeBank_,
                                                  selection_.activePresetNum_);
        if (responseCode == DELETE_PRESET_OK || responseCode == DELETE_PRESET_FILE_NOT_EXIST) {
            Serial.printf("Successfully deleted preset %d-%d\n", selection_.pendingBank_,
                          selection_.activePresetNum_);
            presetNumToEdit_ = 0;
            presetBankToEdit_ = 0;
            selection_.activePreset_ = presetBuilder.getPreset(selection_.pendingBank_,
                                                    selection_.activePresetNum_);
            selection_.pendingPreset_ = selection_.activePreset_;
            if (responseCode == DELETE_PRESET_OK) {
                responseMsg_ = "DELETE OK";
            } else {
                responseMsg_ = "FILE NOT EXITS";
            }
        }
        if (responseCode == DELETE_PRESET_ERROR_OPEN || responseCode == DELETE_PRESET_UNKNOWN_ERROR) {
            responseMsg_ = "DELETE ERROR";
        }
        resetPresetEdit(true, true);
    } else {
        setPresetDeletionFlag();
        presetNumToEdit_ = selection_.activePresetNum_;
        presetBankToEdit_ = selection_.activeBank_;
    }
}

void SparkPresetControl::setPresetDeletionFlag() {
    presetEditMode_ = PRESET_EDIT_DELETE;
}

bool SparkPresetControl::handleDeletePreset() {

    OperationMode operationMode = sparkDC->operationMode();

    if (operationMode != SPARK_MODE_AMP) {
        Serial.println("Delete Preset: Not in AMP mode, doing nothing.");
        return false;
    }

    if (presetEditMode_ == PRESET_EDIT_STORE) {
        resetPresetEdit(true, true);
    } else {
        processPresetEdit();
    }
    return true;
}

bool SparkPresetControl::processPresetSelect(int presetNum) {

    OperationMode operationMode = sparkDC->operationMode();
    if (!sparkDC->processAction()) {
        Serial.println("Action not meeting requirements, ignoring.");
        return false;
    }

    if (operationMode == SPARK_MODE_APP) {

        sparkDC->switchPreset(presetNum, false);

    } else if (operationMode == SPARK_MODE_AMP) { // AMP mode

        processPresetEdit(presetNum);
    }
    return true;
}
