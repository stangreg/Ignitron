#ifndef SPARK_GPIO_MAPPING_H
#define SPARK_GPIO_MAPPING_H

#include "../../Config_Definitions.h"

namespace SparkGpioMapping {
PresetLedButtonNum getButtonNumber(ButtonGpio button);
FxType getFXIndexFromBtnGpio(ButtonGpio button);
LedGpio getLedGpio(int number, bool fxMode);
FxType getFXIndexFromButtonNumber(FxLedButtonNumber number);
}

#endif
