#ifndef AudioEngine_h
#define AudioEngine_h

#include <Arduino.h>
#include <math.h>
#if defined(ARDUINO_ARCH_RP2040)
#include <pico/multicore.h>
#endif
#include "MotherboardPins.h"
#include "AudioOutputI2S.h"

#ifndef MAX_AUDIO_BLOCK_SAMPLES
#define MAX_AUDIO_BLOCK_SAMPLES 256
#endif

namespace mb {

/**
 * @brief User-provided audio render callback function signature.
 * 
 * @param outLeft Pointer to left channel float output buffer [-1.0f, +1.0f]
 * @param outRight Pointer to right channel float output buffer [-1.0f, +1.0f]
 * @param numSamples Number of audio frames in the current block
 */
typedef void (*AudioRenderCallback)(float* outLeft, float* outRight, size_t numSamples);

/**
 * @class AudioEngine
 * @brief Manages real-time audio I/O on Core 1 for the Motherboard platform.
 * 
 * AudioEngine abstracts the dual-core boundary, FPU Flush-to-Zero optimization,
 * I2S DMA streaming, and provides an audio callback pattern similar to Daisy / Bela.
 * 
 * All Core 1 execution paths and buffers reside in SRAM (.time_critical.audio)
 * to ensure 100% glitch-free audio without flash (XIP) stalls.
 */
class AudioEngine {
public:
    /**
     * @brief Initialize audio engine parameters (called on Core 0 during setup).
     */
    static void init(uint32_t sampleRate = 48000, size_t blockSize = 32, int bitsPerSample = 32);

    /**
     * @brief Start the real-time audio engine with an optional callback.
     */
    static void start(AudioRenderCallback callback = nullptr);

    /**
     * @brief Stop / pause audio rendering cleanly.
     */
    static void stop();

    /**
     * @brief Returns true if the audio engine is actively rendering.
     */
    static bool isRunning();

    /**
     * @brief Register or update the audio callback function.
     */
    static void setCallback(AudioRenderCallback callback);

    /**
     * @brief Set audio block size in samples (e.g. 32, 64, 128).
     */
    static void setBlockSize(size_t blockSize);

    /**
     * @brief Set bit depth per sample (16 or 32).
     */
    static void setBitsPerSample(int bits);

    /**
     * @brief Get configured sample rate in Hz.
     */
    static uint32_t getSampleRate();

    /**
     * @brief Get configured block size in samples.
     */
    static size_t getBlockSize();

    /**
     * @brief Thread-safe reading of master output level envelope (0.0f to 1.0f).
     *        Useful for driving panel output/envelope LEDs without extra DSP code.
     */
    static float getLevel();

    /**
     * @brief Enable Flush-to-Zero (FZ) mode on the Cortex-M33 hardware FPU
     *        to prevent severe CPU stalls on floating point denormals.
     */
    static void enableFpuFlushToZero();

    /**
     * @brief Signal from Core 0 that system initialization is complete.
     */
    static void setCore0Ready(bool ready = true);

    /**
     * @brief Core 1 setup hook. Called automatically by the platform runtime.
     */
    static void core1Setup();

    /**
     * @brief Core 1 process hook. Executes the real-time audio render loop in SRAM.
     */
    static void core1Process();

private:
    static AudioOutputI2S s_i2s;
    static AudioRenderCallback s_callback;
    static volatile bool s_audioActive;
    static volatile bool s_i2sRunning;
    static volatile bool s_core0Ready;
    static uint32_t s_sampleRate;
    static size_t s_blockSize;
    static int s_bitsPerSample;
    static volatile float s_outputEnvelope;

    // RAM-resident scratch buffers for rendering
    static float s_outLeft[MAX_AUDIO_BLOCK_SAMPLES];
    static float s_outRight[MAX_AUDIO_BLOCK_SAMPLES];
};

// ============================================================================
// Inline Static Member Definitions
// ============================================================================

inline AudioOutputI2S AudioEngine::s_i2s;
inline AudioRenderCallback AudioEngine::s_callback = nullptr;
inline volatile bool AudioEngine::s_audioActive = false;
inline volatile bool AudioEngine::s_i2sRunning = false;
inline volatile bool AudioEngine::s_core0Ready = false;
inline uint32_t AudioEngine::s_sampleRate = 48000;
inline size_t AudioEngine::s_blockSize = 32;
inline int AudioEngine::s_bitsPerSample = 32;
inline volatile float AudioEngine::s_outputEnvelope = 0.0f;

inline float AudioEngine::s_outLeft[MAX_AUDIO_BLOCK_SAMPLES] = { 0.0f };
inline float AudioEngine::s_outRight[MAX_AUDIO_BLOCK_SAMPLES] = { 0.0f };

inline void AudioEngine::enableFpuFlushToZero() {
#if defined(__ARM_FP) && (__ARM_FP > 0)
    // Enable Flush-to-Zero (FZ) mode on the Cortex-M33 hardware FPU
    uint32_t fpscr;
    __asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
    fpscr |= (1 << 24); // Set bit 24 (FZ)
    __asm__ __volatile__("vmsr fpscr, %0" :: "r"(fpscr));
#endif
}

inline void AudioEngine::init(uint32_t sampleRate, size_t blockSize, int bitsPerSample) {
    enableFpuFlushToZero();
    s_sampleRate = sampleRate;
    s_blockSize = (blockSize <= MAX_AUDIO_BLOCK_SAMPLES) ? blockSize : MAX_AUDIO_BLOCK_SAMPLES;
    s_bitsPerSample = bitsPerSample;
    s_i2s.end(); // Release resources on Core 0 so Core 1 can claim them
}

inline void AudioEngine::start(AudioRenderCallback callback) {
    if (callback != nullptr) {
        s_callback = callback;
    }
    s_audioActive = true;
}

inline void AudioEngine::stop() {
    s_audioActive = false;
    // Wait for Core 1 to park I2S cleanly
    while (s_i2sRunning) {
        delay(1);
    }
}

inline bool AudioEngine::isRunning() {
    return s_audioActive && s_i2sRunning;
}

inline void AudioEngine::setCallback(AudioRenderCallback callback) {
    s_callback = callback;
}

inline void AudioEngine::setBlockSize(size_t blockSize) {
    s_blockSize = (blockSize <= MAX_AUDIO_BLOCK_SAMPLES) ? blockSize : MAX_AUDIO_BLOCK_SAMPLES;
    if (s_i2sRunning) {
        s_i2s.configure(s_bitsPerSample, s_blockSize);
    }
}

inline void AudioEngine::setBitsPerSample(int bits) {
    s_bitsPerSample = bits;
    if (s_i2sRunning) {
        s_i2s.configure(s_bitsPerSample, s_blockSize);
    }
}

inline uint32_t AudioEngine::getSampleRate() {
    return s_sampleRate;
}

inline size_t AudioEngine::getBlockSize() {
    return s_blockSize;
}

inline float AudioEngine::getLevel() {
    return s_outputEnvelope;
}

inline void AudioEngine::setCore0Ready(bool ready) {
    s_core0Ready = ready;
}

// ============================================================================
// Core 1 Audio Lifecycle (100% SRAM Resident)
// ============================================================================

inline void AudioEngine::core1Setup() {
    enableFpuFlushToZero();
#if defined(ARDUINO_ARCH_RP2040)
    multicore_lockout_victim_init();
#endif
    while (!s_core0Ready) {
        delay(1);
    }
}

inline void __attribute__((section(".time_critical.audio"), noinline)) AudioEngine::core1Process() {
    enableFpuFlushToZero();

    if (s_audioActive) {
        if (!s_i2sRunning) {
            s_i2s.configure(s_bitsPerSample, s_blockSize);
            s_i2sRunning = true;
        }

        // 1. Clear output buffers
        for (size_t i = 0; i < s_blockSize; i++) {
            s_outLeft[i] = 0.0f;
            s_outRight[i] = 0.0f;
        }

        // 2. Execute user audio callback
        AudioRenderCallback cb = s_callback;
        if (cb != nullptr) {
            cb(s_outLeft, s_outRight, s_blockSize);
        }

        // 3. Track output envelope for panel LED feedback
        float maxSample = 0.0f;
        for (size_t i = 0; i < s_blockSize; i++) {
            float absL = fabsf(s_outLeft[i]);
            float absR = fabsf(s_outRight[i]);
            if (absL > maxSample) maxSample = absL;
            if (absR > maxSample) maxSample = absR;
        }

        // Ignore residual DSP DC offset / filter noise floor (< -54 dB)
        if (maxSample < 0.002f) {
            maxSample = 0.0f;
        }

        if (maxSample > s_outputEnvelope) {
            s_outputEnvelope = maxSample; // Fast attack
        } else {
            // Snappy envelope decay for percussive feedback
            s_outputEnvelope *= 0.9f;   // Responsive musical decay
            if (s_outputEnvelope < 0.002f) {
                s_outputEnvelope = 0.0f; // Drop cleanly to absolute zero when silent
            }
        }

        // 4. Stream to I2S DAC (stereo)
        s_i2s.write(s_outLeft, s_outRight);
    } else {
        if (s_i2sRunning) {
            s_i2s.end();
            s_i2sRunning = false;
        }
        delay(1);
    }
}

} // namespace mb

#if defined(ARDUINO_ARCH_RP2040)
// Automatically connect Core 1 lifecycle to AudioEngine
extern "C" {
    void __attribute__((weak)) setup1() {
        mb::AudioEngine::core1Setup();
    }

    void __attribute__((weak)) loop1() {
        mb::AudioEngine::core1Process();
    }
}
#endif

#endif // AudioEngine_h
