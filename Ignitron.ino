/** @file
 *  @brief Composes ESP32 adapters and drives the Ignitron application loop.
 */

#define CONFIG_LITTLEFS_SPIFFS_COMPAT

#include <Arduino.h>
#include <LittleFS.h>
#include <NimBLEDevice.h> // github NimBLE
#include <SPI.h>
#include <Wire.h>
#include <string>

#include "src/platform/esp32/SparkButtonHandler.h"
#include "src/platform/esp32/SparkBTControl.h"
#include "src/application/SparkDataControl.h"
#include "src/platform/esp32/SparkDisplayControl.h"
#include "src/platform/esp32/SparkLEDControl.h"
#include "src/application/preset/SparkPresetControl.h"
#include "src/platform/esp32/SparkLittleFsPresetStorage.h"
#include "src/platform/esp32/SparkEsp32Platform.h"

using namespace std;

// Device Info Definitions
const string DEVICE_NAME = "Ignitron";

// Control classes
SparkEsp32Platform spark_platform;
SparkFreeRtosInput spark_input;
SparkLittleFsPresetStorage spark_storage;
SparkBTControl spark_bt(spark_input);
SparkDataControl spark_dc(spark_bt, spark_platform, spark_input, spark_storage);
SparkButtonHandler spark_bh;
SparkLEDControl spark_led;
SparkDisplayControl sparkDisplay;

unsigned long lastInitialPresetTimestamp = 0;
unsigned long currentTimestamp = 0;
int initialRequestInterval = 3000;

// Check for initial boot
bool isInitBoot;
bool filesystemReady = false;
OperationMode operationMode = SPARK_MODE_APP;

void updateLEDs() {
    const SparkPresetControl &preset = spark_dc.presetControl();
    const SparkLooperControl &looper = spark_dc.looperControl();
    const SparkLedState state = {
        spark_dc.operationMode(), spark_dc.subMode(), preset.activePreset(),
        preset.activePresetNum(), spark_dc.isInitBoot(),
        preset.presetEditMode() != PRESET_EDIT_NONE, preset.presetNumToEdit(),
        spark_dc.lastKeyboardButtonPressed(), static_cast<bool>(looper.beatOnOff()),
        looper.isRecRunning(), looper.isPlaying(), looper.isRecAvailable(),
        looper.canUndo(), looper.canRedo(), spark_dc.status().noteOffsetCents()
    };
    spark_led.updateLEDs(state);
}

SparkDisplayState displayState() {
    const SparkPresetControl &preset = spark_dc.presetControl();
    const SparkLooperControl &looper = spark_dc.looperControl();
    const SparkStatus &status = spark_dc.status();
    return {spark_dc.operationMode(), spark_dc.subMode(), spark_dc.currentBTMode(),
            spark_dc.isAmpConnected() || spark_dc.isAppConnected(),
            spark_dc.keyboardChanged(), spark_dc.lastKeyboardButtonPressedString(),
            spark_dc.currentKeyboard(),
            {preset.activePreset(), preset.pendingPreset(), preset.appReceivedPreset(),
             preset.responseMsg(), preset.activePresetNum(), preset.activeBank(), preset.pendingBank(),
             preset.activeHWBank(), preset.pendingHWBank(), preset.numberOfHWBanks(), preset.presetEditMode()},
            {looper.currentBeat(), looper.currentBar(), looper.totalBars(), looper.bpm()},
            {status.noteString(), status.noteOffsetCents(), status.inputVolume(), status.isVolumeChanged(),
             status.ampBatteryChargingStatus()}
#ifdef ENABLE_BATTERY_STATUS_INDICATOR
            , spark_dc.batteryLevel()
#endif
    };
}

void updateDisplay(bool isInitBoot = false) {
    const SparkDisplayEvents events = sparkDisplay.update(displayState(), isInitBoot);
    if (events.keyboardChangeShown) spark_dc.resetKeyboardChangeIndicator();
    if (events.keyboardPressExpired) spark_dc.resetLastKeyboardButtonPressed();
    if (events.presetResponseShown) spark_dc.resetPresetEditResponse();
    if (events.volumeChangeShown) spark_dc.takeVolumeChanged();
}

void handleButtonEvent(const SparkButtonEvent &event) {
    spark_dc.handleButtonEvent(event);
    if (event.type == SparkButtonEvent::TOGGLE_LOOP ||
        event.type == SparkButtonEvent::TOGGLE_TUNER ||
        event.type == SparkButtonEvent::TOGGLE_SUBMODE) {
        spark_bh.configureButtons(spark_dc.operationMode(), spark_dc.subMode());
    }
}

/////////////////////////////////////////////////////////
//
// INIT AND RUN
//
/////////////////////////////////////////////////////////

/** Mount storage, wire input and initialize the selected operating mode. */
void setup() {

    Serial.begin(115200);
    while (!Serial)
        ;

    Serial.println("Initializing");
    if (!LittleFS.begin(false)) {
        Serial.println("LittleFS Mount failed");
        return;
    }
    filesystemReady = true;
    spark_bh.setEventHandler(handleButtonEvent);
    operationMode = spark_bh.checkBootOperationMode();

    // Setting operation mode before initializing
    operationMode = spark_dc.init(operationMode);
    spark_bh.configureButtons(spark_dc.operationMode(), spark_dc.subMode());
    Serial.printf("Operation mode: %d\n", operationMode);

    switch (operationMode) {
    case SPARK_MODE_APP:
        Serial.println("======= Entering APP mode =======");
        break;
    case SPARK_MODE_AMP:
        Serial.println("======= Entering AMP mode =======");
        break;
    case SPARK_MODE_KEYBOARD:
        Serial.println("======= Entering Keyboard mode =======");
        break;
    }

    sparkDisplay.init(displayState());
    Serial.println("Initialization done.");
}

/** Service connection, application actions and presentation cooperatively. */
void loop() {
    if (!filesystemReady) {
        delay(1000);
        return;
    }

    spark_dc.updateLooper();
    // Methods to call only in APP mode
    if (operationMode == SPARK_MODE_APP) {
        while (!(spark_dc.checkBLEConnection())) {
            spark_dc.updateLooper();
            updateDisplay(spark_dc.isInitBoot());
            updateLEDs();
            spark_bh.readButtons();
            delay(1);
        }

        // After connection is established, continue.
        //  On first boot, get the amp type and set the preset to Hardware setting 1.

        if (spark_dc.isInitBoot()) { // && !spark_dc.isInitHWRead()) {
            // This is only done once after the connection has been established
            // Read AMP name to determine special parameters
            spark_dc.getSerialNumber();
            //spark_dc.getAmpName();
            // delay(100);
            // spark_dc.getCurrentPresetFromSpark();
            spark_dc.completeInitialBoot();
            // spark_dc.configureLooper();
        }
    }

    // Check if presets have been updated (not needed in Keyboard mode)
    if (operationMode != SPARK_MODE_KEYBOARD) {
        spark_dc.checkForUpdates();
    }
    // Reading button input
    spark_bh.configureButtons(spark_dc.operationMode(), spark_dc.subMode());
    spark_bh.readButtons();
#ifdef ENABLE_BATTERY_STATUS_INDICATOR
    // Update battery level
    spark_dc.updateBatteryLevel();
#endif
    // Update LED status
    updateLEDs();
    // Update display
    updateDisplay();
}
