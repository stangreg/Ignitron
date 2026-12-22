#ifndef SPARKPRESETCONTROL_H
#define SPARKPRESETCONTROL_H

#include "SparkPresetRepository.h"
#include "../../shared/SparkPresetEditMode.h"
#include "SparkPresetPoller.h"
#include "SparkPresetSelection.h"
#include "SparkPresetStorage.h"
#include "../SparkStatus.h"
#include "../../shared/SparkTypes.h"

class SparkPresetControl {
public:
    struct Action {
        enum Type { NONE, TOGGLE_DRIVE, CHANGE_HARDWARE, CHANGE_CUSTOM } type;
        int presetNumber;
    };

    SparkPresetControl(SparkStatus &status, SparkPresetStorage &storage);
    ~SparkPresetControl();
    SparkPresetControl(const SparkPresetControl &) = delete; // Disable copy constructor
    SparkPresetControl &operator=(const SparkPresetControl &) = delete;

    void init(OperationMode mode);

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
    const int numberOfHWBanks() const { return presetRepository.numberOfHWbanks(); }
    const int numberOfBanks() const { return presetRepository.getNumberOfBanks(); }
    const Preset &appReceivedPreset() const { return appReceivedPreset_; }

    void updatePendingWithActive();
    void updateActiveWithPendingPreset();
    bool prepareHardwarePreset(int preset);
    void beginPresetChange(bool custom);
    void cancelPresetChange() {
        presetChangePending_ = false;
        selectionCommandPending_ = false;
        commandedPreset_ = {};
    }
    bool presetChangePending() const { return presetChangePending_; }

    bool readLastPresetFromFile(int &presetNum);
    bool writeCurrentPresetToFile();

    const bool allHWPresetsAvailable() const { return allHWPresetsAvailable_; }

    const int presetNumToEdit() const { return presetNumToEdit_; }
    const string &responseMsg() const { return responseMsg_; }
    const PresetEditMode presetEditMode() const { return presetEditMode_; }

    void setAmpParameters(string ampName);

    void setBank(int i);
    void increaseBank(OperationMode mode);
    void decreaseBank(OperationMode mode);
    Action increasePresetLooper(OperationMode mode, SubMode subMode, bool connected);
    Action decreasePresetLooper(OperationMode mode, SubMode subMode, bool connected);
    Action switchPreset(int pre, bool isInitial, OperationMode mode);
    bool updateFromSparkResponseHWPreset(int presetNum);
    void toggleFX(Pedal receivedEffect);
    // TODO: Clean up with toggleFX
    void switchFXOnOff(const string name, bool onOff);

    void updateFromSparkResponsePreset(bool isSpecial);
    void updateFromSparkResponseAmpPreset(char *presetJson);
    bool updateFromSparkResponseACK();

    void processPresetEdit(int presetNum = 0);
    void resetPresetEdit(bool resetEditMode, bool resetPreset = false);
    void resetPresetEditResponse();
    bool handleDeletePreset(OperationMode mode);

    // get a preset from saved presets
    Preset getPreset(int bank, int pre);
    Preset getAmpCompatiblePreset(int bank, int pre);

    SparkPresetPoller::Action pollMissingHWPresets(uint32_t now, bool connected, bool canSend);
    void cancelHWRead() { presetPoller.cancel(); }
    bool hardwareReadPending() const { return presetPoller.waiting(); }
    void resetStatus();
    bool checkForUpdates(int operationMode);
    void validateChecksums(vector<byte> checksums);

private:
    // PRESET variables
    SparkPresetSelection selection_;
    bool presetChangePending_ = false;
    bool selectionCommandPending_ = false;
    Preset commandedPreset_;
    int commandedBank_ = 0;
    int commandedPresetNum_ = 0;
    int commandedHWBank_ = 0;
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
    SparkPresetStorage &presetStorage;
    SparkPresetRepository presetRepository;
    SparkPresetPoller presetPoller;

    string sparkPresetFileName = "/config/SparkPreset.config";

    // AMP mode preset operations
    void processStorePresetRequest(int presetNum);
    void processDeletePresetRequest();
    void setPresetDeletionFlag();
    void updatePendingBankStatus(OperationMode mode);

    void updatePendingPreset(int bnk);
    bool setActiveHWPreset();
    bool pendingMatchesActive() const;
    Action movePresetLooper(int direction, OperationMode mode, SubMode subMode, bool connected);
};

#endif