#ifndef SPARKPRESETCONTROL_H
#define SPARKPRESETCONTROL_H

#include "SparkPresetBuilder.h"
#include "SparkPresetPoller.h"
#include "SparkPresetSelection.h"
#include "SparkLittleFsPresetStorage.h"
#include "SparkStatus.h"
#include "SparkTypes.h"

enum PresetEditMode {
    PRESET_EDIT_NONE,
    PRESET_EDIT_STORE,
    PRESET_EDIT_DELETE
};

class SparkDataControl;

class SparkPresetControl {
public:
    explicit SparkPresetControl(SparkStatus &status);
    ~SparkPresetControl();
    SparkPresetControl(const SparkPresetControl &) = delete; // Disable copy constructor
    SparkPresetControl &operator=(const SparkPresetControl &) = delete;

    void init(SparkDataControl &dataControl);

    // Return active or pending preset/bank, set/get active preset number
    const Preset &activePreset() const { return selection_.activePreset_; }
    const Preset &pendingPreset() const { return selection_.pendingPreset_; }
    const int &activePresetNum() const { return selection_.activePresetNum_; }
    const int &pendingPresetNum() const { return selection_.pendingPresetNum_; }

    // int& activePresetNum() {return selection_.activePresetNum_;}
    const int &activeBank() const { return selection_.activeBank_; }
    const int &pendingBank() const { return selection_.pendingBank_; }
    const int &activeHWBank() const { return selection_.activeHWBank_; }
    const int &pendingHWBank() const { return selection_.pendingHWBank_; }
    const int numberOfHWBanks() const { return presetBuilder.numberOfHWbanks(); }
    const int numberOfBanks() const { return presetBuilder.getNumberOfBanks(); }
    const Preset &appReceivedPreset() const { return appReceivedPreset_; }

    void updatePendingWithActive();
    void updateActiveWithPendingPreset();

    bool readLastPresetFromFile();
    bool writeCurrentPresetToFile();

    const bool allHWPresetsAvailable() const { return allHWPresetsAvailable_; }

    const int presetNumToEdit() const { return presetNumToEdit_; }
    const string responseMsg() const { return responseMsg_; }
    const PresetEditMode presetEditMode() const { return presetEditMode_; }

    void setAmpParameters(string ampName);

    void setBank(int i);
    void increaseBank();
    void decreaseBank();
    bool increasePresetLooper();
    bool decreasePresetLooper();
    bool switchPreset(int pre, bool isInitial);
    void updateFromSparkResponseHWPreset(int presetNum);
    void toggleFX(Pedal receivedEffect);
    // TODO: Clean up with toggleFX
    void switchFXOnOff(const string name, bool onOff);

    void updateFromSparkResponsePreset(bool isSpecial);
    void updateFromSparkResponseAmpPreset(char *presetJson);
    void updateFromSparkResponseACK();

    void processPresetEdit(int presetNum = 0);
    void resetPresetEdit(bool resetEditMode, bool resetPreset = false);
    void resetPresetEditResponse();
    bool handleDeletePreset();
    bool processPresetSelect(int presetNum);

    // get a preset from saved presets
    Preset getPreset(int bank, int pre);

    void getMissingHWPresets();
    void resetStatus();
    void checkForUpdates(int operationMode);
    void validateChecksums(vector<byte> checksums);

private:
    // PRESET variables
    SparkPresetSelection selection_;
    bool allHWPresetsAvailable_ = false;
    const string lastPresetFileNamePrefix = "/LastPreset";

    // HW variables
    // AMP Mode presets
    Preset appReceivedPreset_;
    int presetNumToEdit_ = 0;
    int presetBankToEdit_ = 0;
    PresetEditMode presetEditMode_ = PRESET_EDIT_NONE;

    string responseMsg_ = "";

    SparkStatus &statusObject;
    SparkLittleFsPresetStorage presetStorage;
    SparkPresetBuilder presetBuilder;
    SparkPresetPoller presetPoller;
    SparkDataControl *sparkDC = nullptr;

    string sparkPresetFileName = "/config/SparkPreset.config";

    // AMP mode preset operations
    void processStorePresetRequest(int presetNum);
    void processDeletePresetRequest();
    void setPresetDeletionFlag();
    void updatePendingBankStatus();

    void updatePendingPreset(int bnk);
    void setActiveHWPreset();
};

#endif