/*
 * SparkKeyboardControl.h
 *
 *  Created on: 12.02.2024
 *      Author: steffen
 */

#ifndef SPARKKEYBOARDCONTROL_H_
#define SPARKKEYBOARDCONTROL_H_

#include <vector>
#include "../shared/SparkTypes.h"
#include "SparkPlatform.h"

using namespace std;

/** @brief Selects keyboard mappings and dispatches keys through SparkPlatform. */
class SparkKeyboardControl {
public:
	SparkKeyboardControl();
	virtual ~SparkKeyboardControl();

	const KeyboardMapping &getNextKeyboard();
	const KeyboardMapping &getPreviousKeyboard();
	const KeyboardMapping &getCurrentKeyboard() const;
	/** Send the mapped key and modifier only when a keyboard peer is connected. */
	void sendKey(const keyboardKeyDefinition &key, SparkPlatform &platform);
	bool changed() const { return changed_; }
	void resetChanged() { changed_ = false; }
	uint8_t lastPressed() const { return lastPressed_; }
	const string &lastPressedString() const { return lastPressedString_; }
	void resetLastPressed() { lastPressed_ = 0; lastPressedString_.clear(); }
	/** Return the mapping for a button/press, or nullptr if it is out of range. */
	static const keyboardKeyDefinition *keyboardKey(const KeyboardMapping &mapping, int button, bool longPress);


private:
	void init();
	vector<KeyboardMapping> keyboards;
	int currentKeyboardIndex = 0;
	bool changed_ = false;
	uint8_t lastPressed_ = 0;
	string lastPressedString_;

};

#endif /* SPARKKEYBOARDCONTROL_H_ */
