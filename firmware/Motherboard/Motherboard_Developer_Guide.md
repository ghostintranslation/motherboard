# Motherboard Developer Guide & Architecture Reference

Welcome to the **Motherboard Platform SDK** for Eurorack module development on the **Raspberry Pi Pico 2 (RP2350)**.

Inspired by platforms like **Electro-Smith Daisy** and **Bela**, Motherboard abstracts all low-level hardware concerns—dual-core synchronization, I2S DMA streaming, FPU optimization, 16-channel analog multiplexing, addressable NeoPixels, MIDI, and flash persistence—into an intuitive, callback-driven API.

---

## 1. System Architecture

The Motherboard leverages the RP2350's dual ARM Cortex-M33 cores (running up to 250 MHz with 520 KB SRAM):

```
┌────────────────────────────────────────────────────────────────────────┐
│                   Motherboard Platform Architecture                    │
│                                                                        │
│   CORE 0: Control & Background Loop        CORE 1: Real-Time Audio Core│
│   ─────────────────────────────────        ────────────────────────────│
│   • 16-Channel MUX Scanner (ADC0)          • 100% SRAM Resident (.text)│
│   • Auto-Calibration (Channel 15)          • Hardware FPU Flush-to-Zero│
│   • Button Debounce & Trigger Latching     • Real-time Audio Callback  │
│   • NeoPixel LED Drivers (GP10)            • Stereo I2S DMA Streaming  │
│   • Hardware UART0 MIDI (GP1 RX / GP0 TX)  • Zero-XIP Flash Stalls     │
│   • Sub-ms Live Flash Page Log             • Output Level Envelope     │
│                                                                        │
│                 │                                     ▲                │
│                 └─────── Lock-Free Parameter ─────────┘                │
│                            Snapshot Array                              │
└────────────────────────────────────────────────────────────────────────┘
```

### Key Highlights
* **Zero Audio Dropouts**: Core 1 runs out of SRAM (`.time_critical.audio`) with Cortex-M33 FPU Flush-to-Zero enabled to avoid denormal stalls.
* **Live Saving While Playing**: Settings save in ~0.3 ms using 512-byte append-only flash page programming into a pre-erased 128 KB circular pool (256 slots) with `multicore_lockout` safety. Requires a Flash Size partition with **at least 128 KB FS** in Arduino IDE.
* **Lock-Free Parameter Passing**: Core 0 captures pots/CVs; Core 1 reads stable parameters via `Motherboard::inputs.get(channel)` in constant O(1) time without mutexes.

---

## 2. Hardware Specification

| Periph | RP2350 Pin | Description |
|---|---|---|
| **I2S BCLK** | GP20 | Bit Clock for external stereo DAC |
| **I2S LRCLK** | GP21 | Word Select / Frame Clock |
| **I2S DATA** | GP22 | Serial Audio Data Output |
| **NeoPixels** | GP10 | 12 chained WS2812B RGB LEDs |
| **MUX S0..S3** | GP2, GP3, GP6, GP7 | CD4067 16-Channel Multiplexer Address Select |
| **MUX ADC** | A0 / GP26 | Shared Analog Input for all 16 MUX channels |
| **Calibration** | GP11 | Reference voltage switch for auto-calibration on Ch 15 |
| **MIDI RX / TX** | GP1 / GP0 | Hardware UART0 (31250 baud DIN or TRS MIDI) |

### Multiplexer Channel Allocation:
* **Channels 0 to 14 (15 Generic Inputs)**: Any channel can be assigned as a potentiometer, CV input (1V/Oct or modulation), gate/trigger input, or front-panel button.
* **Channel 15**: Dedicated hardware self-calibration network.

---

## 3. Quickstart: Building a Module in 50 Lines

Here is a complete, working module using the Motherboard SDK:

```cpp
#include <Motherboard.h>

volatile float g_phase = 0.0f;
volatile float g_decay = 0.0f;

// 1. Core 1: Real-time Audio Callback (automatically executed in SRAM)
void renderAudio(float* outLeft, float* outRight, size_t numSamples) {
    // Read thread-safe parameter snapshot from Core 0
    float freqParam = Motherboard::inputs.get(8); // Pot on Channel 8
    float cvParam   = Motherboard::inputs.get(4); // 1V/Oct CV on Channel 4

    float freq = 55.0f * powf(2.0f, (freqParam + cvParam) * 5.0f);
    float phaseInc = freq / 48000.0f;

    for (size_t i = 0; i < numSamples; i++) {
        g_phase += phaseInc;
        if (g_phase >= 1.0f) g_phase -= 1.0f;

        float sample = sinf(g_phase * 6.2831853f) * g_decay;
        g_decay *= 0.999f; // Exponential decay

        outLeft[i]  = sample * 0.5f;
        outRight[i] = sample * 0.5f;
    }
}

void setup() {
    // 2. Initialize Motherboard Platform (Inputs, LEDs, MIDI, Audio Engine)
    Motherboard::init(48000, 32, 16);

    // 3. Configure Front Panel Inputs (15 generic channels: 0 to 14)
    Motherboard::inputs.setPot(8, 0.85f);            // Pot on Channel 8 (smoothed)
    Motherboard::inputs.setCv(4, 16);                // CV on Channel 4 (fast, high priority)
    Motherboard::inputs.setTrigger(1, 12800, 1280);  // Trigger jack on Channel 1
    Motherboard::inputs.setButton(0);                // Push button on Channel 0

    Motherboard::inputs.onTrigger(1, [](int val) {
        if (val > 0) g_decay = 1.0f; // Strike voice
    });

    Motherboard::inputs.onShortPress(0, []() {
        g_decay = 1.0f; // Manual trigger on button press
    });

    // 4. Persistent Settings (midiChannel default 1 is auto-registered & synced)
    Motherboard::config.begin({ { "basePitch", 60 } });

    // 5. Configure MIDI Callbacks
    Motherboard::midi.onNoteOn([](uint8_t note, uint8_t velocity) {
        if (velocity > 0) g_decay = (float)velocity / 127.0f;
    });

    // 6. Start Audio Engine
    Motherboard::audio.start(renderAudio);
    Motherboard::audio.setCore0Ready(true);
}

void loop() {
    // Core 0: scans inputs, debounces, updates LEDs, parses MIDI, auto-saves
    Motherboard::update();

    // Visual feedback (output envelope level on LED index 7)
    uint8_t ledLevel = (uint8_t)(constrain(Motherboard::audio.getLevel() * 255.0f, 0.0f, 255.0f));
    Motherboard::leds.setPixelRGB(7, 0, ledLevel, 0);
}
```

---

## 4. API Reference

All platform classes reside inside `namespace mb { ... }` to guarantee **zero global naming collisions**. Developers interact with the unified `Motherboard::` facade (or directly with `mb::` types):

### 4.1 Platform Coordinator (`Motherboard::`)
```cpp
// Initialize inputs, LEDs, MIDI, and AudioEngine in one call
Motherboard::init(uint32_t sampleRate = 48000, size_t blockSize = 32, int bitsPerSample = 16);

// Main tick function to run in loop()
// Automatically calls inputs.update(), midi.update(), leds.update(), config.update()
Motherboard::update();
```

### 4.2 Front Panel Inputs (`Motherboard::inputs`)
Configures and reads the 15 generic multiplexer channels (0 to 14):
```cpp
// Channel configuration
Motherboard::inputs.setPot(channel, smoothing = 0.8f);
Motherboard::inputs.setCv(channel, priority = 16);
Motherboard::inputs.setTrigger(channel, onThresh = 12800, offThresh = 1280, priority = 32);
Motherboard::inputs.setButton(channel, onThresh = 25600, offThresh = 38400, longPressMs = 1000);

// Reading values (Thread-safe on both Core 0 and Core 1)
float val = Motherboard::inputs.get(channel);       // Normalized 0.0f to 1.0f
uint16_t raw = Motherboard::inputs.getInt(channel); // Calibrated 16-bit integer 0 to 65535

// Trigger and Button state
bool fired = Motherboard::inputs.isTriggered(channel); // Latched trigger query
bool down  = Motherboard::inputs.isPressed(channel);   // Button/gate state

// Event callbacks
Motherboard::inputs.onChange(channel, [](int rawVal) { ... });
Motherboard::inputs.onTrigger(channel, [](int val) { ... });
Motherboard::inputs.onShortPress(channel, []() { ... });
Motherboard::inputs.onLongPress(channel, []() { ... });
```

### 4.3 Real-Time Audio (`Motherboard::audio`)
Manages the real-time audio pipeline on Core 1:
```cpp
// Start audio streaming with user callback
Motherboard::audio.start(renderAudio);

// Clean pause/resume
Motherboard::audio.stop();
Motherboard::audio.start();

// Read output envelope level (0.0f to 1.0f) for driving panel output LEDs
float level = Motherboard::audio.getLevel();

// Enable Cortex-M33 Flush-to-Zero hardware mode
Motherboard::audio.enableFpuFlushToZero();
```

### 4.4 Persistent Config (`Motherboard::config`)
Zero-dropout live persistence on Pico 2 on-board flash (requires **≥ 128 KB FS** configured in Tools → Flash Size):
```cpp
// Initialize with module-specific defaults ("midiChannel" default 1 is auto-registered)
Motherboard::config.begin({
    { "selectedAlgo", 0 },
    { "ccPitch", 1 }
});

// Read and write settings
uint16_t val = Motherboard::config.get("selectedAlgo");
Motherboard::config.set("selectedAlgo", 3); // Marks config as dirty

// Action when any setting changes (via USB Serial or code)
Motherboard::config.onSet([](const String &key, uint16_t value) {
    // Global change handler
});

// Or listen to a specific key:
Motherboard::config.onSet("ccPitch", [](uint16_t value) {
    // Specific key change handler
});

// Automatic background save: handled by Motherboard::update() after 2 seconds idle!
if (Motherboard::config.getDirty()) {
    Motherboard::config.save(); // Manual immediate save if needed
}

// Built-in USB Serial Configuration Commands (handled automatically in loop):
// - "GET"         -> Replies "CONFIG:{"selectedAlgo":0,"midiChannel":1,...}"
// - "SET key=val" -> Updates config, triggers onSet, replies "OK:key=val"
// - "SAVE"        -> Immediately commits to flash, replies "OK:SAVED"
// * Note: "midiChannel" changes automatically sync to Motherboard::midi without any custom code.
```

### 4.5 MIDI (`Motherboard::midi`)
Non-blocking hardware UART0 MIDI (31250 baud on GP1 RX / GP0 TX):
```cpp
Motherboard::midi.setChannel(1);

// Event callbacks
Motherboard::midi.onNoteOn([](uint8_t note, uint8_t velocity) { ... });
Motherboard::midi.onNoteOff([](uint8_t note, uint8_t velocity) { ... });
Motherboard::midi.onCC(1, [](uint8_t value) { ... });
Motherboard::midi.onClock([]() { ... });
Motherboard::midi.onStart([]() { ... });

// Send & query CC values
Motherboard::midi.sendCC(1, 127);
uint8_t val = Motherboard::midi.getCCValue(1);

// Polling: automatically called by Motherboard::update()
```

### 4.6 Addressable LEDs (`Motherboard::leds`)
Drives the 12 addressable RGB NeoPixels (~60 Hz update rate) with hardware animations, smoothing, one-shot trigger flashes, and brightness control:
```cpp
// Set brightness value [0, 255] or normalized float [0.0f, 1.0f]
Motherboard::leds.setValue(index, 255);
Motherboard::leds.set(index, 1.0f);

// Array bracket access is also supported
Motherboard::leds[index].setValue(255);

// Configure exponential smoothing (0.0f = instant, 0.9f = slow fade)
Motherboard::leds.setSmoothing(index, 0.0f);

// Set color and hardware animations
Motherboard::leds.setColour(index, Motherboard::leds.GREEN); // or RED, BLUE, CYAN, ORANGE, YELLOW, PURPLE, WHITE
Motherboard::leds.setAnimation(index, Motherboard::leds.AnimFastFlash); // or AnimSmoothFlash, AnimSmoothBlink, AnimNone
Motherboard::leds.resetColour(index); // Restore default green / non-animated state

// Trigger a one-shot flash/blink overlay that smoothly ducks the base LED color
Motherboard::leds.triggerFlash(index, Motherboard::leds.BLUE, 350);
Motherboard::leds.triggerBlink(index, Motherboard::leds.BLUE, 350);

// Set direct RGB values
Motherboard::leds.setRGB(index, 255, 0, 128);
Motherboard::leds.setPixelRGB(index, r, g, b);

// Set global brightness scale (0.0f to 1.0f)
Motherboard::leds.setBrightness(0.8f);

// Push frame to strip: automatically called by Motherboard::update()
Motherboard::leds.update();
```

---

## 5. Integrating Faust DSP Code

Faust C++ code integrates seamlessly into the Motherboard callback.

### Step 1: Compile your Faust `.dsp` file
Compile using the Faust CLI targeting C++:
```sh
faust -lang cpp -es 1 -mcd 16 -ftz 2 MyFilter.dsp -o MyFilter.h
```

### Step 2: Include and Instantiate in your Sketch
```cpp
#include <Motherboard.h>
#include "MyFilter.h"

mydsp filter;
float* inputs[1];
float* outputs[2];
float inBuf[32] = { 0 };

void renderAudio(float* outLeft, float* outRight, size_t numSamples) {
    // Update Faust UI controls from Motherboard parameters
    filter.setParamValue("cutoff", Motherboard::inputs.get(8));
    filter.setParamValue("resonance", Motherboard::inputs.get(9));

    inputs[0] = inBuf;
    outputs[0] = outLeft;
    outputs[1] = outRight;

    // Run Faust DSP compute block
    filter.compute(numSamples, inputs, outputs);
}

void setup() {
    Motherboard::init(48000, 32, 16);
    Motherboard::inputs.setPot(8);
    Motherboard::inputs.setPot(9);

    filter.init(48000);

    Motherboard::audio.start(renderAudio);
    Motherboard::audio.setCore0Ready(true);
}

void loop() {
    Motherboard::update();
}
```

---

## 6. Using External Audio Libraries (pico-audio, Teensy Audio, CV/MIDI Modules)

Motherboard is designed to be fully modular. If your project uses an external audio library (such as `pico-audio`, Teensy Audio, or DaisySP) or is a CV/MIDI controller without audio, you can deactivate the internal audio engine by defining `MOTHERBOARD_DISABLE_AUDIO`:

```cpp
// 1. Deactivate Motherboard's internal Core 1 audio engine
#define MOTHERBOARD_DISABLE_AUDIO

#include <Motherboard.h>
#include <pico-audio.h> // Or any external audio library

void setup() {
    // Initializes MUX inputs, NeoPixels, and MIDI, while enabling Cortex-M33 FPU Flush-to-Zero
    Motherboard::init();

    // Initialize your external audio library freely
    // (Pins mb::pins::I2S_BCLK, mb::pins::I2S_LRCLK, mb::pins::I2S_DATA remain available)
}

void loop() {
    Motherboard::update(); // Handles MUX scanning, debouncing, MIDI, LEDs, and auto-save
}

void setup1() {
    // Required if you define your own Core 1 loop and use Motherboard::config flash persistence
    multicore_lockout_victim_init();
}
```

### Benefits:
* **Zero Resource Contention**: Omits `Motherboard::audio`, freeing Core 1 and preventing I2S DMA conflicts.
* **No Header Collisions**: Avoids header guard and class name collisions with external libraries.
* **Automatic FPU Flush-to-Zero**: `Motherboard::init()` still enables hardware FPU Flush-to-Zero on the RP2350 Cortex-M33, preventing denormal slowdowns in external DSP code.

---

## 7. Directory Structure

```
Motherboard/
├── Motherboard.h                   // Main umbrella header (supports MOTHERBOARD_DISABLE_AUDIO)
├── MotherboardPins.h               // Centralized RP2350 hardware pin mappings
├── AudioEngine.h                   // Core 1 dual-core audio engine & callback API
├── ControlManager.h                // Unified 15-channel MUX & input controller
├── ConfigManager.h                 // Zero-dropout live flash page log persistence
├── AudioOutputI2S.h                // Low-level I2S DAC DMA output
├── Input.h                         // Base analog MUX input with auto-calibration
├── InputButton.h                   // Debounced short/long press button driver
├── InputTrigger.h                  // Threshold-based gate/trigger detector
├── SnapInput.h                     // Soft takeover / catch pot driver
├── LED.h                           // Addressable NeoPixel RGB LED driver
├── MidiManager.h                   // Hardware UART MIDI parser & queued TX
├── Registrar.h                     // Static component lifecycle registry
├── README.md                       // Project overview, setup, and quickstart
├── Motherboard_Developer_Guide.md  // Full architecture & API reference
├── LICENSE                         // MIT License
├── Doxyfile                        // Doxygen configuration
├── library.properties              // Arduino library manifest
├── docs/                           // Doxygen theme & generated API HTML
└── examples/
    ├── StarterModule/
    │   └── StarterModule.ino       // Working template module (built-in AudioEngine)
    └── PicoAudioModule/
        └── PicoAudioModule.ino     // Working synth example using pico-audio on Core 1
```
