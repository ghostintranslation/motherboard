#ifndef MB_AudioOutputI2S_h
#define MB_AudioOutputI2S_h

#include <I2S.h>
#include "MotherboardPins.h"

#ifndef AUDIO_SAMPLE_RATE
#define AUDIO_SAMPLE_RATE 48000
#endif

namespace mb {

class AudioOutputI2S {
public:
  AudioOutputI2S();
  void write(float* outBufferLeft, float* outBufferRight);
  void end();
  void begin();
  void setBitsPerSample(int bits);
  void setBlockSamples(int samples);
  void configure(int bits, int samples);

private:
  I2S i2s;
  bool isRunning = false;
  byte isPaused = false;
  int bitsPerSample = 32; // Default to 32-bit audio
  int blockSamples = 32;  // Default to 32 samples block size
};

// Hardware I2S initialization is deferred to explicit begin() / configure() calls
// rather than running during global static construction.
inline AudioOutputI2S::AudioOutputI2S() = default;

inline void AudioOutputI2S::configure(int bits, int samples) {
  // Re-initialize if not currently running or if parameters changed
  bool changed = (!isRunning || bitsPerSample != bits || blockSamples != samples);
  if (changed) {
    bitsPerSample = bits;
    blockSamples = samples;
    end();
    begin();
  }
}

inline void AudioOutputI2S::setBitsPerSample(int bits) {
  configure(bits, blockSamples);
}

inline void AudioOutputI2S::setBlockSamples(int samples) {
  configure(bitsPerSample, samples);
}

inline void AudioOutputI2S::write(float* outBufferLeft, float* outBufferRight) {
  if (isPaused) {
    return;
  }

  if (bitsPerSample == 16) {
    // When calling end and begin, the samples available are off and the next loop crashes.
    // Waiting prevents issues in such case.
    while ((int)i2s.availableForWrite() < (blockSamples * 4)) {
      __asm__ __volatile__("nop");
    }

    for (int i = 0; i < blockSamples; i++) {
      // Scale to full signed 16-bit range
      int16_t outL = outBufferLeft[i] * 32767.0f;
      int16_t outR = outBufferRight[i] * 32767.0f;
      i2s.write16(outL, outR);
    }
  } else {
    // When calling end and begin, the samples available are off and the next loop crashes.
    // Waiting prevents issues in such case.
    while ((int)i2s.availableForWrite() < (blockSamples * 8)) {
      __asm__ __volatile__("nop");
    }

    for (int i = 0; i < blockSamples; i++) {
      // Scale to full signed 32-bit range
      int32_t outL = outBufferLeft[i] * 2147483647.0f;
      int32_t outR = outBufferRight[i] * 2147483647.0f;
      i2s.write32(outL, outR);
    }
  }
}

inline void AudioOutputI2S::begin() {
  // Configure I2S Pins using Motherboard hardware definitions
  i2s.setDATA(pins::I2S_DATA);
  i2s.setBCLK(pins::I2S_BCLK);
  i2s.setBitsPerSample(bitsPerSample);
  i2s.setFrequency(AUDIO_SAMPLE_RATE);
  // Calculate buffer size in 32-bit words based on bits per sample and block samples
  int wordsPerBlock = (bitsPerSample == 16) ? blockSamples : (blockSamples * 2);
  i2s.setBuffers(12, wordsPerBlock);
  i2s.begin();
  isRunning = true;
}

/**
 * This is useful when storing data in EEPROM or FLASH
 * to avoid loud "pop"/"click" sound as the clock is unregular during the process.
 */
inline void AudioOutputI2S::end() {
  if (isRunning) {
    i2s.end();
    isRunning = false;
  }
}

} // namespace mb

#endif