# Motherboard

**A reusable Eurorack hardware and firmware platform powered by the Raspberry Pi Pico 2 (RP2350).**

Motherboard separates generic processing circuitry and low-level firmware from the front-panel user interface, making it easy to build new Eurorack modules without reinventing power, I/O, audio, MIDI, or persistence for every design.

This is the third version, previous iterations can be found under the releases tab.

## The Idea

Whether analog or digital, Eurorack modules are often designed from scratch as one-off creations—solving the same hardware and software challenges over and over in slightly different ways.

By separating the **functional circuitry** from the **user interface circuitry**, reusable building blocks emerge:

- **Hardware:** A single generic Motherboard handles power, audio, MIDI, multiplexing, and processing, connecting via standardized headers to any module-specific front panel (pots, jacks, buttons, and LEDs).
- **Firmware:** Low-level hardware management is shared across all modules through the Motherboard SDK, leaving each module's firmware focused purely on its own behavior and DSP.

---

## Hardware Features

- **MCU:** Raspberry Pi Pico 2 (RP2350)
- **Inputs:** 15 multiplexed analog inputs (pots, CV, gates/triggers, or buttons) + 1 dedicated self-calibration channel
- **Outputs:** 16 digital outputs on the expansion header
- **Audio:** 2 Eurorack audio outputs (stereo I2S DAC)
- **LEDs:** Addressable RGB LED output (WS2812B / NeoPixel chain)
- **MIDI:** TRS Type A MIDI In and Out
- **Power:** 10-pin Eurorack either-way (reverse-polarity safe) power header

---

## Repository Structure

```text
motherboard/
├── firmware/
│   └── Motherboard/                # Header-only Arduino SDK, examples, and API docs
├── hardware/
│   └── One_1-0-0_schematic.png     # Reference front-panel ("One") schematic & header pinout
└── LICENSE                         # MIT License
```

---

## Documentation

- **Firmware SDK & Setup:** [`firmware/Motherboard/README.md`](firmware/Motherboard/README.md) — features, requirements, installation, quick start, and RP2350 pinout.
- **Developer Guide:** [`firmware/Motherboard/Motherboard_Developer_Guide.md`](firmware/Motherboard/Motherboard_Developer_Guide.md) — system architecture, full API reference, Faust integration, and external audio library support (`pico-audio`, etc.).
- **Examples:** [`StarterModule.ino`](firmware/Motherboard/examples/StarterModule/StarterModule.ino) and [`PicoAudioModule.ino`](firmware/Motherboard/examples/PicoAudioModule/PicoAudioModule.ino).
- **Hardware Reference:** [`One_1-0-0_schematic.png`](hardware/One_1-0-0_schematic.png) — reference front panel showing the dual 25-pin board-to-board headers connecting a UI board to the Motherboard.

---

## About

Assembled modules and hardware are available on my website:
- Website: https://www.ghostintranslation.com/

Follow my music and hardware projects:
- Bandcamp: https://ghostintranslation.bandcamp.com/
- Instagram: https://www.instagram.com/ghostintranslation/
- YouTube: https://www.youtube.com/ghostintranslation

Support my work:
- Ko-fi: https://ko-fi.com/ghostintranslation
- Buy Me a Coffee: https://www.buymeacoffee.com/ghostintranslation

---

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details.
