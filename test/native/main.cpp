#include "src/SparkMessage.h"
#include "src/SparkLooperControl.h"
#include "src/SparkInputQueue.h"
#include "src/SparkCommandQueue.h"
#include "src/SparkModeConfig.h"
#include "src/SparkPresetBuilder.h"
#include "src/SparkPresetJson.h"
#include "src/SparkPresetPoller.h"
#include "src/SparkStatus.h"
#include "src/SparkStreamReader.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

uint32_t nativeMillis = 0;

static void check(bool condition, const char *description) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", description);
        std::exit(1);
    }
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
    SparkStreamReader reader(first);
    ByteVector block = message.getCurrentPresetNum(8)[0].data;
    check(reader.processBlock(block) == MSG_PROCESS_RES_REQUEST,
          "a preset-number request is recognized");
    check(first.lastMessageType() == MSG_REQ_CURR_PRESET_NUM,
          "the request is decoded to the expected message type");
    check(first.lastMessageNum() == 8,
          "the request sequence number is retained");
    check(second.lastMessageType() == MSG_TYPE_NONE,
          "parsing leaves other status instances untouched");
}

static void testFragmentedRequest() {
    SparkStatus::getInstance().resetStatus();
    SparkMessage message;
    SparkStreamReader reader;
    ByteVector block = message.getCurrentPresetNum(8)[0].data;
    ByteVector first(block.begin(), block.begin() + 19);
    ByteVector middle(block.begin() + 19, block.begin() + 21);
    ByteVector last(block.begin() + 21, block.end());
    check(reader.processBlock(first) == MSG_PROCESS_RES_INCOMPLETE,
          "a partial message header remains incomplete");
    check(reader.processBlock(middle) == MSG_PROCESS_RES_INCOMPLETE,
          "a continuation without an end marker remains incomplete");
    check(reader.processBlock(last) == MSG_PROCESS_RES_REQUEST,
          "a fragmented request is reassembled");
    check(SparkStatus::getInstance().lastMessageType() == MSG_REQ_CURR_PRESET_NUM,
          "fragmented request retains its command");
}

static void testEmptyAndShortBlocks() {
    SparkStatus::getInstance().resetStatus();
    SparkStreamReader reader;
    ByteVector empty;
    ByteVector shortBlock = {0xF0, 0x01, 0xF7};
    check(reader.processBlock(empty) == MSG_PROCESS_RES_INCOMPLETE,
          "empty input is ignored");
    check(reader.processBlock(shortBlock) == MSG_PROCESS_RES_INVALID,
          "a short frame is rejected");
    SparkMessage message;
    ByteVector valid = message.getCurrentPresetNum(8)[0].data;
    check(reader.processBlock(valid) == MSG_PROCESS_RES_REQUEST,
          "the parser recovers after rejecting a short frame");
}

static void testMalformedPayloadDoesNotChangeStatus() {
    SparkStatus status;
    status.note() = 4;
    status.noteOffset() = 0.25f;
    SparkStreamReader reader(status);
    ByteVector truncated = {0xF0, 0x01, 0x12, 0x00, 0x03, 0x64, 0xF7};
    check(reader.processBlock(truncated) == MSG_PROCESS_RES_INVALID,
          "a complete frame with a truncated tuner payload is rejected");
    check(status.note() == 4 && status.noteOffset() == 0.25f &&
              status.lastMessageType() == MSG_TYPE_NONE,
          "a malformed payload does not update application status");
    ByteVector shortChunk = {0xF0, 0x01, 0x12, 0x00, 0x03, 0x01, 0x00, 0x01, 0x00, 0xF7};
    check(reader.processBlock(shortChunk) == MSG_PROCESS_RES_INVALID,
          "a truncated multi-chunk header is rejected");
    ByteVector oversized(SparkProtocolLimits::MAX_BUFFERED_BYTES + 1, 0);
    oversized[0] = 0xF0;
    oversized[1] = 0x01;
    check(reader.processBlock(oversized) == MSG_PROCESS_RES_INVALID,
          "an oversized incomplete frame is rejected");
    SparkMessage message;
    ByteVector valid = message.getCurrentPresetNum(8)[0].data;
    check(reader.processBlock(valid) == MSG_PROCESS_RES_REQUEST,
          "the parser recovers after malformed payloads");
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

    SparkStatus::getInstance().resetStatus();
    SparkStreamReader reader;
    ByteVector intermediate = {0xF0, 0x01, 0x12, 0x00, 0x05, 0x01, 0xF7};
    check(reader.processBlock(intermediate) == MSG_PROCESS_RES_COMPLETE,
          "an intermediate acknowledgment is recognized");
    AckData ack = reader.getLastAckAndEmpty();
    check(ack.msgNum == 0x12 && ack.cmd == 0x05 && ack.subcmd == 0x01,
          "intermediate acknowledgment metadata is retained");
    ByteVector finalAck = blocks[0].data;
    check(reader.processBlock(finalAck) == MSG_PROCESS_RES_COMPLETE,
          "a final acknowledgment is recognized");
    ack = reader.getLastAckAndEmpty();
    check(ack.msgNum == 0x12 && ack.cmd == 0x04 && ack.subcmd == 0x15,
          "final acknowledgment metadata is retained");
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

    for (MessageDirection direction : {DIR_TO_SPARK, DIR_FROM_SPARK}) {
        SparkStatus::getInstance().resetStatus();
        SparkMessage message;
        SparkStreamReader reader;
        vector<CmdData> blocks = message.changePreset(preset, direction, 4);
        check(blocks.size() > 1, "the preset produces a multi-block message");
        MessageProcessStatus status = MSG_PROCESS_RES_INCOMPLETE;
        for (CmdData &block : blocks) {
            status = reader.processBlock(block.data);
        }
        check(status == MSG_PROCESS_RES_COMPLETE,
              "the multi-block preset is reassembled");
        const Preset &decoded = SparkStatus::getInstance().currentPreset();
        check(decoded.name == preset.name && decoded.pedals.size() == preset.pedals.size(),
              "the multi-block preset preserves its name and pedals");
        check(decoded.pedals[3].name == "Plexi" &&
                  std::fabs(decoded.pedals[3].parameters[0].value - 1.0f) < 0.0001f,
              "the multi-block preset preserves effect parameters");

        SparkStatus cleanStatus;
        SparkStreamReader missingFirst(cleanStatus);
        blocks = message.changePreset(preset, direction, 4);
        ByteVector wire;
        for (const auto &block : blocks) {
            wire.insert(wire.end(), block.data.begin() + 16, block.data.end());
        }
        auto lastStart = std::find(wire.rbegin(), wire.rend(), 0xF0);
        check(lastStart != wire.rend(), "the preset contains a final chunk");
        ByteVector finalChunk(lastStart.base() - 1, wire.end());
        check(missingFirst.processBlock(finalChunk) == MSG_PROCESS_RES_INVALID &&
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
    nativeMillis = 0;
    looper.resetStatus();
    looper.start();
    looper.tick(250);
    check(!looper.beatOnOff() && looper.currentBeat() == 1,
          "the first half-beat turns the indicator off");
    looper.tick(500);
    check(looper.beatOnOff() && looper.currentBeat() == 2,
          "the next half-beat advances the beat");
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

static void testPresetPolling() {
    SparkPresetPoller poller;
    auto missing = [](int preset) { return preset == 1 || preset == 3; };
    check(poller.tick(3000, true, true, 4, missing).type == SparkPresetPoller::NONE,
          "preset polling waits for the configured interval");
    SparkPresetPoller::Action action = poller.tick(3001, true, true, 4, missing);
    check(action.type == SparkPresetPoller::REQUEST_HARDWARE && action.preset == 1,
          "the first missing hardware preset is requested");
    check(poller.tick(3500, true, true, 4, missing).type == SparkPresetPoller::NONE,
          "hardware preset requests are paced without blocking");
    action = poller.tick(3501, true, true, 4, missing);
    check(action.type == SparkPresetPoller::REQUEST_HARDWARE && action.preset == 3,
          "the next missing hardware preset is requested");
    action = poller.tick(4001, true, true, 4, missing);
    check(action.type == SparkPresetPoller::COMPLETE && !action.allAvailable,
          "a polling pass reports missing presets");
    auto present = [](int) { return false; };
    action = poller.tick(6002, true, true, 4, present);
    check(action.type == SparkPresetPoller::COMPLETE && action.allAvailable,
          "a later polling pass reports all presets present");
    action = poller.tick(9003, true, false, 4, present);
    check(action.type == SparkPresetPoller::REQUEST_CURRENT,
          "the current preset is requested before hardware presets");
    check(poller.tick(12004, false, true, 4, missing).type == SparkPresetPoller::NONE,
          "polling does not request presets while disconnected");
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
    string failWritePath;
    int failures = 0;

    bool exists(const string &path) override { return files.count(path) != 0; }
    bool read(const string &path, string &contents) override {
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

static void testPresetStorage() {
    std::ifstream input("data/DookieSoundGreenDay.json");
    std::ostringstream contents;
    contents << input.rdbuf();
    MemoryPresetStorage storage;
    storage.files["/old.json"] = contents.str();
    storage.files["/PresetList.txt"] = "-- Bank 1\nold.json\n";
    storage.files["/PresetListUUIDs.txt"] = "-- Bank 1\nold.json old-uuid\n";
    SparkPresetBuilder builder(storage);
    builder.init();
    Preset old = builder.getPreset(1, 1);
    check(!old.isEmpty && old.name == "Dookie Sound - Green Day",
          "the real preset builder loads JSON through the storage seam");
    Preset copy = old;
    copy.uuid = "new-uuid";
    check(builder.storePreset(copy, 1, 1) == STORE_PRESET_OK,
          "a preset can be inserted before a commented list entry");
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
    SparkPresetBuilder retry(storage);
    retry.init();
    check(storage.files["/PresetList.txt"] == oldList &&
          storage.files["/PresetListUUIDs.txt"] == oldUuids &&
          !storage.exists("/.ignitron-preset-update"),
          "a later startup retries a failed rollback");

    storage.files["/.ignitron-preset-list.bak"] = oldList;
    storage.files["/.ignitron-preset-uuids.bak"] = oldUuids;
    storage.files["/.ignitron-preset-update"] = "1";
    storage.files["/PresetList.txt"] = "interrupted";
    SparkPresetBuilder restarted(storage);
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
    SparkPresetBuilder legacyBuilder(legacy);
    legacyBuilder.init();
    check(legacy.files["/PresetListUUIDs.txt"].find('\n') ==
              legacy.files["/PresetListUUIDs.txt"].rfind('\n'),
          "generating a legacy UUID list does not duplicate padded bank entries");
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

int main() {
    testPresetRequestEncoding();
    testRequestDecoding();
    testEmptyAndShortBlocks();
    testMalformedPayloadDoesNotChangeStatus();
    testFragmentedRequest();
    testAcknowledgmentEncoding();
    testPresetJson();
    testModeConfig();
    testLooperTiming();
    testPresetPolling();
    testInputQueue();
    testPresetStorage();
    testCommandQueue();
    std::puts("Native tests passed");
    return 0;
}
