#ifndef SPARKPRESETCONTROL_H
#define SPARKPRESETCONTROL_H

#include "SparkPresetRepository.h"
#include "../../shared/SparkPresetEditMode.h"
#include "SparkPresetPoller.h"
#include "SparkPresetSelection.h"
#include "SparkPresetStorage.h"
#include "../SparkStatus.h"
#include "../../shared/SparkTypes.h"

/**
 * @brief Coordinates preset navigation, selection, editing and cache polling.
 *
 * Active state represents the selected preset; pending state can be browsed
 * independently. A commanded selection is retained until its response/ACK.
 * The controller owns its repository and poller, but not status or storage.
 */
class SparkPresetControl {
public:
    /** A preset operation for the coordinator to execute over the transport. */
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

    /** Discard browsing changes by copying the active selection to pending. */
    void updatePendingWithActive();
    /** Confirm the pending selection as active. */
    void updateActiveWithPendingPreset();
    /** Prepare a 1-based hardware preset selection; reject out-of-range values. */
    bool prepareHardwarePreset(int preset);
    /** Capture the pending target before waiting for a preset change response. */
    void beginPresetChange(bool custom);
    void cancelPresetChange() {
        presetChangePending_ = false;
        selectionCommandPending_ = false;
        commandedPreset_ = {};
    }
    bool presetChangePending() const { return presetChangePending_; }

    /** Validate the saved per-amp selection and prepare it as pending. */
    bool readLastPresetFromFile(int &presetNum);
    /** Persist the active selection for the current amp. */
    bool writeCurrentPresetToFile();

    const bool allHWPresetsAvailable() const { return allHWPresetsAvailable_; }

    const int presetNumToEdit() const { return presetNumToEdit_; }
    const string &responseMsg() const { return responseMsg_; }
    const PresetEditMode presetEditMode() const { return presetEditMode_; }

    /** Configure hardware bank count and initialize the cache for the amp. */
    void setAmpParameters(string ampName);

    void setBank(int i);
    void increaseBank(OperationMode mode);
    void decreaseBank(OperationMode mode);
    /** Select the next available looper preset and return its required action. */
    Action increasePresetLooper(OperationMode mode, SubMode subMode, bool connected);
    /** Select the previous available looper preset and return its required action. */
    Action decreasePresetLooper(OperationMode mode, SubMode subMode, bool connected);
    /** Select a 1-based slot in the pending bank and return the required action. */
    Action switchPreset(int pre, bool isInitial, OperationMode mode);
    /** Apply a hardware selection response; indicate whether a fresh read is needed. */
    bool updateFromSparkResponseHWPreset(int presetNum);
    void toggleFX(Pedal receivedEffect);
    // TODO: Clean up with toggleFX
    void switchFXOnOff(const string name, bool onOff);

    /** Apply a current preset response or cache a background hardware read. */
    void updateFromSparkResponsePreset(bool isSpecial);
    /** Parse an AMP-mode preset received from the app and enter store mode. */
    void updateFromSparkResponseAmpPreset(char *presetJson);
    /** Confirm the commanded selection and indicate whether a fresh read is needed. */
    bool updateFromSparkResponseACK();

    /** Advance the AMP-mode store/delete interaction for the selected slot. */
    void processPresetEdit(int presetNum = 0);
    void resetPresetEdit(bool resetEditMode, bool resetPreset = false);
    void resetPresetEditResponse();
    bool handleDeletePreset(OperationMode mode);

    // get a preset from saved presets
    Preset getPreset(int bank, int pre);
    /**
     * Return the requested custom preset or the bank's last real preset for
     * an empty AMP slot; return an empty preset if the bank has none.
     */
    Preset getAmpCompatiblePreset(int bank, int pre);

    /** Advance background polling without blocking; the caller executes actions. */
    SparkPresetPoller::Action pollMissingHWPresets(uint32_t now, bool connected, bool canSend);
    void cancelHWRead() { presetPoller.cancel(); }
    bool hardwareReadPending() const { return presetPoller.waiting(); }
    void resetStatus();
    /** Apply status updates; return true if the current preset must be fetched. */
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