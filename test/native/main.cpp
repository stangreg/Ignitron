#include "src/protocol/SparkMessage.h"
#include "src/application/SparkLooperControl.h"
#include "src/platform/esp32/SparkLEDControl.h"
#include "src/platform/esp32/SparkDisplayControl.h"
#include "src/platform/esp32/SparkButtonHandler.h"
#include "src/platform/esp32/SparkBLEKeyboard.h"
#include "src/platform/esp32/SparkEsp32Platform.h"
#include "src/protocol/SparkInputQueue.h"
#include "src/protocol/SparkCommandQueue.h"
#include "src/application/SparkDataControl.h"
#include "src/application/SparkAmpResponder.h"
#include "src/application/preset/SparkBankNavigation.h"
#include "src/application/SparkConnectionAttempt.h"
#include "src/application/SparkModeConfig.h"
#include "src/platform/esp32/SparkNotificationSubscription.h"
#include "src/application/preset/SparkPresetRepository.h"
#include "src/application/preset/SparkPresetControl.h"
#include "src/application/preset/SparkPresetJson.h"
#include "src/application/preset/SparkPresetPoller.h"
#include "src/application/preset/SparkPresetSelection.h"
#include "src/protocol/SparkSession.h"
#include "src/application/SparkStatus.h"
#include "src/protocol/SparkStreamReader.h"
#include "src/input/SparkButtonMapping.h"
#include "src/presentation/SparkTunerLeds.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

uint32_t nativeMillis = 0;
std::string *nativeSerialOutput = nullptr;
std::string *nativeDisplayOutput = nullptr;
int nativePinValues[64] = {};
BfButton *nativeButtons[64] = {};
SparkButtonEvent lastButtonEvent = {SparkButtonEvent::NONE, 0, false};
NimBLEServer *NimBLEDevice::server = nullptr;
std::vector<std::string> nativeKeyboardCalls;

static void captureButtonEvent(const SparkButtonEvent &event) { lastButtonEvent = event; }

static const char *currentTest = nullptr;

static void check(bool condition, const char *description) {
    std::fprintf(stderr, "[%s] %s | Expected: %s\n",
                 condition ? "PASS" : "FAIL", currentTest, description);
    if (!condition) {
        std::exit(1);
    }
}

static void runTest(const char *name, void (*test)()) {
    currentTest = name;
    std::fprintf(stderr, "[TEST] %s\n", name);
    test();
    std::fprintf(stderr, "[PASS] %s\n", name);
}

#define RUN_TEST(test) runTest(#test, test)

static void testKeyboardAdvertisingLifecycle() {
    SparkBLEKeyboard keyboard;
    NimBLEServer server;
    NimBLEDevice::server = &server;
    server.peers = {1, 2};
    keyboard.end();
    check(!server.advertiseOnDisconnectEnabled && !server.advertising &&
              server.disconnected == std::vector<uint16_t>({1, 2}),
          "stopping keyboard advertising disables auto-restart and disconnects every peer");
    keyboard.start();
    check(server.advertiseOnDisconnectEnabled && server.advertising,
          "starting keyboard advertising restores automatic restart");
    NimBLEDevice::server = nullptr;
    std::string output;
    nativeSerialOutput = &output;
    keyboard.start();
    keyboard.end();
    nativeSerialOutput = nullptr;
    check(output.find("BLE server unavailable") != std::string::npos,
          "keyboard start and stop report a missing server");
}

static void testKeyboardInitialization() {
    NimBLEServer server;
    NimBLEDevice::server = &server;
    nativeKeyboardCalls.clear();
    SparkEsp32Platform platform;
    platform.initKeyboard(true);
    check(nativeKeyboardCalls == std::vector<std::string>({"mac", "name:Ignitron BLE", "begin"}) &&
              !server.advertising && !server.advertiseOnDisconnectEnabled,
          "APP mode initializes the vendored keyboard after setting its address and name, then stops advertising");
    nativeKeyboardCalls.clear();
    SparkEsp32Platform keyboardMode;
    keyboardMode.initKeyboard(false);
    check(nativeKeyboardCalls == std::vector<std::string>({"mac", "name:Ignitron BLE", "begin"}) &&
              server.advertising && server.advertiseOnDisconnectEnabled,
          "keyboard mode initializes the named keyboard with advertising enabled");
    NimBLEDevice::server = nullptr;
}

static MessageProcessStatus processAndApply(SparkStreamReader &reader, SparkStatus &status,
                                            ByteVector &block) {
    const MessageProcessStatus result = reader.processBlock(block);
    if (result == MSG_PROCESS_RES_COMPLETE || result == MSG_PROCESS_RES_REQUEST) {
        status.apply(reader.event());
    }
    return result;
}

static ByteVector protocolFrame(byte sequence, byte cmd, byte subcmd, const ByteVector &payload) {
    ByteVector frame = {0xF0, 0x01, sequence, 0x00, cmd, subcmd};
    for (size_t start = 0; start < payload.size(); start += 7) {
        const size_t count = std::min<size_t>(7, payload.size() - start);
        byte highBits = 0;
        for (size_t i = 0; i < count; ++i) {
            if (payload[start + i] & 0x80) highBits |= 1U << i;
        }
        frame.push_back(highBits);
        for (size_t i = 0; i < count; ++i) frame.push_back(payload[start + i] & 0x7F);
    }
    frame.push_back(0xF7);
    return frame;
}

static void testPresetRequestEncoding() {
    SparkMessage message;
    const vector<CmdData> blocks = message.getCurrentPresetNum(8);
    const ByteVector expected = {
        0x01, 0xFE, 0x00, 0x00, 0x53, 0xFE, 0x17, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xF0, 0x01, 0x08, 0x00, 0x02, 0x10, 0xF7};
    check(blocks.size() == 1 && blocks[0].data == expected,
          "preset-number request matches the documented wire bytes");
}

static void testRequestDecoding() {
    SparkStatus first;
    SparkStatus second;
    SparkMessage message;
    SparkStreamReader reader;
    ByteVector block = message.getCurrentPresetNum(8)[0].data;
    check(reader.processBlock(block) == MSG_PROCESS_RES_REQUEST,
          "a preset-number request is recognized");
    check(first.lastMessageType() == MSG_TYPE_NONE,
          "decoding an event does not mutate application state");
    first.apply(reader.event());
    check(first.lastMessageType() == MSG_REQ_CURR_PRESET_NUM,
          "the request is decoded to the expected message type");
    check(first.lastMessageNum() == 8,
          "the request sequence number is retained");
    check(second.lastMessageType() == MSG_TYPE_NONE,
          "parsing leaves other status instances untouched");
}

static void testFragmentedRequest() {
    SparkStatus status;
    SparkMessage message;
    SparkStreamReader reader;
    ByteVector block = message.getCurrentPresetNum(8)[0].data;
    ByteVector first(block.begin(), block.begin() + 19);
    ByteVector middle(block.begin() + 19, block.begin() + 21);
    ByteVector last(block.begin() + 21, block.end());
    check(processAndApply(reader, status, first) == MSG_PROCESS_RES_INCOMPLETE,
          "a partial message header remains incomplete");
    check(processAndApply(reader, status, middle) == MSG_PROCESS_RES_INCOMPLETE,
          "a continuation without an end marker remains incomplete");
    check(processAndApply(reader, status, last) == MSG_PROCESS_RES_REQUEST,
          "a fragmented request is reassembled");
    check(status.lastMessageType() == MSG_REQ_CURR_PRESET_NUM,
          "fragmented request retains its command");
}

static void testEmptyAndShortBlocks() {
    SparkStatus status;
    SparkStreamReader reader;
    ByteVector empty;
    ByteVector shortBlock = {0xF0, 0x01, 0xF7};
    check(processAndApply(reader, status, empty) == MSG_PROCESS_RES_INCOMPLETE,
          "empty input is ignored");
    check(processAndApply(reader, status, shortBlock) == MSG_PROCESS_RES_INVALID,
          "a short frame is rejected");
    SparkMessage message;
    ByteVector valid = message.getCurrentPresetNum(8)[0].data;
    check(processAndApply(reader, status, valid) == MSG_PROCESS_RES_REQUEST,
          "the parser recovers after rejecting a short frame");
}

static void testMalformedPayloadDoesNotChangeStatus() {
    SparkStatus status;
    status.note() = 4;
    status.noteOffset() = 0.25f;
    SparkStreamReader reader;
    ByteVector truncated = {0xF0, 0x01, 0x12, 0x00, 0x03, 0x64, 0xF7};
    check(processAndApply(reader, status, truncated) == MSG_PROCESS_RES_INVALID,
          "a complete frame with a truncated tuner payload is rejected");
    check(status.note() == 4 && status.noteOffset() == 0.25f &&
              status.lastMessageType() == MSG_TYPE_NONE,
          "a malformed payload does not update application status");
    ByteVector shortChunk = {0xF0, 0x01, 0x12, 0x00, 0x03, 0x01, 0x00, 0x01, 0x00, 0xF7};
    check(processAndApply(reader, status, shortChunk) == MSG_PROCESS_RES_INVALID,
          "a truncated multi-chunk header is rejected");
    ByteVector oversized(SparkProtocolLimits::MAX_BUFFERED_BYTES + 1, 0);
    oversized[0] = 0xF0;
    oversized[1] = 0x01;
    check(processAndApply(reader, status, oversized) == MSG_PROCESS_RES_INVALID,
          "an oversized incomplete frame is rejected");
    SparkMessage message;
    ByteVector valid = message.getCurrentPresetNum(8)[0].data;
    check(processAndApply(reader, status, valid) == MSG_PROCESS_RES_REQUEST,
          "the parser recovers after malformed payloads");
}

static void testPresetInfoDecoding() {
    SparkStreamReader reader;
    SparkStatus status;
    status.currentPresetNumber() = 3;
    ByteVector block = protocolFrame(1, 0x03, 0x1A, {0x91, 0, 5, 0xC2});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.lastMessageType() == MSG_TYPE_PRESET_INFO &&
              reader.getJson() == "{\"Entry 1 current preset\": 0, \"Entry 1 preset number\": 5, "
                                  "\"Entry 1 content changed\": false}" &&
              status.currentPresetNumber() == 3 && !status.isPresetNumberUpdated(),
          "a single 03 1a preset entry is decoded without changing the selected preset");

    block = protocolFrame(2, 0x03, 0x1A, {0x92, 0, 5, 0xC3, 0, 1, 0xC2});
    check(reader.processBlock(block) == MSG_PROCESS_RES_COMPLETE &&
              reader.getJson() == "{\"Entry 1 current preset\": 0, \"Entry 1 preset number\": 5, "
                                  "\"Entry 1 content changed\": true, \"Entry 2 current preset\": 0, "
                                  "\"Entry 2 preset number\": 1, \"Entry 2 content changed\": false}",
          "a two-entry 03 1a response decodes both entries and change flags");

    block = protocolFrame(3, 0x03, 0x1A, {0x91, 0xCC, 0x80, 0xCC, 0xFF, 0xC3});
    check(reader.processBlock(block) == MSG_PROCESS_RES_COMPLETE &&
              reader.getJson() == "{\"Entry 1 current preset\": 128, \"Entry 1 preset number\": 255, "
                                  "\"Entry 1 content changed\": true}",
          "03 1a supports prefixed integer values");

    const vector<ByteVector> invalid = {
        {}, {0x90}, {0x93, 0, 1, 0xC2}, {0x92, 0, 1, 0xC3, 0, 2},
        {0x91, 0, 1, 0}, {0x91, 0xC2, 1, 0xC3},
        {0x91, 0xCC}, {0x91, 0, 1, 0xC2, 0}};
    for (const auto &payload : invalid) {
        block = protocolFrame(4, 0x03, 0x1A, payload);
        check(reader.processBlock(block) == MSG_PROCESS_RES_INVALID,
              "malformed 03 1a payloads are rejected");
    }
    block = protocolFrame(5, 0x03, 0x1A, {0x91, 0, 1, 0xC2});
    check(reader.processBlock(block) == MSG_PROCESS_RES_COMPLETE,
          "the parser recovers after a malformed 03 1a message");
}

static void testDecodedEventApplication() {
    SparkStatus status;
    SparkStreamReader reader;
    SparkMessage message;
    status.currentPresetNumber() = 1;
    ByteVector block = message.sendHWPresetNumber(3)[0].data;
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.currentPresetNumber() == 1 && !status.isPresetNumberUpdated(),
          "an unchanged hardware preset does not set the update flag");

    block = message.changeHardwarePreset(4, 2)[0].data;
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.currentPresetNumber() == 2 && status.isPresetNumberUpdated(),
          "a hardware preset event updates the selected preset");
    status.resetPresetNumberUpdateFlag();
    ByteVector first = protocolFrame(5, 0x03, 0x10, {0, 0});
    ByteVector second = protocolFrame(6, 0x03, 0x10, {0, 1});
    first.insert(first.end(), second.begin(), second.end());
    check(processAndApply(reader, status, first) == MSG_PROCESS_RES_COMPLETE &&
              status.currentPresetNumber() == 2 && status.isPresetNumberUpdated(),
          "multiple preset changes retain an update even when the final value is unchanged");
    status.resetPresetNumberUpdateFlag();
    block = protocolFrame(7, 0x03, 0x27, {0, 0});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.currentPresetNumber() == 2 && !status.isPresetNumberUpdated(),
          "a store-preset response does not change the active hardware preset");

    status.currentEffect().parameters.push_back({});
    block = message.turnEffectOnOff(8, "Drive", true)[0].data;
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.currentEffect().name == "Drive" && status.currentEffect().isOn &&
              status.currentEffect().parameters.size() == 1 && status.isEffectUpdated(),
          "an effect event preserves unrelated effect data");

    status.currentLooperSetting().barsIndex = 5;
    status.currentLooperSetting().changePending = true;
    block = protocolFrame(9, 0x03, 0x76,
                          {110, 3, 8, 0xC3, 0xC2, 0xC3, 0xCD, 0x12, 0x34});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.currentLooperSetting().bpm == 110 && status.currentLooperSetting().bars == 8 &&
              status.currentLooperSetting().barsIndex == 5 && status.currentLooperSetting().changePending &&
              status.currentLooperSetting().maxDuration == 0x1234 && status.isLooperSettingUpdated(),
          "looper settings events preserve local setting state");
    block = protocolFrame(9, 0x03, 0x75, {2});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.lastLooperCommand() == 2, "looper command events retain the command");
    block = protocolFrame(9, 0x03, 0x78, {110, 4, 8, 3, 0, 0});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.numberOfLoops() == 3, "looper status events retain the loop count");
    block = protocolFrame(9, 0x03, 0x77, {0xCA, 0x3F, 0, 0, 0});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              std::fabs(status.measure() - 0.5f) < 0.0001f,
          "looper measure events retain the current position");

    block = protocolFrame(10, 0x03, 0x64, {3, 0xCA, 0x3F, 0, 0, 0});
    check(reader.processBlock(block) == MSG_PROCESS_RES_COMPLETE && status.note() == 0,
          "a decoded tuner event remains separate from application state");
    status.apply(reader.event());
    check(status.note() == 3 && std::fabs(status.noteOffset() - 0.5f) < 0.0001f,
          "applying a tuner event updates its note and offset");
    status.note() = 9;
    status.apply(reader.event());
    check(status.note() == 9, "a protocol event is applied only once");

    block = protocolFrame(11, 0x03, 0x6B, {0xCA, 0x3F, 0x40, 0, 0});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              std::fabs(status.inputVolume() - 0.75f) < 0.0001f && status.isVolumeChanged(),
          "input-volume events update the volume indicator");
    block = protocolFrame(12, 0x03, 0x11, {5, 0xA5, 'S', 'p', 'a', 'r', 'k'});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.ampName() == "Spark", "amp-name events retain the decoded name");
    block = message.sendSerialNumber(13)[0].data;
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.ampSerialNumber() == "S999C999B999",
          "serial-number events retain the decoded serial");
    block = protocolFrame(14, 0x03, 0x2A, {0x94, 1, 0xCC, 0x8F, 0xCC, 0xD5, 4});
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.hwChecksums() == ByteVector({1, 0x8F, 0xD5, 4}),
          "checksum events retain all hardware preset checksums");
    block = message.sendAmpStatus(15)[0].data;
    check(processAndApply(reader, status, block) == MSG_PROCESS_RES_COMPLETE &&
              status.ampBatteryLevel() == 0x0FA9 && !status.isAmpBatteryPowered(),
          "amp-status events retain battery information");

    status.note() = 7;
    first = protocolFrame(16, 0x03, 0x64, {2, 0xCA, 0x3F, 0, 0, 0});
    second = protocolFrame(17, 0x03, 0x64, {3});
    first.insert(first.end(), second.begin(), second.end());
    check(processAndApply(reader, status, first) == MSG_PROCESS_RES_INVALID && status.note() == 7,
          "a malformed later command cannot apply an earlier decoded event");
}

static void testAcknowledgmentEncoding() {
    SparkMessage message;
    const vector<CmdData> blocks = message.sendAck(0x12, 0x15, DIR_FROM_SPARK);
    const ByteVector expected = {
        0x01, 0xFE, 0x00, 0x00, 0x41, 0xFF, 0x17, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xF0, 0x01, 0x12, 0x00, 0x04, 0x15, 0xF7};
    check(blocks.size() == 1 && blocks[0].data == expected,
          "AMP acknowledgment contains the expected direction and command");

    SparkStatus status;
    SparkStreamReader reader;
    ByteVector intermediate = {0xF0, 0x01, 0x12, 0x00, 0x05, 0x01, 0xF7};
    check(processAndApply(reader, status, intermediate) == MSG_PROCESS_RES_COMPLETE,
          "an intermediate acknowledgment is recognized");
    AckData ack = reader.takeAck();
    check(ack.msgNum == 0x12 && ack.cmd == 0x05 && ack.subcmd == 0x01,
          "intermediate acknowledgment metadata is retained");
    ByteVector finalAck = blocks[0].data;
    check(processAndApply(reader, status, finalAck) == MSG_PROCESS_RES_COMPLETE,
          "a final acknowledgment is recognized");
    ack = reader.takeAck();
    check(ack.msgNum == 0x12 && ack.cmd == 0x04 && ack.subcmd == 0x15,
          "final acknowledgment metadata is retained");

    finalAck = blocks[0].data;
    check(reader.processBlock(finalAck) == MSG_PROCESS_RES_COMPLETE,
          "an acknowledgment can be pending before a disconnect");
    reader.clearMessageBuffer();
    check(reader.takeAck().cmd == 0,
          "clearing the reader discards an unconsumed acknowledgment");

    ByteVector ackFrame = protocolFrame(0x12, 0x04, 0x15, {});
    ByteVector malformed = protocolFrame(0x12, 0x03, 0x64, {3});
    ackFrame.insert(ackFrame.end(), malformed.begin(), malformed.end());
    check(reader.processBlock(ackFrame) == MSG_PROCESS_RES_INVALID &&
              reader.takeAck().cmd == 0,
          "an invalid later command discards acknowledgments from the same input");
}

static void testPresetJson() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    check(input.good(), "the supplied preset fixture can be opened");
    std::ostringstream contents;
    contents << input.rdbuf();
    const string json = contents.str();
    JsonDocument document;
    check(!deserializeJson(document, json), "the supplied preset JSON parses");

    const Preset preset = SparkPresetJson::decode(document, json);
    check(!preset.isEmpty && preset.name == "Dookie Sound - Green Day",
          "preset metadata is decoded");
    check(preset.pedals.size() == 7 && preset.pedals[3].name == "Plexi",
          "preset pedals are decoded in order");
    check(preset.checksum == 0xD5 && preset.json == json,
          "the checksum and original JSON are retained");

    SparkMessage backgroundEncoder;
    ByteVector wire;
    for (const CmdData &block : backgroundEncoder.changePreset(preset, DIR_FROM_SPARK, 0xEE)) {
        wire.insert(wire.end(), block.data.begin() + 16, block.data.end());
    }
    vector<ByteVector> chunks;
    ByteVector chunk;
    for (byte value : wire) {
        chunk.push_back(value);
        if (value == 0xF7) {
            chunks.push_back(chunk);
            chunk.clear();
        }
    }
    check(chunks.size() > 1 && chunk.empty(), "background fixture has complete preset chunks");
    SparkStreamReader interleaved;
    SparkStatus backgroundStatus;
    ByteVector first = chunks.front();
    ByteVector ackOne = protocolFrame(0x0E, 0x04, 0x38, {});
    ByteVector ackTwo = protocolFrame(0x0F, 0x04, 0x38, {});
    ByteVector info = protocolFrame(0x20, 0x03, 0x1A, {0x91, 0, 5, 0xC2});
    first.insert(first.end(), ackOne.begin(), ackOne.end());
    first.insert(first.end(), ackTwo.begin(), ackTwo.end());
    first.insert(first.end(), info.begin(), info.end());
    check(processAndApply(interleaved, backgroundStatus, first) == MSG_PROCESS_RES_COMPLETE,
          "foreground acknowledgments are processed while a preset is incomplete");
    check(interleaved.takeAck().msgNum == 0x0E && interleaved.takeAck().msgNum == 0x0F &&
              interleaved.takeAck().cmd == 0,
          "coalesced acknowledgments retain their own sequence numbers and order");
    ByteVector empty;
    check(processAndApply(interleaved, backgroundStatus, empty) == MSG_PROCESS_RES_COMPLETE &&
              backgroundStatus.lastMessageType() == MSG_TYPE_PRESET_INFO &&
              interleaved.getJson().find("\"Entry 1 preset number\": 5") != string::npos,
          "other messages are decoded while a preset response is incomplete");
    for (size_t i = 1; i < chunks.size(); ++i) {
        const MessageProcessStatus result = processAndApply(interleaved, backgroundStatus, chunks[i]);
        check(result == (i + 1 == chunks.size() ? MSG_PROCESS_RES_COMPLETE : MSG_PROCESS_RES_INCOMPLETE),
              "the preset continues assembling after interleaved acknowledgments");
    }
    check(backgroundStatus.lastMessageType() == MSG_TYPE_PRESET &&
              backgroundStatus.lastMessageNum() == 0xEE && backgroundStatus.currentPreset().name == preset.name,
          "the background preset retains its own sequence and decoded content");

    SparkStreamReader coalesced;
    SparkStatus coalescedStatus;
    wire.insert(wire.end(), ackOne.begin(), ackOne.end());
    check(processAndApply(coalesced, coalescedStatus, wire) == MSG_PROCESS_RES_COMPLETE &&
              coalesced.takeAck().msgNum == 0x0E &&
              processAndApply(coalesced, coalescedStatus, empty) == MSG_PROCESS_RES_COMPLETE &&
              coalescedStatus.lastMessageNum() == 0xEE,
          "a complete preset followed by an acknowledgment retains both message numbers");

    for (MessageDirection direction : {DIR_TO_SPARK, DIR_FROM_SPARK}) {
        SparkStatus decodedStatus;
        SparkMessage message;
        SparkStreamReader reader;
        vector<CmdData> blocks = message.changePreset(preset, direction, 4);
        check(blocks.size() > 1, "the preset produces a multi-block message");
        MessageProcessStatus status = MSG_PROCESS_RES_INCOMPLETE;
        for (CmdData &block : blocks) {
            status = processAndApply(reader, decodedStatus, block.data);
        }
        check(status == MSG_PROCESS_RES_COMPLETE,
              "the multi-block preset is reassembled");
        const Preset &decoded = decodedStatus.currentPreset();
        check(decoded.name == preset.name && decoded.pedals.size() == preset.pedals.size(),
              "the multi-block preset preserves its name and pedals");
        check(decoded.pedals[3].name == "Plexi" &&
                  std::fabs(decoded.pedals[3].parameters[0].value - 1.0f) < 0.0001f,
              "the multi-block preset preserves effect parameters");
        SparkMessage checksumEncoder;
        check(decoded.checksum == checksumEncoder.getPresetChecksum(preset),
              "the decoded preset retains the transmitted checksum");

        SparkStatus cleanStatus;
        SparkStreamReader missingFirst;
        blocks = message.changePreset(preset, direction, 4);
        ByteVector wire;
        for (const auto &block : blocks) {
            wire.insert(wire.end(), block.data.begin() + 16, block.data.end());
        }
        auto lastStart = std::find(wire.rbegin(), wire.rend(), 0xF0);
        check(lastStart != wire.rend(), "the preset contains a final chunk");
        ByteVector finalChunk(lastStart.base() - 1, wire.end());
        check(processAndApply(missingFirst, cleanStatus, finalChunk) == MSG_PROCESS_RES_INVALID &&
                  cleanStatus.currentPreset().isEmpty,
              "a final preset chunk without preceding chunks is rejected");
    }

    document.remove("Checksum");
    document["Filler"] = "D5";
    check(SparkPresetJson::decode(document, json).checksum == 0xD5,
          "legacy Filler checksums remain supported");
    document.remove("Filler");
    check(SparkPresetJson::decode(document, json).isEmpty,
          "a preset without either checksum is rejected");
    document["Checksum"] = "not-hex";
    check(SparkPresetJson::decode(document, json).isEmpty,
          "a malformed checksum is rejected without throwing");
    document["Checksum"] = "100";
    check(SparkPresetJson::decode(document, json).isEmpty,
          "an out-of-range checksum is rejected");
}

static void testModeConfig() {
    OperationMode operation = SPARK_MODE_APP;
    BTMode bluetooth = BT_MODE_BLE;
    check(SparkModeConfig::parseOperationMode("2", operation) && operation == SPARK_MODE_AMP,
          "stored AMP mode is recognized");
    check(SparkModeConfig::parseOperationMode("3\n", operation) && operation == SPARK_MODE_KEYBOARD,
          "stored keyboard mode tolerates a trailing newline");
    check(!SparkModeConfig::parseOperationMode("", operation) && operation == SPARK_MODE_KEYBOARD,
          "an empty operation mode leaves the boot selection intact");
    check(!SparkModeConfig::parseOperationMode("0", operation) && operation == SPARK_MODE_KEYBOARD,
          "the stored zero sentinel leaves the boot selection intact");
    check(SparkModeConfig::parseBTMode("2", bluetooth) && bluetooth == BT_MODE_SERIAL,
          "stored Classic Bluetooth mode is recognized");
    check(!SparkModeConfig::parseBTMode("9", bluetooth) && bluetooth == BT_MODE_SERIAL,
          "an invalid Bluetooth value is rejected");
    check(!SparkModeConfig::parseBTMode("", bluetooth),
          "an empty Bluetooth value is rejected");
}

static void testLooperTiming() {
    SparkLooperControl looper;
    SparkLooperControl independent;
    nativeMillis = 0;
    looper.resetStatus();
    looper.start();
    looper.tick(250);
    check(!looper.beatOnOff() && looper.currentBeat() == 1,
          "the first half-beat turns the indicator off");
    looper.tick(500);
    check(looper.beatOnOff() && looper.currentBeat() == 2,
          "the next half-beat advances the beat");
    check(independent.currentBeat() == 1 && independent.currentBar() == 1,
          "advancing one looper does not affect another");
    looper.tick(2000);
    check(looper.currentBeat() == 1 && looper.currentBar() == 2,
          "delayed ticks catch up through the next bar");
    looper.stop();
    looper.tick(3000);
    check(looper.currentBeat() == 1 && looper.currentBar() == 2,
          "stopped looper does not advance beats");

    nativeMillis = UINT32_MAX - 100;
    looper.resetStatus();
    looper.start();
    looper.tick(399);
    check(looper.currentBeat() == 2,
          "looper timing handles millisecond counter wraparound");
}

static void testLooperCommands() {
    SparkLooperControl looper;
    check(looper.playStopAction() == SparkLooperControl::PLAY &&
              looper.recDubAction() == SparkLooperControl::RECORD &&
              looper.undoRedoAction() == SparkLooperControl::NO_ACTION,
          "an empty looper offers play and recording");
    looper.applyCommand(0x04);
    check(looper.isRecRunning() &&
              looper.playStopAction() == SparkLooperControl::STOP_ALL &&
              looper.recDubAction() == SparkLooperControl::STOP_RECORD_AND_PLAY,
          "record command starts recording and changes available actions");
    looper.applyCommand(0x07);
    check(!looper.isRecRunning() && looper.isRecAvailable() &&
              looper.recDubAction() == SparkLooperControl::DUB &&
              looper.undoRedoAction() == SparkLooperControl::UNDO,
          "record completion makes the recording available");
    looper.isRecRunning() = true;
    check(looper.recDubAction() == SparkLooperControl::STOP_RECORD,
          "record while dubbing selects stop recording");
    looper.isRecRunning() = false;
    looper.applyCommand(0x08);
    looper.applyCommand(0x0D);
    check(looper.isPlaying() && looper.canRedo() &&
              looper.playStopAction() == SparkLooperControl::STOP_PLAYING &&
              looper.undoRedoAction() == SparkLooperControl::REDO,
          "play and undo update looper state and available actions");
    looper.applyCommand(0x0A);
    check(!looper.isPlaying() && !looper.isRecAvailable() && !looper.canRedo(),
          "delete resets looper state");
    for (uint32_t t = 400; t <= 1600; t += 400) looper.tapTempo(t);
    check(looper.bpm() == 150, "tap tempo averages the last intervals");
    looper.tapTempo(4000);
    looper.tapTempo(4500);
    check(looper.bpm() == 150, "a long pause restarts tap tempo collection");
}

static void testLooperCommandSequencing() {
    SparkLooperControl looper;
    SparkLooperCommands commands(looper);
    vector<SparkLooperCommands::Request> requests;
    bool failDub = false;
    auto send = [&](const SparkLooperCommands::Request &request) {
        requests.push_back(request);
        return !(failDub && !request.status && request.command == SPK_LOOPER_CMD_DUB);
    };
    check(commands.execute(SparkLooperCommands::RECORD, send) && requests.size() == 1 &&
              requests[0].command == SPK_LOOPER_CMD_COUNTIN && looper.currentBar() == 0,
          "recording sends count-in and waits for the first bar");
    commands.tick(send);
    check(requests.size() == 1, "record command waits while the count-in is running");
    looper.setCurrentBar(1);
    commands.tick(send);
    commands.tick(send);
    check(requests.size() == 2 && requests[1].command == SPK_LOOPER_CMD_REC,
          "record command is sent once after count-in");
    requests.clear();
    check(commands.execute(SparkLooperCommands::STOP_RECORD, send) && requests.size() == 3 &&
              requests[0].command == SPK_LOOPER_CMD_STOP_REC &&
              requests[1].command == SPK_LOOPER_CMD_REC_COMPLETE && requests[2].status,
          "stopping a new recording preserves command and status order");
    requests.clear();
    failDub = true;
    check(!commands.execute(SparkLooperCommands::DUB, send) &&
              requests.size() == 1 && requests[0].command == SPK_LOOPER_CMD_DUB &&
              looper.isPlaying(),
          "a failed dub does not send play and preserves the existing state transition");
}

static void testPresetPolling() {
    SparkPresetPoller poller;
    bool missingPresets[] = {false, true, false, true, false};
    auto missing = [&missingPresets](int preset) { return missingPresets[preset]; };
    check(poller.tick(3000, true, true, 4, true, missing).type == SparkPresetPoller::NONE,
          "preset polling waits for the configured interval");
    check(poller.tick(3001, true, true, 4, false, missing).type == SparkPresetPoller::NONE,
          "background polling does not queue a request behind an active command");
    SparkPresetPoller::Action action = poller.tick(3002, true, true, 4, true, missing);
    check(action.type == SparkPresetPoller::REQUEST_HARDWARE && action.preset == 1,
          "the first missing hardware preset is requested");
    check(poller.tick(6000, true, true, 4, true, missing).type == SparkPresetPoller::NONE,
          "no other hardware preset is requested while a response is pending");
    missingPresets[1] = false;
    check(poller.tick(6100, true, true, 4, true, missing).type == SparkPresetPoller::NONE &&
             poller.tick(7099, true, true, 4, true, missing).type == SparkPresetPoller::NONE,
          "a completed request starts a non-blocking one-second cooldown");
    check(poller.tick(7100, true, true, 4, false, missing).type == SparkPresetPoller::NONE,
          "a pending foreground command delays the next hardware request");
    action = poller.tick(7100, true, true, 4, true, missing);
    check(action.type == SparkPresetPoller::REQUEST_HARDWARE && action.preset == 3,
          "the next missing hardware preset is requested");
    check(poller.tick(12099, true, true, 4, true, missing).type == SparkPresetPoller::NONE,
          "a missing response is given five seconds before timing out");
    action = poller.tick(12100, true, true, 4, true, missing);
    check(action.type == SparkPresetPoller::TIMED_OUT && action.preset == 3,
          "a missing response is reported without disconnecting");
    check(poller.tick(13099, true, true, 4, true, missing).type == SparkPresetPoller::NONE,
          "timed-out requests also have a one-second cooldown");
    action = poller.tick(13100, true, true, 4, true, missing);
    check(action.type == SparkPresetPoller::COMPLETE && !action.allAvailable,
          "a polling pass reports missing presets");
    action = poller.tick(13101, true, true, 4, true, missing);
    check(action.type == SparkPresetPoller::REQUEST_HARDWARE && action.preset == 3,
          "a later polling pass retries the timed-out preset");
    missingPresets[3] = false;
    poller.tick(13102, true, true, 4, true, missing);
    poller.tick(14102, true, true, 4, true, missing);
    action = poller.tick(16102, true, true, 4, true, missing);
    check(action.type == SparkPresetPoller::COMPLETE && action.allAvailable,
          "a later polling pass reports all presets present");
    action = poller.tick(19103, true, false, 4, true, missing);
    check(action.type == SparkPresetPoller::REQUEST_CURRENT,
          "the current preset is requested before hardware presets");
    check(poller.tick(22104, false, true, 4, true, missing).type == SparkPresetPoller::NONE,
          "polling does not request presets while disconnected");

    SparkPresetPoller wraparound;
    missingPresets[1] = true;
    check(wraparound.tick(0xFFFFFF00, true, true, 4, true, missing).type ==
             SparkPresetPoller::REQUEST_HARDWARE,
          "hardware polling starts before the clock wraps");
    missingPresets[1] = false;
    check(wraparound.tick(0xFFFFFF10, true, true, 4, true, missing).type ==
             SparkPresetPoller::NONE &&
             wraparound.tick(0x000002F7, true, true, 4, true, missing).type ==
                 SparkPresetPoller::NONE &&
             wraparound.tick(0x000002F8, true, true, 4, true, missing).type ==
                 SparkPresetPoller::COMPLETE,
          "the cooldown remains correct when millis wraps");

    SparkPresetPoller reconnect;
    missingPresets[1] = true;
    check(reconnect.tick(3001, true, true, 4, true, missing).type ==
              SparkPresetPoller::REQUEST_HARDWARE,
          "a hardware request can be pending before disconnect");
    check(reconnect.tick(3002, false, true, 4, true, missing).type ==
              SparkPresetPoller::NONE &&
              reconnect.tick(6002, true, true, 4, true, missing).type ==
                 SparkPresetPoller::REQUEST_HARDWARE,
          "reconnection cancels the old request and retries the missing preset");
}

static void testInputQueue() {
    SparkInputQueue queue;
    const ByteVector first = {1, 2, 3};
    const ByteVector second = {4, 5};
    ByteVector received;
    check(queue.push(first) && queue.push(second), "input chunks are queued");
    check(queue.pop(received) && received == first, "input chunks retain FIFO order");
    check(queue.pop(received) && received == second, "the second input chunk is retained");
    check(!queue.pop(received), "an empty queue reports no input");
    check(queue.push(ByteVector{}) && queue.push(first) &&
          queue.pop(received) && received.empty() &&
          queue.pop(received) && received == first,
          "a disconnect marker precedes input from the next session");
    check(!queue.push(ByteVector(SparkInputQueue::MAX_BYTES + 1, 0)),
          "an oversized input triggers overflow");
    check(queue.overflowed() && !queue.push(first) && !queue.pop(received),
          "overflow latches until the stream is reset");
    queue.clear();
    check(!queue.overflowed() && queue.push(first) && queue.pop(received) && received == first,
          "the queue accepts new input after recovery");
    for (size_t i = 0; i < SparkInputQueue::MAX_CHUNKS; ++i) {
        check(queue.push(ByteVector(1, 0)), "input chunk capacity is available");
    }
    check(!queue.push(ByteVector(1, 0)) && queue.overflowed(),
          "excessive fragmentation triggers overflow");
}

class MemoryPresetStorage : public SparkPresetStorage {
public:
    std::map<string, string> files;
    vector<string> reads;
    string failWritePath;
    int failures = 0;

    bool exists(const string &path) override { return files.count(path) != 0; }
    bool read(const string &path, string &contents) override {
        reads.push_back(path);
        auto file = files.find(path);
        if (file == files.end()) return false;
        contents = file->second;
        return true;
    }
    bool write(const string &path, const string &contents) override {
        if (path == failWritePath && failures > 0) {
            --failures;
            files[path] = "partial";
            return false;
        }
        files[path] = contents;
        return true;
    }
    bool remove(const string &path) override { return files.erase(path) != 0; }
};

static void testNeoPresetChecksum() {
    // Captured Spark NEO hardware-preset response; the amp reported checksum 0x6B.
    const vector<string> chunks = {
        "F001EE0C03012010001900015924003234393933443900352D374138412D00344342432D4131F7",
        "F001EE3B03010010011937352D360030413237353043104230413126435210554E434823302EF7",
        "F001EE7A0301301002193720286900636F6E2E706E67654A42400000172E00626961732E6E6FF7",
        "F001EE49030100100319697365675861746543130011594A3D4627750111414A3F3F55550211F7",
        "F001EE590301081004194A000000020028426C756543586F6D7043140011454A3E4558110111F7",
        "F001EE760301281005194A3E4F002C0802114A3E2E724D2203114A3F5B4D03222850726F436FF7",
        "F001EE78030140100619526174432D1300114A3E05302C7801114A3E1F5F4C6502114A3F5F3DF7",
        "F001EE7003011010071967274F4460533530434E43156600114A3F1F0B112601114A3F143B23F7",
        "F001EE5303013010081902114A3E35541A5F03114A3F362E147D04114A3F0E4F0C6829477569F7",
        "F001EE1A030100100919746172456C5136431700114A6E3E73777F01114A6C3F060C4D02114AF7",
        "F001EE78030100100A193F0E4D790603114A3F0000004604114A3F13421C2605114A3F161B3EF7",
        "F001EE07030130100B1906114A3F080000002C56696E007461676544656C6C6179431400114AF7",
        "F001EE15030170100C193E1D09591601114A3E48022C6602114A3E1E0C651603114A3F000000F7",
        "F001EE0C030108100D192B62696100732E72657665723662431700114A3F30792D0F01114A3FF7",
        "F001EE6A030120100E196F2015023B114A3E442710031B114A3E7B581C0403114A3F354F6605F7",
        "F001EE1D030158100F18114A3D6D5A613C06114A3D4C1F4C4D4A41680000014A3F0000006BF7"
    };

    SparkStreamReader reader;
    SparkStatus status;
    for (size_t i = 0; i < chunks.size(); ++i) {
        ByteVector frame = SparkHelper::hexStringToByteVector(chunks[i]);
        const MessageProcessStatus result = processAndApply(reader, status, frame);
        check(result == (i + 1 == chunks.size() ? MSG_PROCESS_RES_COMPLETE : MSG_PROCESS_RES_INCOMPLETE),
              "the captured NEO response is reassembled");
    }
    const Preset &preset = status.currentPreset();
    check(preset.name == "CRUNCH" && preset.checksum == 0x6B &&
              preset.json.find("\"Checksum\": \"6B\"") != string::npos,
          "the NEO trailer is skipped and its actual checksum is retained in JSON");

    MemoryPresetStorage storage;
    const string serial = "AMP1";
    SparkPresetRepository repository(storage, serial);
    repository.initHWPresets();
    repository.insertHWPreset(1, preset);
    repository.initHWPresets();
    check(repository.getPreset(0, 2).checksum == 0x6B,
          "the NEO hardware checksum survives saving and reloading");
    repository.validateChecksums({0, 0x6B, 0, 0});
    check(!repository.isHWPresetMissing(2), "a matching NEO checksum keeps the cache valid");
    repository.validateChecksums({0, 0x6C, 0, 0});
    check(repository.isHWPresetMissing(2), "a changed NEO checksum invalidates the cache");

    for (bool truncated : {false, true}) {
        SparkStreamReader malformedReader;
        SparkStatus malformedStatus;
        for (size_t i = 0; i < chunks.size(); ++i) {
            ByteVector frame = SparkHelper::hexStringToByteVector(chunks[i]);
            if (i + 1 == chunks.size()) {
                if (truncated) {
                    --frame[9];
                    frame.erase(frame.end() - 2);
                } else {
                    frame[frame.size() - 7] = 0x49;
                }
            }
            const MessageProcessStatus result = processAndApply(malformedReader, malformedStatus, frame);
            if (i + 1 == chunks.size()) {
                check(result == MSG_PROCESS_RES_INVALID && malformedStatus.currentPreset().isEmpty,
                      "an invalid or truncated preset trailer is rejected rather than cached");
            }
        }
    }
}

class FakeTransport : public SparkTransport {
public:
    bool connected = true;
    int bleClientStarts = 0;
    int bleServerStarts = 0;
    int classicStarts = 0;
    int disconnects = 0;
    int scans = 0;
    int connectionStarts = 0;
    bool failWrites = false;
    bool scanRestart = false;
    bool scanning = false;
    bool found = false;
    bool requestAmpName = false;
    SparkConnectionAttempt::State connectionResult = SparkConnectionAttempt::IDLE;
    vector<ByteVector> sent;
    ByteVector classicBytes;
    size_t classicPosition = 0;

    bool isConnectionFound() const override { return found; }
    bool isAmpConnected() const override { return connected; }
    bool isAppConnected() const override { return connected; }
    bool takeAmpNameRequest() override { bool value = requestAmpName; requestAmpName = false; return value; }
    bool takeScanRestartRequest() override { bool value = scanRestart; scanRestart = false; return value; }
    bool startConnection() override { ++connectionStarts; return true; }
    SparkConnectionAttempt::State takeConnectionResult() override {
        const auto value = connectionResult;
        connectionResult = SparkConnectionAttempt::IDLE;
        return value;
    }
    bool writeToAmp(ByteVector &data, bool) override {
        if (failWrites) return false;
        sent.push_back(data);
        return true;
    }
    void initAmpClient() override { ++bleClientStarts; }
    void startScan() override { ++scans; scanning = true; }
    bool isScanning() const override { return scanning; }
    void startServer(BTMode mode) override {
        if (mode == BT_MODE_BLE) ++bleServerStarts;
        else if (mode == BT_MODE_SERIAL) ++classicStarts;
    }
    bool byteAvailable() override { return classicPosition < classicBytes.size(); }
    byte readByte() override { return classicBytes[classicPosition++]; }
    void setAmpMessageSize(int) override {}
    void notifyClients(const vector<CmdData> &messages) override {
        for (const auto &message : messages) sent.push_back(message.data);
    }
    bool hasSparkPeer() const override { return connected; }
    void disconnectSparkPeer() override {
        ++disconnects;
        connected = false;
    }
};

class FakePlatform : public SparkPlatform {
public:
    int keyboardInits = 0;
    int keyboardStarts = 0;
    int keyboardStops = 0;
    int restarts = 0;
    bool stoppedAfterInit = false;
    ByteVector writtenKeys;

    void initKeyboard(bool stopAfterInit) override {
        ++keyboardInits;
        stoppedAfterInit = stopAfterInit;
    }
    void startKeyboard() override { ++keyboardStarts; }
    void stopKeyboard() override { ++keyboardStops; }
    bool keyboardConnected() override { return true; }
    void pressKey(uint8_t key) override { writtenKeys.push_back(key); }
    void writeKey(uint8_t key) override { writtenKeys.push_back(key); }
    void releaseKey(uint8_t key) override { writtenKeys.push_back(key); }
    int readBattery(int) override { return 0; }
    void restart() override { ++restarts; }
};

class FakeInputPort : public SparkInputPort {
public:
    bool init() override { return true; }
    void push(const ByteVector &chunk) override { queue.push(chunk); }
    void disconnect() override {
        queue.clear();
        queue.push({});
    }
    Result pop(ByteVector &chunk) override {
        return queue.overflowed() ? INPUT_OVERFLOW : (queue.pop(chunk) ? RECEIVED : EMPTY);
    }
    void clear() override { queue.clear(); }
    void markOverflow() override { queue.markOverflow(); }

private:
    SparkInputQueue queue;
};

static void identifyTestAmp(SparkDataControl &app, SparkMessage &encoder) {
    ByteVector ampName = protocolFrame(0x70, 0x03, 0x11,
                                      {7, 0xA8, 'S', 'p', 'a', 'r', 'k', ' ', '4', '0'});
    app.processSparkData(ampName);
    ByteVector serial = encoder.sendSerialNumber(0x71)[0].data;
    app.processSparkData(serial);
}

static void initializeTestAmp(SparkDataControl &app, FakeTransport &transport,
                              SparkMessage &encoder, const Preset &preset) {
    identifyTestAmp(app, encoder);
    ByteVector checksums = encoder.sendHWChecksums(0x72, {0, 0, 0, 0})[0].data;
    app.processSparkData(checksums);
    const byte currentRequest = transport.sent.back()[18];
    for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, currentRequest))
        app.processSparkData(block.data);
}

static void testAmpCacheIdentity() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    JsonDocument document;
    check(!deserializeJson(document, contents.str()), "amp cache fixture parses");
    Preset preset = SparkPresetJson::decode(document, contents.str());
    SparkMessage encoder;
    for (bool nameFirst : {true, false}) {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/PresetList.txt"] = "";
        storage.files["/PresetListUUIDs.txt"] = "";
        for (int i = 1; i <= 4; ++i)
            storage.files["/HW" + std::to_string(i) + "_S999C999B999.json"] = contents.str();
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        storage.reads.clear();
        ByteVector name = protocolFrame(0x70, 0x03, 0x11,
                                        {7, 0xA8, 'S', 'p', 'a', 'r', 'k', ' ', '4', '0'});
        ByteVector serial = encoder.sendSerialNumber(0x71)[0].data;
        if (nameFirst) app.processSparkData(name);
        else app.processSparkData(serial);
        check(std::none_of(storage.reads.begin(), storage.reads.end(), [](const string &path) {
                  return path.find("/HW") == 0;
              }), "hardware cache is not read until both amp name and serial are known");
        ByteVector earlyChecksums = encoder.sendHWChecksums(
            0x72, {preset.checksum, preset.checksum, preset.checksum, preset.checksum})[0].data;
        app.processSparkData(earlyChecksums);
        check(std::none_of(storage.reads.begin(), storage.reads.end(), [](const string &path) {
                  return path.find("/LastPreset") == 0;
              }), "premature checksums cannot restore a preset before cache initialization");
        if (nameFirst) app.processSparkData(serial);
        else app.processSparkData(name);
        for (int i = 1; i <= 4; ++i) {
            const string path = "/HW" + std::to_string(i) + "_S999C999B999.json";
            check(std::count(storage.reads.begin(), storage.reads.end(), path) == 1,
                  "each hardware preset is loaded once using the amp serial");
        }
        check(std::none_of(storage.reads.begin(), storage.reads.end(), [](const string &path) {
                  return path.find("/HW") == 0 && path.find("_.json") != string::npos;
              }), "hardware cache never reads an empty serial filename");
        std::string output;
        nativeSerialOutput = &output;
        app.processSparkData(earlyChecksums);
        nativeSerialOutput = nullptr;
        check(output.find("Cached HW presets are valid.") != string::npos &&
                  output.find("invalidating cache") == string::npos,
              "checksums validate the cache for the identified amp");
        const size_t sent = transport.sent.size();
        app.processSparkData(name);
        app.processSparkData(serial);
        app.processSparkData(earlyChecksums);
        check(transport.sent.size() == sent &&
                  std::count(storage.reads.begin(), storage.reads.end(),
                             "/HW1_S999C999B999.json") == 1,
              "duplicate identity and checksum responses do not reload or restore again");

        storage.reads.clear();
        app.resetStatus();
        check(app.status().ampSerialNumber().empty(), "reconnection clears the previous amp serial");
        app.processSparkData(name);
        check(std::none_of(storage.reads.begin(), storage.reads.end(), [](const string &path) {
                  return path.find("/HW") == 0;
              }), "reconnection cannot read the previous amp cache before identifying the new amp");
        ByteVector otherSerial = protocolFrame(0x73, 0x03, 0x23,
                                               {0xA5, 'A', 'M', 'P', '2', 0xF7});
        app.processSparkData(otherSerial);
        check(std::count(storage.reads.begin(), storage.reads.end(), "/HW1_AMP2.json") == 1 &&
                  std::count(storage.reads.begin(), storage.reads.end(),
                             "/HW1_S999C999B999.json") == 0,
              "a different amp loads only its own hardware cache");
    }
    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/PresetList.txt"] = "";
        storage.files["/PresetListUUIDs.txt"] = "";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, 0x20))
            app.processSparkData(block.data);
        nativeMillis = 3001;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(),
                         encoder.getCurrentPreset(0xEE, 1)[0].data) == 0,
              "background hardware reads wait until the amp cache is validated");
        nativeMillis = SparkPresetPoller::RESPONSE_TIMEOUT_MS;
        app.checkForUpdates();
        check(!transport.sent.empty() &&
                  transport.sent.back() == encoder.getSerialNumber(transport.sent.back()[18])[0].data,
              "a missing serial number is retried without blocking the main loop");
        check(app.getFirmwareVersion(), "other commands remain available while identity is missing");
        check(app.switchPreset(2, true), "manual hardware selection remains available before identification");
        const byte switchRequest = transport.sent.back()[18];
        ByteVector ack = protocolFrame(switchRequest, 0x04, 0x38, {});
        app.processSparkData(ack);
        check(!storage.exists("/LastPreset_.txt"), "an unconfirmed amp identity is not used for persistence");
        preset.presetNumber = 0;
        for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, 0xEE))
            app.processSparkData(block.data);
        check(!storage.exists("/HW1_.json"), "hardware responses are not stored under an empty serial");
        identifyTestAmp(app, encoder);
        nativeMillis += SparkPresetPoller::RESPONSE_TIMEOUT_MS;
        app.checkForUpdates();
        check(!transport.sent.empty() &&
                  transport.sent.back() == encoder.getHwChecksums(transport.sent.back()[18])[0].data,
              "missing hardware checksums are retried without blocking the main loop");
    }
    nativeMillis = 0;
}

static void testBackgroundHardwareReads() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    JsonDocument document;
    check(!deserializeJson(document, contents.str()), "background polling preset fixture parses");
    Preset preset = SparkPresetJson::decode(document, contents.str());
    SparkMessage encoder;
    const ByteVector firstRequest = encoder.getCurrentPreset(0xEE, 1)[0].data;
    const ByteVector secondRequest = encoder.getCurrentPreset(0xEE, 2)[0].data;

    for (bool foregroundBusy : {false, true}) {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/one.json"] = contents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        initializeTestAmp(app, transport, encoder, preset);

        vector<CmdData> outgoingPreset;
        byte sequence = 0;
        if (foregroundBusy) {
            check(app.changePreset(preset), "foreground preset change starts before background polling");
            sequence = transport.sent.back()[18];
            outgoingPreset = encoder.changePreset(preset, DIR_TO_SPARK, sequence);
        }
        nativeMillis = 3001;
        app.checkForUpdates();
        if (foregroundBusy) {
            check(std::count(transport.sent.begin(), transport.sent.end(), firstRequest) == 0,
                  "hardware requests are not queued behind an ongoing preset change");
            for (size_t block = 1; block < outgoingPreset.size(); ++block) {
                ByteVector ack = protocolFrame(sequence, 0x05, 0x01, {});
                app.processSparkData(ack);
            }
            ByteVector ack = protocolFrame(sequence, 0x04, 0x01, {});
            app.processSparkData(ack);
            nativeMillis = 3002;
            app.checkForUpdates();
        }
        check(std::count(transport.sent.begin(), transport.sent.end(), firstRequest) == 1,
              "the first missing hardware preset is sent once");

        nativeMillis = 4001;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), secondRequest) == 0,
              "the next hardware request waits for the first response");
        const size_t sentBeforeForeground = transport.sent.size();
        check(app.getFirmwareVersion() && transport.sent.size() == sentBeforeForeground + 1 &&
                  nativeMillis == 4001,
              "normal commands continue immediately while a hardware response is pending");
        const size_t sentBeforeCurrent = transport.sent.size();
        check(app.getCurrentPresetFromSpark() && transport.sent.size() == sentBeforeCurrent,
              "a foreground preset query waits for the background preset response");

        preset.presetNumber = 0;
        vector<CmdData> response = encoder.changePreset(preset, DIR_FROM_SPARK, 0xEE);
        ByteVector info = protocolFrame(0x20, 0x03, 0x1A, {0x91, 0, 5, 0xC2});
        ByteVector ack = protocolFrame(0x66, 0x05, 0x01, {});
        response.back().data.insert(response.back().data.end(), info.begin(), info.end());
        response.back().data.insert(response.back().data.end(), ack.begin(), ack.end());
        std::string serialOutput;
        nativeSerialOutput = &serialOutput;
        for (CmdData &block : response) {
            app.processSparkData(block.data);
        }
        nativeSerialOutput = nullptr;
        check(serialOutput.find("\"Entry 1 preset number\": 5") != string::npos,
              "coalesced preset-information messages are still logged during a hardware read");
        app.checkForUpdates();
        check(storage.exists("/HW1_S999C999B999.json"), "the received hardware preset is saved using an absolute path");
        check(transport.sent.size() == sentBeforeCurrent + 1,
              "the deferred foreground preset query is sent as soon as the background read finishes");
        const byte foregroundNumber = transport.sent.back()[18];
        check(transport.sent.back() == encoder.getCurrentPreset(foregroundNumber, -1)[0].data,
              "the deferred request asks for the current preset");
        preset.presetNumber = 127;
        for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, foregroundNumber)) {
            app.processSparkData(block.data);
        }
        nativeMillis = 5000;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), secondRequest) == 0,
              "the next request waits for the complete cooldown");
        nativeMillis = 5001;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), secondRequest) == 1,
              "the next missing hardware preset is requested after the cooldown");
    }
    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/one.json"] = contents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        initializeTestAmp(app, transport, encoder, preset);
        check(app.getCurrentPresetFromSpark(), "foreground current preset request starts");
        const byte foregroundNumber = transport.sent.back()[18];
        nativeMillis = 3001;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), firstRequest) == 0,
              "background polling waits for an outstanding current preset response");
        for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, foregroundNumber)) {
            app.processSparkData(block.data);
        }
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), firstRequest) == 1,
              "background polling resumes when the current preset response arrives");
        const size_t beforeSwitch = transport.sent.size();
        check(app.changeHWPreset(2) && transport.sent.size() == beforeSwitch + 1,
              "a user hardware preset change is sent immediately during a background read");
        const byte switchNumber = transport.sent.back()[18];
        preset.presetNumber = 0;
        vector<CmdData> background = encoder.changePreset(preset, DIR_FROM_SPARK, 0xEE);
        ByteVector backgroundWire;
        for (const CmdData &block : background) {
            backgroundWire.insert(backgroundWire.end(), block.data.begin() + 16, block.data.end());
        }
        ByteVector switchAck = protocolFrame(switchNumber, 0x04, 0x38, {});
        auto firstEnd = std::find(backgroundWire.begin(), backgroundWire.end(), 0xF7);
        check(firstEnd != backgroundWire.end(), "background response has a first complete chunk");
        ByteVector firstBlock(backgroundWire.begin(), firstEnd + 1);
        ByteVector remaining(firstEnd + 1, backgroundWire.end());
        firstBlock.insert(firstBlock.end(), switchAck.begin(), switchAck.end());
        app.processSparkData(firstBlock);
        check(transport.sent.size() == beforeSwitch + 1,
              "the switch acknowledgment does not start a competing current-preset read");
        app.processSparkData(remaining);
        app.checkForUpdates();
        check(transport.sent.size() == beforeSwitch + 2,
              "the switch's current-preset read starts after the background response");
    }
    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/one.json"] = contents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        initializeTestAmp(app, transport, encoder, preset);
        nativeMillis = 3001;
        app.checkForUpdates();
        vector<CmdData> partial = encoder.changePreset(preset, DIR_FROM_SPARK, 0xEE);
        ByteVector first(partial.front().data.begin() + 16, partial.front().data.end());
        auto end = std::find(first.begin(), first.end(), 0xF7);
        check(end != first.end(), "timed-out response has a first preset chunk");
        first.erase(end + 1, first.end());
        app.processSparkData(first);
        nativeMillis = 8001;
        app.checkForUpdates();
        nativeMillis = 9001;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), secondRequest) == 1,
              "the next background read follows a timed-out incomplete response");
        preset.presetNumber = 1;
        for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, 0xEE)) {
            app.processSparkData(block.data);
        }
        check(storage.exists("/HW2_S999C999B999.json"),
              "a timed-out partial response cannot corrupt the next preset response");
    }
    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/one.json"] = contents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        preset.presetNumber = 0;
        initializeTestAmp(app, transport, encoder, preset);
        check(app.getCurrentPresetFromSpark(), "current preset request starts before timeout test");
        const byte foregroundNumber = transport.sent.back()[18];
        vector<CmdData> partial = encoder.changePreset(preset, DIR_FROM_SPARK, foregroundNumber);
        ByteVector first(partial.front().data.begin() + 16, partial.front().data.end());
        auto end = std::find(first.begin(), first.end(), 0xF7);
        check(end != first.end(), "foreground timeout fixture has a first preset chunk");
        first.erase(end + 1, first.end());
        app.processSparkData(first);
        nativeMillis = SparkPresetPoller::RESPONSE_TIMEOUT_MS;
        app.checkForUpdates();
        check(std::count(transport.sent.begin(), transport.sent.end(), firstRequest) == 1,
              "background reads resume after a foreground preset timeout");
        for (CmdData &block : encoder.changePreset(preset, DIR_FROM_SPARK, 0xEE)) {
            app.processSparkData(block.data);
        }
        check(storage.exists("/HW1_S999C999B999.json"),
              "a timed-out foreground fragment cannot corrupt the background response");
    }
    nativeMillis = 0;
}

static void testStartupPresetSelection() {
    std::ifstream oldInput("data/DookieSoundGreenDay.json");
    std::ifstream newInput("data/AcDc.json");
    std::ostringstream oldContents;
    std::ostringstream newContents;
    oldContents << oldInput.rdbuf();
    newContents << newInput.rdbuf();
    JsonDocument oldDocument;
    JsonDocument newDocument;
    check(!deserializeJson(oldDocument, oldContents.str()) &&
              !deserializeJson(newDocument, newContents.str()),
          "startup preset fixtures parse");
    Preset oldPreset = SparkPresetJson::decode(oldDocument, oldContents.str());
    Preset newPreset = SparkPresetJson::decode(newDocument, newContents.str());
    check(!oldPreset.isEmpty && !newPreset.isEmpty && oldPreset.name != newPreset.name,
          "startup fixtures contain distinct valid presets");
    SparkMessage encoder;

    for (bool responseBeforeAck : {true, false}) {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/one.json"] = newContents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json " + newPreset.uuid + "\n";
        storage.files["/HW2_S999C999B999.json"] = newContents.str();
        storage.files["/LastPreset_S999C999B999.txt"] = "0 2";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        identifyTestAmp(app, encoder);
        check(app.getCurrentPresetFromSpark(), "startup current-preset query starts");
        const byte oldRequest = transport.sent.back()[18];
        ByteVector checksum = encoder.sendHWChecksums(0x71, {0, newPreset.checksum, 0, 0})[0].data;
        app.processSparkData(checksum);
        const byte selectionRequest = transport.sent.back()[18];
        check(selectionRequest != oldRequest && app.presetControl().pendingPresetNum() == 2,
              "checksum response starts restoring the saved hardware preset");
        const auto deliverOld = [&]() {
            for (CmdData &block : encoder.changePreset(oldPreset, DIR_FROM_SPARK, oldRequest))
                app.processSparkData(block.data);
        };
        if (responseBeforeAck) {
            deliverOld();
            app.checkForUpdates();
            check(app.presetControl().pendingBank() == 0 &&
                      app.presetControl().pendingPresetNum() == 2,
                  "an older current response does not cancel the pending restore");
        }
        ByteVector ack = protocolFrame(selectionRequest, 0x04, 0x38, {});
        app.processSparkData(ack);
        if (!responseBeforeAck) deliverOld();
        app.checkForUpdates();
        check(app.presetControl().activeBank() == 0 && app.presetControl().activePresetNum() == 2 &&
                  app.presetControl().activePreset().name == newPreset.name &&
                  storage.files["/LastPreset_S999C999B999.txt"] == "0 2",
              "restoration retains the selected hardware name and location in either response order");
    }

    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/PresetList.txt"] = "";
        storage.files["/PresetListUUIDs.txt"] = "";
        storage.files["/LastPreset_S999C999B999.txt"] = "0 2";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        identifyTestAmp(app, encoder);
        check(app.getCurrentPresetFromSpark(), "uncached restore starts with a current-preset query");
        const byte oldRequest = transport.sent.back()[18];
        ByteVector checksum = encoder.sendHWChecksums(0x71, {0, 0, 0, 0})[0].data;
        app.processSparkData(checksum);
        const byte selectionRequest = transport.sent.back()[18];
        ByteVector ack = protocolFrame(selectionRequest, 0x04, 0x38, {});
        app.processSparkData(ack);
        check(app.presetControl().activePresetNum() == 2 && app.presetControl().activePreset().isEmpty,
              "an uncached restore keeps its confirmed location while requesting the preset");
        for (CmdData &block : encoder.changePreset(oldPreset, DIR_FROM_SPARK, oldRequest))
            app.processSparkData(block.data);
        const size_t sentBeforeFreshRequest = transport.sent.size();
        app.checkForUpdates();
        check(transport.sent.size() > sentBeforeFreshRequest &&
                  transport.sent.back() == encoder.getCurrentPreset(transport.sent.back()[18], -1)[0].data,
              "a fresh current-preset query follows the stale response");
        const byte freshRequest = transport.sent.back()[18];
        for (CmdData &block : encoder.changePreset(newPreset, DIR_FROM_SPARK, freshRequest))
            app.processSparkData(block.data);
        app.checkForUpdates();
        check(app.presetControl().activePresetNum() == 2 &&
                  app.presetControl().activePreset().name == newPreset.name &&
                  storage.files["/LastPreset_S999C999B999.txt"] == "0 2",
              "a fresh response fills the uncached restored preset without changing its location");
    }

    for (bool responseBeforeAck : {true, false}) {
        MemoryPresetStorage storage;
        storage.files["/one.json"] = newContents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json " + newPreset.uuid + "\n";
        storage.files["/HW2_S999C999B999.json"] = oldContents.str();
        storage.files["/LastPreset_S999C999B999.txt"] = "1 1";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        identifyTestAmp(app, encoder);
        check(app.getCurrentPresetFromSpark(), "custom restore starts with a current-preset query");
        const byte oldRequest = transport.sent.back()[18];
        ByteVector checksum = encoder.sendHWChecksums(0x71, {0, oldPreset.checksum, 0, 0})[0].data;
        app.processSparkData(checksum);
        const byte customRequest = transport.sent.back()[18];
        const auto deliverOld = [&]() {
            for (CmdData &block : encoder.changePreset(oldPreset, DIR_FROM_SPARK, oldRequest))
                app.processSparkData(block.data);
        };
        if (responseBeforeAck) {
            deliverOld();
            app.checkForUpdates();
        }
        check(app.presetControl().pendingBank() == 1 && app.presetControl().pendingPresetNum() == 1,
              "an older response preserves a pending custom restore");
        const vector<CmdData> blocks = encoder.changePreset(newPreset, DIR_TO_SPARK, customRequest);
        for (size_t i = 1; i < blocks.size(); ++i) {
            ByteVector ack = protocolFrame(customRequest, 0x05, 0x01, {});
            app.processSparkData(ack);
        }
        ByteVector customAck = protocolFrame(customRequest, 0x04, 0x01, {});
        app.processSparkData(customAck);
        const byte activateRequest = transport.sent.back()[18];
        ByteVector activateAck = protocolFrame(activateRequest, 0x04, 0x38, {});
        app.processSparkData(activateAck);
        if (!responseBeforeAck) deliverOld();
        app.checkForUpdates();
        check(app.presetControl().activeBank() == 1 && app.presetControl().activePresetNum() == 1 &&
                  app.presetControl().activePreset().name == newPreset.name &&
                  storage.files["/LastPreset_S999C999B999.txt"] == "1 1",
              "custom restoration confirms and persists the requested preset");
        newPreset.presetNumber = 0;
        for (CmdData &block : encoder.changePreset(newPreset, DIR_FROM_SPARK, 0xEE))
            app.processSparkData(block.data);
        app.checkForUpdates();
        check(app.presetControl().activeBank() == 1 && app.presetControl().activePresetNum() == 1 &&
                  app.presetControl().activePreset().name == newPreset.name,
              "a hardware cache entry sharing a UUID cannot relabel a custom preset");
        ByteVector hardwareChange = protocolFrame(0x72, 0x03, 0x38, {0, 1});
        app.processSparkData(hardwareChange);
        app.checkForUpdates();
        check(app.presetControl().activeBank() == 0 && app.presetControl().activePresetNum() == 2 &&
                  app.presetControl().activePreset().name == oldPreset.name &&
                  app.presetControl().pendingPreset().name == oldPreset.name,
              "an amp-side hardware selection reads the hardware cache after a custom preset");
        app.resetStatus();
        check(app.presetControl().activePreset().isEmpty && app.presetControl().pendingPreset().isEmpty &&
                  app.presetControl().activePresetNum() == 0,
              "reconnect clears the previous amp's preset and location");
    }
    {
        MemoryPresetStorage storage;
        storage.files["/one.json"] = newContents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json " + newPreset.uuid + "\n";
        storage.files["/HW6_S999C999B999.json"] = oldContents.str();
        storage.files["/LastPreset_S999C999B999.txt"] = "0 6";
        SparkStatus status;
        SparkStreamReader reader;
        ByteVector serial = encoder.sendSerialNumber(0x71)[0].data;
        processAndApply(reader, status, serial);
        SparkPresetControl presets(status, storage);
        presets.init(SPARK_MODE_APP);
        presets.setAmpParameters(AMP_NAME_SPARK_2);
        int slot = 0;
        check(presets.readLastPresetFromFile(slot) && slot == 2 && presets.pendingHWBank() == 1 &&
                  presets.activeHWBank() == 0,
              "Spark 2 restoration sets the pending hardware bank without changing the active bank");
        check(presets.switchPreset(slot, true, SPARK_MODE_APP).presetNumber == 6,
              "Spark 2 restoration requests the absolute hardware slot");
        presets.beginPresetChange(false);
        check(!presets.updateFromSparkResponseACK() && presets.activeHWBank() == 1 &&
                  presets.activePreset().name == oldPreset.name && presets.writeCurrentPresetToFile() &&
                  storage.files["/LastPreset_S999C999B999.txt"] == "0 6",
              "Spark 2 hardware selection uses and persists the second hardware bank");
        presets.increaseBank(SPARK_MODE_APP);
        check(presets.switchPreset(1, false, SPARK_MODE_APP).type ==
                  SparkPresetControl::Action::CHANGE_CUSTOM,
              "a custom preset can follow the second hardware bank");
        presets.beginPresetChange(true);
        presets.updateFromSparkResponseACK();
        check(presets.writeCurrentPresetToFile() && storage.files["/LastPreset_S999C999B999.txt"] == "1 1",
              "custom preset persistence does not include the previous hardware bank offset");
        storage.files["/LastPreset_S999C999B999.txt"] = "1 6";
        check(!presets.readLastPresetFromFile(slot), "invalid custom restore slots are rejected");
    }
    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/one.json"] = newContents.str();
        storage.files["/PresetList.txt"] = "one.json\n";
        storage.files["/PresetListUUIDs.txt"] = "one.json " + newPreset.uuid + "\n";
        storage.files["/HW2_S999C999B999.json"] = oldContents.str();
        storage.files["/HW3_S999C999B999.json"] = newContents.str();
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        identifyTestAmp(app, encoder);
        check(app.switchPreset(2, true), "first hardware selection starts");
        const byte first = transport.sent.back()[18];
        check(app.switchPreset(3, true), "second hardware selection starts without waiting");
        const byte second = transport.sent.back()[18];
        ByteVector firstAck = protocolFrame(first, 0x04, 0x38, {});
        app.processSparkData(firstAck);
        check(app.presetControl().activePresetNum() == 0 && !storage.exists("/LastPreset_S999C999B999.txt"),
              "an older acknowledgment cannot confirm or persist a newer selection");
        app.changeBank(true);
        ByteVector secondAck = protocolFrame(second, 0x04, 0x38, {});
        app.processSparkData(secondAck);
        check(app.presetControl().activeBank() == 0 && app.presetControl().activePresetNum() == 3 &&
                  app.presetControl().activePreset().name == newPreset.name &&
                  app.presetControl().pendingBank() == 1 &&
                  storage.files["/LastPreset_S999C999B999.txt"] == "0 3",
              "an acknowledgment confirms the commanded preset while preserving a later bank preview");
    }
    {
        MemoryPresetStorage storage;
        storage.files["/PresetList.txt"] = "";
        storage.files["/PresetListUUIDs.txt"] = "";
        storage.files["/HW2_S999C999B999.json"] = newContents.str();
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        identifyTestAmp(app, encoder);
        check(app.switchPreset(2, true), "hardware selection starts before a current query");
        const byte selectionRequest = transport.sent.back()[18];
        check(app.getCurrentPresetFromSpark(), "current query can start while selection awaits acknowledgment");
        const byte oldRequest = transport.sent.back()[18];
        ByteVector ack = protocolFrame(selectionRequest, 0x04, 0x38, {});
        app.processSparkData(ack);
        for (CmdData &block : encoder.changePreset(oldPreset, DIR_FROM_SPARK, oldRequest))
            app.processSparkData(block.data);
        app.checkForUpdates();
        check(app.presetControl().activePresetNum() == 2 &&
                  app.presetControl().activePreset().name == newPreset.name,
              "a query started before selection confirmation cannot overwrite the confirmed preset");
    }
    {
        nativeMillis = 0;
        MemoryPresetStorage storage;
        storage.files["/PresetList.txt"] = "";
        storage.files["/PresetListUUIDs.txt"] = "";
        storage.files["/HW2_S999C999B999.json"] = newContents.str();
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        app.init(SPARK_MODE_APP);
        identifyTestAmp(app, encoder);
        check(app.getCurrentPresetFromSpark(), "current-preset query starts before timing out");
        const byte timedOut = transport.sent.back()[18];
        nativeMillis = SparkPresetPoller::RESPONSE_TIMEOUT_MS;
        app.checkForUpdates();
        check(app.switchPreset(2, true), "selection remains responsive after a query timeout");
        const byte selectionRequest = transport.sent.back()[18];
        ByteVector ack = protocolFrame(selectionRequest, 0x04, 0x38, {});
        app.processSparkData(ack);
        for (CmdData &block : encoder.changePreset(oldPreset, DIR_FROM_SPARK, timedOut))
            app.processSparkData(block.data);
        app.checkForUpdates();
        check(app.presetControl().activePresetNum() == 2 &&
                  app.presetControl().activePreset().name == newPreset.name,
              "a timed-out current-preset response cannot overwrite a later selection");
    }
    nativeMillis = 0;
}

#if defined(ENABLE_BATTERY_STATUS_INDICATOR) && BATTERY_TYPE == BATTERY_TYPE_AMP
static void testBatteryMonitor() {
    SparkBatteryMonitor battery;
    FakePlatform platform;
    SparkStatus status;
    check(battery.shouldPollAmp(1) && !battery.shouldPollAmp(60001) &&
              battery.shouldPollAmp(60002),
          "amp battery polling preserves the strict interval");
    battery.reset();
    check(battery.shouldPollAmp(100), "battery polling resumes immediately after reset");
    status.ampBatteryLevel() = static_cast<int>(BATTERY_MIN_LEVEL);
    battery.update(platform, status);
    check(battery.level() == BATTERY_LEVEL_0, "low amp battery is displayed as empty");
    status.ampBatteryLevel() = static_cast<int>(BATTERY_MAX_LEVEL);
    battery.update(platform, status);
    check(battery.level() == BATTERY_LEVEL_3, "high amp battery is displayed as full");
    status.ampBatteryChargingStatus() = BATTERY_CHARGING_STATUS_CHARGING;
    battery.update(platform, status);
    check(battery.level() == BATTERY_LEVEL_CHARGING, "charging overrides battery level");
}
#endif

static void testApplicationWithFakePlatform() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    MemoryPresetStorage storage;
    storage.files["/one.json"] = contents.str();
    storage.files["/PresetList.txt"] = "one.json\n";
    storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
    {
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, storage);
        check(app.init(SPARK_MODE_APP) == SPARK_MODE_APP &&
                  transport.bleClientStarts == 1 && platform.keyboardInits == 1 &&
                  platform.stoppedAfterInit && transport.bleServerStarts == 0 &&
                  transport.classicStarts == 0,
              "APP startup initializes the BLE client and independent keyboard only");
        string monitorOutput;
        nativeSerialOutput = &monitorOutput;
        ByteVector presetInfo = protocolFrame(7, 0x03, 0x1A, {0x92, 0, 5, 0xC3, 0, 1, 0xC2});
        app.processSparkData(presetInfo);
        nativeSerialOutput = nullptr;
        check(monitorOutput.find("Message processed:\n{\"Entry 1 current preset\": 0, "
                                 "\"Entry 1 preset number\": 5, \"Entry 1 content changed\": true, "
                                 "\"Entry 2 current preset\": 0, \"Entry 2 preset number\": 1, "
                                 "\"Entry 2 content changed\": false}\n") != string::npos &&
                  transport.sent.empty() && transport.connected,
              "APP mode logs the decoded 03 1a message without sending a response");
        monitorOutput.clear();
        nativeSerialOutput = &monitorOutput;
        presetInfo = protocolFrame(8, 0x03, 0x1A, {0x92, 0, 5, 0xC3, 0, 1});
        app.processSparkData(presetInfo);
        nativeSerialOutput = nullptr;
        check(monitorOutput.find("Invalid Spark message frame\n") != string::npos &&
                  monitorOutput.find("Message processed:") == string::npos && transport.sent.empty(),
              "malformed 03 1a messages are reported without logging decoded data");
        check(app.getCurrentPresetNum() && !transport.sent.empty(),
              "the real application sends commands through the injected transport");
        const size_t sentBeforeFailure = transport.sent.size();
        transport.failWrites = true;
        check(!app.getCurrentPresetNum() && transport.connected && transport.disconnects == 0 &&
                  transport.sent.size() == sentBeforeFailure,
              "a failed command is reported without disconnecting the amp");
        transport.failWrites = false;
        check(app.getCurrentPresetNum() && transport.sent.size() == sentBeforeFailure + 1,
              "a later command can be sent after a write failure");
        JsonDocument presetDocument;
        check(!deserializeJson(presetDocument, contents.str()), "preset fixture parses");
        const Preset preset = SparkPresetJson::decode(presetDocument, contents.str());
        SparkMessage encoder;
        check(encoder.changePreset(preset, DIR_TO_SPARK, 1).size() > 1,
              "the preset fixture produces multiple command blocks");
        check(app.changePreset(preset), "a multi-block preset command starts");
        const ByteVector &firstBlock = transport.sent.back();
        check(firstBlock.size() > 18 && firstBlock[16] == 0xF0,
              "the preset command contains a sequence number");
        const byte presetSequence = firstBlock[18];
        const size_t sentBeforeAck = transport.sent.size();
        check(app.getSerialNumber() && transport.sent.size() == sentBeforeAck,
              "later commands wait for the preset acknowledgment");
        transport.failWrites = true;
        ByteVector intermediateAck = protocolFrame(presetSequence, 0x05, 0x01, {});
        app.processSparkData(intermediateAck);
        check(transport.connected && transport.disconnects == 0 &&
                  transport.sent.size() == sentBeforeAck,
              "a failed later preset block does not disconnect");
        transport.failWrites = false;
        ByteVector lateAck = protocolFrame(presetSequence, 0x04, 0x01, {});
        app.processSparkData(lateAck);
        check(transport.sent.size() == sentBeforeAck && app.getFirmwareVersion() &&
                  transport.sent.size() == sentBeforeAck + 1,
              "late acknowledgments cannot resume discarded commands, and new commands work");
        check(app.changePreset(preset), "another multi-block preset command starts");
        const byte successfulSequence = transport.sent.back()[18];
        const vector<CmdData> presetBlocks = encoder.changePreset(preset, DIR_TO_SPARK, successfulSequence);
        const size_t firstPresetBlock = transport.sent.size() - 1;
        check(app.getSerialNumber(), "a request can be queued behind a preset change");
        for (size_t block = 1; block < presetBlocks.size(); ++block) {
            ByteVector ack = protocolFrame(successfulSequence, 0x05, 0x01, {});
            app.processSparkData(ack);
            check(transport.sent.size() == firstPresetBlock + block + 1 &&
                      transport.sent.back() == presetBlocks[block].data,
                  "intermediate acknowledgments send preset blocks in order");
        }
        ByteVector finalAck = protocolFrame(successfulSequence, 0x04, 0x01, {});
        app.processSparkData(finalAck);
        const vector<CmdData> queuedSerial = encoder.getSerialNumber(successfulSequence + 1);
        const vector<CmdData> presetFollowup = encoder.changeHardwarePreset(successfulSequence + 2, 128);
        check(transport.sent.size() == firstPresetBlock + presetBlocks.size() + 2 &&
                  transport.sent[firstPresetBlock + presetBlocks.size()] == queuedSerial[0].data &&
                  transport.sent.back() == presetFollowup[0].data,
              "final preset ACK preserves queued-request and preset-followup order");
        transport.connected = false;
        const int bank = app.presetControl().pendingBank();
        app.changeBank(true);
        check(app.presetControl().pendingBank() == bank,
              "application rejects preset navigation while disconnected");
        transport.connected = true;
        ByteVector tuner = protocolFrame(3, 0x03, 0x64, {2, 0xCA, 0x3F, 0, 0, 0});
        app.processSparkData(tuner);
        check(std::fabs(app.status().noteOffset() - 0.5f) < 0.0001f,
              "the real application applies an incoming protocol event");
        app.switchSubMode(SUB_MODE_LOOPER);
        const string firstKeyboard = app.currentKeyboard().mappingName;
        app.nextKeyboard();
        const string secondKeyboard = app.currentKeyboard().mappingName;
        app.nextKeyboard();
        check(firstKeyboard != secondKeyboard && app.currentKeyboard().mappingName == firstKeyboard,
              "keyboard selection cycles through the available mappings");
        keyboardKeyDefinition key = {1, 'a', 0x81, 1, "a"};
        app.sendButtonPressAsKeyboard(key);
        check(platform.keyboardStarts == 1 &&
                  platform.writtenKeys == (ByteVector{0x81, 'a', 'a', 0x81}) &&
                  app.lastKeyboardButtonPressed() == 1,
              "looper keyboard actions are routed through the platform");
        const SparkButtonEvent keyEvent = SparkButtonMapping::buttonAction(
            SparkButtonMapping::KEYBOARD, BUTTON_PRESET1_GPIO, false);
        app.handleButtonEvent(keyEvent);
        check(app.lastKeyboardButtonPressed() == 1 && platform.writtenKeys.size() > 4,
              "translated button actions drive the application keyboard");
        const SparkButtonEvent configEvent = SparkButtonMapping::buttonAction(
            SparkButtonMapping::LOOPER_CONFIG, BUTTON_PRESET2_GPIO, false);
        const byte previousCount = app.looperControl().looperSetting().count;
        app.handleButtonEvent(configEvent);
        check(app.looperControl().looperSetting().count != previousCount,
              "translated looper configuration actions update application state");
        incoming.markOverflow();
        app.checkForUpdates();
        check(transport.disconnects == 1, "input overflow disconnects through the transport");
    }

    for (BTMode mode : {BT_MODE_BLE, BT_MODE_SERIAL}) {
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        storage.files["/config/BTMode.config"] = std::to_string(mode);
        SparkDataControl app(transport, platform, incoming, storage);
        check(app.init(SPARK_MODE_AMP) == SPARK_MODE_AMP &&
                  transport.bleServerStarts == (mode == BT_MODE_BLE ? 1 : 0) &&
                  transport.classicStarts == (mode == BT_MODE_SERIAL ? 1 : 0) &&
                  transport.bleClientStarts == 0 && platform.keyboardInits == 0,
              "AMP startup activates only the selected server transport");
        SparkMessage message;
        ByteVector request = message.getSerialNumber(8)[0].data;
        app.processSparkData(request);
        check(!transport.sent.empty(), "AMP requests are answered through the transport");
        if (mode == BT_MODE_SERIAL) {
            transport.sent.clear();
            transport.classicBytes = request;
            app.checkForUpdates();
            const ByteVector expected = message.sendSerialNumber(8)[0].data;
            check(std::find(transport.sent.begin(), transport.sent.end(), expected) != transport.sent.end(),
                  "Classic bytes are assembled and answered by the application");
        }
        app.toggleBTMode();
        check(platform.restarts == 1 &&
                  storage.files["/config/BTMode.config"] ==
                      std::to_string(mode == BT_MODE_BLE ? BT_MODE_SERIAL : BT_MODE_BLE),
              "switching AMP transport persists the selection and requests restart");
    }

    {
        MemoryPresetStorage settings;
        settings.files["/one.json"] = contents.str();
        settings.files["/PresetList.txt"] = "one.json\n";
        settings.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        settings.files["/config/SparkMode.config"] = "invalid";
        settings.files["/config/BTMode.config"] = "invalid";
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, settings);
        check(app.init(SPARK_MODE_AMP) == SPARK_MODE_AMP && transport.bleServerStarts == 1,
              "invalid saved modes retain boot operation mode and default to BLE");
        settings.failWritePath = "/config/BTMode.config";
        settings.failures = 1;
        app.toggleBTMode();
        check(platform.restarts == 0 && app.currentBTMode() == BT_MODE_BLE,
              "failed Bluetooth-mode persistence cancels the restart");
    }
    {
        MemoryPresetStorage settings;
        settings.files["/one.json"] = contents.str();
        settings.files["/PresetList.txt"] = "one.json\n";
        settings.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        settings.files["/config/SparkMode.config"] = std::to_string(SPARK_MODE_KEYBOARD);
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        SparkDataControl app(transport, platform, incoming, settings);
        check(app.init(SPARK_MODE_APP) == SPARK_MODE_KEYBOARD &&
                  platform.keyboardInits == 1 && !platform.stoppedAfterInit &&
                  transport.bleClientStarts == 0 && transport.bleServerStarts == 0 &&
                  transport.classicStarts == 0,
              "saved keyboard mode starts only the independent keyboard");
    }
    {
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        MemoryPresetStorage settings;
        settings.files["/one.json"] = contents.str();
        settings.files["/PresetList.txt"] = "one.json\n";
        settings.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        SparkDataControl app(transport, platform, incoming, settings);
        app.init(SPARK_MODE_APP);
        transport.connected = false;
        transport.scanRestart = true;
        check(!app.checkBLEConnection() && transport.scans == 1,
              "a stopped scan is restarted after a reconnect request");
        transport.found = true;
        check(!app.checkBLEConnection() && transport.connectionStarts == 1,
              "discovered amps start a connection attempt");
        transport.connected = true;
        transport.requestAmpName = true;
        check(app.checkBLEConnection() && !transport.sent.empty(),
              "a connected amp name request sends a command");
        JsonDocument presetDocument;
        check(!deserializeJson(presetDocument, contents.str()), "preset fixture parses");
        const Preset preset = SparkPresetJson::decode(presetDocument, contents.str());
        nativeMillis = 100;
        check(app.changePreset(preset), "preset command starts before timeout");
        nativeMillis = 10100;
        app.checkForUpdates();
        check(transport.disconnects == 1, "an acknowledgment timeout still disconnects");
        nativeMillis = 0;
    }
    {
        FakeTransport transport;
        FakePlatform platform;
        FakeInputPort incoming;
        MemoryPresetStorage settings;
        settings.files["/one.json"] = contents.str();
        settings.files["/PresetList.txt"] = "one.json\n";
        settings.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
        SparkDataControl app(transport, platform, incoming, settings);
        app.init(SPARK_MODE_APP);
        SparkMessage message;
        ByteVector serial = message.sendSerialNumber(13)[0].data;
        app.processSparkData(serial);
        check(!transport.sent.empty() && transport.sent.back() == message.getAmpName(1)[0].data,
              "a serial response requests the amp name");
        ByteVector ampName = protocolFrame(14, 0x03, 0x11,
                                          {7, 0xA7, 'S', 'p', 'a', 'r', 'k', ' ', '2'});
        app.processSparkData(ampName);
        check(app.presetControl().numberOfHWBanks() == 2 &&
                  transport.sent.back() == message.getHWChecksumsExtended(2)[0].data,
              "a Spark 2 name configures preset banks and requests extended checksums");
        ByteVector looperStatus = protocolFrame(15, 0x03, 0x78, {120, 4, 4, 3, 0xC2, 0xC2});
        app.processSparkData(looperStatus);
        check(app.looperControl().loopCount() == 3 && app.looperControl().isRecAvailable(),
              "looper status responses update the owned looper state");
    }
}

static void testPresetControlActions() {
    MemoryPresetStorage storage;
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    storage.files["/one.json"] = contents.str();
    storage.files["/PresetList.txt"] = "one.json\n";
    storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
    SparkStatus status;
    SparkPresetControl control(status, storage);
    control.init(SPARK_MODE_APP);
    SparkPresetControl::Action action = control.switchPreset(2, false, SPARK_MODE_APP);
    check(action.type == SparkPresetControl::Action::CHANGE_HARDWARE && action.presetNumber == 2,
          "preset control returns a hardware selection intent");
    check(control.increasePresetLooper(SPARK_MODE_APP, SUB_MODE_LOOPER, false).type ==
              SparkPresetControl::Action::NONE,
          "looper preset selection is rejected while disconnected");
    check(control.updateFromSparkResponseHWPreset(2),
          "an uncached hardware preset requests a current-preset refresh");
    control.increaseBank(SPARK_MODE_APP);
    action = control.switchPreset(1, false, SPARK_MODE_APP);
    check(action.type == SparkPresetControl::Action::CHANGE_CUSTOM &&
              !control.pendingPreset().isEmpty,
          "a valid custom preset returns a change intent without copying its payload");
    check(control.switchPreset(1, false, SPARK_MODE_AMP).type == SparkPresetControl::Action::NONE,
          "APP preset actions are not returned in AMP mode");
    SparkPresetControl pollControl(status, storage);
    pollControl.init(SPARK_MODE_APP);
    nativeMillis = 3001;
    SparkPresetPoller::Action poll = pollControl.pollMissingHWPresets(nativeMillis, false, true);
    check(poll.type == SparkPresetPoller::NONE, "disconnected polling does not request presets");
    poll = pollControl.pollMissingHWPresets(nativeMillis, true, true);
    check(poll.type == SparkPresetPoller::REQUEST_CURRENT,
          "preset polling returns an intent without sending a command");
    nativeMillis = 0;
}

static void testAmpResponder() {
    MemoryPresetStorage storage;
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    storage.files["/one.json"] = contents.str();
    storage.files["/PresetList.txt"] = "one.json\n";
    storage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
    SparkStatus status;
    SparkPresetControl presets(status, storage);
    presets.init(SPARK_MODE_AMP);
    SparkMessage message;
    vector<CmdData> response;
    const ByteVector checksums = {1, 2, 3, 4};
    check(SparkAmpResponder::build(MSG_REQ_SERIAL, 8, checksums, presets, message, response) &&
              response.size() == 1 && response[0].data == message.sendSerialNumber(8)[0].data,
          "AMP serial requests produce the expected sequence and response");
    check(SparkAmpResponder::build(MSG_REQ_PRESET_CHK, 9, checksums, presets, message, response) &&
              response.size() == 1 && response[0].data == message.sendHWChecksums(9, checksums)[0].data,
          "AMP checksum requests use the supplied checksums");
    const MessageType requests[] = {MSG_REQ_PRESET1, MSG_REQ_PRESET2, MSG_REQ_PRESET3, MSG_REQ_PRESET4};
    for (int i = 0; i < 4; ++i) {
        Preset preset = presets.getAmpCompatiblePreset(1, i + 1);
        preset.presetNumber = i;
        const vector<CmdData> expected = message.changePreset(preset, DIR_FROM_SPARK, 10);
        check(SparkAmpResponder::build(requests[i], 10, checksums, presets, message, response) &&
                  response.size() == expected.size(),
              "AMP preset requests return the correct number of response blocks");
        for (size_t block = 0; block < expected.size(); ++block) {
            check(response[block].data == expected[block].data,
                  "AMP preset responses preserve preset numbering and wire data");
        }
    }
    check(!SparkAmpResponder::build(MSG_REQ_INVALID, 11, checksums, presets, message, response),
          "unsupported AMP requests do not produce a response");
    presets.processPresetEdit(4);
    check(presets.activePreset().isEmpty &&
              SparkAmpResponder::build(MSG_REQ_CURR_PRESET, 12, checksums, presets, message, response),
          "an empty selected AMP slot uses a valid protocol-only preset fallback");
    MemoryPresetStorage emptyStorage;
    emptyStorage.files["/PresetList.txt"] = "";
    emptyStorage.files["/PresetListUUIDs.txt"] = "";
    SparkStatus emptyStatus;
    SparkPresetControl emptyPresets(emptyStatus, emptyStorage);
    emptyPresets.init(SPARK_MODE_AMP);
    check(!SparkAmpResponder::build(MSG_REQ_PRESET1, 13, checksums, emptyPresets, message, response) &&
              !SparkAmpResponder::build(MSG_REQ_CURR_PRESET, 13, checksums, emptyPresets, message, response),
          "AMP requests without any valid preset fail safely");
}

static void testPresentation() {
    using namespace SparkButtonMapping;
    const SparkButtonEvent preset = buttonAction(PRESET, BUTTON_PRESET3_GPIO, false);
    const SparkButtonEvent effect = buttonAction(EFFECT, BUTTON_DRIVE_GPIO, false);
    const SparkButtonEvent keyboard = buttonAction(KEYBOARD, BUTTON_PRESET2_GPIO, true);
    check(preset.type == SparkButtonEvent::SELECT_PRESET && preset.value == 3 &&
              effect.type == SparkButtonEvent::TOGGLE_EFFECT && effect.value == INDEX_FX_DRIVE &&
              keyboard.type == SparkButtonEvent::KEYBOARD_KEY && keyboard.value == 2 && keyboard.longPress &&
              buttonAction(BANK, BUTTON_BANK_DOWN_GPIO, false).type == SparkButtonEvent::PREVIOUS_BANK &&
              buttonAction(KEYBOARD_SWITCH, BUTTON_BANK_UP_GPIO, true).type == SparkButtonEvent::NEXT_KEYBOARD &&
              buttonAction(BANK, BUTTON_PRESET1_GPIO, false).type == SparkButtonEvent::NONE,
          "button categories translate to application actions without ButtonFever");
    check(looperButton(BUTTON_PRESET1_GPIO, false, false) == SparkButtonEvent::RECORD_DUB &&
              looperButton(BUTTON_PRESET2_GPIO, false, false) == SparkButtonEvent::PLAY_STOP &&
              looperButton(BUTTON_PRESET3_GPIO, false, false) == SparkButtonEvent::UNDO_REDO &&
              looperButton(BUTTON_PRESET4_GPIO, false, false) == SparkButtonEvent::RECORD_STATUS &&
              looperButton(BUTTON_BANK_DOWN_GPIO, false, false) == SparkButtonEvent::TAP_TEMPO &&
              looperButton(BUTTON_BANK_UP_GPIO, false, false) == SparkButtonEvent::LOOPER_STATUS &&
              looperButton(BUTTON_PRESET3_GPIO, true, false) == SparkButtonEvent::DELETE_RECORDING &&
              looperButton(BUTTON_PRESET1_GPIO, true, false) == SparkButtonEvent::NO_LOOPER_ACTION,
          "looper button actions preserve short and long press mappings");
    check(looperButton(BUTTON_PRESET1_GPIO, false, true) == SparkButtonEvent::CHANGE_BARS &&
              looperButton(BUTTON_PRESET2_GPIO, false, true) == SparkButtonEvent::TOGGLE_COUNT &&
              looperButton(BUTTON_PRESET3_GPIO, false, true) == SparkButtonEvent::TOGGLE_CLICK &&
              looperButton(BUTTON_BANK_DOWN_GPIO, false, true) == SparkButtonEvent::TAP_TEMPO &&
              looperButton(BUTTON_BANK_UP_GPIO, false, true) == SparkButtonEvent::NO_LOOPER_ACTION &&
              looperButton(BUTTON_PRESET1_GPIO, true, true) == SparkButtonEvent::RESET_SETTINGS,
          "looper configuration maps buttons independently of ButtonFever");
    check(SparkPresentation::tunerLeds(-50) == 0 &&
              SparkPresentation::tunerLeds(-49) == 3 &&
              SparkPresentation::tunerLeds(-20) == 2 &&
              SparkPresentation::tunerLeds(-5) == 2 &&
              SparkPresentation::tunerLeds(0) == 6 &&
              SparkPresentation::tunerLeds(5) == 4 &&
              SparkPresentation::tunerLeds(21) == 12,
          "tuner LEDs preserve threshold boundaries");
    KeyboardMapping mapping;
    mapping.keyboardShortPress.push_back({1, 'a', 0, 0, "a"});
    mapping.keyboardLongPress.push_back({11, 'b', 0, 0, "b"});
    const keyboardKeyDefinition *shortKey = SparkKeyboardControl::keyboardKey(mapping, 1, false);
    const keyboardKeyDefinition *longKey = SparkKeyboardControl::keyboardKey(mapping, 1, true);
    check(shortKey && shortKey->key == 'a' && longKey && longKey->key == 'b' &&
              !SparkKeyboardControl::keyboardKey(mapping, 0, false) &&
              !SparkKeyboardControl::keyboardKey(mapping, 2, true),
          "keyboard mapping selects the press type and rejects out-of-range buttons");
}

static void testLedController() {
    Preset preset;
    SparkLedState state = {
        SPARK_MODE_APP, SUB_MODE_PRESET, preset, 2, false, false, 0,
        0, false, false, false, false, false, false, 0
    };
    SparkLEDControl leds;
    leds.updateLEDs(state);
    check(nativePinValues[LED_PRESET1_GPIO] == LOW &&
              nativePinValues[LED_PRESET2_GPIO] == HIGH,
          "preset LEDs reflect the active preset");
    state.isInitBoot = true;
    leds.updateLEDs(state);
    check(nativePinValues[LED_PRESET2_GPIO] == LOW,
          "LEDs stay off during initial connection");
    state.isInitBoot = false;
    state.subMode = SUB_MODE_TUNER;
    leds.updateLEDs(state);
    check(nativePinValues[LED_PRESET1_GPIO] == LOW &&
              nativePinValues[LED_PRESET2_GPIO] == HIGH &&
              nativePinValues[LED_PRESET3_GPIO] == HIGH &&
              nativePinValues[LED_PRESET4_GPIO] == LOW,
          "LED controller displays the tuner state");
    state.operationMode = SPARK_MODE_KEYBOARD;
    state.pressedKey = 13;
    leds.updateLEDs(state);
    check(nativePinValues[LED_PRESET3_GPIO] == HIGH,
          "long keyboard presses select the corresponding LED");
    state.operationMode = SPARK_MODE_AMP;
    state.editingPreset = true;
    state.presetNumToEdit = 0;
    leds.updateLEDs(state);
    check(nativePinValues[LED_PRESET1_GPIO] == HIGH &&
              nativePinValues[LED_PRESET2_GPIO] == HIGH &&
              nativePinValues[LED_PRESET3_GPIO] == HIGH &&
              nativePinValues[LED_PRESET4_GPIO] == HIGH,
          "preset editing indicates that a slot must be selected");
}

static void testButtonAdapter() {
    SparkButtonHandler buttons;
    buttons.setEventHandler(captureButtonEvent);
    buttons.configureButtons(SPARK_MODE_APP, SUB_MODE_PRESET);
    nativeButtons[BUTTON_PRESET3_GPIO]->emit(BfButton::SINGLE_PRESS);
    check(lastButtonEvent.type == SparkButtonEvent::SELECT_PRESET && lastButtonEvent.value == 3,
          "preset button callback emits a preset selection");
    nativeButtons[BUTTON_BANK_DOWN_GPIO]->emit(BfButton::LONG_PRESS);
    check(lastButtonEvent.type == SparkButtonEvent::TOGGLE_TUNER,
          "preset mode long press emits a tuner action");
    buttons.configureButtons(SPARK_MODE_APP, SUB_MODE_LOOP_CONTROL);
    nativeButtons[BUTTON_PRESET3_GPIO]->emit(BfButton::LONG_PRESS);
    check(lastButtonEvent.type == SparkButtonEvent::LOOPER_ACTION &&
              lastButtonEvent.value == SparkButtonEvent::DELETE_RECORDING,
          "looper long press emits the delete recording action");
    buttons.configureButtons(SPARK_MODE_AMP, SUB_MODE_PRESET);
    nativeButtons[BUTTON_BANK_UP_GPIO]->emit(BfButton::LONG_PRESS);
    check(lastButtonEvent.type == SparkButtonEvent::TOGGLE_BLUETOOTH,
          "AMP mode long press emits a transport toggle");
    buttons.configureButtons(SPARK_MODE_KEYBOARD, SUB_MODE_PRESET);
    nativeButtons[BUTTON_PRESET2_GPIO]->emit(BfButton::LONG_PRESS);
    check(lastButtonEvent.type == SparkButtonEvent::KEYBOARD_KEY &&
              lastButtonEvent.value == 2 && lastButtonEvent.longPress,
          "keyboard mode preserves the long press and button number");
    buttons.setEventHandler(nullptr);
}

static void testDisplayEvents() {
    MemoryPresetStorage storage;
    SparkStatus status;
    SparkPresetControl preset(status, storage);
    SparkLooperControl looper;
    KeyboardMapping keyboard;
    for (int i = 0; i < 6; ++i) {
        keyboard.keyboardShortPress.push_back({static_cast<uint8_t>(i + 1), 'a', 0, 0, "a"});
        keyboard.keyboardLongPress.push_back({static_cast<uint8_t>(i + 11), 'b', 0, 0, "b"});
    }
    string pressed = "a";
    string response = "";
    SparkDisplayState state = {
        SPARK_MODE_KEYBOARD, SUB_MODE_PRESET, BT_MODE_BLE, false, true,
        pressed, keyboard,
        {preset.activePreset(), preset.pendingPreset(), preset.appReceivedPreset(),
         response, preset.activePresetNum(), preset.activeBank(), preset.pendingBank(),
         preset.activeHWBank(), preset.pendingHWBank(), preset.numberOfHWBanks(), preset.presetEditMode()},
        {looper.currentBeat(), looper.currentBar(), looper.totalBars(), looper.bpm()},
        {status.noteString(), status.noteOffsetCents(), status.inputVolume(), status.isVolumeChanged(),
         status.ampBatteryChargingStatus()}
#ifdef ENABLE_BATTERY_STATUS_INDICATOR
        , BATTERY_LEVEL_3
#endif
    };
    SparkDisplayControl display;
    nativeMillis = 0;
    display.init(state);
    SparkDisplayEvents events = display.update(state);
    check(events.keyboardChangeShown && !events.keyboardPressExpired,
          "display reports the shown keyboard layout without mutating application state");
    state.keyboardChanged = false;
    nativeMillis += 500;
    events = display.update(state);
    check(!events.keyboardChangeShown && events.keyboardPressExpired && pressed == "a",
          "display reports keyboard press expiry without clearing application state");
    state.operationMode = SPARK_MODE_APP;
    state.subMode = SUB_MODE_TUNER;
    status.isVolumeChanged() = true;
    state.status.volumeChanged = status.isVolumeChanged();
    events = display.update(state);
    check(!events.volumeChangeShown && status.isVolumeChanged(),
          "volume notification remains pending while the tuner is visible");
    state.subMode = SUB_MODE_PRESET;
    events = display.update(state);
    check(events.volumeChangeShown && status.isVolumeChanged(),
          "display reports a volume notification without consuming it");
    state.preset.activeBank = 0;
    state.preset.pendingBank = 1;
    state.status.volumeChanged = false;
    nativeMillis += 501;
    std::string rendered;
    nativeDisplayOutput = &rendered;
    display.update(state);
    nativeDisplayOutput = nullptr;
    check(rendered.find("Empty") != string::npos,
          "an empty pending custom slot is displayed without accessing missing pedals");
    state.preset.pendingBank = 0;
    state.preset.activePresetNum = 0;
    rendered.clear();
    nativeDisplayOutput = &rendered;
    display.update(state);
    nativeDisplayOutput = nullptr;
    check(rendered.find("--") != string::npos,
          "an unknown startup selection is displayed without claiming a hardware bank");
    state.status.volumeChanged = false;
    response = "Saved";
    nativeMillis += 5000;
    events = display.update(state);
    check(events.presetResponseShown && preset.responseMsg().empty(),
          "display renders the supplied preset response independently of the controller");
    nativeMillis = 0;
}

static void testPresetStorage() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    MemoryPresetStorage storage;
    string ampSerial = "AMP1";
    storage.files["/old.json"] = contents.str();
    storage.files["/PresetList.txt"] = "-- Bank 1\nold.json\n";
    storage.files["/PresetListUUIDs.txt"] = "-- Bank 1\nold.json old-uuid\n";
    SparkPresetRepository builder(storage, ampSerial);
    builder.init();
    Preset old = builder.getPreset(1, 1);
    check(!old.isEmpty && old.name == "Dookie Sound - Green Day",
          "the real preset builder loads JSON through the storage seam");
    storage.failWritePath = "/HW1_AMP1.json";
    storage.failures = 1;
    builder.insertHWPreset(0, old);
    check(builder.isHWPresetMissing(1),
          "a failed hardware cache write leaves the preset missing for retry");
    builder.insertHWPreset(0, old);
    check(storage.exists("/HW1_AMP1.json"), "hardware preset cache uses the injected amp serial");
    ampSerial = "AMP2";
    builder.initHWPresets();
    check(builder.isHWPresetMissing(1), "hardware preset caches are isolated by amp serial");
    ampSerial = "AMP1";
    builder.initHWPresets();
    check(!builder.isHWPresetMissing(1), "changing amp serial reloads the matching hardware cache");
    Preset copy = old;
    copy.uuid = "new-uuid";
    check(builder.storePreset(copy, 1, 1) == STORE_PRESET_OK,
          "a preset can be inserted before a commented list entry");
    check(storage.files["/PresetList.txt"].find("DookieSoundGreenDay.json\n") != string::npos &&
              storage.files["/PresetList.txt"].find("/DookieSoundGreenDay.json") == string::npos,
          "preset lists retain relative names while files use absolute storage paths");
    check(builder.getBankPresetNumFromUUID("new-uuid") == std::make_pair(1, 1) &&
          builder.getBankPresetNumFromUUID("old-uuid") == std::make_pair(1, 2),
          "insertions retain UUID order");
    check(builder.deletePreset(1, 1) == DELETE_PRESET_OK &&
          storage.exists("/old.json"),
          "deletion removes only the selected preset");

    const string oldList = storage.files["/PresetList.txt"];
    const string oldUuids = storage.files["/PresetListUUIDs.txt"];
    storage.failWritePath = "/PresetListUUIDs.txt";
    storage.failures = 1;
    check(builder.storePreset(copy, 1, 1) != STORE_PRESET_OK,
          "a failed list write is reported");
    check(storage.files["/PresetList.txt"] == oldList &&
          storage.files["/PresetListUUIDs.txt"] == oldUuids,
          "a failed paired write restores both original lists");
    check(storage.exists("/old.json"), "a failed update preserves existing preset data");

    storage.failures = 2;
    check(builder.storePreset(copy, 1, 1) != STORE_PRESET_OK &&
          storage.exists("/.ignitron-preset-update"),
          "a failed rollback leaves recovery pending");
    SparkPresetRepository retry(storage, ampSerial);
    retry.init();
    check(storage.files["/PresetList.txt"] == oldList &&
          storage.files["/PresetListUUIDs.txt"] == oldUuids &&
          !storage.exists("/.ignitron-preset-update"),
          "a later startup retries a failed rollback");

    storage.files["/.ignitron-preset-list.bak"] = oldList;
    storage.files["/.ignitron-preset-uuids.bak"] = oldUuids;
    storage.files["/.ignitron-preset-update"] = "1";
    storage.files["/PresetList.txt"] = "interrupted";
    SparkPresetRepository restarted(storage, ampSerial);
    restarted.init();
    check(storage.files["/PresetList.txt"] == oldList &&
          storage.files["/PresetListUUIDs.txt"] == oldUuids &&
          !storage.exists("/.ignitron-preset-update"),
          "startup recovers an interrupted list update");

    storage.files["/PresetList.txt"] = "old.json\nold.json\n";
    storage.files["/PresetListUUIDs.txt"] = "old.json old-uuid\nold.json duplicate-uuid\n";
    restarted.init();
    check(restarted.deletePreset(1, 1) == DELETE_PRESET_OK &&
          storage.exists("/old.json"),
          "deleting a shared list entry preserves the referenced preset file");
    check(restarted.storePreset(copy, 1, 2) == STORE_PRESET_OK &&
          restarted.getBankPresetNumFromUUID("new-uuid") == std::make_pair(1, 2),
          "a preset can be appended to the end of a partial bank");

    MemoryPresetStorage legacy;
    legacy.files["/old.json"] = contents.str();
    legacy.files["/PresetList.txt"] = "old.json\n";
    SparkPresetRepository legacyBuilder(legacy, ampSerial);
    legacyBuilder.init();
    check(legacy.files["/PresetListUUIDs.txt"].find('\n') ==
              legacy.files["/PresetListUUIDs.txt"].rfind('\n'),
          "generating a legacy UUID list does not duplicate padded bank entries");

    MemoryPresetStorage names;
    SparkPresetRepository nameBuilder(names, ampSerial);
    check(nameBuilder.processFilename("tone", old) == "tone.json" &&
              nameBuilder.processFilename("tone", old) == "tone1.json" &&
              names.exists("/tone.json") && names.exists("/tone1.json"),
          "duplicate preset names remain relative while both files use absolute storage paths");
}

static void testPartialPresetBanks() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    const string json = contents.str();
    MemoryPresetStorage storage;
    storage.files["/one.json"] = json;
    storage.files["/PresetList.txt"] = "";
    storage.files["/PresetListUUIDs.txt"] = "";
    for (int i = 1; i <= 6; ++i) {
        storage.files["/PresetList.txt"] += "one.json\n";
        storage.files["/PresetListUUIDs.txt"] += "one.json uuid" + std::to_string(i) + "\n";
    }
    string serial;
    SparkPresetRepository repository(storage, serial);
    repository.init();
    check(repository.numberOfCustomPresets() == 6 && repository.getNumberOfBanks() == 2 &&
              repository.hasCustomPreset(2, 2) && !repository.hasCustomPreset(2, 3) &&
              repository.getPreset(2, 3).isEmpty && repository.getPreset(2, 4).isEmpty,
          "the final bank has vacant slots rather than duplicated presets");

    SparkStatus status;
    SparkPresetControl app(status, storage);
    app.init(SPARK_MODE_APP);
    app.updateFromSparkResponseHWPreset(1);
    app.increaseBank(SPARK_MODE_APP);
    check(app.switchPreset(2, false, SPARK_MODE_APP).type == SparkPresetControl::Action::CHANGE_CUSTOM,
          "a filled custom slot can be selected");
    app.updateActiveWithPendingPreset();
    app.increaseBank(SPARK_MODE_APP);
    check(app.switchPreset(2, false, SPARK_MODE_APP).type == SparkPresetControl::Action::CHANGE_CUSTOM,
          "a filled slot in the partial bank can be selected");
    app.updateActiveWithPendingPreset();
    const string activeName = app.activePreset().name;
    check(app.switchPreset(4, false, SPARK_MODE_APP).type == SparkPresetControl::Action::NONE &&
              app.activePresetNum() == 2 && app.pendingPresetNum() == 2 &&
              app.activePreset().name == activeName && app.pendingPreset().name == activeName &&
              app.responseMsg() == "EMPTY",
          "selecting a vacant custom slot leaves active and pending selections unchanged");
    SparkPresetControl::Action next = app.increasePresetLooper(SPARK_MODE_APP, SUB_MODE_LOOPER, true);
    check(next.type == SparkPresetControl::Action::CHANGE_HARDWARE && next.presetNumber == 1,
          "looper forward navigation skips empty slots and wraps to hardware");
    app.updateFromSparkResponseHWPreset(1);
    SparkPresetControl::Action previous = app.decreasePresetLooper(SPARK_MODE_APP, SUB_MODE_LOOPER, true);
    check(previous.type == SparkPresetControl::Action::CHANGE_CUSTOM &&
              app.pendingBank() == 2 && app.pendingPresetNum() == 2,
          "looper reverse navigation wraps to the last occupied custom slot");
    SparkStatus dualStatus;
    SparkPresetControl dual(dualStatus, storage);
    dual.init(SPARK_MODE_APP);
    dual.setAmpParameters(AMP_NAME_SPARK_2);
    dual.updateFromSparkResponseHWPreset(4);
    next = dual.increasePresetLooper(SPARK_MODE_APP, SUB_MODE_LOOPER, true);
    check(next.type == SparkPresetControl::Action::CHANGE_HARDWARE &&
              next.presetNumber == 5 && dual.pendingHWBank() == 1,
          "looper navigation crosses between hardware banks before custom banks");
    dual.updateFromSparkResponseHWPreset(1);
    previous = dual.decreasePresetLooper(SPARK_MODE_APP, SUB_MODE_LOOPER, true);
    check(previous.type == SparkPresetControl::Action::CHANGE_CUSTOM &&
              dual.pendingBank() == 2 && dual.pendingPresetNum() == 2,
          "reverse navigation skips empty custom slots with two hardware banks");

    SparkStatus ampStatus;
    SparkPresetControl amp(ampStatus, storage);
    amp.init(SPARK_MODE_AMP);
    amp.increaseBank(SPARK_MODE_AMP);
    string received = json;
    amp.updateFromSparkResponseAmpPreset(&received[0]);
    amp.processPresetEdit(4);
    check(amp.activePreset().isEmpty && amp.presetNumToEdit() == 4,
          "AMP mode permits selecting an empty slot as a save target");
    amp.processPresetEdit(4);
    check(amp.responseMsg() == "SAVE OK" && amp.activeBank() == 2 && amp.activePresetNum() == 3 &&
              !amp.activePreset().isEmpty && amp.pendingPresetNum() == 3,
          "saving to slot four appends after the last real preset and selects the actual slot");
    SparkPresetRepository reloaded(storage, serial);
    reloaded.init();
    check(reloaded.numberOfCustomPresets() == 7 && reloaded.hasCustomPreset(2, 3) &&
              !reloaded.hasCustomPreset(2, 4),
          "an appended preset survives reload without inserting empty list entries");
    for (int expectedSlot : {2, 1, 4}) {
        check(amp.handleDeletePreset(SPARK_MODE_AMP) && amp.handleDeletePreset(SPARK_MODE_AMP) &&
                  amp.responseMsg() == "DELETE OK" && amp.activePresetNum() == expectedSlot &&
                  !amp.activePreset().isEmpty,
              "deleting the last preset selects the preceding occupied slot");
    }
    check(amp.activeBank() == 1 && amp.pendingBank() == 1,
          "deleting the last preset of a bank returns to the preceding bank");

    JsonDocument document;
    check(!deserializeJson(document, json), "partial-bank storage fixture parses");
    const Preset toStore = SparkPresetJson::decode(document, json);
    for (int count = 1; count <= 3; ++count) {
        MemoryPresetStorage partial;
        partial.files["/one.json"] = json;
        partial.files["/PresetList.txt"] = "";
        partial.files["/PresetListUUIDs.txt"] = "";
        for (int i = 0; i < count; ++i) {
            partial.files["/PresetList.txt"] += "one.json\n";
            partial.files["/PresetListUUIDs.txt"] += "one.json uuid" + std::to_string(i) + "\n";
        }
        SparkPresetRepository partialRepo(partial, serial);
        partialRepo.init();
        pair<int, int> stored;
        check(partialRepo.storePreset(toStore, 1, 4, &stored) == STORE_PRESET_OK &&
                  stored == std::make_pair(1, count + 1) &&
                  partialRepo.numberOfCustomPresets() == count + 1,
              "saving to any final-bank vacancy appends without gaps");
    }

    MemoryPresetStorage empty;
    empty.files["/PresetList.txt"] = "";
    empty.files["/PresetListUUIDs.txt"] = "";
    SparkStatus emptyStatus;
    SparkPresetControl emptyAmp(emptyStatus, empty);
    emptyAmp.init(SPARK_MODE_AMP);
    emptyAmp.increaseBank(SPARK_MODE_AMP);
    check(emptyAmp.pendingBank() == 1, "an empty AMP library retains a selectable first bank");
    emptyAmp.updateFromSparkResponseAmpPreset(&received[0]);
    emptyAmp.processPresetEdit(4);
    emptyAmp.processPresetEdit(4);
    check(emptyAmp.responseMsg() == "SAVE OK" && emptyAmp.activeBank() == 1 &&
              emptyAmp.activePresetNum() == 1 && !emptyAmp.activePreset().isEmpty,
          "saving to any slot in an empty library appends to slot one");

    MemoryPresetStorage noPresets;
    noPresets.files["/PresetList.txt"] = "";
    noPresets.files["/PresetListUUIDs.txt"] = "";
    FakeTransport noPresetTransport;
    FakePlatform noPresetPlatform;
    FakeInputPort noPresetInput;
    SparkDataControl noPresetDevice(noPresetTransport, noPresetPlatform, noPresetInput, noPresets);
    noPresetDevice.init(SPARK_MODE_AMP);
    SparkMessage noPresetMessage;
    ByteVector noPresetRequest = noPresetMessage.getHwChecksums(0x10)[0].data;
    noPresetDevice.processSparkData(noPresetRequest);
    check(noPresetTransport.sent.empty(),
          "an empty AMP library does not send success-shaped preset checksums");

    MemoryPresetStorage ampStorage;
    ampStorage.files["/one.json"] = json;
    ampStorage.files["/PresetList.txt"] = "one.json\n";
    ampStorage.files["/PresetListUUIDs.txt"] = "one.json fixture\n";
    FakeTransport transport;
    FakePlatform platform;
    FakeInputPort incoming;
    SparkDataControl device(transport, platform, incoming, ampStorage);
    device.init(SPARK_MODE_AMP);
    SparkMessage message;
    const byte oldChecksum = message.getPresetChecksum(toStore);
    ByteVector checksumRequest = message.getHwChecksums(0x10)[0].data;
    device.processSparkData(checksumRequest);
    check(!transport.sent.empty() &&
              transport.sent.back() == message.sendHWChecksums(
                  0x10, {oldChecksum, oldChecksum, oldChecksum, oldChecksum})[0].data,
          "AMP checksums match the compatibility fallback for empty slots");

    std::ifstream newInput("data/AcDc.json");
    std::ostringstream newContents;
    newContents << newInput.rdbuf();
    JsonDocument newDocument;
    check(!deserializeJson(newDocument, newContents.str()), "AMP incoming preset fixture parses");
    const Preset incomingPreset = SparkPresetJson::decode(newDocument, newContents.str());
    const byte newChecksum = message.getPresetChecksum(incomingPreset);
    check(newChecksum != oldChecksum, "AMP checksum fixtures are distinct");
    for (CmdData &block : message.changePreset(incomingPreset, DIR_TO_SPARK, 0x33)) {
        device.processSparkData(block.data);
    }
    check(device.selectPreset(4) && device.selectPreset(4) &&
              device.presetControl().activePresetNum() == 2 &&
              device.presetControl().responseMsg() == "SAVE OK",
          "an incoming AMP preset can be saved through any empty physical slot");
    checksumRequest = message.getHwChecksums(0x11)[0].data;
    device.processSparkData(checksumRequest);
    check(transport.sent.back() == message.sendHWChecksums(
              0x11, {oldChecksum, newChecksum, newChecksum, newChecksum})[0].data,
          "AMP checksum responses refresh after appending a preset");
}

static void testCommandQueue() {
    SparkCommandQueue queue;
    CmdData block;
    block.msgNum = 7;
    block.cmd = 1;
    block.subcmd = 1;
    block.data = {1};
    CmdData second = block;
    second.data = {2};
    CmdData following = block;
    following.msgNum = 8;
    following.data = {3};
    check(queue.enqueue({block, second}) && queue.enqueue({following}),
          "overlapping commands are queued");
    vector<byte> sent;
    auto send = [&sent](const CmdData &item) {
        sent.push_back(item.data[0]);
        return true;
    };
    check(queue.pump(UINT32_MAX - 100, send) && sent == ByteVector{1},
          "a multi-block command waits for an intermediate acknowledgment");
    AckData ack;
    ack.cmd = 5;
    ack.subcmd = 1;
    ack.msgNum = 8;
    check(!queue.acceptAck(ack), "an unrelated acknowledgment cannot advance the command");
    ack.msgNum = 7;
    check(queue.acceptAck(ack) && queue.pump(10, send) && sent == (ByteVector{1, 2}),
          "a matching intermediate acknowledgment sends the next block");
    check(!queue.acceptAck(ack), "an extra intermediate acknowledgment cannot finish a command");
    ack.cmd = 4;
    check(queue.acceptAck(ack) && queue.pump(11, send) && sent == (ByteVector{1, 2, 3}),
          "the final acknowledgment releases the next command in order");
    check(queue.enqueue({block, second}) && queue.pump(UINT32_MAX - 100, send),
          "a further multi-block command starts");
    check(!queue.timedOut(100) && queue.timedOut(10000),
          "acknowledgment timeouts handle clock wraparound");
    queue.clear();
    for (size_t i = 0; i < SparkCommandQueue::MAX_COMMANDS; ++i) {
        check(queue.enqueue({block}), "the bounded command queue accepts available capacity");
    }
    check(!queue.enqueue({block}), "the bounded command queue rejects excess commands");
    queue.clear();
    check(queue.enqueue({block, second}) && !queue.pump(0, [](const CmdData &) { return false; }),
          "transport failures are reported");
    check(queue.enqueue({following}) && queue.pump(0, send) && sent.back() == 3,
          "transport failures discard the interrupted command");
}

static void testSession() {
    SparkSession session;
    SparkStatus status;
    SparkMessage message;
    ByteVector request = message.getCurrentPresetNum(8)[0].data;
    check(session.receive(request).status == MSG_PROCESS_RES_REQUEST &&
              status.lastMessageType() == MSG_TYPE_NONE,
          "the session decodes without mutating application status");
    status.apply(session.reader().event());
    check(status.lastMessageType() == MSG_REQ_CURR_PRESET_NUM && status.lastMessageNum() == 8,
          "the application can explicitly apply the session's decoded event");
    CmdData first;
    first.msgNum = session.nextMessageNumber();
    first.cmd = 1;
    first.subcmd = 1;
    first.data = {1};
    CmdData second = first;
    second.data = {2};
    check(session.enqueue({first, second}, 0xEE) && session.nextMessageNumber() == 2,
          "the session assigns the next sequence after accepting a command");
    ByteVector sent;
    auto send = [&sent](const CmdData &block) {
        sent.push_back(block.data[0]);
        return true;
    };
    bool dropped = false;
    check(session.pump(100, send, dropped) && sent == ByteVector{1} && !dropped,
          "the session sends the first block and waits for an acknowledgment");
    ByteVector ackFrame = protocolFrame(first.msgNum, 0x05, 0x01, {});
    check(session.receive(ackFrame).status == MSG_PROCESS_RES_COMPLETE,
          "the session decodes an intermediate acknowledgment");
    AckData ack = session.reader().takeAck();
    check(session.acceptAck(ack) && session.pump(101, send, dropped) &&
              sent == (ByteVector{1, 2}),
          "a matching acknowledgment releases the next block");
    check(session.timedOut(10101), "the session exposes its acknowledgment timeout");
    session.clearInputAndOutgoing();
    check(!session.timedOut(10101), "disconnect recovery clears session sequencing");

    CmdData looper;
    looper.msgNum = session.nextMessageNumber();
    looper.cmd = 1;
    looper.subcmd = 0x75;
    looper.detail = 4;
    looper.data = {3};
    check(session.enqueue({looper}, 0xEE) && session.pump(102, send, dropped),
          "the session sends a looper command");
    byte looperCommand = 0;
    check(!session.takeLooperAck(looper.msgNum + 1, looperCommand) &&
              session.takeLooperAck(looper.msgNum, looperCommand) && looperCommand == 4 &&
              !session.takeLooperAck(looper.msgNum, looperCommand),
          "looper acknowledgments match once by sequence");
    session.reset();
    check(session.nextMessageNumber() == 1, "reset restores the initial sequence");
}

static void testBankNavigation() {
    int bank = 0;
    int hardware = 0;
    SparkBankNavigation::increase(bank, hardware, 2, 2, SPARK_MODE_APP);
    check(bank == 0 && hardware == 1, "bank navigation advances through hardware banks");
    SparkBankNavigation::increase(bank, hardware, 2, 2, SPARK_MODE_APP);
    check(bank == 1 && hardware == 1, "bank navigation advances to custom banks");
    SparkBankNavigation::increase(bank, hardware, 2, 2, SPARK_MODE_APP);
    SparkBankNavigation::increase(bank, hardware, 2, 2, SPARK_MODE_APP);
    check(bank == 0 && hardware == 0, "bank navigation wraps to the first hardware bank");
    SparkBankNavigation::decrease(bank, hardware, 2, 2, SPARK_MODE_APP);
    check(bank == 2 && hardware == 1, "reverse navigation wraps to the last custom bank");
    bank = 1;
    hardware = 0;
    SparkBankNavigation::decrease(bank, hardware, 2, 1, SPARK_MODE_AMP);
    check(bank == 2, "AMP mode skips the hardware bank when navigating backward");
    SparkBankNavigation::increase(bank, hardware, 2, 1, SPARK_MODE_AMP);
    check(bank == 1, "AMP mode wraps to the first custom bank");
}

static void testConnectionAttempt() {
    SparkConnectionAttempt connection;
    check(connection.takeResult() == SparkConnectionAttempt::IDLE,
          "the connection starts idle");
    check(connection.begin() && !connection.begin() &&
          connection.takeResult() == SparkConnectionAttempt::RUNNING,
          "only one connection attempt can be active");
    connection.finish(true);
    check(connection.takeResult() == SparkConnectionAttempt::SUCCEEDED &&
          connection.takeResult() == SparkConnectionAttempt::IDLE,
          "a successful attempt is delivered once");
    check(connection.begin(), "another attempt can start after completion");
    connection.finish(false);
    check(connection.takeResult() == SparkConnectionAttempt::FAILED &&
          connection.begin(), "a failure is delivered and permits a retry");
}

struct FakeNotificationDescriptor {
    bool succeeds = true;
    bool written = false;
    bool writeValue(const uint8_t *value, size_t length, bool response) {
        written = length == 2 && value[0] == 1 && value[1] == 0 && response;
        return succeeds;
    }
};

struct FakeNotificationCharacteristic {
    bool canNotifyValue = true;
    bool hasDescriptor = true;
    bool subscribeSucceeds = true;
    bool subscribed = false;
    FakeNotificationDescriptor descriptor;
    bool canNotify() const { return canNotifyValue; }
    FakeNotificationDescriptor *getDescriptor(int id) {
        return hasDescriptor && id == 0x2902 ? &descriptor : nullptr;
    }
    bool subscribe(bool notifications, void (*callback)()) {
        subscribed = notifications && callback != nullptr;
        return subscribeSucceeds;
    }
};

static void notificationCallback() {}

static void testNotificationSubscription() {
    FakeNotificationCharacteristic characteristic;
    check(!subscribeSparkNotifications(static_cast<FakeNotificationCharacteristic *>(nullptr),
                                       0x2902, notificationCallback),
          "a missing notification characteristic is rejected");
    check(subscribeSparkNotifications(&characteristic, 0x2902, notificationCallback) &&
              characteristic.descriptor.written && characteristic.subscribed,
          "notification subscription succeeds only after enabling the descriptor");
    characteristic = FakeNotificationCharacteristic{};
    characteristic.canNotifyValue = false;
    check(!subscribeSparkNotifications(&characteristic, 0x2902, notificationCallback) &&
              !characteristic.subscribed,
          "a characteristic without notifications is rejected");
    characteristic = FakeNotificationCharacteristic{};
    characteristic.hasDescriptor = false;
    check(!subscribeSparkNotifications(&characteristic, 0x2902, notificationCallback) &&
              !characteristic.subscribed,
          "a missing notification descriptor is rejected");
    characteristic = FakeNotificationCharacteristic{};
    characteristic.descriptor.succeeds = false;
    check(!subscribeSparkNotifications(&characteristic, 0x2902, notificationCallback) &&
              !characteristic.subscribed,
          "a descriptor write failure prevents subscription");
    characteristic = FakeNotificationCharacteristic{};
    characteristic.subscribeSucceeds = false;
    check(!subscribeSparkNotifications(&characteristic, 0x2902, notificationCallback),
          "a failed subscription is reported");
}

static void testPresetSelection() {
    SparkPresetSelection selection;
    selection.activePreset_.name = "active";
    selection.activeBank_ = 1;
    selection.activePresetNum_ = 2;
    selection.activeHWBank_ = 0;
    selection.pendingPreset_.name = "pending";
    selection.pendingBank_ = 0;
    selection.pendingPresetNum_ = 4;
    selection.pendingHWBank_ = 1;
    check(selection.activePreset_.name == "active" && selection.activeBank_ == 1,
          "editing a pending preset does not change the active selection");
    selection.confirm();
    check(selection.activePreset_.name == "pending" && selection.activeBank_ == 0 &&
          selection.activePresetNum_ == 4 && selection.activeHWBank_ == 1,
          "confirming a preset applies the complete pending selection");
    selection.pendingPreset_.name = "discard";
    selection.pendingBank_ = 2;
    selection.pendingPresetNum_ = 1;
    selection.pendingHWBank_ = 0;
    selection.revert();
    check(selection.pendingPreset_.name == "pending" && selection.pendingBank_ == 0 &&
          selection.pendingPresetNum_ == 4 && selection.pendingHWBank_ == 1,
          "reverting a preset restores the complete active selection");
}

int main() {
    RUN_TEST(testKeyboardAdvertisingLifecycle);
    RUN_TEST(testKeyboardInitialization);
    RUN_TEST(testPresetRequestEncoding);
    RUN_TEST(testRequestDecoding);
    RUN_TEST(testEmptyAndShortBlocks);
    RUN_TEST(testMalformedPayloadDoesNotChangeStatus);
    RUN_TEST(testPresetInfoDecoding);
    RUN_TEST(testDecodedEventApplication);
    RUN_TEST(testFragmentedRequest);
    RUN_TEST(testAcknowledgmentEncoding);
    RUN_TEST(testPresetJson);
    RUN_TEST(testModeConfig);
    RUN_TEST(testLooperTiming);
    RUN_TEST(testLooperCommands);
    RUN_TEST(testLooperCommandSequencing);
    RUN_TEST(testPresetPolling);
    RUN_TEST(testInputQueue);
    RUN_TEST(testPresetStorage);
    RUN_TEST(testPartialPresetBanks);
    RUN_TEST(testNeoPresetChecksum);
    RUN_TEST(testPresetControlActions);
    RUN_TEST(testAmpCacheIdentity);
    RUN_TEST(testBackgroundHardwareReads);
    RUN_TEST(testStartupPresetSelection);
    RUN_TEST(testAmpResponder);
    RUN_TEST(testPresentation);
    RUN_TEST(testLedController);
    RUN_TEST(testButtonAdapter);
    RUN_TEST(testDisplayEvents);
    RUN_TEST(testApplicationWithFakePlatform);
#if defined(ENABLE_BATTERY_STATUS_INDICATOR) && BATTERY_TYPE == BATTERY_TYPE_AMP
    RUN_TEST(testBatteryMonitor);
#endif
    RUN_TEST(testCommandQueue);
    RUN_TEST(testSession);
    RUN_TEST(testBankNavigation);
    RUN_TEST(testConnectionAttempt);
    RUN_TEST(testNotificationSubscription);
    RUN_TEST(testPresetSelection);
    std::puts("Native tests passed");
    return 0;
}
