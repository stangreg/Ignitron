/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#include "SparkPresetRepository.h"
#include "SparkPresetJson.h"
#include <sstream>

void SparkPresetRepository::updatePresetListUUID(int bnk, int pre, string uuid) {
    presetUUIDs[uuid] = make_pair(bnk, pre);
}

SparkPresetRepository::SparkPresetRepository(SparkPresetStorage &storage, const string &ampSerialNumber)
    : storage_(storage), ampSerialNumber_(ampSerialNumber), presetBanksNames{} {
}

void SparkPresetRepository::init() {
    // removing for now until further investigation
    // SPIFFS.begin(true);
    //  Creating vector of presets
    Serial.println("Initializing preset repository");
    resetHWPresets();
    if (!recoverPresetLists()) {
        Serial.println("Cannot initialize presets until list recovery succeeds.");
        return;
    }
    initializePresetListFromFS();
}

Preset SparkPresetRepository::getPresetFromJson(char *json) {
    string jsonString(json);

    JsonDocument jsonPreset;
    DeserializationError err = deserializeJson(jsonPreset, json);

    if (err) {
        Serial.print(F("deserializeJson() failed with code "));
        Serial.println(err.c_str());
        return {};
    }
    return SparkPresetJson::decode(jsonPreset, jsonString);
}

void SparkPresetRepository::removeListBackups() {
    if (storage_.exists(listBackupFileName) && !storage_.remove(listBackupFileName)) {
        Serial.println("Could not remove preset list backup.");
    }
    if (storage_.exists(uuidBackupFileName) && !storage_.remove(uuidBackupFileName)) {
        Serial.println("Could not remove preset UUID backup.");
    }
}

bool SparkPresetRepository::recoverPresetLists() {
    if (!storage_.exists(listUpdateMarker)) {
        return true;
    }
    string list;
    string uuids;
    if (!storage_.read(listBackupFileName, list) || !storage_.read(uuidBackupFileName, uuids)) {
        Serial.println("Preset list recovery backups are missing or unreadable.");
        return false;
    }
    if (!storage_.write(presetListFileName, list) ||
        !storage_.write(presetListUUIDFileName, uuids)) {
        Serial.println("Failed to restore preset list backups.");
        return false;
    }
    if (!storage_.remove(listUpdateMarker)) {
        Serial.println("Failed to clear preset list recovery marker.");
        return false;
    }
    removeListBackups();
    Serial.println("Recovered interrupted preset list update.");
    return true;
}

bool SparkPresetRepository::writePresetLists(const string &list, const string &uuids) {
    if (!recoverPresetLists()) {
        return false;
    }
    string oldList;
    string oldUuids;
    if (!storage_.read(presetListFileName, oldList) ||
        !storage_.read(presetListUUIDFileName, oldUuids)) {
        Serial.println("Could not read preset lists before updating.");
        return false;
    }
    // The marker makes recovery restore both lists if either update is interrupted.
    if (!storage_.write(listBackupFileName, oldList) ||
        !storage_.write(uuidBackupFileName, oldUuids) ||
        !storage_.write(listUpdateMarker, "1")) {
        Serial.println("Could not prepare preset list update.");
        return false;
    }
    if (!storage_.write(presetListFileName, list) ||
        !storage_.write(presetListUUIDFileName, uuids)) {
        Serial.println("Preset list update failed; restoring backups.");
        if (!recoverPresetLists()) {
            Serial.println("Preset list recovery remains pending.");
        }
        return false;
    }
    // Removing the marker commits the new pair; backups are no longer needed.
    if (!storage_.remove(listUpdateMarker)) {
        Serial.println("Could not commit preset list update; restoring backups.");
        if (!recoverPresetLists()) {
            Serial.println("Preset list recovery remains pending.");
        }
        return false;
    }
    removeListBackups();
    return true;
}

// string SparkPresetRepository::getJsonFromPreset(preset pset){};

void SparkPresetRepository::initializePresetListFromFS() {

    presetUUIDs.clear();
    Serial.println("Reading custom presets from filesystem.");
    presetBanksNames.clear();
    string allPresetsAsText;
    vector<string> tmpVector;
    bool createUUIDFile = false;
    DEBUG_PRINTLN("Trying to read preset list file");
    string fileContent;
    if (!storage_.read(presetListUUIDFileName, fileContent)) {
        Serial.println("ERROR while trying to open presets list file");
        createUUIDFile = true;
        if (!storage_.read(presetListFileName, fileContent)) {
            Serial.println("ERROR while trying to open fallback preset list.");
            return;
        }
    }
    stringstream fileStream(fileContent);

    string line;
    int bank = 1;
    int preset = 1;
    while (getline(fileStream, line)) {
        line.erase(remove(line.begin(), line.end(), '\r'), line.end());
        line.erase(remove(line.begin(), line.end(), '\n'), line.end());

        // Lines starting with '-' and empty lines
        // are ignored and can be used for comments in the file
        if (line.rfind("-", 0) != 0 && !line.empty()) {
            // store UUIDs into filename
            string presetFilename;
            string uuid;
            stringstream lineStream = stringstream(line);
            lineStream >> presetFilename;
            if (!createUUIDFile) {
                lineStream >> uuid;
                presetUUIDs[uuid] = make_pair(bank, preset);
            }
            tmpVector.push_back(presetFilename);
            preset++;
            if (tmpVector.size() == PRESETS_PER_BANK) {
                presetBanksNames.push_back(tmpVector);
                tmpVector.clear();
                bank++;
                preset = 1;
            }
        }
    }
    if (tmpVector.size() > 0) {
        presetBanksNames.push_back(tmpVector);
    }

    if (createUUIDFile) {
        buildPresetUUIDs();
    }
}

void SparkPresetRepository::initHWPresets() {
    // Determine the number of HW presets and store
    numberOfHWPresets_ = numberOfHWBanks_ * PRESETS_PER_BANK;
    resetHWPresets();
    if (ampSerialNumber_.empty()) {
        Serial.println("Amp serial number unavailable; hardware preset cache not loaded.");
        return;
    }
    // Read HWPresets from file, if present
    for (int presetNum = 1; presetNum <= numberOfHWPresets_; presetNum++) {
        string filename = "HW" + to_string(presetNum) + "_" + ampSerialNumber_ + ".json";
        Preset hwPreset = readPresetFromFile(filename);
        if (!(hwPreset.isEmpty)) {
            hwPresets.at(presetNum - 1) = hwPreset;
            string uuid = hwPreset.uuid;
            updatePresetListUUID(0, presetNum, uuid);
        }
    }
}

void SparkPresetRepository::buildPresetUUIDs() {

    Serial.print("Building UUID file from scratch...");
    string list;
    if (!storage_.read(presetListFileName, list)) {
        Serial.println("ERROR: Could not read preset list.");
        return;
    }
    string contents;
    stringstream stream(list);
    string line;
    int index = 0;
    while (getline(stream, line)) {
        if (line.rfind("-", 0) == 0 || line.empty()) continue;
        string presetName;
        stringstream(line) >> presetName;
        if (!presetName.empty()) {
            Preset preset = readPresetFromFile(presetName);
            contents += presetName + " " + preset.uuid + "\n";
            presetUUIDs[preset.uuid] = make_pair(index / PRESETS_PER_BANK + 1,
                                                  index % PRESETS_PER_BANK + 1);
            ++index;
        }
    }
    if (storage_.write(presetListUUIDFileName, contents)) {
        Serial.println("done.");
    } else {
        Serial.println("ERROR: Could not write preset UUID file.");
    }
}

Preset SparkPresetRepository::getPreset(int bank, int pre) {
    DEBUG_PRINTF("Getting preset number %d - %02d\n", bank, pre);
    Preset retPreset;
    if (pre < 1 || bank < 0) {
        Serial.println("Requested preset out of bounds.");
        return retPreset;
    }
    // HW preset
    if (bank == 0) {
        if (pre > hwPresets.size()) {
            Serial.println("Requested HW preset out of bounds.");
            return retPreset;
        }
        return hwPresets.at(pre - 1);
    }

    // Custom preset
    if (bank > 0) {
        if (pre > PRESETS_PER_BANK) {
            Serial.println("Requested preset out of bounds.");
            return retPreset;
        }

        if (bank > presetBanksNames.size()) {
            if (bank == 1 && presetBanksNames.empty()) return retPreset;
            Serial.println("Requested bank out of bounds.");
            return retPreset;
        }

        if (!hasCustomPreset(bank, pre)) return retPreset;
        string presetFilename = presetBanksNames[bank - 1][pre - 1];
        DEBUG_PRINTF("Reading preset filename: %s\n", presetFilename.c_str());
        return readPresetFromFile(presetFilename);
    }
    return retPreset;
}

bool SparkPresetRepository::hasCustomPreset(int bank, int preset) const {
    return bank >= 1 && bank <= static_cast<int>(presetBanksNames.size()) &&
           preset >= 1 && preset <= static_cast<int>(presetBanksNames[bank - 1].size());
}

int SparkPresetRepository::numberOfCustomPresets() const {
    if (presetBanksNames.empty()) return 0;
    return (presetBanksNames.size() - 1) * PRESETS_PER_BANK + presetBanksNames.back().size();
}

pair<int, int> SparkPresetRepository::getBankPresetNumFromUUID(string uuid) {
    pair<int, int> result;
    try {
        result = presetUUIDs.at(uuid);
        DEBUG_PRINTF("Found UUID %s as preset %d - %d\n", uuid.c_str(), std::get<0>(result), std::get<1>(result));
    } catch (std::out_of_range exception) {
        Serial.print("Preset not found.");
        result = make_pair(0, 0);
    }
    return result;
}

const int SparkPresetRepository::getNumberOfBanks() const {
    return presetBanksNames.size();
}

PresetStoreResult SparkPresetRepository::storePreset(Preset newPreset, int bnk, int pre,
                                                     pair<int, int> *storedAt) {
    if (!recoverPresetLists()) {
        return STORE_PRESET_UNKNOWN_ERROR;
    }
    if (bnk < 1 || bnk > max(1, getNumberOfBanks()) || pre < 1 || pre > PRESETS_PER_BANK) {
        Serial.println("Invalid preset insertion position.");
        return STORE_PRESET_UNKNOWN_ERROR;
    }
    string presetNamePrefix = newPreset.name;
    string presetUUID = newPreset.uuid;
    if (presetNamePrefix == "null" || presetNamePrefix.empty()) {
        presetNamePrefix = "Preset";
    }

    string presetFileName = processFilename(presetNamePrefix, newPreset);
    if (presetFileName.empty()) {
        return STORE_PRESET_ERROR_OPEN;
    }

    // Then insert the preset into the right position
    string filestrPreset = "";
    string filestrPresetUUID = "";
    string oldListFile;
    int lineCount = 1;
    int insertPosition = min(PRESETS_PER_BANK * (bnk - 1) + pre, numberOfCustomPresets() + 1);

    string fileContent;
    if (!storage_.read(presetListUUIDFileName, fileContent)) {
        Serial.println("ERROR while trying to open presets list file");
        return STORE_PRESET_ERROR_OPEN;
    }

    stringstream stream(fileContent);
    string line;

    while (getline(stream, line)) {
        if (line.rfind("-", 0) == 0 || line.empty()) {
            continue;
        }
        string preset;
        string uuid;
        stringstream(line) >> preset >> uuid;
        if (lineCount == insertPosition) {
            filestrPreset += presetFileName + "\n";
            filestrPresetUUID += presetFileName + " " + presetUUID + "\n";
        }
        filestrPreset += preset + "\n";
        filestrPresetUUID += preset + " " + uuid + "\n";
        lineCount++;
    }
    if (insertPosition == lineCount) {
        filestrPreset += presetFileName + "\n";
        filestrPresetUUID += presetFileName + " " + presetUUID + "\n";
    } else if (insertPosition > lineCount) {
        Serial.println("Preset insertion position is beyond the end of the list.");
        return STORE_PRESET_UNKNOWN_ERROR;
    }
    if (writePresetLists(filestrPreset, filestrPresetUUID)) {
        const int storedBank = (insertPosition - 1) / PRESETS_PER_BANK + 1;
        const int storedPreset = (insertPosition - 1) % PRESETS_PER_BANK + 1;
        if (storedAt) *storedAt = make_pair(storedBank, storedPreset);
        Serial.printf("Successfully stored new preset to %d-%d\n", storedBank, storedPreset);
        initializePresetListFromFS();
        return STORE_PRESET_OK;
    }
    return STORE_PRESET_UNKNOWN_ERROR;
}

PresetDeleteResult SparkPresetRepository::deletePreset(int bnk, int pre) {
    if (!recoverPresetLists()) {
        return DELETE_PRESET_UNKNOWN_ERROR;
    }
    if (bnk < 1 || pre < 1 || pre > PRESETS_PER_BANK) {
        Serial.println("Invalid preset deletion position.");
        return DELETE_PRESET_UNKNOWN_ERROR;
    }

    // Remove the preset
    string filestrPreset = "";
    string filestrPresetUUID = "";
    string presetFileToDelete = "";
    int lineCount = 1;
    int presetCount = 1;
    int deletePosition = 4 * (bnk - 1) + pre;
    string fileContent;
    if (!storage_.read(presetListUUIDFileName, fileContent)) {
        Serial.println("ERROR while trying to open presets list file");
        return DELETE_PRESET_ERROR_OPEN;
    }
    stringstream stream(fileContent);
    string line;

    DEBUG_PRINTF("DELETE - File content: %s\n", fileContent.c_str());
    string preset;
    string uuid;
    while (getline(stream, line)) {
        if (line.rfind("-", 0) == 0 || line.empty()) {
            continue;
        }
        if (lineCount != deletePosition) {
                stringstream(line) >> preset >> uuid;
                if (((lineCount - 1) % 4) == 0) {
                    // New bank separator added to file for better readability
                    char bankString[20] = "";
                    int size = sizeof bankString;
                    snprintf(bankString, size, "%d ", ((lineCount - 1) / 4) + 1);
                    filestrPreset += "-- Bank ";
                    filestrPreset += bankString;
                    filestrPreset += "\n";
                }
                filestrPreset += preset + "\n";
                filestrPresetUUID += preset + " " + uuid + "\n";
                lineCount++;
                presetCount++;
        } else {
            // Just increase the line counter, so deleted line
            // does not get into new content.
            // presetCounter not increased to count presets properly
            stringstream(line) >> preset >> uuid;
            presetFileToDelete = !preset.empty() && preset[0] == '/' ? preset : "/" + preset;
            lineCount++;
        }
    }
    if (presetFileToDelete.empty()) {
        Serial.println("Preset to delete was not found in the list.");
        return DELETE_PRESET_FILE_NOT_EXIST;
    }
    if (writePresetLists(filestrPreset, filestrPresetUUID)) {
        initializePresetListFromFS();

        stringstream remaining(filestrPresetUUID);
        string remainingLine;
        while (getline(remaining, remainingLine)) {
            string referenced;
            stringstream(remainingLine) >> referenced;
            if (!referenced.empty() && referenced[0] != '/') referenced = "/" + referenced;
            if (referenced == presetFileToDelete) {
                Serial.println("Preset file is still referenced; keeping it.");
                return DELETE_PRESET_OK;
            }
        }
        if (storage_.remove(presetFileToDelete)) {
            return DELETE_PRESET_OK;
        } else {
            return DELETE_PRESET_FILE_NOT_EXIST;
        }
    }
    return DELETE_PRESET_UNKNOWN_ERROR;
}

void SparkPresetRepository::insertHWPreset(int number, const Preset &preset) {

    if (ampSerialNumber_.empty()) {
        Serial.println("Cannot cache hardware preset without an amp serial number.");
        return;
    }
    if (number < 0 || number > numberOfHWPresets_ - 1) {
        Serial.println("ERROR: HW Preset not inserted, preset number out of bounds.");
        return;
    }
    string filename = "HW" + to_string(number + 1) + "_" + ampSerialNumber_;
    if (processFilename(filename, preset, true).empty()) {
        Serial.printf("Failed to cache HW preset %d; will retry.\n", number + 1);
        return;
    }
    hwPresets.at(number) = preset;
    string uuid = preset.uuid;
    updatePresetListUUID(0, number + 1, uuid);
}

string SparkPresetRepository::processFilename(string filename, const Preset &preset, bool overwrite) {

    Serial.printf("Saving preset: %s\n", filename.c_str());
    string presetNameWithPath;
    // remove any blanks from the name for a new filename

    filename.erase(remove_if(filename.begin(),
                             filename.end(),
                             [](char chr) {
                                 return not(regex_match(string(1, chr), regex("[A-z0-9_/]")));
                             }),
                   filename.end());
    // cut down name to 24 characters (a potential counter + .json will then increase to 30);
    const int nameLength = filename.length();
    filename.resize(min(24, nameLength));

    string presetFileName = filename + ".json";
    auto storagePath = [](const string &name) {
        return !name.empty() && name[0] == '/' ? name : "/" + name;
    };
    unsigned int counter = 0;
    Serial.printf("Store preset with filename %s\n", storagePath(presetFileName).c_str());
    if (!overwrite) {
        while (storage_.exists(storagePath(presetFileName))) {
            counter++;
            Serial.printf("ERROR: File '%s' already exists! Saving as copy.\n", presetFileName.c_str());
            presetFileName = filename + to_string(counter) + ".json";
        }
    }
    if (!storage_.write(storagePath(presetFileName), preset.json)) {
        Serial.printf("Failed to save preset to %s.\n", presetFileName.c_str());
        return "";
    }
    return presetFileName;
}

Preset SparkPresetRepository::readPresetFromFile(string fname) {
    string presetJsonString;
    string fullFilename = !fname.empty() && fname[0] == '/' ? fname : "/" + fname;
    if (!storage_.read(fullFilename, presetJsonString)) {
        Serial.printf("Error while opening file %s, returning empty preset.\n", fullFilename.c_str());
        return {};
    }
    JsonDocument jsonPreset;
    DeserializationError err = deserializeJson(jsonPreset, presetJsonString);
    if (err) {
        Serial.printf("Invalid preset JSON in %s: %s\n", fullFilename.c_str(), err.c_str());
        return {};
    }
    string normalizedJson;
    serializeJson(jsonPreset, normalizedJson);
    return SparkPresetJson::decode(jsonPreset, normalizedJson);
}

void SparkPresetRepository::resetHWPresets() {
    hwPresets.clear();
    Preset examplePreset;
    for (int i = 0; i < numberOfHWPresets_; i++) {
        hwPresets.push_back(examplePreset);
    }
}

void SparkPresetRepository::validateChecksums(vector<byte> checksums) {

    if (hwPresets.size() < numberOfHWPresets_ || checksums.size() < numberOfHWPresets_) {
        Serial.printf("ERROR: Vector HW Presets (size: %d) or Checksums (size: %d) not in the expected size (%d).\n", hwPresets.size(), checksums.size(), numberOfHWPresets_);
        return;
    }

    bool success = true;

    // Compare checksums of stored HW presets with received checksums
    for (int presetNum = 0; presetNum < numberOfHWPresets_; presetNum++) {
        byte presetChk = hwPresets.at(presetNum).checksum;
        byte check = (byte)checksums.at(presetNum);
        if (presetChk != check) {
            Serial.printf("HW checksum for preset %d changed (Cache: %02x / Amp: %02x), invalidating cache.\n", presetNum + 1, presetChk, check);
            Preset emptyPreset;
            hwPresets.at(presetNum) = emptyPreset;
            success = false;
        }
    }
    if (success) {
        Serial.println("Cached HW presets are valid.");
    }
}

bool SparkPresetRepository::isHWPresetMissing(int num) {
    if (num < 1 || num > numberOfHWPresets_) {
        return false;
    }
    if (hwPresets.at(num - 1).isEmpty) {
        return true;
    }
    return false;
}
