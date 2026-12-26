#pragma once

#include <string>
#include <vector>
#include "kiss_fft/kiss_fft.h"
#include "miniaudio/miniaudio.h"
#include <cstring>

struct AudioContext {
    ma_decoder decoder;
    ma_pcm_rb ringBuffer;
    ma_device device;
    ma_context maContext;
    bool isFinished = false;
};

struct AudioData {
    int NUM_FREQ_BANDS;

    std::vector<kiss_fft_cpx> fftLeftOut;
    std::vector<kiss_fft_cpx> fftRightOut;

    std::vector<float> leftBands;
    std::vector<float> rightBands;

    std::vector<float> stereoWidth;
    std::vector<float> panning;
};

void dataCallback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount); 

void dataCallbackListen(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount);

bool initAudioPlayer(std::string audioFile, AudioContext& ctx); 

bool initAudioListener(AudioContext& ctx);

void uninitAudioPlayer(AudioContext& ctx);

void uninitAudioListener(AudioContext& ctx);

void initAudioData(AudioData& data);

void updateFreqBands(std::vector<float>& result, const std::vector<kiss_fft_cpx>& fftData, const std::vector<int>& binStarts, const std::vector<int>& binEnds);

void getStereoWidth(std::vector<float>& result, const std::vector<kiss_fft_cpx>& fftLeft, const std::vector<kiss_fft_cpx>& fftRight, const std::vector<int>& binStarts, const std::vector<int>& binEnds);

void getPanning(std::vector<float>& result, const std::vector<float>& leftBands, const std::vector<float>& rightBands);

void processAudioData(AudioContext& ctx, AudioData& data);
