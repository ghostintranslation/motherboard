#ifndef InputButton_h
#define InputButton_h

#include "Input.h"

namespace mb {

// Callback types for short and long press events
typedef void (*ButtonPressCallback)();

class InputButton : public Input {
private:
    uint16_t _onThreshold;
    uint16_t _offThreshold;
    bool     _isCurrentlyOn;

    // Configurable long-press duration (ms)
    unsigned long _longPressMs;

    // Timestamp (millis) when the button was last pressed down
    unsigned long _pressStartMs;

    // Separate callbacks for short and long press
    ButtonPressCallback _onShortPressCallback;
    ButtonPressCallback _onLongPressCallback;

    // Whether a long-press has already been fired for the current hold
    bool _longPressFired;

    // Timestamp (millis) when the button state last changed (used for debouncing)
    unsigned long _lastStateChangeMs;
    static const unsigned long DEBOUNCE_DELAY_MS = 50;

public:
    // For a 0=ON, 65535=OFF setup:
    //   onThreshold  = 25600 (value must go very low to register as pressed)
    //   offThreshold = 38400 (value must rise higher to register as released)
    //   longPressMs  = 1000  (hold duration that counts as a long press)
    InputButton(int channel,
                uint16_t onThresh    = 25600,
                uint16_t offThresh   = 38400,
                unsigned long longMs = 1000)
        : Input(channel),
          _onThreshold(onThresh),
          _offThreshold(offThresh),
          _isCurrentlyOn(false),
          _longPressMs(longMs),
          _pressStartMs(0),
          _onShortPressCallback(nullptr),
          _onLongPressCallback(nullptr),
          _longPressFired(false),
          _lastStateChangeMs(0)
    {
        smooth(0.0f);
    }

    Type getType() const override { return TYPE_BUTTON; }

    // -------------------------------------------------------
    // Register callbacks
    // -------------------------------------------------------

    // Called when the button is released after a SHORT press (< longPressMs)
    void onShortPress(ButtonPressCallback cb) { _onShortPressCallback = cb; }

    // Called as soon as the hold duration reaches longPressMs (before release)
    void onLongPress(ButtonPressCallback cb)  { _onLongPressCallback  = cb; }

    // -------------------------------------------------------
    // transformValue is called from the ISR-driven timer —
    // keep it lightweight; millis() is safe on RP2040.
    // -------------------------------------------------------
    uint16_t transformValue(uint16_t rawVal) override {
        unsigned long now = millis();
        bool wasOn = _isCurrentlyOn;

        // Apply debounce lockout time window to avoid contact bounces
        if (now - _lastStateChangeMs >= DEBOUNCE_DELAY_MS) {
            // Hysteresis: latch on below onThreshold, latch off above offThreshold
            if (!_isCurrentlyOn && rawVal < _onThreshold) {
                _isCurrentlyOn = true;
                _lastStateChangeMs = now;
            } else if (_isCurrentlyOn && rawVal > _offThreshold) {
                _isCurrentlyOn = false;
                _lastStateChangeMs = now;
            }
        }

        // Rising edge — button just pressed
        if (!wasOn && _isCurrentlyOn) {
            _pressStartMs   = millis();
            _longPressFired = false;
        }

        // While held — check for long-press threshold
        if (_isCurrentlyOn && !_longPressFired) {
            if (millis() - _pressStartMs >= _longPressMs) {
                _longPressFired = true;
                if (_onLongPressCallback) _onLongPressCallback();
            }
        }

        // Falling edge — button just released
        if (wasOn && !_isCurrentlyOn) {
            if (!_longPressFired) {
                // Released before long-press threshold → short press
                if (_onShortPressCallback) _onShortPressCallback();
            }
            _longPressFired = false;
        }

        return _isCurrentlyOn ? 65535 : 0;
    }

    bool isPressed() const {
        return getValue() > 0;
    }
};

} // namespace mb

#endif