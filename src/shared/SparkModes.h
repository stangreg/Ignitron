#ifndef SPARK_MODES_H
#define SPARK_MODES_H

/** @file
 *  @brief Shared operating, Bluetooth, battery, effect and looper enumerations.
 */

/** @brief Battery indicator level, including the charging indicator. */
enum BatteryLevel {
    BATTERY_LEVEL_0,
    BATTERY_LEVEL_1,
    BATTERY_LEVEL_2,
    BATTERY_LEVEL_3,
    BATTERY_LEVEL_CHARGING = 9
};

/** @brief Amp battery charging or external-power state. */
enum BatteryChargingStatus {
    BATTERY_CHARGING_STATUS_DISCHARGING,
    BATTERY_CHARGING_STATUS_POWERED,
    BATTERY_CHARGING_STATUS_CHARGING,
    BATTERY_CHARGING_STATUS_FULL_CHARGED
};

/** @brief Indices of effects in a preset. */
enum FxType {
    INDEX_FX_NOISEGATE,
    INDEX_FX_COMP,
    INDEX_FX_DRIVE,
    INDEX_FX_AMP,
    INDEX_FX_MOD,
    INDEX_FX_DELAY,
    INDEX_FX_REVERB,
    INDEX_FX_INVALID = -1
};

/** @brief Button and presentation submode within an operation mode. */
enum SubMode {
    SUB_MODE_FX,
    SUB_MODE_PRESET,
    SUB_MODE_LOOPER,
    SUB_MODE_SPK_LOOPER,
    SUB_MODE_LOOP_CONFIG,
    SUB_MODE_LOOP_CONTROL,
    SUB_MODE_TUNER
};

/** @brief Startup role of the controller. */
enum OperationMode {
    SPARK_MODE_APP = 1,
    SPARK_MODE_AMP,
    SPARK_MODE_KEYBOARD
};

/** @brief Bluetooth transport selected for the AMP-mode server. */
enum BTMode {
    BT_MODE_BLE = 1,
    BT_MODE_SERIAL
};

/** @brief Amp families used by the application. */
enum AmpType {
    AMP_TYPE_40,
    AMP_TYPE_MINI,
    AMP_TYPE_GO,
    AMP_TYPE_2
};

/** @brief Spark looper protocol command values. */
enum LooperCommand {
    SPK_LOOPER_CMD_COUNTIN = 0x02,
    SPK_LOOPER_CMD_REC = 0x04,
    SPK_LOOPER_CMD_STOP_REC = 0x05,
    SPK_LOOPER_CMD_RETRY = 0x06,
    SPK_LOOPER_CMD_REC_COMPLETE = 0x07,
    SPK_LOOPER_CMD_PLAY = 0x08,
    SPK_LOOPER_CMD_STOP = 0x09,
    SPK_LOOPER_CMD_DELETE = 0x0A,
    SPK_LOOPER_CMD_DUB = 0x0B,
    SPK_LOOPER_CMD_STOP_DUB = 0x0C,
    SPK_LOOPER_CMD_UNDO = 0x0D,
    SPK_LOOPER_CMD_REDO = 0x0E
};

#endif
