#ifndef MotherboardPins_h
#define MotherboardPins_h

#include <Arduino.h>

/**
 * @file MotherboardPins.h
 * @brief Centralized hardware pin definitions and multiplexer channel mappings
 *        for the Motherboard platform (Raspberry Pi Pico 2 / RP2350).
 */
namespace mb {
namespace pins {

    // ========================================================================
    // Audio I2S Interface (Stereo DAC)
    // ========================================================================
    constexpr uint8_t I2S_BCLK = 20;  // Bit Clock (GP20)
    constexpr uint8_t I2S_LRCLK = 21; // Word Select / Left-Right Clock (GP21)
    constexpr uint8_t I2S_DATA = 22;  // Serial Audio Data Out (GP22)

    // ========================================================================
    // User Interface & Display (Addressable NeoPixels)
    // ========================================================================
    constexpr uint8_t NEOPIXEL_PIN = 10;   // NeoPixel Data Pin (GP10)
    constexpr uint8_t NEOPIXEL_COUNT = 12; // Total chained RGB LEDs

    // ========================================================================
    // Analog Multiplexer (CD4067 16-Channel MUX)
    // ========================================================================
    constexpr uint8_t MUX_S0 = 2; // Channel Select Bit 0 (GP2)
    constexpr uint8_t MUX_S1 = 3; // Channel Select Bit 1 (GP3)
    constexpr uint8_t MUX_S2 = 6; // Channel Select Bit 2 (GP6)
    constexpr uint8_t MUX_S3 = 7; // Channel Select Bit 3 (GP7)

    constexpr uint8_t MUX_ADC_PIN = A0; // Shared ADC input (GP26 / ADC0)

    // Hardware Auto-Calibration on Mux Channel 15
    constexpr uint8_t CALIBRATION_PIN = 11; // Reference toggle pin (GP11)
    constexpr uint8_t CALIBRATION_CHANNEL = 15; // MUX channel connected to reference network

    // ========================================================================
    // Communication (MIDI)
    // ========================================================================
    constexpr uint8_t MIDI_RX_PIN = 1; // Hardware UART0 RX (GP1)

    // ========================================================================
    // Multiplexer Channel Counts
    // ========================================================================
    constexpr uint8_t MUX_TOTAL_CHANNELS = 16;  // Total hardware channels on the CD4067 multiplexer
    constexpr uint8_t MUX_AVAILABLE_INPUTS = 15; // Channels 0..14: generic inputs (pots, CVs, jacks, buttons)
    // Channel 15 is CALIBRATION_CHANNEL, reserved for motherboard self-calibration

} // namespace pins
} // namespace mb

#endif // MotherboardPins_h
