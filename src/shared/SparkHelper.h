/*
 * SparkDataControl.cpp
 *
 *  Created on: 19.08.2021
 *      Author: stangreg
 */

#ifndef SPARK_HELPER_H // include guard
#define SPARK_HELPER_H

#include <array>
#include <iomanip>
#include <vector>
// #include <sstream>
#include <cstdio>
#include <string>
#include <Arduino.h>

using namespace std;
using ByteVector = vector<byte>;

/** @brief Helpers for byte vectors, hexadecimal conversion and diagnostics. */
class SparkHelper {

private:
public:
    // Convert a string to a ByteVector
    // static ByteVector HexToBytes(const string& hex);
    // Convert a string hex item to a byte
    /** Convert a hexadecimal string to one byte. */
    static byte HexToByte(const string &hex);
    /** Convert hexadecimal text into bytes. */
    static ByteVector hexStringToByteVector(const string &hexString);
    // Internal test function
    static ByteVector stripHeader(ByteVector input);

    // Convert a byte array to a string
    // static string hexStr(byte *data, int len);
    // convert a byte to a string hex representation
    static string intToHex(byte by);
    // print a vector of byte vectors;
    static void printDataAsHexString(const vector<ByteVector> &data);
    // Print a byte vector
    static void printByteVector(const ByteVector &vec);
    // get a byteVector from int value
    // static ByteVector bytes(int value);

    static int dataVectorNumOfBytes(const vector<ByteVector> &data);

    /** Search a byte vector for a subsequence. */
    static int searchSubVector(const ByteVector &vectorToSearchIn, const ByteVector &vectorToFind);
};

#endif
