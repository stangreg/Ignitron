/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#include "SparkHelper.h"
#include "../Config_Definitions.h"
#include <algorithm>

using ByteVector = vector<byte>;

byte SparkHelper::HexToByte(const string &hex) {
    byte ret_byte;

    if (hex.length() <= 2) {
        ret_byte = (byte)strtol(hex.c_str(), NULL, 16);
    } else {
        Serial.println("Error in HexToByte: String too long");
        ret_byte = 0x00;
    }
    return ret_byte;
}

ByteVector SparkHelper::hexStringToByteVector(const string &hexString) {
    ByteVector outputVector = {};
    for (unsigned int i = 0; i < hexString.length(); i += 2) {
        string byteString = hexString.substr(i, 2);
        byte by = HexToByte(byteString);
        outputVector.push_back(by);
    }
    return outputVector;
}

ByteVector SparkHelper::stripHeader(ByteVector input) {
    int numberOfChunks = input[0];
    int length = 0;
    int start = 0;
    int end = 0;
    ByteVector currentVector;
    ByteVector output;
    for (int currentPos = 0; currentPos < input.size();) {
        length = input[currentPos + 2];
        start = currentPos + 3;
        end = min(start + length, (int)input.size());
        currentPos = end;
        currentVector.assign(input.begin() + start, input.begin() + end);
        for (auto by : currentVector) {
            output.push_back(by);
        }
        currentVector.clear();
    }
    DEBUG_PRINTLN("Pure Preset data:");
    DEBUG_PRINTVECTOR(output);
    DEBUG_PRINTLN();
    return output;
}

string SparkHelper::intToHex(byte by) {
    char hexString[20];
    int size = sizeof hexString;
    snprintf(hexString, size, "%02X", by);
    return hexString;
}

void SparkHelper::printDataAsHexString(const vector<ByteVector> &data) {
    for (auto elements : data) {
        for (auto by : elements) {
            char hexString[20];
            int size = sizeof hexString;
            snprintf(hexString, size, "%02X", by);
            Serial.print(hexString);
            Serial.print(" ");
        }
        Serial.println();
    }
}

void SparkHelper::printByteVector(const ByteVector &vec) {
    for (auto by : vec) {
        Serial.print(SparkHelper::intToHex(by).c_str());
    }
}

int SparkHelper::dataVectorNumOfBytes(const vector<ByteVector> &data) {
    int count = 0;
    for (auto vec : data) {
        count += vec.size();
    }
    return count;
}

int SparkHelper::searchSubVector(const ByteVector &vectorToSearchIn,
                                 const ByteVector &vectorToFind) {
    auto it = std::search(vectorToSearchIn.begin(), vectorToSearchIn.end(), vectorToFind.begin(), vectorToFind.end());
    return it - vectorToSearchIn.begin();
}
