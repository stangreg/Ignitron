/*
 * SparkBLEKeyboard.h
 *
 *  Created on: 27.12.2021
 *      Author: steffen
 */

#ifndef SPARKBLEKEYBOARD_H_
#define SPARKBLEKEYBOARD_H_


#include <Arduino.h>
#include <NimBleKeyboard.h>
#include <NimBLEDevice.h>

using namespace std;

/** @brief Adds advertising and peer-disconnect lifecycle to vendored BleKeyboard. */
class SparkBLEKeyboard: public BleKeyboard {
public:
	SparkBLEKeyboard();
	virtual ~SparkBLEKeyboard();

	/** Start advertising and allow advertising again after disconnect. */
	void start();
	/** Stop advertising and disconnect keyboard peers. */
	void end();
};

#endif /* SPARKBLEKEYBOARD_H_ */
