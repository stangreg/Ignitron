# Ignitron - Software
This document describes the software part of the **Ignitron** foot pedal.

## IDE
I am using the Visual Studio Code IDE with PlatfromIO plugin for development as it offers more convenient functions than the standard Arduino IDE. Of course, you can use the IDE of your choice.
Whichever IDE you are using, you will need to set it up so it can build the code for the ESP32.
I assume you already know how to setup an ESP32 project in an IDE, only specifics I have used will be described here. When you use PlatformIO, the config file of the project should already contain most settings, you might need to slightly adjust depending on the exact board you are using.

You need to add the board manager URL https://dl.espressif.com/dl/package_esp32_index.json

The following board configuration has been setup for the specific board used:
- Board: ESP 32 (Node32s)
- Upload protocol : Default
- Port: *select a serial port from the dropdown*
- Partition scheme: No OTA (Large Apps) (or similar)
- Flash frequency: 80 Mhz
- Core Debug Level: None
- Upload Speed: 921600

When configuring the Serial monitor, please make sure to select a baud rate of 115200, otherwise nothing will be visible.

### Libraries
There is a number of custom libraries used on top of the standard ones to use with ESP32.

| Library | Version | Comment | Source |
|---|---:|---|---|
| Adafruit SSD1306 | 2.5.13 | Display control | Arduino IDE Library |
| Adafruit SH110X | 2.1.11 | Display control | Arduino IDE Library |
| Adafruit BusIO | 1.14.5 | Bus IO | Arduino IDE Library |
| Adafruit_GFX_Library | 1.11.11 | Advanced display control | Arduino IDE Library |
| ArduinoJson | 7.3.0 | JSON document parsing | Arduino IDE Library |
| ButtonFever | 1.0.0 | Button library | Arduino IDE Library |
| ESP32-BLE-Keyboard | 0.3.2 | Keyboard used for the looper app control | [GitHub](https://github.com/T-vK/ESP32-BLE-Keyboard) |
| NimBLE-Arduino  | 1.4.3 | BLE library | Arduino IDE Library |

## Structure of the code
A (rudimentary and incomplete) doxygen documentation has been created [here](https://github.com/stangreg/Ignitron/blob/main/doxygen/html/index.html).\

The sketch constructs the application and its transport, input, platform and
storage dependencies. `SparkDataControl` coordinates application state.
`SparkCommunication` owns the protocol session, command sequencing, input
framing and recovery; `SparkAppResponseHandler` translates decoded responses
into domain updates and coordinator actions. `SparkConnectionControl` manages
connection attempts, and `SparkModeSettings` handles persisted modes. Preset,
looper and keyboard controllers own their respective state and rules.
`SparkAmpResponder` builds AMP-mode responses; looper command sequencing uses
a temporary sender supplied by the coordinator.

- `application/` contains the coordinator, status, ports, keyboard and looper
  logic; `application/preset/` groups preset navigation, storage and editing.
  The transport port selects the AMP server by configured mode; platform code
  owns the Classic and NimBLE server implementations.
- `protocol/` contains message encoding, decoding, events and session queues.
- `input/` maps configured button presses to application actions independently
  of the button driver.
- `shared/` contains shared types and utilities.
- `presentation/` contains display/LED input snapshots, display events and shared
  presentation decisions. The display and LEDs receive read-only values and
  references to existing presets, not application controllers; the
  sketch applies any display events back to the application.
- `platform/esp32/` contains Bluetooth, BLE keyboard, FreeRTOS input, LittleFS,
  button, display and LED adapters. The button adapter emits translated events;
  it does not depend on the application or execute application actions.
- `Config_Definitions.h` remains at the root for hardware configuration.
  Arduino types and `millis()` are still used in shared code; native tests
  provide a small compatibility shim.

The Arduino loop owns application and protocol state. Bluetooth callbacks hand
incoming data off through the synchronized bounded input queue. APP uses the
NimBLE amp client; AMP starts the configured NimBLE or Classic server and a
mode change takes effect after restart. The independent BLE keyboard remains
available in APP looper mode.

In APP mode, received `03 1a` preset-information messages are decoded and
logged; they do not change the selected preset or trigger a response.

### Class structure
| Class/File | Function |
|---|---|
| Ignitron.ino | Basic .ino file which only provides the setup() and loop() functions. It invokes the other control classes (see below) and controls the execution loop |
| SparkBTControl | Coordinates the BLE amp client, BLE app server, and Classic app transport selected at startup. |
| SparkClassicTransport | Implements the Classic Bluetooth app connection. |
| SparkBLEKeyboard | BLE Keyboard class, inherited from BleKeyboard. Adds start method to enable/disable easily |
| SparkButtonHandler | Registers hardware buttons and emits application button events. |
| **SparkDataControl** | **Owns the application subsystems and coordinates actions and state.** |
| SparkCommunication | Owns the session and coordinates command delivery, framing, acknowledgments and recovery. |
| SparkAppResponseHandler | Applies APP response effects and returns follow-up actions. |
| SparkConnectionControl | Manages transport startup and APP connection attempts. |
| SparkModeSettings | Reads and writes persisted operating and Bluetooth modes. |
| SparkBatteryMonitor | Classifies battery status and schedules amp battery polling. |
| SparkDisplayControl | This controls which information is shown when on the display |
| SparkHelper | Few helper functions for byte manipulation |
| SparkLEDControl | Controls the LEDs depending on current status |
| SparkMessage | Builds command messages to be sent to the Spark Amp via BLE |
| SparkSession | Owns message sequencing, outgoing command/ACK handling and the protocol reader. |
| SparkPresetRepository | Manages preset files, bank indexes, recovery and hardware preset cache. |
| SparkPresetJson | Converts parsed preset JSON into the shared preset model. |
| SparkPresetControl | Manages current status of active and pending presets and switching between presets. |
| SparkStatus | Holds the current messages received from the app (preset, number, looper status etc.); owned by SparkDataControl. |
| SparkStreamReader | Decodes received Spark Amp or Spark App data into protocol events. |
| SparkProtocolEvent | Carries decoded protocol data for the application status to apply. |
| SparkTypes | Container class to hold Preset and CommandData structs |
| Config_Definitions | Configuration items to map LEDs and buttons to GPIOs, enable DEBUG mode, enable additional features, and other technical definitions |

## Building the code
After setting up the project in the IDE, the code should build with the standard tool chain.

To compile, add the switch **`-D USE_NIMBLE`** to the compile options.

### Native tests

From the project directory, build and run the native tests without an ESP32:

```sh
pio run -e native -t run-native-tests
```

The output names each test and reports each expected outcome as PASS or FAIL.
The run stops at the first failed check.

In VS Code, select **PlatformIO: native > Custom > Run native tests** from
Project Tasks. The tests exercise
the real application with fake transport, platform, input and in-memory storage;
protocol framing and ACK ordering; preset storage, navigation and JSON;
looper scheduling and command ordering; startup modes; button events; and
selected LED/display behavior with fake hardware drivers. They do not
validate actual Bluetooth, FreeRTOS,
LittleFS, display rendering, or physical hardware. Build the firmware
separately with `pio run -e node32s`.

The firmware does not format LittleFS automatically if mounting fails. Preset
list updates use backup files and a recovery marker; an interrupted update is
rolled back at startup. Existing preset files are not removed during recovery.
Incoming data and outgoing commands are bounded; overflow or a 10-second
multi-block acknowledgment timeout disconnects the Spark peer to resynchronize.
A failed command write discards pending outgoing work without forcing a
disconnect. These limits and timeout require validation with real devices.

Missing hardware presets are read cooperatively in APP mode: only one background
request is outstanding, followed by a one-second pause after its response or
five-second timeout. Background reads wait for a current-preset response; a
current-preset query requested during a background read is deferred until that
read completes or times out. User commands continue during the wait, and
interleaved acknowledgments are processed without waiting for the preset.
Preset decoding and filesystem writes still run on the main loop.

Preset frame logs and background preset logs are concise by default to avoid
excessive serial output. Define `DEBUG_VERBOSE_PRESET_DATA` in
`Config_Definitions.h` to include raw preset frames and decoded background
preset JSON when diagnosing protocol issues.

In APP mode, BLE connection and notification setup run in a temporary FreeRTOS
task so button and display updates can continue while connecting. Incoming
notifications are queued until setup completes; subscription failure causes a
disconnect and retry. The BLE keyboard remains independent of the selected
Spark transport.

Before deploying, verify APP connection/reconnection, presets, effects, tuner,
looper and BLE keyboard; AMP communication over BLE and Classic Bluetooth;
mode switching and restart; and preset storage using existing filesystem data.
Measure free heap, largest free block, responsiveness and looper timing on the
target, including the connection task's 8192-byte stack. Check responsiveness
and incoming queue behavior during slow or failed connections. Native tests
cannot establish radio interoperability or power-loss behavior on LittleFS.

**Note:** Ignitron will work as a bluetooth keyboard in Looper mode. This could lead to your mobile OS keyboard to disappear, which can ben annoying. In order to prevent this, in the file "BleKeyboard.cpp" (part of ESP-BLE-Keyboard library) change line\
`USAGE(1),           0x06,`\
to `USAGE(1),           0x07,`\
in the `_hidReportDescriptor` array.

This will cause Ignitron to be treated like a **keypad** instead of a **keyboard**, which keeps your phone's keyboard active.

## Installing Firmware and data files
After building and installing the firmware on the board, it is required to also transfer the data directory to the board. In order to do so, use the PlatformIO targets 'Build Filesystem Image' and 'Upload Filesystem image'. You might need to specify the correct partitioning in the platformio.ini file. Please make sure to set the board settings correctly before uploading (see above). 

In case you don't like the default presets, you can delete the presets you don't want, and also change the file *PresetList.txt* accordingly. This file contains the file names of the presets to use. Lines starting with `--` are ignored.

Custom presets are kept in a compact list of four-slot banks. Unused slots in
the last bank appear as `Empty`; APP mode leaves the active preset unchanged
when one is selected, and sequential looper navigation skips them. In AMP mode,
saving to any empty slot appends immediately after the last stored preset,
which may be an earlier slot than the one selected. Deleting a preset shifts
later presets forward.

For compatibility with Spark clients that request four AMP presets, an empty
slot's protocol response and checksum use the last real preset in that bank.
This does not create a list entry or file. If a required preset cannot be read,
or the library is empty, the firmware logs the error and cannot provide those
preset or checksum responses; client interoperability with an entirely empty
library is not established.

**Note:** Be aware that when storing or deleting a preset to Ignitron using the AMP mode, the file is automatically rewritten, so custom commented lines will be removed.

## Additional Features

### Battery Indicator

Starting from version 1.7.2, Ignitron can be powered by an internal battery pack and displays the remaining capacity on the LED screen.

Benefits of using an internal battery:

- No AC adapter, fewer cables, and no buzzing from the AC adapter.
- Can use the battery to power other pedals.

To enable this feature:

1. Follow the battery indicator section of the hardware guide in [hardware/README.md](../hardware/README.md#battery-indicator) and wire the hardware components.
2. Go to [src/Config_Definitions.h](Config_Definitions.h) and uncomment `#define ENABLE_BATTERY_STATUS_INDICATOR` by removing the `//` at the beginning of that line.
3. Select the type of battery you are using. The default settings are for Li-ion batteries. If you are using LiFePO4 batteries, change the `#define BATTERY_TYPE` line to `#define BATTERY_TYPE BATTERY_TYPE_LI_FE_PO4`.
4. Select the series type. The default is for 3S batteries. Change the `#define BATTERY_CELLS` line to `#define BATTERY_CELLS 2` if you are using a 2S battery pack.
5. If you have custom resistors for the voltage divider, change `#define VOLTAGE_DIVIDER_R1` and `#define VOLTAGE_DIVIDER_R2` accordingly.
6. Build and flash the ESP32 with the new settings.

There will be a battery indicator in APP Mode with four states for different levels: 0-10%, 10-50%, 50-90%, 90-100%.

### SH1106 1.3" OLED Display driver

The SH1106 driver is already linked in the Libraries section of the platform.ini file, but it needs to be activated in code since the two drivers uses different handles and somewhat different API. By default the SSD1306 driver is active but can be exchanged to the SH1106.

Go to [src/Config_Definitions.h](Config_Definitions.h) and enable **one of** `#define OLED_DRIVER_SSD1306` or `#define OLED_DRIVER_SH1106` by moving the `//` at the beginning of the line to the definition that should be **disabled**. 

### Dedicated Preset LEDs

Go to [src/Config_Definitions.h](Config_Definitions.h) and uncomment the line `#define DEDICATED_PRESET_LEDS`.
This will enable the use of 4 new GPIO pins (0, 4, 12, 15) and related hardware LEDs and resistors as described in the hardware Readme. This also enables a different behavior in **Ignitron** as it will light up the corresponding FX LEDs for the active pedals when a preset is selected, instead of displaying the FX symbols in the OLED display (which is redundant in this config). The bottom line of the OLED display will also show the current mode that is active (Preset mode|Manual FX|Looper mode). 