#ifndef Input_h
#define Input_h

#include "MotherboardPins.h"

namespace mb {

typedef void (*ADCChangeCallback)(int newValue);

class Input {
protected:
  static int _s_muxPins[4];
  static uint16_t _s_adcValues[16];
  static uint16_t _s_lastValues[16];
  static Input *_s_instances[16];
  static byte _s_weights[16];
  static uint16_t _s_smoothFactors[16]; // Fixed-point: 0 to 1024
  static byte _s_sequence[256];
  static uint16_t _s_seqLength;
  static uint16_t _s_seqIndex;
  static bool _s_initialized;
  static struct repeating_timer _s_timer;
  // static bool autoCalibrationPinLevel = 0;
  static uint32_t autoCalibrationSamples;
  static uint16_t autoCalibrationMin;
  static uint16_t autoCalibrationMax;
  static float _s_scaleFactor;

  int _channel;
  ADCChangeCallback _onChangeCallback;

  // Virtual Hook: Default behavior is to return the value as-is
  virtual uint16_t transformValue(uint16_t rawVal) { return rawVal; }

  static void rebuildSequence() {
    int totalWeight = 0;
    for (int i = 0; i < 16; i++) {
      totalWeight += _s_weights[i];
    }

    // Sequence length matches total weight up to buffer capacity (256)
    _s_seqLength =
        (totalWeight > 256) ? 256 : (totalWeight > 0 ? totalWeight : 16);

    int accumulators[16] = {0};
    for (uint16_t step = 0; step < _s_seqLength; step++) {
      int bestChannel = 0;
      int maxAccum = -1000000;
      for (int i = 0; i < 16; i++) {
        accumulators[i] += _s_weights[i];
        if (accumulators[i] > maxAccum) {
          maxAccum = accumulators[i];
          bestChannel = i;
        }
      }
      _s_sequence[step] = (byte)bestChannel;
      // Subtract totalWeight to balance rate-multiplier additions and guarantee
      // every non-zero weight channel is allocated scan slots
      accumulators[bestChannel] -= totalWeight;
    }

    // Guard against index out of range if sequence length changed
    if (_s_seqIndex >= _s_seqLength) {
      _s_seqIndex = 0;
    }
  }

  // static void onTimer(uint alarm_num) {
  static bool onTimer(struct repeating_timer *t) {

    // hardware_alarm_set_target(alarm_num, time_us_64() + 20);

    byte channel = _s_sequence[_s_seqIndex];

    // 1. Read raw (natively 12-bit: 0 to 4095)
    uint16_t rawVal = analogRead(pins::MUX_ADC_PIN);

    // 2. Scale your sensor value to THAT calculated 5V ceiling (clamped and
    // scaled to 16-bit: 0 to 65535) using pre-calculated scale factor
    int32_t diff = (int32_t)rawVal - (int32_t)autoCalibrationMin;
    if (diff < 0)
      diff = 0;

    float floatCalibrated = (float)diff * _s_scaleFactor;
    if (floatCalibrated > 65535.0f) {
      floatCalibrated = 65535.0f;
    }
    uint16_t calibratedVal = (uint16_t)floatCalibrated;

    // 3. Transform (if instance exists and overrides)
    if (_s_instances[channel] != nullptr) {
      calibratedVal = _s_instances[channel]->transformValue(calibratedVal);
    }

    // 4. Smooth the transformed value in 16-bit space
    // Fixed-point EMA:
    // factor 1024 = 100% old value (max smooth)
    // factor 0    = 100% new value (no smooth)
    uint32_t f = _s_smoothFactors[channel];
    uint16_t filtered = (((uint32_t)calibratedVal * (1024 - f)) +
                         ((uint32_t)_s_adcValues[channel] * f)) >>
                        10;

    _s_adcValues[channel] = filtered;

    // Fast-toggling auto-calibration for channel 15 (switches on every sample
    // of channel 15)
    if (channel == pins::CALIBRATION_CHANNEL) {
      uint32_t f_cal = 921; // Smooth factor 0.9
      if ((autoCalibrationSamples % 2) == 0) {
        autoCalibrationMin = (((uint32_t)rawVal * (1024 - f_cal)) +
                              ((uint32_t)autoCalibrationMin * f_cal)) >>
                             10;
      } else {
        autoCalibrationMax = (((uint32_t)rawVal * (1024 - f_cal)) +
                              ((uint32_t)autoCalibrationMax * f_cal)) >>
                             10;
      }
      autoCalibrationSamples++;
      digitalWriteFast(pins::CALIBRATION_PIN, autoCalibrationSamples % 2);

      // Recalculate calibration ceiling and scale factor only when calibration
      // changes
      float rawMax5V = (autoCalibrationMax - autoCalibrationMin) * 1.44117647f +
                       autoCalibrationMin;
      float range = rawMax5V - autoCalibrationMin;
      if (range < 1.0f)
        range = 1.0f; // prevent division by zero
      _s_scaleFactor = 65535.0f / range;
    }

    _s_seqIndex = (_s_seqIndex + 1) % _s_seqLength;
    byte nextChannel = _s_sequence[_s_seqIndex];

    digitalWriteFast(_s_muxPins[0], nextChannel & 1);
    digitalWriteFast(_s_muxPins[1], nextChannel & 2);
    digitalWriteFast(_s_muxPins[2], nextChannel & 4);
    digitalWriteFast(_s_muxPins[3], nextChannel & 8);

    return true; // Keep repeating
  }

public:
  Input(int channel) : _channel(channel), _onChangeCallback(nullptr) {
    if (channel >= 0 && channel < 16) {
      _s_instances[channel] = this;
      _s_weights[channel] = 1;
      _s_smoothFactors[channel] = 921; // Default 0.8 smoothing
    }
  }

  enum Type { TYPE_ANALOG, TYPE_TRIGGER, TYPE_BUTTON, TYPE_SNAP };
  virtual Type getType() const { return TYPE_ANALOG; }

  virtual ~Input() {
    if (_channel >= 0 && _channel < 16 && _s_instances[_channel] == this) {
      _s_instances[_channel] = nullptr;
    }
  }

  static Input *getInstance(uint8_t channel) {
    return (channel < 16) ? _s_instances[channel] : nullptr;
  }

  static uint16_t getRawValue(uint8_t channel) {
    return (channel < 16) ? _s_adcValues[channel] : 0;
  }

  int getChannel() const { return _channel; }

  static void begin(int p1 = pins::MUX_S0, int p2 = pins::MUX_S1,
                    int p3 = pins::MUX_S2, int p4 = pins::MUX_S3) {
    if (_s_initialized)
      return;
    _s_muxPins[0] = p1;
    _s_muxPins[1] = p2;
    _s_muxPins[2] = p3;
    _s_muxPins[3] = p4;
    for (int i = 0; i < 4; i++)
      pinMode(_s_muxPins[i], OUTPUT);

    // Autocalibration reference setup
    pinMode(pins::CALIBRATION_PIN, OUTPUT);
    digitalWrite(pins::CALIBRATION_PIN, HIGH);

    analogReadResolution(12);
    rebuildSequence();

    // Use the SDK repeating timer to trigger the multiplexed scan loop
    add_repeating_timer_us(-20, onTimer, NULL, &_s_timer);
    _s_initialized = true;
  }

  void setPriority(byte weight) {
    if (_channel >= 0 && _channel < 16) {
      _s_weights[_channel] = (weight > 0) ? weight : 1;
      rebuildSequence();
    }
  }

  // value 0.0 (raw) to 0.999 (heavy smoothing)
  void smooth(float factor) {
    if (_channel >= 0 && _channel < 16) {
      if (factor < 0)
        factor = 0;
      if (factor > 0.9999f)
        factor = 0.9999f;
      _s_smoothFactors[_channel] = (uint16_t)(factor * 1024.0f);
    }
  }

  uint16_t getValue() const { return _s_adcValues[_channel]; }
  void onChange(ADCChangeCallback cb) { _onChangeCallback = cb; }

  // Polls all active ADC input instances and executes their onChange callback
  // in the main thread context if values have changed. This keeps callback
  // processing (like sending MIDI CC or LED writes) out of the ISR timer.
  static void update() {
    for (int i = 0; i < 16; i++) {
      if (_s_instances[i] != nullptr) {
        uint16_t currentVal = _s_adcValues[i];
        if (currentVal != _s_lastValues[i]) {
          if (_s_instances[i]->_onChangeCallback) {
            _s_instances[i]->_onChangeCallback(currentVal);
          }
          _s_lastValues[i] = currentVal;
        }
      }
    }
  }
};

// Inline static definitions (header-only safe across multiple translation units)
inline int Input::_s_muxPins[4] = {0};
inline uint16_t Input::_s_adcValues[16] = {0};
inline uint16_t Input::_s_lastValues[16] = {
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
inline Input *Input::_s_instances[16] = {nullptr};
inline byte Input::_s_weights[16] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
inline uint16_t Input::_s_smoothFactors[16] = {819};
inline byte Input::_s_sequence[256] = {0};
inline uint16_t Input::_s_seqLength = 16;
inline uint16_t Input::_s_seqIndex = 0;
inline bool Input::_s_initialized = false;
inline struct repeating_timer Input::_s_timer;
inline uint16_t Input::autoCalibrationMin = 0;
inline uint16_t Input::autoCalibrationMax = 4095;
inline uint32_t Input::autoCalibrationSamples = 0;
inline float Input::_s_scaleFactor = 16.0f; // Default scale factor (65535 / 4095)
// byte Input::autoCalibrationPinLevel = 0;

} // namespace mb

#endif