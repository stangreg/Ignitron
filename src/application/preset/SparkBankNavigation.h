#ifndef SPARK_BANK_NAVIGATION_H
#define SPARK_BANK_NAVIGATION_H

#include "../../shared/SparkTypes.h"

/** @file
 *  @brief Navigation rules for custom and hardware preset banks.
 */

/** @brief Mutate pending bank indices, wrapping and respecting AMP mode. */
namespace SparkBankNavigation {

inline void increase(int &bank, int &hardwareBank, int customBanks,
                     int hardwareBanks, OperationMode mode) {
    if (bank == customBanks) {
        bank = 0;
        hardwareBank = 0;
    } else if (hardwareBank < hardwareBanks - 1) {
        ++hardwareBank;
    } else {
        ++bank;
    }
    if (mode == SPARK_MODE_AMP && bank == 0) {
        bank = customBanks > 0 ? 1 : 0;
    }
}

inline void decrease(int &bank, int &hardwareBank, int customBanks,
                     int hardwareBanks, OperationMode mode) {
    if (bank == 0 && hardwareBank == 0) {
        bank = customBanks;
        hardwareBank = hardwareBanks - 1;
    } else if (bank == 0) {
        --hardwareBank;
    } else {
        --bank;
    }
    if (mode == SPARK_MODE_AMP && bank == 0) {
        bank = customBanks;
    }
}

}

#endif
