/**
 * @file StarterModule.ino
 * @brief Minimal starter template for creating Eurorack modules on Motherboard.
 * 
 * Hardware: Raspberry Pi Pico 2 (RP2350)
 * Architecture:
 * - Core 0: Controls (Pots, CV, Triggers, Buttons), LEDs, MIDI, and Live Config Saves
 * - Core 1: Real-time Audio Callback running 100% in SRAM at 48kHz
 */

#include <Motherboard.h>

// ----------------------------------------------------------------------------
// Module Configuration & State
// ----------------------------------------------------------------------------
// Simple state variables (written by Core 0, read by Core 1)
volatile float g_phase = 0.0f;
volatile float g_envelope = 0.0f;

// ----------------------------------------------------------------------------
// Core 1: Real-Time Audio Callback (100% SRAM Resident)
// ----------------------------------------------------------------------------
void renderAudio(float* outLeft, float* outRight, size_t numSamples) {
    // 1. Read thread-safe parameter snapshots from Core 0
    // Channel 8 = Frequency Pot, Channel 4 = 1V/Oct Pitch CV
    float freqParam = Motherboard::inputs.get(8); // Normalized 0.0 to 1.0
    float cvParam   = Motherboard::inputs.get(4); // Normalized 0.0 to 1.0

    // Map to frequency (55Hz to 1760Hz, 5 octaves)
    float baseFreq = 55.0f * powf(2.0f, (freqParam + cvParam) * 5.0f);
    float phaseInc = (baseFreq / 48000.0f);

    // 2. Synthesize audio block
    for (size_t i = 0; i < numSamples; i++) {
        // Simple band-limited or raw saw/sine wave oscillator
        g_phase += phaseInc;
        if (g_phase >= 1.0f) g_phase -= 1.0f;

        // Sine wave sample
        float sample = sinf(g_phase * 2.0f * 3.14159265f);

        // Apply simple trigger envelope
        sample *= g_envelope;
        g_envelope *= 0.999f; // Exponential decay

        // Write stereo output [-1.0f, +1.0f]
        outLeft[i]  = sample * 0.5f;
        outRight[i] = sample * 0.5f;
    }
}

// ----------------------------------------------------------------------------
// Core 0: Hardware Initialization
// ----------------------------------------------------------------------------
void setup() {
    Serial.begin(115200);

    // 1. Initialize Motherboard Platform (Inputs, LEDs, MIDI UART/USB, and Audio Engine)
    Motherboard::init(48000, 32, 16);

    // 2. Configure Front-Panel Inputs (15 generic MUX channels: 0 to 14)
    Motherboard::inputs.setPot(8, 0.85f);            // Pot on Channel 8 (smooth response)
    Motherboard::inputs.setCv(4, 16);                // 1V/Oct Pitch CV on Channel 4 (fast scan priority)
    Motherboard::inputs.setTrigger(1, 12800, 1280);  // Gate/Trigger input on Channel 1
    Motherboard::inputs.setButton(0);                // Front-panel Push Button on Channel 0

    // 3. Register Trigger & Button Callbacks
    Motherboard::inputs.onTrigger(1, [](int val) {
        if (val > 0) {
            g_envelope = 1.0f; // Strike voice on trigger high edge
        }
    });

    Motherboard::inputs.onShortPress(0, []() {
        g_envelope = 1.0f; // Manual trigger on button press
    });

    // 4. Initialize Persistent Configuration (Live Flash Page Log)
    // Note: "midiChannel" (default 1) is automatically registered and synced by Motherboard
    Motherboard::config.begin({
        { "basePitch", 60 }
    });

    // 5. Configure MIDI Callbacks
    Motherboard::midi.onNoteOn([](uint8_t note, uint8_t velocity) {
        if (velocity > 0) {
            g_envelope = (float)velocity / 127.0f;
        }
    });

    // 6. Start Audio Engine with Render Callback
    Motherboard::audio.start(renderAudio);
    Motherboard::audio.setCore0Ready(true);
}

// ----------------------------------------------------------------------------
// Core 0: Background Task Loop (Inputs, LEDs, MIDI, Auto-Save)
// ----------------------------------------------------------------------------
void loop() {
    // 1. Tick all Motherboard subsystems (Inputs, MIDI, LEDs, Auto-Save)
    Motherboard::update();

    // 2. Visual feedback (e.g. output level feedback on LED index 7)
    uint8_t ledLevel = (uint8_t)(constrain(Motherboard::audio.getLevel() * 255.0f, 0.0f, 255.0f));
    Motherboard::leds.setPixelRGB(7, 0, ledLevel, 0); // Green output LED
}
