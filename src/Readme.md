# Ignitron - Software
This document describes the software part of the **Ignitron** foot pedal.

## IDE
The project is configured for Visual Studio Code with the PlatformIO extension,
or the PlatformIO command line. The repository's
[platformio.ini](../platformio.ini) defines the toolchain, dependencies, build
flags and board environments. Adjust the board and serial port for your hardware.

For an Arduino IDE setup, add the ESP32 board manager URL
https://dl.espressif.com/dl/package_esp32_index.json and configure the required
libraries and build settings separately.

The default PlatformIO environment is `node32s`; `nodemcu-32s`,
`esp32doit-devkit-v1` and `esp32dev` are also configured. The ESP32
environments use Arduino on `espressif32@6.10.0`, the `no_ota.csv` partition
scheme, LittleFS and an upload speed of 921600 baud. The configured serial
ports are machine-specific; select the appropriate port before uploading or
opening the serial monitor.

Set the serial monitor to 115200 baud.

### Libraries
PlatformIO installs the dependencies declared in
[platformio.ini](../platformio.ini). Versions below reflect the declarations,
not necessarily the resolved versions in an existing PlatformIO installation.

| Library | Version | Comment | Source |
|---|---:|---|---|
| Adafruit SSD1306 | 2.5.13 | SSD1306 display | PlatformIO Registry |
| Adafruit SH110X | ^2.1.11 | SH1106/SH1107 displays | PlatformIO Registry |
| Adafruit BusIO | Unpinned | Bus I/O | PlatformIO Registry |
| Adafruit GFX Library | 1.11.11 | Display graphics | PlatformIO Registry |
| ArduinoJson | 7.3.0 | Preset JSON parsing | PlatformIO Registry |
| ButtonFever | 1.0.0 | Button handling | PlatformIO Registry |
| NimBLE-Arduino | 2.6.0 | BLE client, server and HID | PlatformIO Registry |
| BleKeyboard | Vendored, modified | BLE keyboard for looper and Keyboard modes | [Local source](../lib/BleKeyboard/) |

The vendored keyboard is based on [T-vK's ESP32-BLE-Keyboard](https://github.com/T-vK/ESP32-BLE-Keyboard)
and [Berg0162's NimBLE-Arduino 2.x adaptation](https://github.com/Berg0162/ESP32-NIMBLE-Keyboard).
PlatformIO discovers it as a local library; do not install the older
ESP32-BLE-Keyboard dependency alongside it. BluetoothSerial, LittleFS,
SPI and Wire come from the Arduino ESP32 framework.

## Structure of the code

The checked-in [Doxygen configuration](../doxyfile) documents the sketch and
project-owned source files. With Doxygen and Graphviz installed, run
`doxygen doxyfile` from the repository root and open
`.pio/doxygen/html/index.html`. Generated output is kept under the ignored
PlatformIO build directory.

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
incoming data off through the mutex-protected bounded input queue. APP uses the
NimBLE amp client; AMP starts the configured NimBLE or Classic server. AMP
transport changes are saved and take effect after restart; both Spark server
transports are not run together. In APP mode the BLE keyboard server can
coexist with the BLE amp client for looper control.

The keyboard is named `Ignitron BLE` before initialization. In APP mode it is
initialized with advertising stopped, then enabled for keyboard looper mode;
leaving that mode stops advertising and disconnects keyboard peers. In
Keyboard mode it starts advertising immediately.

In APP mode, received `03 1a` preset-information messages are decoded and
logged; they do not change the selected preset or trigger a response. Preset
parsing also accepts the two additional floats sent by Spark NEO before the
checksum; these fields are not stored.

### Class structure

The tables include important interfaces, data structures and namespaces as well
as classes. Links point to their declarations; implementations with the same
base name are alongside them.

#### Composition and application

| Class / file | Responsibility and relationships |
|---|---|
| [Ignitron.ino](../Ignitron.ino) | Constructs the ESP32 adapters and `SparkDataControl`, wires button events, mounts LittleFS, and drives the application, display and LEDs from `setup()` and `loop()`. |
| [SparkDataControl](application/SparkDataControl.h) | Coordinates operation modes, input actions and application state. It owns the communication, connection, mode, preset, keyboard and looper controllers, and uses the injected platform, transport, input and storage ports. |
| [SparkCommunication](application/SparkCommunication.h) | Connects the application to a `SparkSession`, `SparkTransport` and `SparkInputPort`. It sends and receives data, handles Classic framing, pumps outgoing commands and handles timeout/overflow recovery. |
| [SparkConnectionControl](application/SparkConnectionControl.h) | Starts the amp client or selected AMP server through `SparkTransport` and coordinates APP connection attempts and scanning. |
| [SparkConnectionAttempt](application/SparkConnectionAttempt.h) | Holds the atomic state of an asynchronous connection attempt; `SparkBLEClient` uses it to report completion to the application. |
| [SparkAppResponseHandler](application/SparkAppResponseHandler.h) | Applies APP-mode response and acknowledgment effects to status, preset and looper state, and returns follow-up actions to `SparkDataControl`. |
| [SparkAmpResponder](application/SparkAmpResponder.h) | Builds AMP-mode responses with `SparkMessage`, using preset data and checksums supplied by the coordinator. |
| [SparkStatus](application/SparkStatus.h) | Applies `SparkProtocolEvent` data and holds received amp, preset, looper, tuner and other status for the application and presentation. |
| [SparkModeSettings](application/SparkModeSettings.h), [SparkModeConfig](application/SparkModeConfig.h) | `SparkModeSettings` reads and writes mode configuration through `SparkPresetStorage`; `SparkModeConfig` parses stored mode values. |
| [SparkBatteryMonitor](application/SparkBatteryMonitor.h) | When enabled, schedules amp battery polling and derives a battery level from `SparkStatus` or the platform's battery reading. |
| [SparkKeyboardControl](application/SparkKeyboardControl.h) | Maintains keyboard mappings and the last key; sends mapped keys through `SparkPlatform`. |
| [SparkLooperControl](application/SparkLooperControl.h), [SparkLooperCommands](application/SparkLooperCommands.h) | The controller tracks looper settings, state, timing and tap tempo. The command helper sequences looper actions against that state using a sender supplied by `SparkDataControl`. |

#### Presets

| Class / file | Responsibility and relationships |
|---|---|
| [SparkPresetControl](application/preset/SparkPresetControl.h) | Coordinates active and pending selections, bank navigation, editing and incoming preset updates. It owns the repository and poller and uses `SparkStatus` and `SparkPresetStorage`. |
| [SparkPresetSelection](application/preset/SparkPresetSelection.h) | Stores active and pending preset/bank selections and provides confirm/revert operations for `SparkPresetControl`. |
| [SparkBankNavigation](application/preset/SparkBankNavigation.h) | Provides bank-navigation rules used by the preset controller, including the distinction between APP and AMP modes. |
| [SparkPresetRepository](application/preset/SparkPresetRepository.h) | Manages custom preset banks and UUID indexes, list recovery, and the per-amp hardware-preset cache. It accesses files through `SparkPresetStorage`. |
| [SparkPresetJson](application/preset/SparkPresetJson.h) | Decodes an ArduinoJson document into a shared `Preset` for the repository. |
| [SparkPresetPoller](application/preset/SparkPresetPoller.h) | Schedules cooperative requests for missing hardware presets, including response timeouts and pauses. The preset controller and coordinator execute its actions. |

#### Application ports

These interfaces separate application logic from ESP32 services. The sketch
injects their ESP32 implementations; native tests provide fakes.

| Interface | Responsibility and ESP32 implementation |
|---|---|
| [SparkTransport](application/SparkTransport.h) | Spark peer connection, writes, notifications and Classic byte input; implemented by `SparkBTControl`. |
| [SparkInputPort](application/SparkInputPort.h) | Incoming chunk handoff, disconnect notification and overflow reporting; implemented by `SparkFreeRtosInput`. |
| [SparkPlatform](application/SparkPlatform.h) | Keyboard, battery ADC and restart operations; implemented by `SparkEsp32Platform`. |
| [SparkPresetStorage](application/preset/SparkPresetStorage.h) | File existence, read, write and removal for presets and configuration; implemented by `SparkLittleFsPresetStorage`. |

#### Protocol

| Class / file | Responsibility and relationships |
|---|---|
| [SparkSession](protocol/SparkSession.h) | Owns the message builder, stream reader and command queue; assigns message numbers and tracks outgoing acknowledgments. `SparkCommunication` owns the session. |
| [SparkMessage](protocol/SparkMessage.h) | Encodes Spark commands, responses and acknowledgments into chunks/blocks for either direction. |
| [SparkStreamReader](protocol/SparkStreamReader.h) | Reassembles and decodes received blocks into a `SparkProtocolEvent`, and extracts acknowledgment data. |
| [SparkProtocolEvent](protocol/SparkProtocolEvent.h), [SparkMessageType](protocol/SparkMessageType.h) | The event carries decoded fields and a message type from the reader to `SparkStatus` and response handling; the enum identifies events and requests. |
| [SparkCommandQueue](protocol/SparkCommandQueue.h) | Bounds outgoing commands and sends multi-block commands in acknowledgment order; `SparkSession` owns it. |
| [SparkInputQueue](protocol/SparkInputQueue.h), [SparkProtocolLimits](protocol/SparkProtocolLimits.h) | The bounded chunk queue and its limits are used by `SparkFreeRtosInput`; synchronization is provided by that adapter, not by the queue itself. |

#### Input and presentation

| Class / file | Responsibility and relationships |
|---|---|
| [SparkButtonMapping](input/SparkButtonMapping.h), [SparkButtonEvent](application/SparkButtonEvent.h) | The mapping translates button categories and short/long presses into events; the event carries the action, value and press type. `SparkButtonHandler` emits them for the sketch to forward to `SparkDataControl`. |
| [SparkDisplayState and SparkDisplayEvents](presentation/SparkDisplayState.h) | Carry display inputs and feedback. The sketch builds the state from the application and applies events returned by `SparkDisplayControl`. |
| [SparkLedState](presentation/SparkLedState.h) | Carries the application values needed by `SparkLEDControl`, constructed by the sketch. |
| [SparkPresentation](presentation/SparkTunerLeds.h) | Provides the tuner LED decision used by the LED presentation. |

#### ESP32 adapters

| Class / file | Responsibility and relationships |
|---|---|
| [SparkBTControl, SparkBLEClient and SparkBLEServer](platform/esp32/SparkBTControl.h) | `SparkBTControl` implements `SparkTransport` and owns the NimBLE amp client, NimBLE app server and Classic transport. The client handles scanning and connection setup; the server handles the BLE app connection. |
| [SparkClassicTransport](platform/esp32/SparkClassicTransport.h) | Wraps `BluetoothSerial` for AMP-mode Classic connections; `SparkBTControl` selects it or the BLE server at startup. |
| [subscribeSparkNotifications](platform/esp32/SparkNotificationSubscription.h) | Checks notification support, enables the notification descriptor and subscribes the callback during BLE amp connection setup. |
| [SparkEsp32Platform and SparkFreeRtosInput](platform/esp32/SparkEsp32Platform.h) | Implement `SparkPlatform` and `SparkInputPort`. The former provides keyboard, ADC and restart services; the latter protects `SparkInputQueue` with a FreeRTOS mutex. |
| [SparkBLEKeyboard](platform/esp32/SparkBLEKeyboard.h) | Extends the vendored `BleKeyboard` with advertising and peer-disconnect lifecycle operations; owned by `SparkEsp32Platform`. |
| [SparkLittleFsPresetStorage](platform/esp32/SparkLittleFsPresetStorage.h) | Implements the storage port using LittleFS for preset and configuration files. |
| [SparkButtonHandler](platform/esp32/SparkButtonHandler.h), [SparkGpioMapping](platform/esp32/SparkGpioMapping.h) | The handler uses ButtonFever and the button mapping to emit events; GPIO mapping translates configured button, effect and LED identifiers. |
| [SparkDisplayControl](platform/esp32/SparkDisplayControl.h), [SparkLEDControl](platform/esp32/SparkLEDControl.h) | Render their respective state snapshots to the configured OLED and LEDs. The display returns feedback events rather than modifying application controllers directly. |

#### Shared types and configuration

| Class / file | Responsibility and relationships |
|---|---|
| [SparkTypes](shared/SparkTypes.h) | Shared models including `Preset`, `Pedal`, `Parameter`, `CmdData`, `AckData`, `LooperSetting` and keyboard mappings, used across application, protocol and presentation. |
| [SparkModes](shared/SparkModes.h), [SparkPresetEditMode](shared/SparkPresetEditMode.h) | Shared enums for operating modes, Bluetooth, effects, looper, battery and preset editing. |
| [CircularBuffer](shared/CircularBuffer.h) | Bounded sample buffer used by `SparkLooperControl` for tap-tempo timing. |
| [SparkHelper](shared/SparkHelper.h), [StringBuilder](shared/StringBuilder.h) | `SparkHelper` provides byte and hexadecimal conversion and inspection helpers. `StringBuilder` builds raw, text and JSON representations used by protocol and model code. |
| [Config_Definitions.h](Config_Definitions.h) | Hardware pins, display selection, feature flags and other build-time configuration used across layers. |

#### Main data flows

- **Input:** ButtonFever -> `SparkButtonHandler` / `SparkButtonMapping` ->
  `SparkButtonEvent` -> `SparkDataControl` -> the relevant controller.
- **Incoming Spark data:** BLE callbacks -> `SparkFreeRtosInput` ->
  `SparkCommunication` -> `SparkSession` / `SparkStreamReader` ->
  `SparkProtocolEvent` -> `SparkStatus` and application response handling.
  Classic input is read as bytes through the transport and framed by
  `SparkCommunication`.
- **Outgoing Spark data:** application action -> `SparkMessage` ->
  `SparkSession` / `SparkCommandQueue` -> `SparkTransport` -> the selected
  Spark connection. AMP responses and acknowledgments also use the transport.
- **Presentation and storage:** the sketch builds display/LED snapshots from
  application state. Preset and mode code use the storage port, whose ESP32
  adapter accesses LittleFS.

## Building the code
Build from the project root:

```sh
pio run -e node32s
```

Replace `node32s` with the environment matching your board. PlatformIO supplies
`-D USE_NIMBLE` through the ESP32 build flags. An Arduino IDE configuration
must supply the equivalent setting and use the vendored keyboard.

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

The filesystem download/extraction tests are separate. After installing the
optional dependency described under [Backing up the filesystem](../README.md#backing-up-the-filesystem),
run them with PlatformIO's Python from the project root:

```sh
~/.platformio/penv/bin/python -m unittest discover -s test -p test_download_fs.py
```

On Windows, use `%USERPROFILE%\.platformio\penv\Scripts\python.exe` instead.
These tests use generated LittleFS images and do not connect to a device.

### Runtime behavior and diagnostics

The firmware does not format LittleFS automatically if mounting fails. Preset
list updates use backup files and a recovery marker; an interrupted list
update is rolled back at startup. Existing preset files are not removed during
recovery.

The incoming queue is limited to 256 chunks and 16 KiB; the outgoing queue is
limited to 32 commands and 16 KiB. Input overflow or a 10-second multi-block
acknowledgment timeout disconnects the Spark peer to resynchronize. A rejected
outgoing command is logged; a failed write discards pending outgoing work
without forcing a disconnect. These limits and timeouts require validation
with real devices.

After connecting to an amp, APP mode waits for both its name and serial number
before loading the per-amp hardware cache and requesting checksums. Cache files
are named `HW<n>_<serial>.json`; the last selected preset is stored in
`LastPreset_<serial>.txt`. Once checksums are received, mismatched cached
entries are discarded in memory and missing hardware presets are reread.
Selection restoration keeps the commanded target separate from pending
previews and ignores stale current-preset responses.

Missing hardware presets are read cooperatively in APP mode: only one background
request is outstanding, followed by a one-second pause after its response or
five-second timeout. Background reads wait for a current-preset response; a
current-preset query requested during a background read is deferred until that
read completes or times out. User commands continue during the wait, and
interleaved acknowledgments are processed without waiting for the preset.
Preset decoding and filesystem writes still run on the main loop.

Preset frame logs and background preset logs are concise by default to avoid
excessive serial output. Define `DEBUG_VERBOSE_PRESET_DATA` in
`Config_Definitions.h` to include decoded background preset JSON when
diagnosing protocol issues. To also log raw preset frames, enable `DEBUG` in
the same file; general `DEBUG` logging is disabled by default.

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

## Installing Firmware and data files
On first installation, upload the contents of `data/` using PlatformIO's
`Build Filesystem Image` and `Upload Filesystem Image` targets, or
`pio run -e node32s -t uploadfs`. Select the correct environment, port and
partition scheme first. **Uploading a filesystem image replaces the existing
filesystem**, including presets and configuration: back it up before updating.
See [Backing up the filesystem](../README.md#backing-up-the-filesystem) for the
`downloadfs` target, extraction dependency and backup behavior.

In case you don't like the default presets, you can delete the presets you don't want, and also change the file *PresetList.txt* accordingly. This file contains the file names of the presets to use. Lines starting with `--` are ignored.

The firmware normally reads `PresetListUUIDs.txt`, which contains each preset
filename and UUID. After manually changing the files or `PresetList.txt` in
`data/`, regenerate that index before building the filesystem image:

```sh
pio run -e node32s -t buildpresetuuids
```

This target rewrites `data/PresetListUUIDs.txt`. If the UUID list is missing on
the device, the firmware attempts to rebuild it from `PresetList.txt`.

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

The indicator is enabled by default and currently configured to display the
Spark amp battery (`BATTERY_TYPE_AMP`). For an internal Ignitron battery:

1. Follow the battery indicator section of the hardware guide in [hardware/README.md](../hardware/README.md#battery-indicator) and wire the hardware components.
2. In [Config_Definitions.h](Config_Definitions.h), keep `ENABLE_BATTERY_STATUS_INDICATOR` defined and set `BATTERY_TYPE` to `BATTERY_TYPE_LI_ION` or `BATTERY_TYPE_LI_FE_PO4`.
3. Set the `BATTERY_CELLS` constant to the number of cells in series.
4. Set the `VOLTAGE_DIVIDER_R1` and `VOLTAGE_DIVIDER_R2` constants to match the fitted resistors. Ensure the ADC voltage remains within the ESP32's limits.
5. Build and flash the ESP32 with the new settings.

Comment out `ENABLE_BATTERY_STATUS_INDICATOR` to disable the indicator.

### OLED display driver

The SSD1306 driver is selected by default. SH1106 and SH1107 use the Adafruit
SH110X library and must be selected in the configuration.

In [Config_Definitions.h](Config_Definitions.h), define **one of**
`OLED_DRIVER_SSD1306`, `OLED_DRIVER_SH1106` or `OLED_DRIVER_SH1107` and comment
out the others.

### Dedicated Preset LEDs

Go to [src/Config_Definitions.h](Config_Definitions.h) and uncomment the line `#define DEDICATED_PRESET_LEDS`.
This will enable the use of 4 new GPIO pins (0, 4, 12, 15) and related hardware LEDs and resistors as described in the hardware Readme. This also enables a different behavior in **Ignitron** as it will light up the corresponding FX LEDs for the active pedals when a preset is selected, instead of displaying the FX symbols in the OLED display (which is redundant in this config). The bottom line of the OLED display will also show the current mode that is active (Preset mode|Manual FX|Looper mode). 