/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#include "SparkStreamReader.h"
#include "SparkProtocolLimits.h"

#include <cstdint>
#include <cstring>

SparkStreamReader::SparkStreamReader()
    : message{}, unstructuredData{}, msgData{}, msgPos(0) {
}

string SparkStreamReader::getJson() {
    return sb.getJson();
}

void SparkStreamReader::setMessage(const vector<ByteVector> &msg_) {
    unstructuredData = msg_;
    message.clear();
    parseError_ = false;
}

byte SparkStreamReader::readByte() {
    if (static_cast<size_t>(msgPos) >= msgData.size()) {
        parseError_ = true;
        return 0;
    }
    return msgData[msgPos++];
}

string SparkStreamReader::readPrefixedString() {

    (void)readByte();
    // offset removed from string length byte to get real length
    int realStrLength = readByte() - 0xa0;
    string aStr = "";
    if (realStrLength < 0 || static_cast<size_t>(realStrLength) > msgData.size() - msgPos) {
        parseError_ = true;
        return aStr;
    }
    // reading string
    for (int i = 0; i < realStrLength; i++) {
        aStr += char(readByte());
    }
    return aStr;
}

string SparkStreamReader::readString() {
    byte aByte = readByte();
    int strLength;
    if (aByte == 0xd9) {
        aByte = readByte();
        strLength = aByte;
    } else if (aByte >= 0xa0) {
        strLength = aByte - 0xa0;
    } else {
        aByte = readByte();
        strLength = aByte - 0xa0;
    }

    string aStr = "";
    if (strLength < 0 || static_cast<size_t>(strLength) > msgData.size() - msgPos) {
        parseError_ = true;
        return aStr;
    }
    for (int i = 0; i < strLength; i++) {
        aStr += char(readByte());
    }
    return aStr;
}

// floats are special - bit 7 is actually stored in the format byte and not in the data
float SparkStreamReader::readFloat() {
    byte prefix = readByte(); // should be ca

    byte a, b, c, d;
    a = readByte();
    b = readByte();
    c = readByte();
    d = readByte();
    const uint32_t bits = (static_cast<uint32_t>(a) << 24) |
                          (static_cast<uint32_t>(b) << 16) |
                          (static_cast<uint32_t>(c) << 8) | d;
    static_assert(sizeof(float) == sizeof(bits), "Spark protocol requires 32-bit floats");
    float val;
    std::memcpy(&val, &bits, sizeof(val));
    return val;
}

bool SparkStreamReader::readOnOff() {
    byte aByte = readByte();
    switch (aByte) {
    case 0xC3:
        return true;
        break;
    case 0xC2:
        return false;
        break;
    default:
        DEBUG_PRINTLN("Incorrect on/off state");
        parseError_ = true;
        return false;
    }
}

void SparkStreamReader::readEffectParameter() {
    // Read object
    string effect = readPrefixedString();
    byte param = readByte();
    float val = readFloat();
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addStr("Effect", effect);
    sb.addSeparator();
    sb.addInt("Parameter", param);
    sb.addSeparator();
    sb.addFloat("Value", val);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_FX_PARAM;
}

void SparkStreamReader::readEffect() {
    // Read object
    string effect1 = readPrefixedString();
    string effect2 = readPrefixedString();
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addStr("OldEffect", effect1);
    sb.addSeparator();
    sb.addNewline();
    sb.addStr("NewEffect", effect2);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_FX_CHANGE;
}

void SparkStreamReader::readHardwarePreset() {
    // Read object
    readByte();
    byte presetNum = readByte() + 1;
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addInt("New HW Preset number", presetNum);
    sb.endStr();

    // Set values
    if ((event_.fields_ & SparkProtocolEvent::HARDWARE_PRESET) &&
        presetNum != event_.hardwarePreset_) {
        event_.fields_ |= SparkProtocolEvent::HARDWARE_PRESET_CHANGED;
    }
    event_.hardwarePreset_ = presetNum;
    event_.fields_ |= SparkProtocolEvent::HARDWARE_PRESET;
    event_.type_ = MSG_TYPE_HWPRESET;
}

void SparkStreamReader::readHWChecksums(byte subCmd) {

    vector<byte> checksums;
    sb.startStr();

    // determine number of HW presets based on amp type (subCmd)
    int numberOfPresets;
    if (subCmd == 0x2a) {
        numberOfPresets = 4;
    } else if (subCmd == 0x2b) {
        numberOfPresets = 8;
    }

    // Array prefix byte
    readByte();
    for (int i = 0; i < numberOfPresets; i++) {
        int sum = readInt();
        checksums.push_back(sum);
        sb.addStr("Checksum Preset " + to_string(i + 1), SparkHelper::intToHex(sum));
        if (i < numberOfPresets - 1) {
            sb.addSeparator();
        }
    }
    sb.endStr();

    if (parseError_) return;
    event_.checksums_ = std::move(checksums);
    event_.fields_ |= SparkProtocolEvent::CHECKSUMS;
    event_.type_ = MSG_TYPE_HWCHECKSUM;
}

void SparkStreamReader::readStoreHardwarePreset() {
    // Read object
    readByte();
    byte presetNum = readByte() + 1;
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addInt("NewStoredPreset", presetNum);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_HWPRESET;
}

void SparkStreamReader::readPresetInfo() {
    const byte arrayHeader = readByte();
    if (arrayHeader != 0x91 && arrayHeader != 0x92) {
        parseError_ = true;
        return;
    }

    const int count = arrayHeader - 0x90;
    int currentPresets[2];
    int presetNumbers[2];
    bool changed[2];
    const auto readInteger = [this]() {
        const byte prefix = readByte();
        if (prefix <= 0x7f) return static_cast<int>(prefix);
        if (prefix == 0xcc) return static_cast<int>(readByte());
        parseError_ = true;
        return 0;
    };
    for (int i = 0; i < count; ++i) {
        currentPresets[i] = readInteger();
        presetNumbers[i] = readInteger();
        changed[i] = readOnOff();
    }
    if (parseError_ || static_cast<size_t>(msgPos) != msgData.size()) {
        parseError_ = true;
        return;
    }

    sb.startStr();
    for (int i = 0; i < count; ++i) {
        if (i != 0) sb.addSeparator();
        const string entry = "Entry " + to_string(i + 1);
        sb.addInt(entry + " current preset", currentPresets[i]);
        sb.addSeparator();
        sb.addInt(entry + " preset number", presetNumbers[i]);
        sb.addSeparator();
        sb.addBool(entry + " content changed", changed[i]);
    }
    sb.endStr();
    event_.type_ = MSG_TYPE_PRESET_INFO;
}

void SparkStreamReader::readEffectOnOff() {
    // Read object
    string effect = readPrefixedString();
    boolean isOn = readOnOff();
    if (parseError_) return;

    event_.effect_.name = effect;
    event_.effect_.isOn = isOn;
    // Build string representations
    sb.startStr();
    sb.addStr("Effect", effect);
    sb.addSeparator();
    sb.addBool("IsOn", isOn);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_FX_ONOFF;
    event_.fields_ |= SparkProtocolEvent::EFFECT;
}

void SparkStreamReader::readPreset() {
    // Read object (Preset main data)
    // DEBUG_PRINTF("Free memory before reading preset: %d\n", xPortGetFreeHeapSize());

    /*DEBUG_PRINTLN("Parsing message:");
    DEBUG_PRINTVECTOR(msgData);
    DEBUG_PRINTLN();
    */

    Preset currentPreset;

    readByte();
    byte preset = readByte();
    // DEBUG_PRINTF("Read PresetNumber: %d\n", preset);
    currentPreset.presetNumber = preset;
    string uuid = readString();
    // DEBUG_PRINTF("Read UUID: %s\n", uuid.c_str());
    currentPreset.uuid = uuid;
    string name = readString();
    // DEBUG_PRINTF("Read Name: %s\n", name.c_str());
    currentPreset.name = name;
    string version = readString();
    // DEBUG_PRINTF("Read Version: %s\n", version.c_str());
    currentPreset.version = version;
    string descr = readString();
    // DEBUG_PRINTF("Read Description: %s\n", descr.c_str());
    currentPreset.description = descr;
    string icon = readString();
    // DEBUG_PRINTF("Read Icon: %s\n", icon.c_str());
    currentPreset.icon = icon;
    float bpm = readFloat();
    // DEBUG_PRINTF("Read BPM: %f\n", bpm);
    currentPreset.bpm = bpm;
    // Build string representations
    // DEBUG_PRINTF("Free memory before adds: %d\n", xPortGetFreeHeapSize());
    sb.startStr();
    sb.addInt("PresetNumber", preset);
    sb.addSeparator();
    sb.addStr("UUID", uuid);
    sb.addSeparator();
    sb.addNewline();
    sb.addStr("Name", name);
    sb.addSeparator();
    sb.addStr("Version", version);
    sb.addSeparator();
    sb.addStr("Description", descr);
    sb.addSeparator();
    sb.addStr("Icon", icon);
    sb.addSeparator();
    sb.addFloat("BPM", bpm, "python");
    sb.addSeparator();
    sb.addNewline();
    // DEBUG_PRINTF("Free memory after adds: %d\n", xPortGetFreeHeapSize());
    //  Read Pedal data (including string representations)

    // !!! number of pedals not used currently, assumed constant as 7 !!!
    // int num_effects = readByte() - 0x90;
    // DEBUG_PRINTF("Read Number of effects: %d\n", num_effects);
    sb.addPython("\"Pedals\": [");
    sb.addNewline();
    currentPreset.pedals = {};
    int numberOfPedals = currentPreset.numberOfPedals;
    for (int i = 0; i < numberOfPedals; i++) { // Fixed to 7, but could maybe also be derived from num_effects?
        Pedal currentPedal = {};
        // DEBUG_PRINTF("Reading Pedal %d:\n", i);
        string eStr = readString();
        // DEBUG_PRINTF("  Pedal name: %s\n", eStr.c_str());
        currentPedal.name = eStr;
        boolean eOnOff = readOnOff();
        // DEBUG_PRINTF("  Pedal state: %s\n", eOnOff);
        currentPedal.isOn = eOnOff;
        sb.addPython("{");
        sb.addStr("Name", eStr);
        sb.addSeparator();
        sb.addBool("IsOn", eOnOff);
        sb.addSeparator();
        int numOfParameters = readByte() - 0x90;
        if (numOfParameters < 0) {
            parseError_ = true;
            return;
        }
        // DEBUG_PRINTF("  Number of Parameters: %d\n", numOfParameters);
        // DEBUG_PRINTF("Free memory before parameters: %d\n", xPortGetFreeHeapSize());
        sb.addPython("\"Parameters\":[");
        // Read parameters of current pedal
        currentPedal.parameters = {};
        for (int p = 0; p < numOfParameters; p++) {
            Parameter currentParameter = {};
            // DEBUG_PRINTF("  Reading parameter %d:\n", p);
            byte num = readByte();
            // DEBUG_PRINTF("    Parameter ID: %d\n", SparkHelper::intToHex(num));
            byte spec = readByte();
            // DEBUG_PRINTF("    Parameter Special: %s\n",
            //	SparkHelper::intToHex(spec));
            // DEBUG_PRINTF("Free memory before reading float: %d\n", xPortGetFreeHeapSize());
            float val = readFloat();
            if (parseError_) return;
            // DEBUG_PRINTF("    Parameter Value: %f\n", val);
            currentParameter.number = num;
            currentParameter.special = spec;
            currentParameter.value = val;
            // sb.addInt("Parameter", num, "python");
            // sb.addStr("Special", SparkHelper::intToHex(spec), "python");
            // sb.addFloat("Value", val, "python");
            sb.addFloatPure(val, "python");
            if (p < numOfParameters - 1) {
                sb.addSeparator();
            }
            currentPedal.parameters.push_back(currentParameter);
            // DEBUG_PRINTF("Free memory after reading preset: %d\n", xPortGetFreeHeapSize());
        }

        sb.addPython("]");
        // deleteIndent();
        sb.addPython("}");
        if (i < numberOfPedals - 1) {
            sb.addSeparator();
            sb.addNewline();
        }
        currentPreset.pedals.push_back(currentPedal);
    }
    sb.addPython("],");
    sb.addNewline();
    if (parseError_) return;
    const size_t remaining = msgData.size() - static_cast<size_t>(msgPos);
    // Spark NEO includes two additional floats between the pedals and checksum.
    if (remaining == 11 && msgData[msgPos] == 0xCA && msgData[msgPos + 5] == 0xCA) {
        DEBUG_PRINT("Reading additional floats between pedals and checksum\n");
        readFloat();
        readFloat();
    } else if (remaining != 1) {
        parseError_ = true;
        return;
    }
    byte chksum = readByte();
    if (parseError_) return;
    currentPreset.checksum = chksum;
    sb.addStr("Checksum", SparkHelper::intToHex(chksum));
    sb.addNewline();
    sb.endStr();
    currentPreset.text = sb.getText();
    currentPreset.raw = sb.getRaw();
    currentPreset.json = sb.getJson();
    currentPreset.isEmpty = false;

    event_.preset_ = std::move(currentPreset);
    event_.fields_ |= SparkProtocolEvent::PRESET;
    event_.type_ = MSG_TYPE_PRESET;
}

void SparkStreamReader::readLooperSettings() {

    DEBUG_PRINT("Reading looper settings:");
    DEBUG_PRINTVECTOR(msgData);
    DEBUG_PRINTLN();

    int bpm = readByte();
    // if the first byte is 0xCC, this is a prefix and the real BPM are in the next byte
    // CC is prefixed if the bpm is exceeding 128.
    if (bpm == 0xCC) {
        bpm = readByte();
    }
    int countByte = readByte();
    string countStr = countByte == 0x04 ? "straight" : "shuffle";
    int bars = readByte();
    bool freeIndicator = readOnOff();
    bool click = readOnOff();
    bool unknownOnOff = readOnOff();
    unsigned int maxDuration = readInt16();
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addInt("BPM", bpm);
    sb.addSeparator();
    sb.addStr("Count", countStr);
    sb.addSeparator();
    sb.addInt("Bars", bars);
    sb.addSeparator();
    sb.addBool("Free", freeIndicator);
    sb.addSeparator();
    sb.addBool("Click", click);
    sb.addSeparator();
    sb.addBool("Unknown switch", unknownOnOff);
    sb.addSeparator();
    sb.addInt("Max duration", maxDuration);
    sb.endStr();

    LooperSetting &looperSetting = event_.looperSetting_;
    looperSetting.bpm = bpm;
    looperSetting.countStr = countStr;
    looperSetting.count = countByte;
    looperSetting.bars = bars;
    looperSetting.freeIndicator = freeIndicator;
    looperSetting.click = click;
    looperSetting.unknownOnOff = unknownOnOff;
    looperSetting.maxDuration = maxDuration;

    looperSetting.json = sb.getJson();
    looperSetting.text = sb.getText();
    looperSetting.raw = sb.getRaw();

    event_.fields_ |= SparkProtocolEvent::LOOPER_SETTINGS;
    event_.type_ = MSG_TYPE_LOOPER_SETTING;
}

void SparkStreamReader::readLooperCommand() {

    const byte command = readByte();
    if (parseError_) return;
    event_.looperCommand_ = command;
    event_.fields_ |= SparkProtocolEvent::LOOPER_COMMAND;
    DEBUG_PRINT("Received looper command: ");
    DEBUG_PRINTVECTOR(msgData);
    DEBUG_PRINTLN();
    event_.type_ = MSG_TYPE_LOOPER_COMMAND;
}

void SparkStreamReader::readLooperStatus() {
    // 4C0404004242
    int bpm = readByte();
    byte count = readByte();
    byte bars = readByte();
    int numberOfLoops = readByte();
    bool unknownOnOff1 = readByte();
    bool unknownOnOff2 = readByte();
    if (parseError_) return;
    event_.loopCount_ = numberOfLoops;
    event_.fields_ |= SparkProtocolEvent::LOOP_COUNT;

    sb.startStr();
    sb.addInt("BPM", bpm);
    sb.addSeparator();
    sb.addInt("Count", count);
    sb.addSeparator();
    sb.addInt("Bars", bars);
    sb.addSeparator();
    sb.addInt("Loops", numberOfLoops);
    sb.addSeparator();
    sb.addStr("Unknown OnOff1", SparkHelper::intToHex(unknownOnOff1));
    sb.addSeparator();
    sb.addStr("Unknown OnOff2", SparkHelper::intToHex(unknownOnOff2));
    sb.endStr();

    event_.type_ = MSG_TYPE_LOOPER_STATUS;
}

void SparkStreamReader::readTapTempo() {
    float bpm = readFloat();
    if (parseError_) return;

    sb.startStr();
    sb.addFloat("BPM", bpm, "python");
    sb.endStr();
    event_.type_ = MSG_TYPE_TAP_TEMPO;
}

void SparkStreamReader::readMeasure() {
    float measure = readFloat();
    if (parseError_) return;
    event_.measure_ = measure;
    event_.fields_ |= SparkProtocolEvent::MEASURE;

    sb.startStr();
    sb.addFloat("Measure", measure, "python");
    sb.endStr();
    event_.type_ = MSG_TYPE_MEASURE;
}

void SparkStreamReader::readTuner() {
    byte note = readByte();
    float offset = readFloat();
    if (parseError_) return;
    event_.note_ = note;
    event_.noteOffset_ = offset;
    event_.fields_ |= SparkProtocolEvent::TUNER;

    sb.startStr();
    sb.addInt("Note", note);
    sb.addFloat("Offset", offset, "python");
    sb.endStr();
    event_.type_ = MSG_TYPE_TUNER_OUTPUT;
}

void SparkStreamReader::readTunerOnOff() {
    // Read object
    boolean isOn = readOnOff();
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addBool("Tuner mode", isOn);
    sb.endStr();

    // Set values
    if (isOn) {
        event_.type_ = MSG_TYPE_TUNER_ON;
    } else {
        event_.type_ = MSG_TYPE_TUNER_OFF;
    }
}

void SparkStreamReader::readPresetRequest() {
    int type = readByte();
    if (parseError_) return;
    if (type == 1) {
        event_.type_ = MSG_REQ_CURR_PRESET;
    } else {
        int presetNum = readByte();
        if (parseError_) return;
        DEBUG_PRINTF("Request for preset %d\n", presetNum + 1);
        switch (presetNum) {
        case 0:
            event_.type_ = MSG_REQ_PRESET1;
            break;
        case 1:
            event_.type_ = MSG_REQ_PRESET2;
            break;
        case 2:
            event_.type_ = MSG_REQ_PRESET3;
            break;
        case 3:
            event_.type_ = MSG_REQ_PRESET4;
            break;
        default:
            DEBUG_PRINTF("Unknown preset number request: %d\n", presetNum);
            break;
        }
    }
}

void SparkStreamReader::readAmpStatus() {

    // 0a ?
    readByte();
    // 01 (always 01?)
    readByte();
    // 01 (powered(?))
    bool isBatteryPowered = readByte() == 0x01 ? true : false;
    // 00 (discharging) 01 (constant power) 02 (charging) 03 (full charged)
    int chargingStatus = readByte();
    // CD 0f CD (4045) (Battery level)
    // CD 06 73 (1651) (?)
    // 20  (?)
    // Default value when power cable is connected
    int batteryLevel = readInt();
    // Unknown UINT16/int and last byte
    readInt();
    readInt();

    if (parseError_) return;
    event_.batteryPowered_ = isBatteryPowered;
    event_.batteryLevel_ = batteryLevel;
    event_.chargingStatus_ = chargingStatus;
    event_.fields_ |= SparkProtocolEvent::AMP_STATUS;
    event_.type_ = MSG_TYPE_AMPSTATUS;
}

void SparkStreamReader::readSerialNumber() {
    string serialNumber = readString();
    if (parseError_) return;
    // Serial number seems to come with additional F7 character at the end
    serialNumber = serialNumber.substr(0, serialNumber.length() - 1);

    // Build string representations
    sb.startStr();
    sb.addStr("Serial Number", serialNumber);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_AMP_SERIAL;
    event_.ampSerial_ = std::move(serialNumber);
    event_.fields_ |= SparkProtocolEvent::AMP_SERIAL;
}

void SparkStreamReader::readInputVolume() {
    // Read object
    float volume = readFloat();
    if (parseError_) return;
    // Build string representations
    sb.startStr();
    sb.addFloat("Input Volume", volume);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_INPUT_VOLUME;
    event_.inputVolume_ = volume;
    event_.fields_ |= SparkProtocolEvent::INPUT_VOLUME;
}

boolean SparkStreamReader::structureData(bool processHeader) {

    ByteVector blockContent;
    blockContent.clear();
    message.clear();

    for (auto block : unstructuredData) {

        // DEBUG_PRINTVECTOR(block);

        int blockLength;
        if (processHeader) {
            if (block.size() < 16) return false;
            blockLength = block[6];
        } else {
            blockLength = block.size();
        }
        int dataSize = block.size();
        // DEBUG_PRINTF("Read block size %d, %d\n", blockLength, dataSize);
        if (dataSize != blockLength) {
            DEBUG_PRINTF("Data is of size %d and reports %d\n", dataSize, blockLength);
            Serial.println("Corrupt block:");
            for (auto by : block) {
                Serial.print(SparkHelper::intToHex(by).c_str());
            }
            Serial.println();
        }
        // DEBUG_PRINTLN("Sizes match");
        ByteVector chunk;
        if (processHeader) {
            // Cut away header
            chunk.assign(block.begin() + 16, block.end());
        } else {
            chunk.assign(block.begin(), block.end());
        }

        for (auto chunkByte : chunk) {
            blockContent.push_back(chunkByte);
        } // FOR chunkByte

        // DEBUG_PRINTLN("Pushed chunk bytes to block content");
    } // FOR block
    DEBUG_PRINTLN();
    // DEBUG_PRINTLN("...Processed");

    if (blockContent.size() < 2 || blockContent[0] != 0xF0 || blockContent[1] != 0x01) {
        Serial.println("Invalid block start, ignoring all data");
        return false;
    }

    // DEBUG_PRINTLN("Data seems correct");
    //  and split them into chunks now, splitting on each f7
    vector<ByteVector> chunks;
    chunks.clear();
    ByteVector chunkTemp = {};
    for (byte by : blockContent) {
        chunkTemp.push_back(by);
        if (by == 0xf7) {
            chunks.push_back(chunkTemp);
            chunkTemp = {};
        }
    }

    ByteVector concatData;
    int expectedChunk = 0;
    int expectedCount = 0;
    byte expectedCmd = 0;
    byte expectedMessageNum = 0;
    for (const auto &chunk : chunks) {
        if (chunk.size() < 7 || chunk[0] != 0xF0 || chunk[1] != 0x01) {
            return false;
        }
        byte thisCmd = chunk[4];
        byte thisSubCmd = chunk[5];
        ByteVector data7bit = {};
        data7bit.assign(chunk.begin() + 6, chunk.end() - 1);

        CmdData currData;
        currData.msgNum = chunk[2];
        currData.cmd = thisCmd;
        currData.subcmd = thisSubCmd;
        currData.data = convertDataTo8bit(data7bit);
        if ((thisCmd == 0x01 || thisCmd == 0x03) && thisSubCmd == 0x01) {
            if (currData.data.size() < 3) return false;
            const int count = currData.data[0];
            const int index = currData.data[1];
            if (expectedChunk == 0) {
                expectedCount = count;
                expectedCmd = thisCmd;
                expectedMessageNum = chunk[2];
            }
            if (count < 1 || count != expectedCount || index != expectedChunk ||
                thisCmd != expectedCmd || chunk[2] != expectedMessageNum ||
                currData.data[2] != currData.data.size() - 3) {
                return false;
            }
            concatData.insert(concatData.end(), currData.data.begin() + 3, currData.data.end());
            ++expectedChunk;
            if (expectedChunk == expectedCount) {
                currData.data = std::move(concatData);
                message.push_back(currData);
                concatData.clear();
                expectedChunk = 0;
            }
        } else {
            if (expectedChunk != 0 && thisCmd != 0x04 && thisCmd != 0x05) return false;
            message.push_back(currData);
        }
    }

    return expectedChunk == 0 && !chunks.empty();
}

void SparkStreamReader::setInterpreter(const ByteVector &_msg) {
    msgData = _msg;
    msgPos = 0;
}

int SparkStreamReader::runInterpreter(byte _cmd, byte _subCmd) {
    // Message from APP to AMP
    if (_cmd == 0x01) {
        switch (_subCmd) {
        case 0x01:
            DEBUG_PRINTLN("01 01 - Reading preset");
            readPreset();
            break;
        case 0x04:
            DEBUG_PRINTLN("01 04 - Reading effect param");
            readEffectParameter();
            break;
        case 0x06:
            DEBUG_PRINTLN("01 06 - Reading effect");
            readEffect();
            break;
        case 0x15:
            DEBUG_PRINTLN("01 15 - Reading effect on/off");
            readEffectOnOff();
            break;
        case 0x38:
            DEBUG_PRINTLN("01 38 - Change to different preset");
            readHardwarePreset();
            break;
        default:
            DEBUG_PRINTF("%02x %02x - not handled: ", _cmd, _subCmd);
            DEBUG_PRINTVECTOR(msgData);
            DEBUG_PRINTLN();
            break;
        }

    }
    // Request to AMP
    else if (_cmd == 0x02) {
        DEBUG_PRINTLN("Reading request from Amp");
        switch (_subCmd) {
        case 0x23:
            DEBUG_PRINTLN("Found request for serial number");
            event_.type_ = MSG_REQ_SERIAL;
            break;
        case 0x2F:
            DEBUG_PRINTLN("Found request for firmware version");
            event_.type_ = MSG_REQ_FW_VER;
            break;
        case 0x2A:
            DEBUG_PRINTLN("Found request for hw checksum");
            event_.type_ = MSG_REQ_PRESET_CHK;
            break;
        case 0x10:
            DEBUG_PRINTLN("Found request for hw preset number");
            event_.type_ = MSG_REQ_CURR_PRESET_NUM;
            break;
        case 0x01:
            DEBUG_PRINTLN("Found request for current preset");
            readPresetRequest();
            break;
        case 0x71:
            DEBUG_PRINTLN("Found request for 02 71");
            event_.type_ = MSG_REQ_AMP_STATUS;
            break;
        case 0x72:
            DEBUG_PRINTLN("Found request for 02 72");
            event_.type_ = MSG_REQ_72;
            break;
        default:
            DEBUG_PRINTF("Found invalid request: %02x \n", _subCmd);
            event_.type_ = MSG_REQ_INVALID;
            break;
        }
    }
    // Message from AMP to APP
    else if (_cmd == 0x03) {
        switch (_subCmd) {
        case 0x01:
            DEBUG_PRINTLN("03 01 - Reading preset");
            readPreset();
            break;
        case 0x2a:
            DEBUG_PRINTLN("03 2A - Reading HW checksums");
            readHWChecksums(0x2a);
            break;
        case 0x2b:
            DEBUG_PRINTLN("03 2B - Reading HW checksums");
            readHWChecksums(0x2b);
            break;
        case 0x06:
            DEBUG_PRINTLN("03 06 - Reading effect");
            readEffect();
            break;
        case 0x11:
            DEBUG_PRINTLN("03 11 - Reading amp name");
            readAmpName();
            break;
        case 0x15:
            DEBUG_PRINTLN("03 15 - Reading effect on/off");
            readEffectOnOff();
            break;
        case 0x1a:
            DEBUG_PRINTLN("03 1A - Reading preset information");
            readPresetInfo();
            break;
        case 0x23:
            DEBUG_PRINTLN("03 23 - Reading serial number");
            readSerialNumber();
            break;
        case 0x27:
            DEBUG_PRINTLN("03 27 - Storing HW preset");
            readStoreHardwarePreset();
            break;
        case 0x37:
            DEBUG_PRINTLN("03 37 - Reading effect param");
            readEffectParameter();
            break;
        case 0x38:
        case 0x10:
            DEBUG_PRINTLN("03 38/10 - Reading HW preset");
            readHardwarePreset();
            break;
        case 0x63:
            DEBUG_PRINTLN("03 63 - Reading Tap Tempo");
            readTapTempo();
            break;
        case 0x64:
            DEBUG_PRINTLN("03 64 - Reading Tuner Output");
            readTuner();
            break;
        case 0x65:
            DEBUG_PRINTLN("03 65 - Tuner On/Off");
            readTunerOnOff();
            break;
        case 0x6B:
            DEBUG_PRINTLN("03 6B - Reading Input Volume");
            readInputVolume();
            break;
        case 0x71:
            DEBUG_PRINTLN("03 71 - Reading Amp Status");
            readAmpStatus();
            break;
        case 0x75:
            DEBUG_PRINTLN("03 75 - Reading Looper Record Status");
            readLooperCommand();
            break;
        case 0x76:
            DEBUG_PRINTLN("03 76 - Reading Looper settings");
            readLooperSettings();
            break;
        case 0x77:
            DEBUG_PRINTLN("03 77 - Reading current measure");
            readMeasure();
            break;
        case 0x78:
            DEBUG_PRINTLN("03 78 - Reading current Looper status");
            readLooperStatus();
            break;
        default:
            DEBUG_PRINTF("%02x %02x - not handled: ", _cmd, _subCmd);
            DEBUG_PRINTVECTOR(msgData);
            DEBUG_PRINTLN();
            break;
        }
    }
    // Acknowledgement
    else if (_cmd == 0x04 || _cmd == 0x05) {
        DEBUG_PRINT("ACK number ");
        byte lastMessageNum = event_.number_;
        DEBUG_PRINTLN(lastMessageNum);
        byte detail = 0x00; // detail is only used for Acks received from Amp
        AckData ack;
        ack.msgNum = lastMessageNum;
        ack.cmd = _cmd;
        ack.subcmd = _subCmd;
        event_.acknowledgments_.push_back(ack);
        DEBUG_PRINTF("Acknowledgment for command %02x %02x\n", _cmd, _subCmd);
    } else {
        // unprocessed command (likely the initial ones sent from the app
        DEBUG_PRINTF("Unprocessed: %02x, %02x - ", _cmd,
                     _subCmd);
        DEBUG_PRINTVECTOR(msgData);
        DEBUG_PRINTLN();
    }

    return 1;
}

tuple<bool, byte, byte> SparkStreamReader::needsAck(const ByteVector &blk) {

    if (blk.size() < 22) { // Block is too short, does not need acknowledgement
        return tuple<bool, byte, byte>(false, 0, 0);
    }
    byte direction[2] = {blk[4], blk[5]};
    byte lastMessageNum = blk[18];
    byte cmd = blk[20];
    byte subCmd = blk[21];

    byte msgToSpark[2] = {0x53, 0xFE};
    int msgToSparkCompare = memcmp(direction, msgToSpark, sizeof(direction));
    if (msgToSparkCompare == 0) {
        if (cmd == 0x01 && subCmd != 0x04) {
            // the app sent a message that needs a response
            return tuple<bool, byte, byte>(true, lastMessageNum, subCmd);
        }
    }

    return tuple<bool, byte, byte>(false, 0, 0);
}

AckData SparkStreamReader::takeAck() {
    AckData lastAck;
    if (!event_.acknowledgments_.empty()) {
        lastAck = event_.acknowledgments_.front();
        event_.acknowledgments_.erase(event_.acknowledgments_.begin());
    }
    return lastAck;
}

void SparkStreamReader::preProcessBlock(const ByteVector &blk) {

    // Special behavior: When receiving messages from Spark APP, blocks might be split into two.
    // This will reassemble the block by appending to the previous one.

    // Iterate through block and split into F001/F7 chunks into response.

    // A new response must begin with a Spark frame.
    if (response.empty()) {
        if (blockIsStarted(blk)) {
            lastReadByte = endMarker;
        } else {
            DEBUG_PRINTLN("Incomplete fragment found, ignoring.");
            return;
        }
    }

    for (byte value : blk) {
        if (lastReadByte == endMarker) response.emplace_back();
        response.back().push_back(value);
        lastReadByte = value;
    }
}

bool SparkStreamReader::blockIsStarted(const ByteVector &blk) {
    if (blk.size() < 2)
        return false;
    bool newStart = (blk[0] == 0xF0 && blk[1] == 0x01);

    return newStart;
}

MessageProcessStatus SparkStreamReader::processBlock(ByteVector &blk) {

    MessageProcessStatus retValue = MSG_PROCESS_RES_INCOMPLETE;
    bool msgToSpark = false;
    bool msgFromSpark = true;

    /*
        DEBUG_PRINTLN("Processing block");
        DEBUG_PRINTVECTOR(blk);
        DEBUG_PRINTLN();
    */
    // Process:
    // 1. Remove 01FE header if present
    // 2. Build command (response) vector by splitting blocks into F001...F7 blocks

    // Remove 01FE header
    if (blk.empty() && response.empty()) {
        return retValue;
    }

    if (blk.size() > 16 && blk[0] == 0x01 && blk[1] == 0xFE) {
        // Block starts with 01FE and is long enough
        // Read meta data of block
        int blkLength = blk[6];
        byte dir[2] = {blk[4], blk[5]};

        msgToSpark = dir[0] == 0x53 && dir[1] == 0xFE;
        msgFromSpark = dir[0] == 0x41 && dir[1] == 0xFF;

        // Cut off header after extracting information
        blk.erase(blk.begin(), blk.begin() + 16);
    }
    size_t bufferedBytes = 0;
    for (const auto &chunk : response) {
        bufferedBytes += chunk.size();
    }
    if (blk.size() > SparkProtocolLimits::MAX_BUFFERED_BYTES - bufferedBytes) {
        clearMessageBuffer();
        return MSG_PROCESS_RES_INVALID;
    }
    // FROM HERE NO HEADER IS PRESENT ANYMORE and blk should start with F001 (after preprocessing)

    // Cut blk into chunks and append to response
    if (!blk.empty()) preProcessBlock(blk);

    if (response.size() > SparkProtocolLimits::MAX_BUFFERED_CHUNKS) {
        clearMessageBuffer();
        return MSG_PROCESS_RES_INVALID;
    }
    if (response.size() == 0) {
        return retValue;
    }

    // Other messages must not wait behind a preset response.
    bool hasPreset = false;
    bool presetIncomplete = false;
    for (const auto &chunk : response) {
        if (!isValidBlockWithoutHeader(chunk) || chunk.size() < 10 ||
            (chunk[4] != 0x01 && chunk[4] != 0x03) || chunk[5] != 0x01) continue;
        hasPreset = true;
        presetIncomplete = chunk[8] + 1 != chunk[7];
    }
    if (hasPreset) {
        vector<ByteVector> separate;
        bool acknowledgments = false;
        for (auto it = response.begin(); it != response.end();) {
            if (!isValidBlockWithoutHeader(*it)) {
                ++it;
                continue;
            }
            const bool preset = ((*it)[4] == 0x01 || (*it)[4] == 0x03) && (*it)[5] == 0x01;
            const bool ack = (*it)[4] == 0x04 || (*it)[4] == 0x05;
            if (!preset && (separate.empty() || (acknowledgments && ack))) {
                acknowledgments = ack;
                separate.push_back(std::move(*it));
                it = response.erase(it);
                if (!ack) break;
            } else {
                ++it;
            }
        }
        if (!separate.empty()) {
            event_.clear();
            setMessage(separate);
            readMessage(false);
            if (parseError_) {
                clearMessageBuffer();
                return MSG_PROCESS_RES_INVALID;
            }
            lastReadByte = response.empty() ? 0 : response.back().back();
            return separate.front()[4] == 0x02 ? MSG_PROCESS_RES_REQUEST : MSG_PROCESS_RES_COMPLETE;
        }
    }
    if (presetIncomplete) {
        return MSG_PROCESS_RES_INCOMPLETE;
    }

    // Check if last block is final and which command
    ByteVector currentBlock = response.back();
    if (!(isValidBlockWithoutHeader(currentBlock))) {
        if (currentBlock.back() == endMarker) {
            clearMessageBuffer();
            return MSG_PROCESS_RES_INVALID;
        }
        return retValue;
    }

    byte cmd = currentBlock[4];
    byte subCmd = currentBlock[5];

    // Check if currentBlock is last block of command
    // If we don't have a 01 or 03 command with 01/10/38 sub command, we are ready to process
    if ((cmd != 0x01 && cmd != 0x03) || (subCmd != 01 && subCmd != 10 && subCmd != 38)) {
        msgLastBlock = true;
    }
    // Multi-chunk message
    else {
        if (currentBlock.size() < 10) {
            clearMessageBuffer();
            return MSG_PROCESS_RES_INVALID;
        }
        int numChunks = currentBlock[7];
        int thisChunk = currentBlock[8];
        if ((thisChunk + 1) == numChunks) {
            msgLastBlock = true;
        }
    }

    // Process data if the block just analyzed was the last
    if (msgLastBlock) {
        msgLastBlock = false;
        event_.clear();
        setMessage(response);
        bool presetMessage = false;
        for (const auto &chunk : response) {
            if (chunk.size() >= 6 && chunk[4] == 0x03 && chunk[5] == 0x01)
                presetMessage = true;
        }
#if defined(DEBUG_VERBOSE_PRESET_DATA)
        presetMessage = false;
#endif
        if (presetMessage) {
            DEBUG_PRINTLN("Received preset response.");
        } else {
            DEBUG_PRINT("Message received: ");
            for (const auto &chunk : response) {
                DEBUG_PRINTVECTOR(chunk);
                DEBUG_PRINTLN();
            }
        }

        readMessage(false);
        if (parseError_) {
            event_.clear();
            clearMessageBuffer();
            return MSG_PROCESS_RES_INVALID;
        }
        response.clear();
        lastReadByte = 0x00;
        retValue = MSG_PROCESS_RES_COMPLETE;
    } // msgLastBlock

    // Message is not complete, has not been processed yet
    // if request was an initiating one from the app, return value for INITIAL message,
    // so SparkDataControl knows how to notify.
    // so notifications will be triggered
    if (cmd == 0x02) {
        retValue = MSG_PROCESS_RES_REQUEST;
    }

    return retValue;
}

void SparkStreamReader::interpretData() {
    for (auto msgData : message) {
        int thisCmd = msgData.cmd;
        int thisSubCmd = msgData.subcmd;
        ByteVector thisData = msgData.data;

        event_.number_ = msgData.msgNum;
        if (thisCmd != 0x04 && thisCmd != 0x05) {
            event_.fields_ |= SparkProtocolEvent::MESSAGE_NUMBER;
        }
        setInterpreter(thisData);
        runInterpreter(thisCmd, thisSubCmd);
        if (parseError_) return;
    }
    for (auto it = message.rbegin(); it != message.rend(); ++it) {
        if (it->cmd != 0x04 && it->cmd != 0x05) {
            event_.number_ = it->msgNum;
            return;
        }
    }
    if (!message.empty()) event_.fields_ |= SparkProtocolEvent::MESSAGE_NUMBER;
    // message.clear();
}

vector<CmdData> SparkStreamReader::readMessage(bool processHeader) {
    if (structureData(processHeader)) {
        interpretData();
    } else {
        parseError_ = true;
    }
    return message;
}

bool SparkStreamReader::isValidBlockWithoutHeader(const ByteVector &blk) {

    // Checks done:
    // 1. Block contains the header and end marker
    // 2. Block starts with F0 01
    // 3. Block ends with F7

    if (blk.size() < 7)
        return false;
    if (blk[0] != 0xF0 || blk[1] != 0x01)
        return false;
    if (blk.back() != 0xF7)
        return false;

    return true;
}

int SparkStreamReader::readInt() {

    int result = 0;
    byte first = readByte();
    byte major = 0;
    byte minor = 0;
    // If int value is greater than 128 it is prefixed with 0xCC
    switch (first) {
    case 0xCC:
    case 0xD0:
        result = readByte();
        break;
    case 0xCD:
        major = readByte();
        minor = readByte();
        result = (major << 8 | minor);
        break;
    default:
        result = first;
        break;
    }

    return result;
}

unsigned int SparkStreamReader::readInt16() {
    // Read the following two bytes as INT
    // INT is prefixed with 0xCD
    byte prefix = readByte();
    byte major = readByte();
    byte minor = readByte();
    unsigned int result = (major << 8 | minor);
    return result;
}

void SparkStreamReader::clearMessageBuffer() {
    DEBUG_PRINTLN("Clearing response buffer.");
    response.clear();
    event_.clear();
    lastReadByte = 0;
    msgLastBlock = false;
    parseError_ = false;
}

ByteVector SparkStreamReader::convertDataTo8bit(ByteVector input) {
    int chunkLength = input.size();
    // DEBUG_PRINT("Chunk_len:");
    // DEBUG_PRINTLN(chunkLength);
    int numOfSequences = int((chunkLength + 7) / 8);
    ByteVector data8bit = {};

    for (int thisSequence = 0; thisSequence < numOfSequences; thisSequence++) {
        int seqLength = min(8, chunkLength - (thisSequence * 8));
        ByteVector seq = {};
        byte bit8 = input[thisSequence * 8];
        for (int ind = 0; ind < seqLength - 1; ind++) {
            byte dat = input[thisSequence * 8 + ind + 1];
            if ((bit8 & (1 << ind)) == (1 << ind)) {
                dat |= 0x80;
            }
            seq.push_back(dat);
        }
        for (auto by : seq) {
            data8bit.push_back(by);
        }
    }
    return data8bit;
}

void SparkStreamReader::readAmpName() {
    string ampName = readPrefixedString();
    if (parseError_) return;

    // Build string representations
    sb.startStr();
    sb.addStr("Amp Name", ampName);
    sb.endStr();

    // Set values
    event_.type_ = MSG_TYPE_AMP_NAME;
    event_.ampName_ = std::move(ampName);
    event_.fields_ |= SparkProtocolEvent::AMP_NAME;
}
