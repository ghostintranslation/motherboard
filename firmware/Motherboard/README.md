# Motherboard

Header-only Hardware Abstraction and Audio DSP Platform SDK for **Raspberry Pi Pico 2 (RP2350)** Eurorack modules by [Ghost In Translation](https://ghostintranslation.com).

Motherboard handles dual-core audio streaming, 16-channel multiplexed analog/digital controls with hardware auto-calibration, addressable RGB NeoPixel LEDs, non-blocking hardware UART MIDI, and live append-only flash persistence so you can focus on synthesis and module behavior.

---

## Features

- **Core 1 Real-Time Audio Engine (`Motherboard::audio`)** — Stereo I2S DAC callback running in SRAM (`.time_critical.audio`) with Cortex-M33 FPU Flush-to-Zero enabled and built-in output level envelope tracking. Easily disabled via `#define MOTHERBOARD_DISABLE_AUDIO` when using `pico-audio`.
- **16-Channel Multiplexed Controls (`Motherboard::inputs`)** — 15 configurable channels (pots with smoothing, high-priority CV inputs, debounced short/long-press buttons, latched triggers) plus automatic 5 V range self-calibration on channel 15. Lock-free snapshots safe to read from both cores.
- **Addressable RGB LEDs (`Motherboard::leds`)** — 12 chained NeoPixels updated at ~60 Hz with per-LED smoothing, continuous animations (`AnimSmoothFlash`, `AnimFastFlash`), and one-shot trigger flashes (`triggerFlash`, `triggerBlink`, `AnimSmoothBlink`).
- **Hardware UART MIDI (`Motherboard::midi`)** — Non-blocking 31250 baud parser and queued CC transmitter supporting Note On/Off, CC, Clock, Start/Continue, and running status.
- **Zero-Dropout Flash Persistence (`Motherboard::config`)** — Sub-millisecond 512-byte append-only flash page log across a 128 KB circular pool (256 slots) with automatic idle saving and built-in USB Serial `GET` / `SET` / `SAVE` commands.
- **Namespace Isolation** — All internal classes live in `namespace mb` to avoid global symbol collisions.

---

## Requirements

- **Hardware:** Raspberry Pi Pico 2 (RP2350) + Motherboard PCB (or compatible wiring — see pinout below).
- **Arduino Core:** [Earle Philhower's `arduino-pico`](https://github.com/earlephilhower/arduino-pico) (RP2040/RP2350).
- **Library Dependencies:**
  - `Adafruit NeoPixel`
  - `I2S` (bundled with `arduino-pico`)

### Required Arduino IDE / `arduino-cli` Board Settings

| Setting | Recommended Value | Why |
|---|---|---|
| **Board** | Raspberry Pi Pico 2 (`rp2040:rp2040:rpipico2`) | RP2350 Cortex-M33 + hardware FPU |
| **Flash Size** | **4MB (Sketch: 3968KB, FS: 128KB)** or larger (`flash=4194304_131072`) | **Required:** `ConfigManager` uses a 128 KB flash pool starting at `_FS_start` |
| **CPU Speed** | 150 MHz (default) or 250 MHz (Overclock) | Extra DSP headroom for heavy synth engines |
| **Optimize** | `-O2`, `-O3`, or `-Ofast` (`opt=Fast`) | Recommended for real-time audio |

---

## Installation

### Option 1: Arduino Library Folder
Copy or clone this repository into your Arduino sketchbook libraries folder:
```bash
git clone <repo-url> ~/Documents/Arduino/libraries/Motherboard
```
Then include it in your sketch:
```cpp
#include <Motherboard.h>
```

### Option 2: Bundled Inside a Sketch
Because Motherboard is header-only, you can also copy the `Motherboard/` folder directly into a sketch directory and include it relatively:
```cpp
#include "Motherboard/Motherboard.h"
```

---

## Quick Start

See [examples/StarterModule/StarterModule.ino](examples/StarterModule/StarterModule.ino) for a complete, ready-to-compile module template:

```cpp
#include <Motherboard.h>

volatile float g_phase = 0.0f;
volatile float g_envelope = 0.0f;

// Runs on Core 1 in SRAM
void renderAudio(float* outLeft, float* outRight, size_t numSamples) {
    float freq = 55.0f * powf(2.0f, (Motherboard::inputs.get(8) + Motherboard::inputs.get(4)) * 5.0f);
    float inc = freq / 48000.0f;
    for (size_t i = 0; i < numSamples; i++) {
        g_phase += inc;
        if (g_phase >= 1.0f) g_phase -= 1.0f;
        float s = sinf(g_phase * 6.2831853f) * g_envelope * 0.5f;
        g_envelope *= 0.999f;
        outLeft[i] = s;
        outRight[i] = s;
    }
}

void setup() {
    Motherboard::init(48000, 32, 16);
    Motherboard::inputs.setPot(8, 0.85f);
    Motherboard::inputs.setCv(4, 16);
    Motherboard::inputs.setButton(0);
    Motherboard::inputs.onShortPress(0, []() { g_envelope = 1.0f; });

    Motherboard::config.begin({ { "basePitch", 60 } });
    Motherboard::audio.start(renderAudio);
    Motherboard::audio.setCore0Ready(true);
}

void loop() {
    Motherboard::update();
}
```

### Using External Audio Libraries (`pico-audio`, DaisySP, etc.)
See [examples/PicoAudioModule/PicoAudioModule.ino](examples/PicoAudioModule/PicoAudioModule.ino) for a complete working synthesizer example using `pico-audio` on Core 1. Define `MOTHERBOARD_DISABLE_AUDIO` before including `Motherboard.h` to free Core 1 and the I2S peripheral while keeping inputs, LEDs, MIDI, config persistence, and FPU Flush-to-Zero:

```cpp
#define MOTHERBOARD_DISABLE_AUDIO
#include <Motherboard.h>
```
> **Important:** If you define your own `setup1()` / `loop1()` while using `Motherboard::config`, call `multicore_lockout_victim_init();` at the start of `setup1()` so Core 0 flash saves can safely pause Core 1.

---

## Hardware Pinout (RP2350)

| Peripheral | Pin | Notes |
|---|---|---|
| I2S BCLK / LRCLK / DATA | GP20 / GP21 / GP22 | Stereo I2S DAC output |
| NeoPixel Data | GP10 | 12 chained WS2812B LEDs |
| CD4067 MUX S0..S3 | GP2, GP3, GP6, GP7 | 16-channel analog multiplexer |
| MUX Shared ADC | GP26 (`A0`) | 12-bit ADC scaled to calibrated 16-bit `[0..65535]` |
| Auto-Calibration Reference | GP11 (MUX Ch 15) | Toggled reference divider for live 5 V range calibration |
| Hardware UART0 MIDI | GP1 (RX) / GP0 (TX) | 31250 baud |

---

## Documentation

- **Developer Guide & Architecture Reference:** [Motherboard_Developer_Guide.md](Motherboard_Developer_Guide.md)
- **Doxygen API Reference:** Open `docs/html/index.html` or regenerate locally with:
  ```bash
  doxygen Doxyfile
  ```

---

## License

Released under the [MIT License](LICENSE). Copyright (c) 2026 Ghost In Translation.
