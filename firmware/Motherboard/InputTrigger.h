#ifndef InputTrigger_h
#define InputTrigger_h

#include "Input.h"

namespace mb {

class InputTrigger : public Input {
private:
    uint16_t _onThreshold;
    uint16_t _offThreshold;
    bool _isCurrentlyOn;
    volatile bool _latchedOn; // Added to catch pulses between loops

public:
    InputTrigger(int channel, uint16_t onThresh = 50, uint16_t offThresh = 5) 
        : Input(channel), _onThreshold(onThresh), _offThreshold(offThresh), _isCurrentlyOn(false), _latchedOn(false) {
        smooth(0.0f);
    }

    Type getType() const override { return TYPE_TRIGGER; }

    uint16_t transformValue(uint16_t rawVal) override {
        if (_isCurrentlyOn && rawVal < _offThreshold) {
            _isCurrentlyOn = false;
        } 
        else if (!_isCurrentlyOn && rawVal > _onThreshold) {
            _isCurrentlyOn = true;
            _latchedOn = true; // Mark that a trigger happened
        }

        return _isCurrentlyOn ? 65535 : 0;
    }

    // New function: Returns true if a trigger happened since last check
    bool getLatchedAndReset() {
        if (_latchedOn) {
            _latchedOn = false;
            return true;
        }
        return false;
    }

    bool isOn() {
        return getValue() > 0;
    }

    void setLatched(){
      transformValue(UINT16_MAX);
    }
};

} // namespace mb

#endif
