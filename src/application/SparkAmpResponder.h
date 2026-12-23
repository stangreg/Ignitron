#ifndef SPARK_AMP_RESPONDER_H
#define SPARK_AMP_RESPONDER_H

#include "../protocol/SparkMessage.h"
#include "../protocol/SparkMessageType.h"
#include "preset/SparkPresetControl.h"

/** @brief Builds responses to supported AMP-mode requests using preset state. */
class SparkAmpResponder {
public:
    /** Return false when no valid response can be built for the request. */
    static bool build(MessageType type, byte sequence, const ByteVector &checksums,
                      SparkPresetControl &presets, SparkMessage &message, vector<CmdData> &response);
};

#endif
