/**
 * ============================================================================
 * Motherboard Eurorack Platform SDK
 * ============================================================================
 * @file    Motherboard.h
 * @version 1.0.0
 * @author  Ghost In Translation (https://ghostintranslation.com)
 * @copyright Copyright (c) 2026 Ghost In Translation — MIT License (see LICENSE)
 * @brief   Umbrella header for the Motherboard Eurorack Platform SDK (RP2350).
 *          Provides access to hardware pin mappings, multiplexed inputs,
 *          addressable NeoPixel LEDs, I2S audio output, MIDI, and configuration.
 * ============================================================================
 */

#ifndef Motherboard_h
#define Motherboard_h

// Semantic version macros for compile-time feature/compatibility checks
#define MOTHERBOARD_VERSION_MAJOR 1
#define MOTHERBOARD_VERSION_MINOR 0
#define MOTHERBOARD_VERSION_PATCH 0
#define MOTHERBOARD_VERSION       "1.0.0"

#include "MotherboardPins.h"
// Compile-time option to disable the internal Core 1 audio engine
// (e.g., when using external libraries like pico-audio, Teensy Audio, DaisySP, or building CV/MIDI controllers)
#if !defined(MOTHERBOARD_DISABLE_AUDIO) && !defined(MOTHERBOARD_NO_AUDIO)
#define MOTHERBOARD_AUDIO_ENABLED 1
#include "AudioOutputI2S.h"
#include "AudioEngine.h"
#endif

#include "ControlManager.h"
#include "MidiManager.h"
#include "ConfigManager.h"
#include "Input.h"
#include "InputButton.h"
#include "InputTrigger.h"
#include "SnapInput.h"
#include "LED.h"
#include "Registrar.h"

/**
 * @class Motherboard
 * @brief Unified platform facade coordinating all hardware subsystems.
 * 
 * Provides centralized access to:
 * - Motherboard::inputs   (15 generic MUX analog & digital inputs)
 * - Motherboard::audio    (Core 1 real-time audio pipeline & callback - optional)
 * - Motherboard::config   (Zero-dropout live flash parameter persistence)
 * - Motherboard::midi     (Hardware UART0 MIDI on GP1 RX / GP0 TX)
 * - Motherboard::leds     (12 addressable RGB NeoPixels)
 * - Motherboard::pins     (Hardware pinout definitions)
 */
class Motherboard {
public:
    // SDK version constants (runtime & compile-time access)
    static constexpr uint8_t VERSION_MAJOR = MOTHERBOARD_VERSION_MAJOR;
    static constexpr uint8_t VERSION_MINOR = MOTHERBOARD_VERSION_MINOR;
    static constexpr uint8_t VERSION_PATCH = MOTHERBOARD_VERSION_PATCH;
    static constexpr const char* VERSION   = MOTHERBOARD_VERSION;

    // Subsystem instances (Dot-syntax access: Motherboard::inputs.setPot(8))
    inline static mb::InputManager inputs;
#if defined(MOTHERBOARD_AUDIO_ENABLED)
    inline static mb::AudioEngine audio;
#endif
    inline static mb::ConfigManager config;
    inline static mb::MidiManager midi;
    inline static mb::LedManager leds;

    // Hardware pins
    struct pins {
        static constexpr uint8_t I2S_BCLK = mb::pins::I2S_BCLK;
        static constexpr uint8_t I2S_LRCLK = mb::pins::I2S_LRCLK;
        static constexpr uint8_t I2S_DATA = mb::pins::I2S_DATA;
        static constexpr uint8_t NEOPIXEL_PIN = mb::pins::NEOPIXEL_PIN;
        static constexpr uint8_t NEOPIXEL_COUNT = mb::pins::NEOPIXEL_COUNT;
        static constexpr uint8_t MUX_S0 = mb::pins::MUX_S0;
        static constexpr uint8_t MUX_S1 = mb::pins::MUX_S1;
        static constexpr uint8_t MUX_S2 = mb::pins::MUX_S2;
        static constexpr uint8_t MUX_S3 = mb::pins::MUX_S3;
        static constexpr uint8_t MUX_ADC_PIN = mb::pins::MUX_ADC_PIN;
        static constexpr uint8_t CALIBRATION_PIN = mb::pins::CALIBRATION_PIN;
        static constexpr uint8_t CALIBRATION_CHANNEL = mb::pins::CALIBRATION_CHANNEL;
        static constexpr uint8_t MIDI_RX_PIN = mb::pins::MIDI_RX_PIN;
        static constexpr uint8_t MUX_TOTAL_CHANNELS = mb::pins::MUX_TOTAL_CHANNELS;
        static constexpr uint8_t MUX_AVAILABLE_INPUTS = mb::pins::MUX_AVAILABLE_INPUTS;
    };

    // Type aliases
    using ConfigItem = mb::ConfigItem;
#if defined(MOTHERBOARD_AUDIO_ENABLED)
    using AudioCallback = mb::AudioRenderCallback;
#endif
    using LedColour = mb::LedManager::Colour;
    using LedColor = mb::LedManager::Color;
    using LedAnimation = mb::LedManager::Animation;

    // Subsystem type aliases (Scope-resolution access: Motherboard::Inputs::setPot(8))
    using Inputs = mb::InputManager;
#if defined(MOTHERBOARD_AUDIO_ENABLED)
    using Audio = mb::AudioEngine;
#endif
    using Config = mb::ConfigManager;
    using Midi = mb::MidiManager;
    using Leds = mb::LedManager;

    /**
     * @brief Enable Flush-to-Zero on the Cortex-M33 hardware FPU.
     *        Prevents denormal numbers from causing severe floating point CPU stalls.
     *        Always available, even when the internal AudioEngine is deactivated.
     */
    static void enableFpuFlushToZero() {
#if defined(__ARM_FP) && (__ARM_FP > 0)
        uint32_t fpscr;
        __asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
        fpscr |= (1 << 24); // Set bit 24 (FZ)
        __asm__ __volatile__("vmsr fpscr, %0" :: "r"(fpscr));
#endif
    }

    /**
     * @brief Initialize all Motherboard hardware subsystems.
     *        Initializes front-panel inputs, LEDs, MIDI, and Audio Engine (if enabled).
     * 
     * @param sampleRate Audio sample rate (default 48000 Hz, ignored if audio disabled)
     * @param blockSize Audio buffer block size (default 32 samples, ignored if audio disabled)
     * @param bitsPerSample Bit depth for I2S DAC (default 16 bits, ignored if audio disabled)
     */
    static void init(uint32_t sampleRate = 48000, size_t blockSize = 32, int bitsPerSample = 16) {
        inputs.begin();
        leds.init();
        midi.begin(Serial1, mb::pins::MIDI_RX_PIN);
#if defined(MOTHERBOARD_AUDIO_ENABLED)
        audio.init(sampleRate, blockSize, bitsPerSample);
#else
        (void)sampleRate;
        (void)blockSize;
        (void)bitsPerSample;
        enableFpuFlushToZero(); // Still enable hardware FPU optimization for external audio/DSP
#endif
    }

    /**
     * @brief Main tick function to be called in loop().
     *        Performs MUX scanning, button debouncing, Core 1 snapshot sync,
     *        MIDI processing, LED frame pushing, and non-blocking auto-save.
     */
    static void update() {
        inputs.update();
        midi.update();
        leds.update();
        config.update();
    }
};

#endif // Motherboard_h
