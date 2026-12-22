#include "SparkPresetControl.h"
#include "SparkBankNavigation.h"
#include <sstream>

SparkPresetControl::SparkPresetControl(SparkStatus &status, SparkPresetStorage &storage)
    : statusObject(status), presetStorage(storage),
      presetRepository(storage, statusObject.ampSerialNumber()) {
}

SparkPresetControl::~SparkPresetControl() {
}

void SparkPresetControl::init(OperationMode operationMode) {
    presetRepository.init();
    if (operationMode == SPARK_MODE_APP) {
        Serial.print("Initializing APP mode");
    }
    if (operationMode == SPARK_MODE_AMP) {
        Serial.print("Initializing AMP mode");
        selection_.pendingBank_ = 1;
        selection_.activeBank_ = 1;
        selection_.activePresetNum_ = 1;
        selection_.pendingPresetNum_ = 1;

        selection_.activePreset_ = presetRepository.getPreset(selection_.activePresetNum_, selection_.activeBank_);
        selection_.pendingPreset_ = presetRepository.getPreset(selection_.activePresetNum_,
                                                 selection_.pendingBank_);
    }
}

/////////////////////////////////////////////////////////
// PRESET RELATED
/////////////////////////////////////////////////////////

Preset SparkPresetControl::getPreset(int bank, int pre) {
    return presetRepository.getPreset(bank, pre);
}

Preset SparkPresetControl::getAmpCompatiblePreset(int bank, int pre) {
    if (presetRepository.hasCustomPreset(bank, pre)) return getPreset(bank, pre);
    for (int slot = PRESETS_PER_BANK; slot >= 1; --slot) {
        if (presetRepository.hasCustomPreset(bank, slot)) {
            Serial.printf("AMP slot %d-%d is empty; using slot %d for protocol compatibility.\n",
                          bank, pre, slot);
            return getPreset(bank, slot);
        }
    }
    Serial.printf("No preset available for AMP slot %d-%d.\n", bank, pre);
    return {};
}

SparkPresetPoller::Action SparkPresetControl::pollMissingHWPresets(uint32_t now, bool connected, bool canSend) {
    const SparkPresetPoller::Action action = presetPoller.tick(
        now, connected, !selection_.activePreset_.isEmpty,
        presetRepository.numberOfHWPresets(), canSend,
        [this](int preset) { return presetRepository.isHWPresetMissing(preset); });
    if (action.type == SparkPresetPoller::COMPLETE) {
        allHWPresetsAvailable_ = action.allAvailable;
    }
    return action;
}

void SparkPresetControl::resetStatus() {

    presetPoller.cancel();
    presetRepository.numberOfHWBanks() = 1;
    presetRepository.initHWPresets();
    selection_ = {};
    cancelPresetChange();
    allHWPresetsAvailable_ = false;
}

bool SparkPresetControl::checkForUpdates(int operationMode) {
    bool requestCurrent = false;

    if (statusObject.isPresetNumberUpdated() &&
        (operationMode == SPARK_MODE_APP)) {
        if (selection_.pendingBank_ == 0) {
            DEBUG_PRINTLN("Preset number has changed, updating active preset");
            requestCurrent = setActiveHWPreset();
        }
        statusObject.resetPresetNumberUpdateFlag();
    }

    // Check if active preset has been updated
    // If so, update the preset variables

    if (statusObject.isPresetUpdated() &&
        (operationMode == SPARK_MODE_APP)) {

        DEBUG_PRINTLN("Preset has changed, updating active with current preset");
        const bool updatePending = pendingMatchesActive() && !selectionCommandPending_;
        selection_.activePreset_ = statusObject.currentPreset();
        if (updatePending) selection_.pendingPreset_ = selection_.activePreset_;
        /*
        selection_.pendingPreset_ = statusObject.currentPreset();
        updateActiveWithPendingPreset();
        */
        statusObject.resetPresetUpdateFlag();
    }
    return requestCurrent;
}

void SparkPresetControl::updateActiveWithPendingPreset() {
    selection_.confirm();
}

bool SparkPresetControl::prepareHardwarePreset(int preset) {
    if (preset < 1 || preset > presetRepository.numberOfHWBanks() * PRESETS_PER_BANK) {
        Serial.println("Requested hardware preset out of bounds.");
        return false;
    }
    selection_.pendingBank_ = 0;
    selection_.pendingHWBank_ = (preset - 1) / PRESETS_PER_BANK;
    selection_.pendingPresetNum_ = (preset - 1) % PRESETS_PER_BANK + 1;
    selection_.pendingPreset_ = presetRepository.getPreset(0, preset);
    return true;
}

void SparkPresetControl::beginPresetChange(bool custom) {
    commandedPreset_ = selection_.pendingPreset_;
    commandedBank_ = selection_.pendingBank_;
    commandedPresetNum_ = selection_.pendingPresetNum_;
    commandedHWBank_ = selection_.pendingHWBank_;
    selectionCommandPending_ = true;
    presetChangePending_ = custom;
}

bool SparkPresetControl::pendingMatchesActive() const {
    return selection_.pendingBank_ == selection_.activeBank_ &&
           selection_.pendingPresetNum_ == selection_.activePresetNum_ &&
           (selection_.pendingBank_ != 0 || selection_.pendingHWBank_ == selection_.activeHWBank_);
}

void SparkPresetControl::setAmpParameters(string ampName) {
    if (ampName == AMP_NAME_SPARK_2) {
        presetRepository.numberOfHWBanks() = 2;
    } else {
        presetRepository.numberOfHWBanks() = 1;
    }
    presetRepository.initHWPresets();
}

void SparkPresetControl::setBank(int i) {
    if (i > presetRepository.getNumberOfBanks() || i < 0)
        return;
    selection_.activeBank_ = selection_.pendingBank_ = i;
}

void SparkPresetControl::increaseBank(OperationMode operationMode) {
    const int customBanks = operationMode == SPARK_MODE_AMP ? max(1, numberOfBanks()) : numberOfBanks();
    SparkBankNavigation::increase(selection_.pendingBank_, selection_.pendingHWBank_, customBanks,
                                  presetRepository.numberOfHWBanks(), operationMode);
    updatePendingBankStatus(operationMode);
}

void SparkPresetControl::decreaseBank(OperationMode operationMode) {
    const int customBanks = operationMode == SPARK_MODE_AMP ? max(1, numberOfBanks()) : numberOfBanks();
    SparkBankNavigation::decrease(selection_.pendingBank_, selection_.pendingHWBank_, customBanks,
                                  presetRepository.numberOfHWBanks(), operationMode);
    updatePendingBankStatus(operationMode);
}

void SparkPresetControl::updatePendingBankStatus(OperationMode operationMode) {
    // Mark selected bank as the pending Bank to mark in display.
    // The device is configured so that it does not immediately
    // switch presets when a bank is changed, it does so only when
    // the preset button is pushed afterwards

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
    presetRepository.validateChecksums(checksums);
}

void SparkPresetControl::updatePendingPreset(int bnk) {
    int presetNum = selection_.activePresetNum_ == 0 ? 1 : selection_.activePresetNum_;
    const int cachePresetNum = bnk == 0 ? presetNum + selection_.pendingHWBank_ * PRESETS_PER_BANK : presetNum;
    selection_.pendingPreset_ = getPreset(bnk, cachePresetNum);
    selection_.pendingPresetNum_ = presetNum;
}

void SparkPresetControl::updatePendingWithActive() {
    selection_.revert();
}

bool SparkPresetControl::setActiveHWPreset() {

    selection_.activePreset_ = presetRepository.getPreset(
        selection_.pendingBank_, selection_.pendingPresetNum_ + selection_.pendingHWBank_ * PRESETS_PER_BANK);
    selection_.activePresetNum_ = selection_.pendingPresetNum_;
    selection_.activeHWBank_ = selection_.pendingHWBank_;
    if (selection_.activePreset_.isEmpty) {
        DEBUG_PRINTLN("Cache not filled, getting preset from Spark");
        return true;
    }
    return false;
}

SparkPresetControl::Action SparkPresetControl::switchPreset(int pre, bool isInitial, OperationMode operationMode) {

    DEBUG_PRINTLN("Entering switchPreset()");
    Action action = {Action::NONE, 0};

    int bnk = selection_.pendingBank_;
    if (pre < 1 || pre > PRESETS_PER_BANK) {
        Serial.println("Requested preset out of bounds.");
        return action;
    }
    const bool sameActive = pre == selection_.activePresetNum_ &&
        selection_.activeBank_ == selection_.pendingBank_ &&
        selection_.pendingHWBank_ == selection_.activeHWBank_ &&
        !selection_.activePreset_.isEmpty && !isInitial;
    if (operationMode == SPARK_MODE_APP && bnk > 0 && !sameActive) {
        if (!presetRepository.hasCustomPreset(bnk, pre)) {
            Serial.printf("Preset slot %d-%d is empty.\n", bnk, pre);
            responseMsg_ = "EMPTY";
            return action;
        }
        Preset preset = presetRepository.getPreset(bnk, pre);
        if (preset.isEmpty) return action;
        selection_.pendingPreset_ = std::move(preset);
    }
    selection_.pendingPresetNum_ = pre;

    if (operationMode == SPARK_MODE_APP) {
        // Check if selected preset is equal to active preset.
        // In this case toggle the drive pedal only
        if (sameActive) {

            action.type = Action::TOGGLE_DRIVE;

        }
        // Preset is actually changing
        else {
            // Switch HW preset
            if (bnk == 0) {
                int presetNum = pre + selection_.pendingHWBank_ * PRESETS_PER_BANK;
                Serial.printf("Changing to HW preset %d...", presetNum);
                selection_.pendingPreset_ = presetRepository.getPreset(bnk, presetNum);
                if (selection_.pendingPreset_.isEmpty) {
                    DEBUG_PRINTLN("Pending preset empty");
                }
                action = {Action::CHANGE_HARDWARE, presetNum};
            }
            // Switch to custom preset
            else {
                Serial.printf("Changing to preset %02d-%d...", bnk, pre);
                action.type = Action::CHANGE_CUSTOM;

            } // Else (custom preset)
        } // else (preset changing)
    } // if APP / LOOPER mode
    return action;
}

bool SparkPresetControl::updateFromSparkResponseHWPreset(int presetNum) {

    // selection_.activePreset_ = statusObject.currentPreset();
    Preset newPreset = presetRepository.getPreset(0, presetNum);
    if (newPreset.isEmpty) {
        Serial.println("Preset number changed, preset not cached, getting current preset from Spark");
    }
    // In case there are more than (PRESETS_PER_BANK) HW Presets, we have to calculate modulo (for internal display);
    selection_.activePresetNum_ = ((presetNum - 1) % PRESETS_PER_BANK) + 1;
    selection_.activeBank_ = 0;
    // calculate current HW bank
    selection_.activeHWBank_ = (presetNum - 1) / PRESETS_PER_BANK;
    selection_.activePreset_ = newPreset;

    if (!selectionCommandPending_) selection_.revert();
    return newPreset.isEmpty;
    /* TODO: IMPORTANT: When preset is changed at AMP (0338), we need to read the current preset and update the bank/preset.
                If preset number was requested by us (0310), we need to compare if the current preset is the same as the number of the current HW preset number.
                In case it is the same, we need to update the bank/preset number, otherwise stay as is.
    */
}

void SparkPresetControl::toggleFX(Pedal receivedEffect) {
    DEBUG_PRINTF("Received FX: %s, Status: %s\n", receivedEffect.name.c_str(), receivedEffect.isOn ? "on" : "off");
    for (Pedal &pdl : selection_.activePreset_.pedals) {
        if (pdl.name == receivedEffect.name) {
            DEBUG_PRINTF("activePreset before: %s, Status: %s\n", pdl.name.c_str(), pdl.isOn ? "on" : "off");
        }
    }
    for (Pedal &pdl : selection_.activePreset_.pedals) {
        if (pdl.name == receivedEffect.name) {
            pdl.isOn = receivedEffect.isOn;
        }
    }
    for (Pedal &pdl : selection_.activePreset_.pedals) {
        if (pdl.name == receivedEffect.name) {
            DEBUG_PRINTF("activePreset after: %s, Status: %s\n", pdl.name.c_str(), pdl.isOn ? "on" : "off");
        }
    }
    if (pendingMatchesActive() && !selectionCommandPending_) selection_.pendingPreset_ = selection_.activePreset_;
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
        const bool updatePending = pendingMatchesActive() && !selectionCommandPending_;
        selection_.activePreset_ = statusObject.currentPreset();
        if (updatePending) selection_.pendingPreset_ = selection_.activePreset_;
    }
    if (isSpecial) {
        DEBUG_PRINTF("Storing preset %d into cache.\n", presetNumber + 1);
        presetRepository.insertHWPreset(presetNumber, receivedPreset);
    }
    statusObject.resetPresetUpdateFlag();
}

void SparkPresetControl::updateFromSparkResponseAmpPreset(char *presetJson) {
    presetEditMode_ = PRESET_EDIT_STORE;
    appReceivedPreset_ = presetRepository.getPresetFromJson(presetJson);
    DEBUG_PRINTLN("received from app:");
    DEBUG_PRINTLN(appReceivedPreset_.json.c_str());
    presetNumToEdit_ = 0;
}

bool SparkPresetControl::updateFromSparkResponseACK() {
    const bool pendingIsCommanded = selection_.pendingBank_ == commandedBank_ &&
        selection_.pendingPresetNum_ == commandedPresetNum_ &&
        (commandedBank_ != 0 || selection_.pendingHWBank_ == commandedHWBank_);
    selection_.activeBank_ = commandedBank_;
    selection_.activePresetNum_ = commandedPresetNum_;
    selection_.activeHWBank_ = commandedHWBank_;
    selection_.activePreset_ = commandedPreset_;
    if (commandedBank_ == 0 && selection_.activePreset_.isEmpty) {
        selection_.activePreset_ = presetRepository.getPreset(
            0, commandedPresetNum_ + commandedHWBank_ * PRESETS_PER_BANK);
    }
    if (pendingIsCommanded) selection_.pendingPreset_ = selection_.activePreset_;
    selectionCommandPending_ = false;
    return commandedBank_ == 0 && selection_.activePreset_.isEmpty;
}

SparkPresetControl::Action SparkPresetControl::increasePresetLooper(OperationMode mode, SubMode subMode, bool connected) {
    return movePresetLooper(1, mode, subMode, connected);
}

SparkPresetControl::Action SparkPresetControl::decreasePresetLooper(OperationMode mode, SubMode subMode, bool connected) {
    return movePresetLooper(-1, mode, subMode, connected);
}

SparkPresetControl::Action SparkPresetControl::movePresetLooper(int direction, OperationMode mode,
                                                               SubMode subMode, bool connected) {
    if (!connected ||
        (subMode != SUB_MODE_LOOPER && subMode != SUB_MODE_LOOP_CONTROL)) {
        Serial.println("Looper preset change: Spark Amp not connected or not in Looper mode, doing nothing");
        return {Action::NONE, 0};
    }

    const int hardwareBanks = presetRepository.numberOfHWBanks();
    const int totalSlots = (hardwareBanks + numberOfBanks()) * PRESETS_PER_BANK;
    int bankIndex = selection_.pendingBank_ == 0
        ? selection_.pendingHWBank_ : hardwareBanks + selection_.pendingBank_ - 1;
    int index = bankIndex * PRESETS_PER_BANK + max(1, selection_.activePresetNum_) - 1;
    for (int checked = 0; checked < totalSlots; ++checked) {
        index = (index + direction + totalSlots) % totalSlots;
        bankIndex = index / PRESETS_PER_BANK;
        const int slot = index % PRESETS_PER_BANK + 1;
        const int bank = bankIndex < hardwareBanks ? 0 : bankIndex - hardwareBanks + 1;
        if (bank != 0 && !presetRepository.hasCustomPreset(bank, slot)) continue;
        selection_.pendingBank_ = bank;
        if (bank == 0) selection_.pendingHWBank_ = bankIndex;
        return switchPreset(slot, false, mode);
    }
    Serial.println("No preset available for looper navigation.");
    return {Action::NONE, 0};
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
        selection_.activePresetNum_ = selection_.pendingPresetNum_ = presetNum;
        DEBUG_PRINTF("Reading presetEdit %d - %02d\n", selection_.activeBank_, selection_.activePresetNum_);
        selection_.activePreset_ = presetRepository.getPreset(selection_.activeBank_, selection_.activePresetNum_);
        selection_.pendingPreset_ = selection_.activePreset_;
    }
}

void SparkPresetControl::processStorePresetRequest(int presetNum) {

    responseMsg_ = "";
    if (presetEditMode_ == PRESET_EDIT_STORE) {
        if (presetNumToEdit_ == presetNum && presetBankToEdit_ == selection_.pendingBank_) {
            PresetStoreResult responseCode;
            pair<int, int> storedAt;
            responseCode = presetRepository.storePreset(appReceivedPreset_,
                                                     selection_.pendingBank_, presetNum, &storedAt);
            if (responseCode == STORE_PRESET_OK) {
                Serial.println("Successfully stored preset");
                resetPresetEdit(true, true);
                appReceivedPreset_ = {};
                selection_.activeBank_ = selection_.pendingBank_ = storedAt.first;
                selection_.activePresetNum_ = selection_.pendingPresetNum_ = storedAt.second;
                selection_.activePreset_ = presetRepository.getPreset(storedAt.first, storedAt.second);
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
            selection_.activePresetNum_ = selection_.pendingPresetNum_ = presetNum;
            selection_.activePreset_ = presetRepository.getPreset(selection_.activeBank_,
                                                    selection_.activePresetNum_);
            selection_.pendingPreset_ = selection_.activePreset_;
            presetNumToEdit_ = presetNum;
            presetBankToEdit_ = selection_.pendingBank_;
        }
    }
}

bool SparkPresetControl::readLastPresetFromFile(int &selectedPresetNum) {

    if (statusObject.ampSerialNumber().empty()) {
        Serial.println("Cannot read the last preset without an amp serial number.");
        return false;
    }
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
    if (!(fileStream >> bank >> presetNum) || bank < 0 || presetNum < 1 ||
        (bank == 0 && presetNum > presetRepository.numberOfHWBanks() * PRESETS_PER_BANK) ||
        (bank > 0 && !presetRepository.hasCustomPreset(bank, presetNum))) {
        Serial.println("Invalid last preset file.");
        return false;
    }
    selection_.pendingBank_ = bank;
    // In case there are more than (PRESETS_PER_BANK) HW Presets, we have to calculate modulo (for internal display);
    selection_.pendingPresetNum_ = ((presetNum - 1) % PRESETS_PER_BANK) + 1;
    // calculate current HW bank
    if (bank == 0) selection_.pendingHWBank_ = (presetNum - 1) / PRESETS_PER_BANK;
    selectedPresetNum = selection_.pendingPresetNum_;
    return true;
}

bool SparkPresetControl::writeCurrentPresetToFile() {
    // Save currentPreset to file
    // Serial.println("Saving preset to last preset file.");

    // in case of multiple HW banks, calculate "real" preset number
    if (statusObject.ampSerialNumber().empty()) {
        Serial.println("Cannot save the last preset without an amp serial number.");
        return false;
    }
    if (selection_.activePresetNum_ < 1 || selection_.activePresetNum_ > PRESETS_PER_BANK) {
        Serial.println("Cannot save an unknown preset selection.");
        return false;
    }
    int currentPresetNum = selection_.activePresetNum_;
    if (selection_.activeBank_ == 0) currentPresetNum += selection_.activeHWBank_ * PRESETS_PER_BANK;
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
        responseCode = presetRepository.deletePreset(selection_.activeBank_,
                                                  selection_.activePresetNum_);
        if (responseCode == DELETE_PRESET_OK || responseCode == DELETE_PRESET_FILE_NOT_EXIST) {
            Serial.printf("Successfully deleted preset %d-%d\n", selection_.pendingBank_,
                          selection_.activePresetNum_);
            presetNumToEdit_ = 0;
            presetBankToEdit_ = 0;
            if (responseCode == DELETE_PRESET_OK) {
                const int count = presetRepository.numberOfCustomPresets();
                const int index = min((selection_.activeBank_ - 1) * PRESETS_PER_BANK +
                                      selection_.activePresetNum_, max(1, count));
                selection_.activeBank_ = selection_.pendingBank_ = (index - 1) / PRESETS_PER_BANK + 1;
                selection_.activePresetNum_ = selection_.pendingPresetNum_ = (index - 1) % PRESETS_PER_BANK + 1;
            }
            selection_.activePreset_ = presetRepository.getPreset(selection_.pendingBank_,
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

bool SparkPresetControl::handleDeletePreset(OperationMode operationMode) {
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
