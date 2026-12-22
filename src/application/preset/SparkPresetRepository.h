/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#ifndef SPARK_PRESET_REPOSITORY_H // include guard
#define SPARK_PRESET_REPOSITORY_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <map>
#include <regex>

#include "../../Config_Definitions.h"

#include "../../shared/SparkHelper.h"
#include "SparkPresetStorage.h"
#include "../../shared/SparkTypes.h"

const int PRESETS_PER_BANK = 4;

enum PresetStoreResult {
    STORE_PRESET_OK,
    STORE_PRESET_FILE_EXISTS,
    STORE_PRESET_ERROR_OPEN,
    STORE_PRESET_UNKNOWN_ERROR
};

enum PresetDeleteResult {
    DELETE_PRESET_OK,
    DELETE_PRESET_FILE_NOT_EXIST,
    DELETE_PRESET_ERROR_OPEN,
    DELETE_PRESET_UNKNOWN_ERROR
};

using namespace std;
using ByteVector = vector<byte>;

class SparkPresetRepository {

private:
    SparkPresetStorage &storage_;
    const string &ampSerialNumber_;
    vector<vector<string>> presetBanksNames;
    std::map<string, pair<int, int>> presetUUIDs;
    vector<Preset> hwPresets;

    int numberOfHWBanks_ = 1;
    int numberOfHWPresets_ = PRESETS_PER_BANK;

    const char *presetListFileName = "/PresetList.txt";
    const char *presetListUUIDFileName = "/PresetListUUIDs.txt";
    const char *listBackupFileName = "/.ignitron-preset-list.bak";
    const char *uuidBackupFileName = "/.ignitron-preset-uuids.bak";
    const char *listUpdateMarker = "/.ignitron-preset-update";
    bool deletePresetFile(int bnk, int pre);
    void updatePresetListUUID(int bnk, int pre, string uuid);
    void initializePresetListFromFS();
    bool recoverPresetLists();
    bool writePresetLists(const string &list, const string &uuids);
    void removeListBackups();

    void buildPresetUUIDs();

public:
    SparkPresetRepository(SparkPresetStorage &storage, const string &ampSerialNumber);
    // string getJsonFromPreset(preset pset);
    void init();
    void initHWPresets();

    void resetHWPresets();

    const int numberOfHWbanks() const { return numberOfHWBanks_; }
    int &numberOfHWBanks() { return numberOfHWBanks_; }
    const int numberOfHWPresets() const { return numberOfHWPresets_; }

    void validateChecksums(vector<byte> checksums);
    Preset getPreset(int bank, int preset);
    bool hasCustomPreset(int bank, int preset) const;
    int numberOfCustomPresets() const;
    pair<int, int> getBankPresetNumFromUUID(string uuid);
    const int getNumberOfBanks() const;
    Preset getPresetFromJson(char *json);
    PresetStoreResult storePreset(Preset newPreset, int bnk, int pre,
                                  pair<int, int> *storedAt = nullptr);
    PresetDeleteResult deletePreset(int bnk, int pre);

    void insertHWPreset(int number, const Preset &preset);
    string processFilename(string filename, const Preset &preset, bool overwrite = false);
    Preset readPresetFromFile(string filename);
    bool isHWPresetMissing(int num);
};

#endif
