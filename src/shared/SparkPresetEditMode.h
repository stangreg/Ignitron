#ifndef SPARK_PRESET_EDIT_MODE_H
#define SPARK_PRESET_EDIT_MODE_H

/** @file
 *  @brief Preset editing state shared by application and presentation.
 */

/** @brief Current preset editing operation. */
enum PresetEditMode {
    PRESET_EDIT_NONE,
    PRESET_EDIT_STORE,
    PRESET_EDIT_DELETE
};

#endif
