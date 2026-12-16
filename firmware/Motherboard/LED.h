#ifndef LedOutput_h
#define LedOutput_h

#include "Registrar.h"
#include "MotherboardPins.h"
#include <Adafruit_NeoPixel.h>
#include <algorithm>

// Hardware settings mapped from Motherboard definitions
#ifndef LED_PIN
#define LED_PIN mb::pins::NEOPIXEL_PIN
#endif
#ifndef LED_COUNT
#define LED_COUNT mb::pins::NEOPIXEL_COUNT
#endif

namespace mb {

class LED : public Registrar<LED, 16> {
public:
  // Animation modes (drive the LED independently of setValue)
  enum Animation {
    AnimNone,        // Static brightness set via setValue()
    AnimSmoothFlash, // Slow sine wave pulse (~1 Hz)
    AnimFastFlash,   // Fast sine wave pulse (~4 Hz)
    AnimSmoothBlink  // Smooth one-shot trigger decay (flash and fade)
  };

  // Supported LED Colors
  enum Colour { _RED, _GREEN, _BLUE, CYAN, ORANGE, YELLOW, PURPLE, WHITE };

  // Static control interfaces
  static void init();
  static void clear();
  static void update();
  static void setPixelRGB(uint8_t index, uint8_t r, uint8_t g, uint8_t b);

  // Settings
  static float global_brightness;

  LED(int8_t index);
  uint8_t getIndex() const { return index; }
  void setSmoothing(float smoothing);
  void setValue(uint8_t value);
  void setColour(LED::Colour colour);
  void setAnimation(LED::Animation anim, LED::Colour flashCol = _BLUE, uint16_t durationMs = 350);
  void resetColour();
  void setRGB(uint8_t r, uint8_t g, uint8_t b);
  void triggerFlash(LED::Colour colour = _BLUE, uint16_t durationMs = 350);
  void triggerBlink(LED::Colour colour = _BLUE, uint16_t durationMs = 350);
  void tick();

private:
  uint8_t index;
  float smoothing = 0;
  float currentSmoothedValue = 0.0f;       // Current smoothed value (0.0 to 255.0)
  uint8_t targetValue = 0;                // Target value set by setValue()
  int16_t smoothingPrevValue1 = INT16_MIN; // Used for deduplicating LED updates

  // Active colour override (used by setColour / animations)
  LED::Colour activeColour = _GREEN;
  LED::Animation animation = AnimNone;

  bool customRGBActive = false;
  uint8_t customR = 0;
  uint8_t customG = 0;
  uint8_t customB = 0;

  // One-shot trigger flash overlay (e.g. blue trigger flash on top of green signal)
  uint32_t flashStartMs = 0;
  uint16_t flashDurationMs = 0;
  LED::Colour flashColour = _BLUE;

  void renderOutput(uint8_t r_base, uint8_t g_base, uint8_t b_base);

  // Private static hardware interfaces
  static uint32_t timeCount;
  static Adafruit_NeoPixel pixels;
  static uint8_t cachedSmoothFlashBrightness;
  static uint8_t cachedFastFlashBrightness;
  static void setLed(uint8_t i, uint8_t r, uint8_t g, uint8_t b);
  static void colourToRGB(LED::Colour c, uint8_t brightness, uint8_t &r, uint8_t &g, uint8_t &b);
};

// Static definitions with inline to support multi-inclusion
inline float LED::global_brightness = 1.0f;
inline uint32_t LED::timeCount = 0;
inline Adafruit_NeoPixel LED::pixels(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
inline uint8_t LED::cachedSmoothFlashBrightness = 0;
inline uint8_t LED::cachedFastFlashBrightness = 0;

inline void LED::init() {
  pixels.begin();
}

inline void LED::clear() {
  pixels.clear();
}

inline void LED::setLed(uint8_t i, uint8_t r, uint8_t g, uint8_t b) {
  if (i >= LED_COUNT)
    return;

  uint8_t gr = r * global_brightness;
  uint8_t gg = g * global_brightness;
  uint8_t gb = b * global_brightness;

  pixels.setPixelColor(i, pixels.Color(gr, gg, gb));
}

// Constructor
inline LED::LED(int8_t index) {
  this->index = index;
  this->smoothing = 0.6f; // Default smoothing factor (opt-in/adjust via setSmoothing)
  this->currentSmoothedValue = 0.0f;
  this->targetValue = 0;
  this->animation = AnimNone;
  this->customRGBActive = false;
  this->customR = 0;
  this->customG = 0;
  this->customB = 0;
  this->flashStartMs = 0;
  this->flashDurationMs = 0;
  this->flashColour = _BLUE;
}

/**
 * @brief Set the smoothing coefficient
 *
 * @param smoothing Between 0 and 1 (0 = no smoothing, near 1 = heavy smoothing)
 */
inline void LED::setSmoothing(float smoothing) {
  if (smoothing < 0) {
    smoothing = 0;
  } else if (smoothing >= 1) {
    smoothing = 0.999999;
  }

  this->smoothing = smoothing;
}

// Map a Colour enum to R/G/B components (0–255 each)
inline void LED::colourToRGB(LED::Colour c, uint8_t brightness, uint8_t &r,
                             uint8_t &g, uint8_t &b) {
  r = g = b = 0;
  switch (c) {
  case LED::_RED:
    r = brightness;
    break;
  case LED::_GREEN:
    g = brightness;
    break;
  case LED::_BLUE:
    b = brightness;
    break;
  case LED::CYAN:
    g = brightness;
    b = brightness;
    break;
  case LED::ORANGE:
    r = brightness;
    g = brightness / 4;
    break;
  case LED::YELLOW:
    r = brightness;
    g = brightness;
    break;
  case LED::PURPLE:
    r = brightness;
    b = brightness;
    break;
  case LED::WHITE:
    r = brightness;
    g = brightness;
    b = brightness;
    break;
  }
}

inline void LED::triggerFlash(LED::Colour colour, uint16_t durationMs) {
  flashColour = colour;
  flashDurationMs = durationMs;
  flashStartMs = millis();
  smoothingPrevValue1 = INT16_MIN; // force redraw
}

inline void LED::renderOutput(uint8_t r_base, uint8_t g_base, uint8_t b_base) {
  if (flashDurationMs > 0) {
    uint32_t now = millis();
    uint32_t elapsed = now - flashStartMs;
    if (elapsed < flashDurationMs) {
      uint8_t flashBrightness;
      constexpr uint32_t HOLD_MS = 40;
      if (elapsed < HOLD_MS) {
        flashBrightness = 255; // 100% full intensity hold
      } else {
        float progress = (float)(elapsed - HOLD_MS) / (float)(flashDurationMs - HOLD_MS);
        float fade = 1.0f - progress;
        flashBrightness = (uint8_t)(255.0f * (fade * fade)); // Smooth quadratic fade
      }

      uint8_t r_f = 0, g_f = 0, b_f = 0;
      colourToRGB(flashColour, flashBrightness, r_f, g_f, b_f);

      // Duck all base colors proportionally to the flash brightness.
      // When the flash is at 100% (flashBrightness = 255), all existing colors are
      // decreased to 0 (duck = 0) so the flash cleanly replaces the existing color.
      // As the flash disappears, duck increases back to 255 and the base color returns smoothly.
      uint8_t duck = 255 - flashBrightness;
      uint8_t outR = (uint8_t)std::min(255, (int)(((uint16_t)r_base * duck) / 255) + (int)r_f);
      uint8_t outG = (uint8_t)std::min(255, (int)(((uint16_t)g_base * duck) / 255) + (int)g_f);
      uint8_t outB = (uint8_t)std::min(255, (int)(((uint16_t)b_base * duck) / 255) + (int)b_f);
      setLed(this->index, outR, outG, outB);
      return;
    } else {
      flashDurationMs = 0;
      if (animation == AnimSmoothBlink) {
        animation = AnimNone;
      }
    }
  }

  setLed(this->index, r_base, g_base, b_base);
}

inline void LED::setValue(uint8_t value) {
  targetValue = value;

  // If custom RGB is active, it takes precedence
  if (customRGBActive) {
    setLed(this->index, customR, customG, customB);
    return;
  }

  // If a continuous animation is active, it completely drives the LED
  if (animation != AnimNone && animation != AnimSmoothBlink) {
    return;
  }

  // If smoothing is disabled, write to the LED buffer immediately
  if (smoothing == 0.0f) {
    currentSmoothedValue = value;

    uint8_t r, g, b;
    colourToRGB(activeColour, value, r, g, b);
    renderOutput(r, g, b);
  }
}

inline void LED::setColour(LED::Colour colour) {
  activeColour = colour;
  smoothingPrevValue1 = INT16_MIN; // force redraw
}

inline void LED::setAnimation(LED::Animation anim, LED::Colour flashCol, uint16_t durationMs) {
  animation = anim;
  if (anim == AnimSmoothBlink) {
    triggerFlash(flashCol, durationMs);
  }
  smoothingPrevValue1 = INT16_MIN; // force redraw
}

inline void LED::triggerBlink(LED::Colour colour, uint16_t durationMs) {
  triggerFlash(colour, durationMs);
}

// Drive animations and smoothing for this single instance (called every 16ms by update())
inline void LED::tick() {
  if (customRGBActive) {
    setLed(this->index, customR, customG, customB);
    return;
  }

  // 1. Continuous animation tick (overrides normal static brightness)
  if (animation != AnimNone && animation != AnimSmoothBlink) {
    uint8_t brightness = (animation == AnimFastFlash) ? cachedFastFlashBrightness : cachedSmoothFlashBrightness;

    if (this->smoothingPrevValue1 != brightness || flashDurationMs > 0) {
      this->smoothingPrevValue1 = brightness;
      uint8_t r, g, b;
      colourToRGB(activeColour, brightness, r, g, b);
      renderOutput(r, g, b);
    }
    return;
  }

  // 2. Normal static value updates with smoothing
  if (smoothing > 0.0f) {
    currentSmoothedValue =
        (smoothing * currentSmoothedValue) + ((1.0f - smoothing) * targetValue);
    uint8_t brightness = (uint8_t)(currentSmoothedValue + 0.5f);

    if (this->smoothingPrevValue1 != brightness || flashDurationMs > 0) {
      this->smoothingPrevValue1 = brightness;
      uint8_t r, g, b;
      colourToRGB(activeColour, brightness, r, g, b);
      renderOutput(r, g, b);
    }
  } else {
    // If smoothing is disabled, still update renderOutput in tick if flash is fading
    if (flashDurationMs > 0) {
      uint8_t r, g, b;
      colourToRGB(activeColour, targetValue, r, g, b);
      renderOutput(r, g, b);
    }
  }
}

// Static: tick every registered LED instance.
// Call once per loop() — non-animated and non-smoothed LEDs are skipped in O(1).
inline void LED::update() {
  // ~60 Hz frame rate (16 ms) for ultra-low latency LED and visual feedback
  if (millis() - timeCount < 16)
    return;
  timeCount = millis();

  // Pre-calculate animation values once per update frame to avoid redundant float math and sinf() calls
  float currentSecs = timeCount / 1000.0f;
  float phaseSmooth = currentSecs * 1.0f * 2.0f * 3.14159265f;
  float phaseFast = currentSecs * 4.0f * 2.0f * 3.14159265f;
  cachedSmoothFlashBrightness = (uint8_t)((sinf(phaseSmooth) * 0.5f + 0.5f) * 255.0f);
  cachedFastFlashBrightness = (uint8_t)((sinf(phaseFast) * 0.5f + 0.5f) * 255.0f);

  uint8_t n = Registrar<LED, 16>::count();
  LED **all = Registrar<LED, 16>::getAll();
  for (uint8_t i = 0; i < n; i++) {
    if (all[i])
      all[i]->tick();
  }

  pixels.show();
}

// Restore legacy mode (activeColour = Yellow); next setValue() call will drive red/green channels
inline void LED::resetColour() {
  animation = AnimNone;
  activeColour = _GREEN;
  customRGBActive = false;
  flashDurationMs = 0;
  smoothingPrevValue1 = INT16_MIN; // force redraw on next setValue()
}

inline void LED::setRGB(uint8_t r, uint8_t g, uint8_t b) {
  customRGBActive = true;
  customR = r;
  customG = g;
  customB = b;
  animation = AnimNone;
  smoothingPrevValue1 = INT16_MIN; // force redraw on next update
  setLed(this->index, r, g, b);
}

inline void LED::setPixelRGB(uint8_t index, uint8_t r, uint8_t g, uint8_t b) {
  setLed(index, r, g, b);
}

class LedManager {
public:
  using Colour = LED::Colour;
  using Color = LED::Colour;
  using Animation = LED::Animation;

  static constexpr Colour _RED = LED::_RED;
  static constexpr Colour RED = LED::_RED;
  static constexpr Colour _GREEN = LED::_GREEN;
  static constexpr Colour GREEN = LED::_GREEN;
  static constexpr Colour _BLUE = LED::_BLUE;
  static constexpr Colour BLUE = LED::_BLUE;
  static constexpr Colour CYAN = LED::CYAN;
  static constexpr Colour ORANGE = LED::ORANGE;
  static constexpr Colour YELLOW = LED::YELLOW;
  static constexpr Colour PURPLE = LED::PURPLE;
  static constexpr Colour WHITE = LED::WHITE;

  static constexpr Animation AnimNone = LED::AnimNone;
  static constexpr Animation AnimSmoothFlash = LED::AnimSmoothFlash;
  static constexpr Animation AnimFastFlash = LED::AnimFastFlash;
  static constexpr Animation AnimSmoothBlink = LED::AnimSmoothBlink;

  static void init() { LED::init(); }
  static void clear() { LED::clear(); }
  static void update() { LED::update(); }

  static void setBrightness(float b) {
    LED::global_brightness = b;
  }
  static float getBrightness() {
    return LED::global_brightness;
  }

  // Get or dynamically allocate individual LED instance (0 to 15)
  static LED* getLed(uint8_t index) {
    if (index >= 16) return nullptr;
    if (!s_ledInstances[index]) {
      uint8_t count = Registrar<LED, 16>::count();
      LED** all = Registrar<LED, 16>::getAll();
      for (uint8_t i = 0; i < count; i++) {
        if (all[i] && all[i]->getIndex() == index) {
          s_ledInstances[index] = all[i];
          break;
        }
      }
      if (!s_ledInstances[index]) {
        s_ledInstances[index] = new LED(index);
      }
    }
    return s_ledInstances[index];
  }

  // Bracket operator for intuitive array access: Motherboard::leds[0].setValue(255)
  LED& operator[](uint8_t index) {
    return *getLed(index);
  }

  // Direct channel-based methods (matching Motherboard::inputs style)
  static void setValue(uint8_t index, uint8_t value) {
    LED* led = getLed(index);
    if (led) led->setValue(value);
  }

  static void set(uint8_t index, float normalized) {
    setValue(index, (uint8_t)constrain((int)(normalized * 255.0f), 0, 255));
  }

  static void setSmoothing(uint8_t index, float smoothing) {
    LED* led = getLed(index);
    if (led) led->setSmoothing(smoothing);
  }

  static void setColour(uint8_t index, Colour colour) {
    LED* led = getLed(index);
    if (led) led->setColour(colour);
  }

  static void setColor(uint8_t index, Color color) {
    setColour(index, color);
  }

  static void setAnimation(uint8_t index, Animation anim, Colour flashCol = BLUE, uint16_t durationMs = 350) {
    LED* led = getLed(index);
    if (led) led->setAnimation(anim, flashCol, durationMs);
  }

  static void triggerFlash(uint8_t index, Colour colour = BLUE, uint16_t durationMs = 350) {
    LED* led = getLed(index);
    if (led) led->triggerFlash(colour, durationMs);
  }

  static void triggerBlink(uint8_t index, Colour colour = BLUE, uint16_t durationMs = 350) {
    triggerFlash(index, colour, durationMs);
  }

  static void resetColour(uint8_t index) {
    LED* led = getLed(index);
    if (led) led->resetColour();
  }

  static void resetColor(uint8_t index) {
    resetColour(index);
  }

  static void setRGB(uint8_t index, uint8_t r, uint8_t g, uint8_t b) {
    LED* led = getLed(index);
    if (led) led->setRGB(r, g, b);
  }

  static void setPixelRGB(uint8_t index, uint8_t r, uint8_t g, uint8_t b) {
    LED::setPixelRGB(index, r, g, b);
  }

private:
  inline static LED* s_ledInstances[16] = { nullptr };
};

} // namespace mb

#endif
