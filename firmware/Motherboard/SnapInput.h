#ifndef SnapInput_h
#define SnapInput_h

#include "Input.h"

// SnapInput extends the base Input class to support storing multiple virtual values
// (e.g. for long-range and short-range parameters) with a soft takeover/catch mechanism.
// This prevents parameters from jumping when a physical potentiometer controls multiple ranges.
namespace mb {

class SnapInput : public Input {
private:
  int _numValues;             // Number of stored virtual parameter values
  uint16_t* _storedValues;    // Array holding the stored virtual values
  bool _isCaught;             // True if the physical pot has "caught" the virtual value for the current mode
  int _currentIndex;          // The currently active index (e.g. 0 = long range, 1 = short range)
  uint16_t _tolerance;        // Error margin to consider the pot "caught" (takeover threshold)

public:
  // Constructor: takes the ADC channel, tolerance threshold, and number of stored values
  SnapInput(int channel, uint16_t tolerance = 2048, int numValues = 2)
    : Input(channel), _numValues(numValues > 0 ? numValues : 1), _isCaught(false),
      _currentIndex(-1), _tolerance(tolerance) {
    _storedValues = new uint16_t[_numValues];
    for (int i = 0; i < _numValues; i++) {
      _storedValues[i] = 32768; // Default initial value (midpoint for 16-bit: 32768)
    }
  }

  Type getType() const override { return TYPE_SNAP; }

  // Destructor: cleans up dynamically allocated stored values
  ~SnapInput() {
    delete[] _storedValues;
  }

  // Switches the active parameter index (mode)
  void setCurrentIndex(int index) {
    if (index >= 0 && index < _numValues && index != _currentIndex) {
      // Save the current smoothed value of the active parameter back to _storedValues
      // to ensure mathematical continuity when it becomes inactive.
      if (_channel >= 0 && _channel < 16 && _currentIndex >= 0) {
        _storedValues[_currentIndex] = _s_adcValues[_channel];
      }

      _isCaught = false; // Reset catch state since the virtual value targets a new position
      _currentIndex = index;
      
      // Instantly load the stored value into parent class ADC buffers
      if (_channel >= 0 && _channel < 16) {
        _s_adcValues[_channel] = _storedValues[index];
        _s_lastValues[_channel] = _storedValues[index];
        
        // Notify the callback about the updated value immediately to prevent any delay
        if (_onChangeCallback) {
          _onChangeCallback(_storedValues[index]);
        }
      }
    }
  }

  // Returns the currently active mode/index
  int getCurrentIndex() const { return _currentIndex; }

  // Set the stored value directly for a specific mode index (useful on startup load)
  void setValueForIndex(int index, uint16_t val) {
    if (index >= 0 && index < _numValues) {
      _storedValues[index] = val;
    }
  }

  // Get the stored value for a specific mode index (returns smoothed active value or frozen inactive value)
  uint16_t getValueForIndex(int index) const {
    if (index >= 0 && index < _numValues) {
      if (index == _currentIndex) {
        return getValue(); // Returns the parent class's smoothed value
      } else {
        return _storedValues[index]; // Returns the frozen inactive value
      }
    }
    return 0;
  }

  uint16_t transformValue(uint16_t physicalVal) override {
    // Guard against ISR firing before setCurrentIndex() has selected an active slot
    if (_currentIndex < 0 || _currentIndex >= _numValues) {
      return physicalVal;
    }

    // If not currently caught, check if the physical value has crossed/reached the stored virtual value
    if (!_isCaught) {
      int diff = (int)physicalVal - (int)_storedValues[_currentIndex];
      if (abs(diff) <= _tolerance) {
        _isCaught = true;
      }
    }

    // If caught, the virtual value tracks the physical potentiometer's movements
    if (_isCaught) {
      _storedValues[_currentIndex] = physicalVal;
    }

    // Return the virtual parameter value (frozen until caught, then tracks)
    return _storedValues[_currentIndex];
  }
};

} // namespace mb

#endif
