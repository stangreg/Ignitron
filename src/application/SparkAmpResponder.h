#ifndef SPARK_AMP_RESPONDER_H
#define SPARK_AMP_RESPONDER_H

#include "../protocol/SparkMessage.h"
#include "../protocol/SparkMessageType.h"
#include "preset/SparkPresetControl.h"

class SparkAmpResponder {
public:
    static bool build(MessageType type, byte sequence, const ByteVector &checksums,
                      SparkPresetControl &presets, SparkMessage &message, vector<CmdData> &response);
};

#endif
