#ifndef MidiManager_h
#define MidiManager_h

#include <Arduino.h>
#include "MotherboardPins.h"
#if defined(ARDUINO_ARCH_RP2040)
#include <hardware/irq.h>
#include <hardware/uart.h>
#endif

namespace mb {

// Callback function type signature for CC value changes
typedef void (*MidiCCCallback)(uint8_t value);
typedef void (*MidiNoteCallback)(uint8_t note, uint8_t velocity);
typedef void (*MidiSystemCallback)();

class MidiManager {
private:
  inline static HardwareSerial *_serial = nullptr;
  inline static uint8_t _rxPin = pins::MIDI_RX_PIN;

  // Stored values for the 128 CCs to detect changes
  inline static uint8_t _ccValues[128] = { 0 };

  // Registered callbacks for the 128 CCs
  inline static MidiCCCallback _ccCallbacks[128] = { nullptr };

  // MIDI Parser State Variables
  inline static uint8_t _runningStatus = 0;
  inline static uint8_t _pendingCcNumber = 0;
  inline static uint8_t _pendingNoteNumber = 0;

  enum ParserState {
    STATE_IDLE,
    STATE_WAIT_DATA_1,
    STATE_WAIT_DATA_2,
    STATE_SYSEX
  };
  inline static ParserState _parserState = STATE_IDLE;

  // Last sent values to filter out duplicates (0xFF = uninitialized sentinel)
  inline static uint8_t _lastSentCcValues[128] = { 0xFF };

  // Deferred outgoing CC queue
  struct PendingCC {
    uint8_t ccNumber;
    uint8_t value;
    uint8_t channel;
  };
  static const uint8_t TX_QUEUE_SIZE = 128;
  inline static PendingCC _txQueue[TX_QUEUE_SIZE];
  inline static volatile uint8_t _txHead = 0;
  inline static volatile uint8_t _txTail = 0;

  inline static MidiSystemCallback _clockCallback = nullptr;
  inline static MidiSystemCallback _startCallback = nullptr;
  inline static MidiNoteCallback _noteOnCallback = nullptr;
  inline static MidiNoteCallback _noteOffCallback = nullptr;

  // Active MIDI Channel (1-16)
  inline static uint8_t _midiChannel = 1;

public:
  // Default constructor for static Motherboard subsystem instance
  MidiManager() = default;

  /**
   * @brief Initialize hardware serial for MIDI reception.
   *
   * @param serialPort Reference to the HardwareSerial port (e.g. Serial1, Serial2)
   * @param rxPin The GPIO pin to map to Serial RX (RP2040/RP2350 specific)
   * @param txPin The GPIO pin to map to Serial TX (default GP0)
   */
  static void begin(HardwareSerial &serialPort = Serial1, uint8_t rxPin = pins::MIDI_RX_PIN, uint8_t txPin = 0) {
    _serial = &serialPort;
    _rxPin = rxPin;

    // Mark all outgoing CC slots as uninitialized so an initial value of 0 is not suppressed
    memset(_lastSentCcValues, 0xFF, sizeof(_lastSentCcValues));

#if defined(ARDUINO_ARCH_RP2040)
    // RP2040/RP2350 core pin mapping API
    if (_serial == &Serial1) {
      Serial1.setRX(_rxPin);
      Serial1.setTX(txPin);
    }
#if defined(Serial2)
    else if (_serial == &Serial2) {
      Serial2.setRX(_rxPin);
      Serial2.setTX(txPin);
    }
#endif
#endif

    // Enable internal pull-up on the RX pin in case the optocoupler circuit lacks one
    pinMode(_rxPin, INPUT_PULLUP);

    // Standard MIDI baud rate is 31250
    _serial->begin(31250);

#if defined(ARDUINO_ARCH_RP2040)
    // Set UART interrupt priority to a lower priority (0x80) to ensure
    // audio interrupts can pre-empt it, preventing sound crackling.
    irq_set_priority(_serial == &Serial1 ? UART0_IRQ : UART1_IRQ, 0x80);
#endif
  }

  /**
   * @brief Assign a callback function to a CC number.
   *
   * @param ccNumber CC controller number (0-127)
   * @param callback Function to call when the value of the CC changes
   */
  static void onCC(uint8_t ccNumber, MidiCCCallback callback) {
    if (ccNumber < 128) {
      _ccCallbacks[ccNumber] = callback;
    }
  }

  static void onNoteOn(MidiNoteCallback callback) { _noteOnCallback = callback; }

  static void onNoteOff(MidiNoteCallback callback) { _noteOffCallback = callback; }

  static void onClock(MidiSystemCallback callback) { _clockCallback = callback; }

  static void onStart(MidiSystemCallback callback) { _startCallback = callback; }

  static void setChannel(uint8_t channel) {
    if (channel >= 1 && channel <= 16) {
      _midiChannel = channel;
    }
  }

  static uint8_t getChannel() { return _midiChannel; }

  /**
   * @brief Send a MIDI CC message (deferred through a queue).
   *
   * @param ccNumber CC controller number (0-127)
   * @param value CC value (0-127)
   * @param channel MIDI channel (1-16, default is 1)
   */
  static void sendCC(uint8_t ccNumber, uint8_t value, uint8_t channel = 0) {
    if (!_serial || ccNumber >= 128)
      return;

    uint8_t targetChannel = (channel == 0) ? _midiChannel : channel;

    noInterrupts(); // Protect shared queue and state access against hardware timer ISR

    // 1. Only queue if the value differs from the last sent value
    if (_lastSentCcValues[ccNumber] == value) {
      interrupts();
      return;
    }

    // 2. Queue the message to be sent by update() in the main thread
    uint8_t nextHead = (_txHead + 1) % TX_QUEUE_SIZE;
    if (nextHead != _txTail) { // Check for overflow
      _txQueue[_txHead] = {ccNumber, value, targetChannel};
      _lastSentCcValues[ccNumber] = value; // Update only if successfully queued!

#if defined(ARDUINO_ARCH_RP2040)
      asm volatile("" ::
                       : "memory"); // compiler barrier to ensure write ordering
#endif
      _txHead = nextHead;
    }

    interrupts();
  }

  /**
   * @brief Process incoming bytes and deferred outgoing CC messages.
   *        This should be called periodically in the main loop().
   */
  static void update() {
    if (!_serial)
      return;

    // 1. Process any deferred outgoing CC messages in the main loop context
    while (_txTail != _txHead) {
      PendingCC msg = _txQueue[_txTail];
#if defined(ARDUINO_ARCH_RP2040)
      asm volatile("" ::: "memory"); // compiler barrier to ensure read ordering
#endif
      _txTail = (_txTail + 1) % TX_QUEUE_SIZE;
      uint8_t status = 0xB0 | ((msg.channel - 1) & 0x0F);
      _serial->write(status);
      _serial->write(msg.ccNumber & 0x7F);
      _serial->write(msg.value & 0x7F);
    }

    // 2. Read all available bytes in the Serial RX buffer
    while (_serial->available() > 0) {
      uint8_t b = _serial->read();

      // 1. Handle MIDI Real-Time Messages (0xF8 - 0xFF)
      // These are single-byte messages that can interleave anywhere,
      // and they MUST NOT disrupt the current running status or state machine.
      if (b >= 0xF8) {
        if (b == 0xF8 && _clockCallback != nullptr) {
          _clockCallback();
        } else if ((b == 0xFA || b == 0xFB) && _startCallback != nullptr) {
          _startCallback();
        }
        continue;
      }

      // 2. Status Bytes (0x80 - 0xF7)
      if (b & 0x80) {
        // System Common / SysEx status bytes (0xF0 - 0xF7)
        if (b >= 0xF0) {
          _runningStatus = 0; // SysCommon clears running status
          if (b == 0xF0) {
            _parserState = STATE_SYSEX;
          } else {
            _parserState = STATE_IDLE;
          }
          continue;
        }

        // Channel Voice Messages (0x80 - 0xEF)
        _runningStatus = b;
        _parserState = STATE_WAIT_DATA_1;
      }
      // 3. Data Bytes (0x00 - 0x7F)
      else {
        // If we are currently parsing a SysEx block, skip the byte
        if (_parserState == STATE_SYSEX) {
          continue;
        }

        // Identify message type from running status (high nibble)
        uint8_t messageType = _runningStatus & 0xF0;
        uint8_t channel = (_runningStatus & 0x0F) + 1;
        bool channelMatches = (channel == _midiChannel);

        if (messageType == 0xB0) {
          // Control Change (CC) Message
          // Filter by MIDI Channel (0-15 matches _midiChannel - 1)
          if (channelMatches) {
            if (_parserState == STATE_WAIT_DATA_1) {
              _pendingCcNumber = b;
              _parserState = STATE_WAIT_DATA_2;
            } else if (_parserState == STATE_WAIT_DATA_2) {
              uint8_t value = b;
              if (_pendingCcNumber < 128) {
                // Trigger callback only if the CC value has changed
                if (_ccValues[_pendingCcNumber] != value) {
                  _ccValues[_pendingCcNumber] = value;
                  if (_ccCallbacks[_pendingCcNumber] != nullptr) {
                    _ccCallbacks[_pendingCcNumber](value);
                  }
                }
              }
              // Transition back to WAIT_DATA_1 to support MIDI running status
              _parserState = STATE_WAIT_DATA_1;
            }
          } else {
            // Skip data bytes for other channels to maintain parser alignment
            if (_parserState == STATE_WAIT_DATA_1) {
              _parserState = STATE_WAIT_DATA_2;
            } else {
              _parserState = STATE_WAIT_DATA_1;
            }
          }
        } else if (messageType == 0x90 || messageType == 0x80) {
          // Note On (0x90) and Note Off (0x80) Messages
          if (channelMatches) {
            if (_parserState == STATE_WAIT_DATA_1) {
              _pendingNoteNumber = b; // MIDI note number (0-127)
              _parserState = STATE_WAIT_DATA_2;
            } else if (_parserState == STATE_WAIT_DATA_2) {
              uint8_t velocity = b;
              if (messageType == 0x90 && velocity > 0) {
                if (_noteOnCallback != nullptr) {
                  _noteOnCallback(_pendingNoteNumber, velocity);
                }
              } else {
                // Note Off message (0x80) or Note On (0x90) with velocity 0
                if (_noteOffCallback != nullptr) {
                  _noteOffCallback(_pendingNoteNumber, velocity);
                }
              }
              // Transition back to WAIT_DATA_1 to support MIDI running status
              _parserState = STATE_WAIT_DATA_1;
            }
          } else {
            // Skip data bytes for other channels to maintain parser alignment
            if (_parserState == STATE_WAIT_DATA_1) {
              _parserState = STATE_WAIT_DATA_2;
            } else {
              _parserState = STATE_WAIT_DATA_1;
            }
          }
        } else {
          // Other message types (Pitch Bend, Program Change, etc.)
          // We need to keep tracking state so the parser doesn't get
          // misaligned.
          uint8_t numDataBytes = 2;
          if (messageType == 0xC0 || messageType == 0xD0) {
            numDataBytes =
                1; // Program Change and Channel Pressure only have 1 data byte
          }

          if (_parserState == STATE_WAIT_DATA_1) {
            if (numDataBytes == 1) {
              // 1-byte message completed. Stay in WAIT_DATA_1 to support
              // running status.
            } else {
              _parserState = STATE_WAIT_DATA_2;
            }
          } else if (_parserState == STATE_WAIT_DATA_2) {
            // 2-byte message completed. Transition back to WAIT_DATA_1.
            _parserState = STATE_WAIT_DATA_1;
          }
        }
      }
    }
  }

  /**
   * @brief Get the current value of a CC controller.
   *
   * @param ccNumber CC controller number (0-127)
   * @return uint8_t Current CC value (0-127)
   */
  static uint8_t getCCValue(uint8_t ccNumber) {
    if (ccNumber < 128) {
      return _ccValues[ccNumber];
    }
    return 0;
  }
};

} // namespace mb

#endif
