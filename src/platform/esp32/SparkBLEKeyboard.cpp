/*
 * SparkBLEKeyboard.cpp
 *
 *  Created on: 27.12.2021
 *      Author: steffen
 */

#include "SparkBLEKeyboard.h"

SparkBLEKeyboard::SparkBLEKeyboard() {
}

SparkBLEKeyboard::~SparkBLEKeyboard() {
}

void SparkBLEKeyboard::end() {
	NimBLEServer *pServer = NimBLEDevice::getServer();
	if (!pServer) {
		Serial.println("Cannot stop keyboard: BLE server unavailable");
		return;
	}
	pServer->advertiseOnDisconnect(false);
	Serial.println("Stopping advertising keyboard");
	if (!pServer->stopAdvertising()) Serial.println("Failed to stop keyboard advertising");
	for (uint16_t handle : pServer->getPeerDevices()) {
		if (!pServer->disconnect(handle)) Serial.println("Failed to disconnect keyboard peer");
	}
}

void SparkBLEKeyboard::start() {
	NimBLEServer *pServer = NimBLEDevice::getServer();
	if (!pServer) {
		Serial.println("Cannot start keyboard: BLE server unavailable");
		return;
	}
	pServer->advertiseOnDisconnect(true);
	Serial.println("Starting advertising keyboard");
	if (!pServer->startAdvertising()) Serial.println("Failed to start keyboard advertising");
}
