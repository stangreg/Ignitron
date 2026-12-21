#ifndef SPARK_INPUT_PORT_H
#define SPARK_INPUT_PORT_H

#include <cstdint>
#include <vector>

class SparkInputPort {
public:
    enum Result { EMPTY, RECEIVED, INPUT_OVERFLOW };
    virtual ~SparkInputPort() = default;
    virtual bool init() = 0;
    virtual void push(const std::vector<uint8_t> &chunk) = 0;
    virtual void disconnect() = 0;
    virtual Result pop(std::vector<uint8_t> &chunk) = 0;
    virtual void clear() = 0;
    virtual void markOverflow() = 0;
};

#endif
