#include "SparkProtocolEvent.h"

void SparkProtocolEvent::clear() {
    fields_ = 0;
    type_ = MSG_TYPE_NONE;
    acknowledgments_.clear();
    preset_ = Preset{};
}

