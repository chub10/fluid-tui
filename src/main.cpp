#include <algorithm>
#include <cmath>
#include <cstring>
#include <ftxui/ftxui.hpp>
#include <random>
#include <vector>
#include "miniaudio/miniaudio.h"
#include "kiss_fft/kiss_fftr.h"

using namespace ftxui;

struct AudioData {
    int NUM_FREQ_BANDS;

    std::vector<kiss_fft_cpx> fftLeftOut;
    std::vector<kiss_fft_cpx> fftRightOut;

    std::vector<float> leftBands;
    std::vector<float> rightBands;

    std::vector<float> stereoWidth;
    std::vector<float> panning;
};

// random number generator
std::random_device rd;
std::mt19937 gen(rd());
std::uniform_real_distribution<float> dist(0.0f, 1.0f);

// TODO: move class into own file
class FluidSim {
    public:
        const int NUM_X = 100;
        const int NUM_Y = 100;

        FluidSim() :
            vx(NUM_X, std::vector<float>(NUM_Y)),
            vy(NUM_X, std::vector<float>(NUM_Y)),
            density(NUM_X, std::vector<float>(NUM_Y)),
            lifetime(NUM_X, std::vector<float>(NUM_Y)) {}

        void update(float dt) {
            applyDivergence();
            applyAdvection(dt);

            // gradually remove density
            for (auto& row : density) {
                for (auto& i : row) {
                    i *= std::max(0.0f, 1.0f - (7.0f * dt));
                }
            }
        }

        void addDensity(int x, int y, float strength, int radius) {
            radius = std::max(1, radius);
            const int maxDist = radius * 3;
            for(int offsetX = -maxDist; offsetX <= maxDist; offsetX++) {
                for (int offsetY = -maxDist; offsetY <= maxDist; offsetY++) {
                    // ensure radius stays in bounds
                    if (x + offsetX >= 0 && x + offsetX < NUM_X && y + offsetY >= 0 && y + offsetY < NUM_Y) {
                        // add less to cells further from center
                        float weight = exp(-(offsetX*offsetX + offsetY*offsetY) / (2 * radius*radius));
                        density[x+offsetX][y+offsetY] += strength * weight;
                        if (weight > 0.2f) {
                            lifetime[x+offsetX][y+offsetY] = 0.0f;
                        }
                    }
                }
            }
        }

        void addVelocity(int x, int y, int velX, int velY, int radius) {
            radius = std::max(1, radius);
            const int maxDist = radius * 3;
            for(int offsetX = -maxDist; offsetX <= maxDist; offsetX++) {
                for (int offsetY = -maxDist; offsetY <= maxDist; offsetY++) {
                    // ensure radius stays in bounds
                    if (x + offsetX >= 0 && x + offsetX < NUM_X && y + offsetY >= 0 && y + offsetY < NUM_Y) {
                        // add less to cells further from center
                        float weight = exp(-(offsetX*offsetX + offsetY*offsetY) / (2 * radius*radius));
                        vx[x+offsetX][y+offsetY] += velX * weight;
                        vy[x+offsetX][y+offsetY] += velY * weight;
                    }
                }
            }
        }

        void reactToAudio(const AudioData& data) {
            float totalPower = 0.0f;
            for (int i = 0; i < data.NUM_FREQ_BANDS; i++) {
                totalPower += data.leftBands[i] + data.rightBands[i];
            }
            for (int i = 0; i < data.NUM_FREQ_BANDS; i++) {
                float width = data.stereoWidth[i];
                float pan = data.panning[i];
                float power = data.leftBands[i] + data.rightBands[i] * 200;
                if (i < 2) {
                    power *= 2;
                }
                float speed = power;
                float density = power / 100.0f;
                if (i < 2 && power > 200) {
                    density *= 10;
                }
                float angle = dist(gen) * 2 * std::numbers::pi;

                int x = NUM_X / 2;
                x += pan * NUM_X;
                x += NUM_X * (dist(gen) * 2 - 1) * width * 0.5;
                int y = static_cast<float>(NUM_Y) / data.NUM_FREQ_BANDS * i - 5;
                y = NUM_Y - 1 - y;
                y += static_cast<int>(dist(gen) * 10 - 5);

                // clamp x and y to valid range
                x = std::clamp(x, 0, NUM_X - 1);
                y = std::clamp(y, 0, NUM_Y - 1);

                float velX = cos(angle) * speed;
                float velY = sin(angle) * speed;

                addDensity(x, y, density, 1);
                addVelocity(x, y, velX, velY, totalPower * 0.5f);
            }
        }

        float getDensity(int x, int y) {
            return density[x][y];
        }

        float getLifetime(int x, int y) {
            return lifetime[x][y];
        }

        int screenToWorldX(int screenX, int screenWidth) {
            int result = static_cast<float>(screenX) / screenWidth * NUM_X + 0.5f;
            return std::clamp(result, 0, NUM_X - 1);
        }
        int screenToWorldY(int screenY, int screenHeight) {
            int result = static_cast<float>(screenY) / screenHeight * NUM_Y + 0.5f;
            return std::clamp(result, 0, NUM_Y - 1);
        }

    private:
        std::vector<std::vector<float>> vx;
        std::vector<std::vector<float>> vy;
        std::vector<std::vector<float>> density;
        std::vector<std::vector<float>> lifetime;

        void applyDivergence() {
            // manually set velocities of border cells
            // top and bottom
            for (int i = 0; i < NUM_X; i++) {
                vx[i][0] = -vx[i][1];
                vy[i][0] = -vy[i][1];
                vx[i][NUM_Y-1] = -vx[i][NUM_Y-2];
                vy[i][NUM_Y-1] = -vy[i][NUM_Y-2];
            }
            // left and right
            for (int i = 0; i < NUM_Y; i++) {
                vx[0][i] = -vx[1][i];
                vy[0][i] = -vx[1][i];
                vx[NUM_X-1][i] = -vx[NUM_X-2][i];
                vy[NUM_X-1][i] = -vx[NUM_X-2][i];
            }
            // prevent corners from exploding
            vx[0][0] = 0;
            vy[0][0] = 0;
            vx[0][NUM_Y-1] = 0;
            vy[0][NUM_Y-1] = 0;
            vx[NUM_X-1][0] = 0;
            vy[NUM_X-1][0] = 0;
            vx[NUM_X-1][NUM_Y-1] = 0;
            vy[NUM_X-1][NUM_Y-1] = 0;

            // apply divergence to inner cells
            for (int i = 1; i < NUM_X - 1; i++) {
                for (int j = 1; j < NUM_Y; j++) {
                    float divergence = 0;
                    divergence -= vx[i-1][j];
                    divergence += vx[i+1][j];
                    divergence -= vy[i][j-1];
                    divergence += vy[i][j+1];
                    float diff = divergence / 4.0f;
                    diff *= 1.9;
                    vx[i-1][j] += diff;
                    vx[i+1][j] -= diff;
                    vy[i][j-1] += diff;
                    vy[i][j+1] -= diff;
                }
            }
        }

        float sampleField(float x, float y, const std::vector<std::vector<float>>& field) {
            // get dimensions of field
            const int fieldWidth = field.size();
            const int fieldHeight = field[0].size();

            // clamp coordinates to valid indices
            x = std::clamp(x, 0.0f, static_cast<float>(fieldWidth-1));
            y = std::clamp(y, 0.0f, static_cast<float>(fieldHeight-1));

            // get field indices surrounding the point
            const int left = std::max(0, static_cast<int>(std::floor(x)));
            const int right = std::min(left + 1, fieldWidth - 1);
            const int top = std::max(0, static_cast<int>(std::floor(y)));
            const int bottom = std::min(top + 1, fieldHeight - 1);

            // get weights in each direction
            const float rightWeight = x - left;
            const float leftWeight = 1.0f - rightWeight;
            const float bottomWeight = y - top;
            const float topWeight = 1.0f - bottomWeight;

            // return weighted average of surrounding cells
            return field[left][top] * leftWeight * topWeight +
                field[right][top] * rightWeight * topWeight +
                field[left][bottom] * leftWeight * bottomWeight +
                field[right][bottom] * rightWeight * bottomWeight;
        }

        void applyAdvection(float dt) {
            // track updated values in separate arrays
            std::vector<std::vector<float>> newVX(NUM_X, std::vector<float>(NUM_Y));
            std::vector<std::vector<float>> newVY(NUM_X, std::vector<float>(NUM_Y));
            std::vector<std::vector<float>> newDensity(NUM_X, std::vector<float>(NUM_Y));
            std::vector<std::vector<float>> newLifetime(NUM_X, std::vector<float>(NUM_Y));

            for (int i = 0; i < NUM_X; i++) {
                for (int j = 0; j < NUM_Y; j++) {
                    // get current cell's velocity
                    float thisVX = vx[i][j];
                    float thisVY = vy[i][j];

                    // get previous location of current cell
                    float x = static_cast<float>(i) - dt * thisVX;
                    float y = static_cast<float>(j) - dt * thisVY;

                    newVX[i][j] = sampleField(x, y, vx);
                    newVY[i][j] = sampleField(x, y, vy);
                    newDensity[i][j] = sampleField(x, y, density);
                    newLifetime[i][j] = sampleField(x, y, lifetime) + dt;
                }
            }

            // copy updated values to original arrays
            vx = newVX;
            vy = newVY;
            density = newDensity;
            lifetime = newLifetime;
        }
};

// TODO: move all audio related stuff into its own file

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

struct AudioContext {
    ma_decoder decoder;
    ma_pcm_rb ringBuffer;
    ma_device device;
    bool isFinished = false;
};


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

    return true;
}

void uninitAudioPlayer(AudioContext& ctx) {
    ma_device_uninit(&ctx.device);
    ma_pcm_rb_uninit(&ctx.ringBuffer);
    ma_decoder_uninit(&ctx.decoder);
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



int main(int argc, char* argv[]) {

    if (argc < 2) {
        return 1;
    }

    AudioContext ctx;
    if (!initAudioPlayer(argv[1], ctx)) {
        return 1;
    }

    AudioData audioData;
    initAudioData(audioData);

    ma_device_start(&ctx.device);

    FluidSim* fluidSim = new FluidSim();
    bool isMouseDown = false;
    float prevMouseX = 0.0f;
    float prevMouseY = 0.0f;
    int renderSize = 0;

    Box bounds;
    auto fluidRenderer = Renderer([&] {
        int numCellsX = std::max(0, bounds.x_max - bounds.x_min + 1);
        int numCellsY = std::max(0, bounds.y_max - bounds.y_min + 1);
        renderSize = std::min(numCellsX, numCellsY * 2);

        // force size to be even
        renderSize = (renderSize / 2) * 2;

        // clamp size
        renderSize = std::clamp(renderSize, 10, 100);

        // get color of each pixel
        std::vector<std::vector<Color>> colors(renderSize, std::vector<Color>(renderSize, Color::Black));
        for (int i = 0; i < renderSize; i++) {
            for (int j = 0; j < renderSize; j++) {
                int x = fluidSim->screenToWorldX(i, renderSize);
                int y = fluidSim->screenToWorldY(j, renderSize);
                float d = fluidSim->getDensity(x, y);
                float hue = std::clamp(100 + fluidSim->getLifetime(x, y) * 30, 0.0f, 255.0f);
                float saturation = std::clamp(255.0f - std::min(1.0f, sqrtf(d)) * 255.0f, 0.0f, 255.0f);
                float value = std::clamp(sqrtf(d) * 255, 0.0f, 255.0f);
                colors[i][j] = Color::HSV(hue, saturation, value);
            }
        }

        // draw grid
        Elements rows;
        for (int r = 0; r < renderSize / 2; r++) {
            Elements thisRow;
            for (int c = 0; c < renderSize; c++) {
                thisRow.push_back(text("▀") | color(colors[c][r*2]) | bgcolor(colors[c][r*2+1]));
            }
            rows.push_back(hbox(std::move(thisRow)));
        }

        return vbox(rows) | flex | reflect(bounds);
    });

    // mouse interaction
    fluidRenderer |= CatchEvent([&](Event event) {
        if (!event.is_mouse()) return false;
        const Mouse& m = event.mouse();
        if (m.button == Mouse::Left) {

            if (m.motion == Mouse::Pressed) {
                isMouseDown = true;
                return true;
            }
            if (m.motion == Mouse::Released) {
                isMouseDown = false;
                return true;
            }
        }
        if (m.motion == Mouse::Moved && isMouseDown) {
            int x = fluidSim->screenToWorldX(m.x, renderSize);
            int y = fluidSim->screenToWorldX(m.y * 2, renderSize);
            float velX = -(m.x - prevMouseX) * 200;
            float velY = -(m.y - prevMouseY) * 200;
            fluidSim->addDensity(x, y, 1, 1);
            fluidSim->addVelocity(x, y, velX, velY, 1);
            prevMouseX = m.x;
            prevMouseY = m.y;
            return true;
        }
        return false;
    });

    auto mainContent = Container::Horizontal({fluidRenderer});

    auto renderer = Renderer(mainContent, [&] { return mainContent->Render(); });
    auto screen = ScreenInteractive::Fullscreen();

    // quit keybind
    renderer |= CatchEvent([&](Event event) {
        if (event == Event::Character('q') || event == Event::Escape) {
            screen.Exit();
            return true;
        }
        return false;
    });

    // main loop
    Loop loop(&screen, renderer);
    auto prevTime = std::chrono::steady_clock::now();

    while(!loop.HasQuitted()) {
        // calculate delta time
        auto now = std::chrono::steady_clock::now();
        std::chrono::duration<double> timeElapsed = now - prevTime;
        prevTime = now;
        float dt = timeElapsed.count();

        processAudioData(ctx, audioData);

        // update simulation
        fluidSim->reactToAudio(audioData);
        fluidSim->update(dt);

        screen.RequestAnimationFrame();
        loop.RunOnce();

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    uninitAudioPlayer(ctx);
    return 0;
}
