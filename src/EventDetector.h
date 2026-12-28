
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "ClimbingEvent.h"

class EventDetector {
public:
    static constexpr size_t AXES = 8;
    static constexpr size_t WINDOW = 30;

    void reset();
    void addSample(const float sample[8]);

    bool ready() const {
        return count_ >= WINDOW;
    }

    bool shouldClassify() const;

    bool classify(
        ClimbingEvent& event,
        float& confidence,
        uint32_t& durationMs
    );

private:
    float ring_[WINDOW][AXES]{};
    float linear_[WINDOW * AXES]{};

    size_t next_ = 0;
    size_t count_ = 0;

    uint32_t samplesSinceInference_ = 0;

    static EventDetector* active_;

    static int getData(
        size_t offset,
        size_t length,
        float* out
    );
};
