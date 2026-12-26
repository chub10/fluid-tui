#include <algorithm>
#include <string>
#include <vector>
#include "kiss_fft/kiss_fftr.h"
#include "miniaudio/miniaudio.h"
#include "audio_utils.hpp"
#include <cstring>

namespace {
    const int FFT_SIZE = 1024;
    const int NUM_CHANNELS = 2;
    const int NUM_FREQ_BANDS = 10;

    std::vector<float> leftSampleWindow(FFT_SIZE, 0.0f);
    std::vector<float> rightSampleWindow(FFT_SIZE, 0.0f);

    kiss_fftr_cfg fftConfig = kiss_fftr_alloc(static_cast<int>(FFT_SIZE), 0, nullptr, nullptr);
    std::vector<kiss_fft_scalar> fftLeftIn(FFT_SIZE, 0.0f);
    std::vector<kiss_fft_scalar> fftRightIn(FFT_SIZE, 0.0f);

    std::vector<float> hann(FFT_SIZE);

    std::vector<int> binStarts(NUM_FREQ_BANDS);
    std::vector<int> binEnds(NUM_FREQ_BANDS);

}

void dataCallback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount) {
    auto* ctx = static_cast<AudioContext*>(pDevice->pUserData);
    float* output = static_cast<float*>(pOutput);

    ma_uint64 framesRead = 0;
    ma_decoder_read_pcm_frames(&ctx->decoder, output, frameCount, &framesRead);

    // handle case where number of frames read is less than expected amount
    if (framesRead < frameCount) {
        ctx->isFinished = true;
    }

    // write frames to ring buffer
    ma_uint32 framesToWrite = static_cast<ma_uint32>(framesRead);
    void* pWriteBuffer = nullptr;
    if (ma_pcm_rb_acquire_write(&ctx->ringBuffer, &framesToWrite, &pWriteBuffer) == MA_SUCCESS && framesToWrite > 0) {
        std::memcpy(pWriteBuffer, output, framesToWrite * NUM_CHANNELS * sizeof(float));
        ma_pcm_rb_commit_write(&ctx->ringBuffer, framesToWrite);
    }
}

void dataCallbackListen(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount) {
    auto* ctx = static_cast<AudioContext*>(pDevice->pUserData);
    const float* inputSamples = static_cast<const float*>(pInput);
    ma_uint32 framesWritten = 0;

    while (framesWritten < frameCount) {
        void* pMappedBuffer = nullptr;
        ma_uint32 framesToWrite = frameCount - framesWritten;

        if (ma_pcm_rb_acquire_write(&ctx->ringBuffer, &framesToWrite, &pMappedBuffer) != MA_SUCCESS || framesToWrite == 0) {
            break;
        }

        // copy frames into ring buffer
        const float* src = inputSamples + framesWritten * NUM_CHANNELS;
        ma_copy_pcm_frames(pMappedBuffer, src, framesToWrite, pDevice->capture.format, NUM_CHANNELS); 
        ma_pcm_rb_commit_write(&ctx->ringBuffer, framesToWrite);
        framesWritten += framesToWrite;
    }
}

bool initAudioPlayer(std::string audioFile, AudioContext& ctx) {
    // configure decoder
    ma_decoder_config decConfig = ma_decoder_config_init(ma_format_f32, NUM_CHANNELS, 44100);
    if (ma_decoder_init_file(audioFile.c_str(), &decConfig, &ctx.decoder) != MA_SUCCESS) {
        return false;
    }

    // set up ring buffer
    if (ma_pcm_rb_init(ma_format_f32, NUM_CHANNELS, FFT_SIZE * 4, nullptr, nullptr, &ctx.ringBuffer) != MA_SUCCESS) {
        ma_decoder_uninit(&ctx.decoder);
        return false;
    }

    // set device options
    ma_device_config devConfig = ma_device_config_init(ma_device_type_playback);
    devConfig.playback.format = ma_format_f32;
    devConfig.playback.channels = NUM_CHANNELS;
    devConfig.sampleRate = 44100;
    devConfig.dataCallback = dataCallback;
    devConfig.pUserData = &ctx;

    // initialize device
    if (ma_device_init(nullptr, &devConfig, &ctx.device) != MA_SUCCESS) {
        return false;
    }

    // start device
    if (ma_device_start(&ctx.device) != MA_SUCCESS) {
        ma_device_uninit(&ctx.device);
        return false;
    }

    return true;
}

bool initAudioListener(AudioContext& ctx) {
    // initialize pulseaudio context
    ma_backend backends[] = {ma_backend_pulseaudio};
    if (ma_context_init(backends, 1, NULL, &ctx.maContext) != MA_SUCCESS) {
        return false;
    }

    // get lists of playback and capture devices
    ma_device_info* playbackDevices;
    ma_uint32 playbackCount;
    ma_device_info* captureDevices;
    ma_uint32 captureCount;
    if (ma_context_get_devices(&ctx.maContext, &playbackDevices, &playbackCount, &captureDevices, &captureCount) != MA_SUCCESS) {
        ma_context_uninit(&ctx.maContext);
        return false;
    }

    // find default playback device
    std::string defaultPlaybackID;
    for (ma_uint32 i = 0; i < playbackCount; i++) {
        if (playbackDevices[i].isDefault) {
            defaultPlaybackID = playbackDevices[i].id.pulse;
        }
    }
    if (defaultPlaybackID.empty()) {
        ma_context_uninit(&ctx.maContext);
        return false;
    }

    // find default playback device's corresponding monitor
    ma_device_id* monitorID = nullptr;
    const std::string expectedMonitorID = defaultPlaybackID + ".monitor";
    for (ma_uint32 i = 0; i < captureCount; i++) {
        if (captureDevices[i].id.pulse == expectedMonitorID) {
            monitorID = &captureDevices[i].id;
        }
    }
    if (!monitorID) {
        ma_context_uninit(&ctx.maContext);
        return false;
    }

    // set device options
    ma_device_config devConfig = ma_device_config_init(ma_device_type_capture);
    devConfig.capture.pDeviceID = monitorID;
    devConfig.capture.format = ma_format_f32;
    devConfig.capture.channels = 2;
    devConfig.sampleRate = 48000;
    devConfig.dataCallback = dataCallbackListen;
    devConfig.pUserData = &ctx;

    // initialize device
    if (ma_device_init(nullptr, &devConfig, &ctx.device) != MA_SUCCESS) {
        return false;
    }

    // set up ring buffer
    if (ma_pcm_rb_init(ma_format_f32, NUM_CHANNELS, FFT_SIZE * 4, nullptr, nullptr, &ctx.ringBuffer) != MA_SUCCESS) {
        ma_context_uninit(&ctx.maContext);
        return false;
    }

    // start device
    if (ma_device_start(&ctx.device) != MA_SUCCESS) {
        ma_device_uninit(&ctx.device);
        return false;
    }

    return true;
}

void uninitAudioPlayer(AudioContext& ctx) {
    ma_device_uninit(&ctx.device);
    ma_pcm_rb_uninit(&ctx.ringBuffer);
    ma_decoder_uninit(&ctx.decoder);
}

void uninitAudioListener(AudioContext& ctx) {
    ma_device_uninit(&ctx.device);
    ma_context_uninit(&ctx.maContext);
    ma_pcm_rb_uninit(&ctx.ringBuffer);
}

void initAudioData(AudioData& data) {
    // precompute hann window
    for (int i = 0; i < FFT_SIZE; ++i) {
        hann[i] = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(std::numbers::pi) * i / (FFT_SIZE - 1)));
    }

    // precompute bin ranges for each frequency band
    const int maxBin = FFT_SIZE / 2;
    for (int i = 0; i < NUM_FREQ_BANDS; i++) {
        float bandLeft = static_cast<float>(i) / NUM_FREQ_BANDS;
        float bandRight = static_cast<float>(i+1) / NUM_FREQ_BANDS;

        // calculate indexes of bin bounds for current band
        binStarts[i] = static_cast<int>(std::pow(maxBin, bandLeft));
        binEnds[i] = std::max(binStarts[i]+1, static_cast<int>(std::pow(maxBin, bandRight)));

        // clamp bins within valid range
        binStarts[i] = std::min(binStarts[i], maxBin - 1);
        binEnds[i] = std::min(binEnds[i], maxBin);
    }

    // initialize audio data struct
    data.NUM_FREQ_BANDS = NUM_FREQ_BANDS;

    data.fftLeftOut.resize(FFT_SIZE / 2 + 1);
    data.fftRightOut.resize(FFT_SIZE / 2 + 1);

    data.leftBands.resize(NUM_FREQ_BANDS, 0.0f);
    data.rightBands.resize(NUM_FREQ_BANDS, 0.0f);

    data.stereoWidth.resize(NUM_FREQ_BANDS);
    data.panning.resize(NUM_FREQ_BANDS);
}

void updateFreqBands(std::vector<float>& result, const std::vector<kiss_fft_cpx>& fftData, const std::vector<int>& binStarts, const std::vector<int>& binEnds) {
    for (int i = 0; i < NUM_FREQ_BANDS; i++) {
        // find highest magnitude in each bin
        float peak = 0.0f;
        for (int j = binStarts[i]; j < binEnds[i]; j++) {
            float real = fftData[j].r;
            float imaginary = fftData[j].i;
            float mag = sqrtf(real*real + imaginary*imaginary) / (FFT_SIZE / 2.0f);
            peak = std::max(peak, mag);
        }

        // convert to db, then normalize between 0 and 1
        float db = 20.0f * std::log10(peak + 1e-6f);
        db = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);

        result[i] = db;
    }
}

void getStereoWidth(std::vector<float>& result, const std::vector<kiss_fft_cpx>& fftLeft, const std::vector<kiss_fft_cpx>& fftRight, const std::vector<int>& binStarts, const std::vector<int>& binEnds) {
    for (int i = 0; i < NUM_FREQ_BANDS; i++) {
        float midEnergy = 0.0f;
        float sideEnergy = 0.0f;

        for (int j = binStarts[i]; j < binEnds[i]; j++) {
            kiss_fft_cpx thisMid;
            kiss_fft_cpx thisSide;
            thisMid.r = (fftLeft[j].r + fftRight[j].r) * 0.5f;
            thisMid.i = (fftLeft[j].i + fftRight[j].i) * 0.5f;
            thisSide.r = (fftLeft[j].r - fftRight[j].r) * 0.5f;
            thisSide.i = (fftLeft[j].i - fftRight[j].i) * 0.5f;
            midEnergy += thisMid.r*thisMid.r + thisMid.i*thisMid.i;
            sideEnergy += thisSide.r*thisSide.r + thisSide.i*thisSide.i;
        }

        result[i] = sqrtf(sideEnergy) / (sqrtf(sideEnergy) + sqrtf(midEnergy) + 0.1f);
        result[i] = powf(result[i], 0.5);
    }
}

void getPanning(std::vector<float>& result, const std::vector<float>& leftBands, const std::vector<float>& rightBands) {
    for (int i = 0; i < NUM_FREQ_BANDS; i++) {
        float r = powf(10, (rightBands[i] - leftBands[i]) * 3);
        result[i] = 4 / std::numbers::pi * atan(r) - 1;
    }
}

void processAudioData(AudioContext& ctx, AudioData& data) {
    ma_uint32 numFramesAvailable = ma_pcm_rb_available_read(&ctx.ringBuffer);
    if (numFramesAvailable > 0) {

        ma_uint32 toRead = std::min(numFramesAvailable, static_cast<ma_uint32>(FFT_SIZE));
        void* pReadBuffer = nullptr;
        if (ma_pcm_rb_acquire_read(&ctx.ringBuffer, &toRead, &pReadBuffer) == MA_SUCCESS && toRead > 0) {

            // update sliding windows for sample data
            const float* samples = static_cast<const float*>(pReadBuffer);

            // Shift old samples out
            std::memmove(leftSampleWindow.data(), leftSampleWindow.data() + toRead, (FFT_SIZE - toRead) * sizeof(float));
            std::memmove(rightSampleWindow.data(), rightSampleWindow.data() + toRead, (FFT_SIZE - toRead) * sizeof(float));

            // separate left and right channels
            size_t offset = FFT_SIZE - toRead;
            for (ma_uint32 i = 0; i < toRead; ++i) {
                leftSampleWindow[offset + i]  = samples[i * 2];
                rightSampleWindow[offset + i] = samples[i * 2 + 1];
            }

            ma_pcm_rb_commit_read(&ctx.ringBuffer, toRead);
        }
    }

    // apply hann window to FFT inputs
    for (int i = 0; i < FFT_SIZE; i++) {
        fftLeftIn[i] = leftSampleWindow[i] * hann[i];
        fftRightIn[i] = rightSampleWindow[i] * hann[i];
    }

    // run FFT on each channel
    kiss_fftr(fftConfig, fftLeftIn.data(), data.fftLeftOut.data());
    kiss_fftr(fftConfig, fftRightIn.data(), data.fftRightOut.data());

    updateFreqBands(data.leftBands, data.fftLeftOut, binStarts, binEnds);
    updateFreqBands(data.rightBands, data.fftRightOut, binStarts, binEnds);
    getStereoWidth(data.stereoWidth, data.fftLeftOut, data.fftRightOut, binStarts, binEnds);
    getPanning(data.panning, data.leftBands, data.rightBands);
}
