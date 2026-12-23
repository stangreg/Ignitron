#ifndef SPARK_GPIO_MAPPING_H
#define SPARK_GPIO_MAPPING_H

#include "../../Config_Definitions.h"

/** @file
 *  @brief Translate configured GPIO identifiers to button, LED and effect indices.
 */

/** @brief Mapping helpers shared by button and LED adapters. */
namespace SparkGpioMapping {
PresetLedButtonNum getButtonNumber(ButtonGpio button);
FxType getFXIndexFromBtnGpio(ButtonGpio button);
LedGpio getLedGpio(int number, bool fxMode);
FxType getFXIndexFromButtonNumber(FxLedButtonNumber number);
}

#endif
