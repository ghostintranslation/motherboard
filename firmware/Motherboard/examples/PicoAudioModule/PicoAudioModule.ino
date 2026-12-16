/**
 * @file PicoAudioModule.ino
 * @brief Minimal example showing how to use pico-audio with Motherboard.
 *
 * Disables Motherboard's built-in AudioEngine so Core 1 and I2S are driven
 * by pico-audio: a single sine oscillator routed directly to stereo I2S out,
 * with one potentiometer controlling pitch.
 *
 * Hardware: Raspberry Pi Pico 2 (RP2350)
 * Libraries: Motherboard, pico-audio, Adafruit NeoPixel
 */

// 1. Disable Motherboard's built-in Core 1 audio engine BEFORE including Motherboard.h
#define MOTHERBOARD_DISABLE_AUDIO

#define AUDIO_SAMPLE_RATE_EXACT 48000
#define AUDIO_SAMPLE_RATE 48000

#include <Motherboard.h>
#include <pico-audio.h>

// Multiplexer channel for the pitch potentiometer
constexpr uint8_t CH_POT_PITCH = 8;

// pico-audio graph: single oscillator -> stereo I2S output
AudioSynthWaveform osc;
AudioOutputI2S     audioOutput;

AudioConnection patchOscToL(osc, 0, audioOutput, 0);
AudioConnection patchOscToR(osc, 0, audioOutput, 1);

// Inter-core handshake: Core 1 waits until Core 0 finishes setup
volatile bool isInitYet = false;

// ----------------------------------------------------------------------------
// Core 0: Hardware Setup & Control Loop
// ----------------------------------------------------------------------------
void setup() {
  // Allocate pico-audio block memory pool
  AudioMemory(8);

  // Initialize Motherboard (MUX inputs, LEDs, MIDI, and FPU Flush-to-Zero)
  Motherboard::init();
  Motherboard::inputs.setPot(CH_POT_PITCH, 0.85f);

  // Start a continuous sine wave oscillator
  osc.begin(0.5f, 110.0f, WAVEFORM_SINE);

  // Signal Core 1 to start I2S DMA audio streaming
  isInitYet = true;
}

void loop() {
  // Scan front-panel controls on Core 0
  Motherboard::update();

  // Map pitch pot [0.0..1.0] across 5 octaves (55 Hz to 1760 Hz)
  float pitchNorm = Motherboard::inputs.get(CH_POT_PITCH);
  float freqHz = 55.0f * exp2f(pitchNorm * 5.0f);
  osc.frequency(freqHz);
}

// ----------------------------------------------------------------------------
// Core 1: Dedicated pico-audio I2S DMA Engine
// ----------------------------------------------------------------------------
void setup1() {
#if defined(ARDUINO_ARCH_RP2040)
  // Allow Core 0 flash writes (Motherboard::config) to safely pause Core 1
  multicore_lockout_victim_init();
#endif

  // Wait for Core 0 to finish AudioMemory() and graph initialization
  while (!isInitYet) {
    delay(1);
  }

  // Enable Cortex-M33 FPU Flush-to-Zero on Core 1
  Motherboard::enableFpuFlushToZero();

  // Start I2S on Core 1 so DMA interrupts and pico-audio updates run on Core 1
  audioOutput.begin(Motherboard::pins::I2S_BCLK,
                    Motherboard::pins::I2S_LRCLK,
                    Motherboard::pins::I2S_DATA);
}

void loop1() {
  // Core 1 sleeps between I2S DMA interrupts
  __WFI();
}
