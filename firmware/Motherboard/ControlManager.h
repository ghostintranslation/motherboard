#ifndef ControlManager_h
#define ControlManager_h

#include "Input.h"
#include "InputButton.h"
#include "InputTrigger.h"
#include "MotherboardPins.h"
#include "SnapInput.h"
#include <Arduino.h>

namespace mb {

/**
 * @class InputManager
 * @brief Unified interface for Motherboard front-panel inputs (pots, CVs,
 * buttons, triggers).
 *
 * Manages the 16-channel analog multiplexer:
 * - Channels 0 to 14: generic configurable user inputs
 * - Channel 15: dedicated hardware auto-calibration reference
 *
 * Features:
 * - Simple channel setup: setPot(), setCv(), setTrigger(), setButton()
 * - Thread-safe lock-free snapshots: get() for float [0.0f, 1.0f], getInt() for
 * raw [0, 65535]
 * - Debounced button events and latched trigger detection
 */
class InputManager {
public:
  /**
   * @brief Initialize multiplexer hardware, calibration, and timer.
   */
  static void begin(int p1 = pins::MUX_S0, int p2 = pins::MUX_S1,
                    int p3 = pins::MUX_S2, int p4 = pins::MUX_S3);

  /**
   * @brief Process callbacks and refresh lock-free snapshots for both cores.
   *        Call inside loop() on Core 0.
   */
  static void update();

  // ------------------------------------------------------------------------
  // Channel Configuration
  // ------------------------------------------------------------------------

  /**
   * @brief Configure channel as an analog potentiometer with smoothing.
   * @param channel Multiplexer channel (0 to 14)
   * @param smoothing Exponential moving average factor (0.0 = raw, 0.8 =
   * default, 0.99 = heavy)
   */
  static void setPot(uint8_t channel, float smoothing = 0.8f);

  /**
   * @brief Configure channel as a fast Control Voltage (CV) input.
   * @param channel Multiplexer channel (0 to 14)
   * @param priority Scan weighting priority (higher = scanned more frequently)
   */
  static void setCv(uint8_t channel, uint8_t priority = 16);

  /**
   * @brief Configure channel as a gate / trigger detector.
   * @param channel Multiplexer channel (0 to 14)
   * @param onThresh High threshold to trigger (default 12800)
   * @param offThresh Low threshold to reset (default 1280)
   * @param priority Scan priority for fast response (default 32)
   */
  static void setTrigger(uint8_t channel, uint16_t onThresh = 12800,
                         uint16_t offThresh = 1280, uint8_t priority = 32);

  /**
   * @brief Configure channel as a debounced push button with short/long press
   * support.
   * @param channel Multiplexer channel (0 to 14)
   * @param onThresh Threshold for pressed state (default 25600)
   * @param offThresh Threshold for released state (default 38400)
   * @param longPressMs Duration in ms to trigger long press (default 1000)
   */
  static void setButton(uint8_t channel, uint16_t onThresh = 25600,
                        uint16_t offThresh = 38400,
                        unsigned long longPressMs = 1000);

  // ------------------------------------------------------------------------
  // Reading Values (Lock-free, thread-safe on Core 0 and Core 1)
  // ------------------------------------------------------------------------

  /**
   * @brief Read normalized value as a float [0.0f, 1.0f].
   *        Thread-safe single-cycle SRAM lookup for Core 0 and Core 1.
   */
  static float get(uint8_t channel);

  /**
   * @brief Read raw calibrated 16-bit value [0, 65535].
   *        Thread-safe single-cycle SRAM lookup for Core 0 and Core 1.
   */
  static uint16_t getInt(uint8_t channel);

  // ------------------------------------------------------------------------
  // Triggers and Buttons
  // ------------------------------------------------------------------------

  /**
   * @brief Returns true if a trigger pulse was detected since the last check.
   *        Automatically resets the latch.
   */
  static bool isTriggered(uint8_t channel);

  /**
   * @brief Returns true if the channel (gate or button) is currently active.
   */
  static bool isPressed(uint8_t channel);

  // ------------------------------------------------------------------------
  // Event Callbacks
  // ------------------------------------------------------------------------

  static void onChange(uint8_t channel, ADCChangeCallback cb);
  static void onTrigger(uint8_t channel, ADCChangeCallback cb);
  static void onShortPress(uint8_t channel, ButtonPressCallback cb);
  static void onLongPress(uint8_t channel, ButtonPressCallback cb);

  // ------------------------------------------------------------------------
  // Low-level Instance Access
  // ------------------------------------------------------------------------
  static Input *getInput(uint8_t channel);

private:
  static Input *ensureInstance(uint8_t channel);
  static volatile float s_floatSnapshot[pins::MUX_AVAILABLE_INPUTS];
  static volatile uint16_t s_intSnapshot[pins::MUX_AVAILABLE_INPUTS];
};

// ============================================================================
// Inline Static Member Definitions
// ============================================================================

inline volatile float
    InputManager::s_floatSnapshot[pins::MUX_AVAILABLE_INPUTS] = {0.0f};
inline volatile uint16_t
    InputManager::s_intSnapshot[pins::MUX_AVAILABLE_INPUTS] = {0};

inline void InputManager::begin(int p1, int p2, int p3, int p4) {
  Input::begin(p1, p2, p3, p4);
}

inline void InputManager::update() {
  Input::update();

  // Refresh lock-free snapshots for both Core 0 and Core 1
  for (uint8_t i = 0; i < pins::MUX_AVAILABLE_INPUTS; i++) {
    uint16_t raw = Input::getRawValue(i);
    s_intSnapshot[i] = raw;
    s_floatSnapshot[i] = (float)raw / 65535.0f;
  }
}

inline Input *InputManager::ensureInstance(uint8_t channel) {
  if (channel >= pins::MUX_AVAILABLE_INPUTS)
    return nullptr;
  Input *inst = Input::getInstance(channel);
  if (!inst) {
    inst = new Input(channel);
  }
  return inst;
}

inline Input *InputManager::getInput(uint8_t channel) {
  return (channel < pins::MUX_AVAILABLE_INPUTS) ? Input::getInstance(channel)
                                                : nullptr;
}

inline void InputManager::setPot(uint8_t channel, float smoothing) {
  Input *inst = ensureInstance(channel);
  if (inst) {
    inst->smooth(smoothing);
    inst->setPriority(1);
  }
}

inline void InputManager::setCv(uint8_t channel, uint8_t priority) {
  Input *inst = ensureInstance(channel);
  if (inst) {
    inst->smooth(0.0f); // CV inputs need instant reaction
    inst->setPriority(priority);
  }
}

inline void InputManager::setTrigger(uint8_t channel, uint16_t onThresh,
                                     uint16_t offThresh, uint8_t priority) {
  if (channel >= pins::MUX_AVAILABLE_INPUTS)
    return;
  Input *existing = Input::getInstance(channel);
  if (existing) {
    delete existing;
  }
  InputTrigger *trig = new InputTrigger(channel, onThresh, offThresh);
  trig->smooth(0.0f);
  trig->setPriority(priority);
}

inline void InputManager::setButton(uint8_t channel, uint16_t onThresh,
                                    uint16_t offThresh,
                                    unsigned long longPressMs) {
  if (channel >= pins::MUX_AVAILABLE_INPUTS)
    return;
  Input *existing = Input::getInstance(channel);
  if (existing) {
    delete existing;
  }
  new InputButton(channel, onThresh, offThresh, longPressMs);
}

inline float InputManager::get(uint8_t channel) {
  return (channel < pins::MUX_AVAILABLE_INPUTS) ? s_floatSnapshot[channel]
                                                : 0.0f;
}

inline uint16_t InputManager::getInt(uint8_t channel) {
  return (channel < pins::MUX_AVAILABLE_INPUTS) ? s_intSnapshot[channel] : 0;
}

inline bool InputManager::isTriggered(uint8_t channel) {
  Input *inst = getInput(channel);
  if (inst && inst->getType() == Input::TYPE_TRIGGER) {
    InputTrigger *trig = static_cast<InputTrigger *>(inst);
    return trig->getLatchedAndReset();
  }
  return false;
}

inline bool InputManager::isPressed(uint8_t channel) {
  Input *inst = getInput(channel);
  if (inst) {
    if (inst->getType() == Input::TYPE_BUTTON) {
      return static_cast<InputButton *>(inst)->isPressed();
    }
    if (inst->getType() == Input::TYPE_TRIGGER) {
      return static_cast<InputTrigger *>(inst)->isOn();
    }
  }
  return false;
}

inline void InputManager::onChange(uint8_t channel, ADCChangeCallback cb) {
  Input *inst = ensureInstance(channel);
  if (inst) {
    inst->onChange(cb);
  }
}

inline void InputManager::onTrigger(uint8_t channel, ADCChangeCallback cb) {
  Input *inst = getInput(channel);
  if (inst) {
    inst->onChange(cb);
  }
}

inline void InputManager::onShortPress(uint8_t channel,
                                       ButtonPressCallback cb) {
  Input *inst = getInput(channel);
  if (inst && inst->getType() == Input::TYPE_BUTTON) {
    static_cast<InputButton *>(inst)->onShortPress(cb);
  }
}

inline void InputManager::onLongPress(uint8_t channel, ButtonPressCallback cb) {
  Input *inst = getInput(channel);
  if (inst && inst->getType() == Input::TYPE_BUTTON) {
    static_cast<InputButton *>(inst)->onLongPress(cb);
  }
}

} // namespace mb

#endif // ControlManager_h
