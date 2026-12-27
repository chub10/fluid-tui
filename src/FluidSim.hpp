#pragma once

#include "audio_utils.hpp"
#include <random>

struct Config {
    float volumeSensitivity = 1.0f;
    float hueShiftSpeed = 1.0f;
    float densityDecay = 1.0f;
    float startHue = 100.0f;
    float endHue = 255.0f;
};

class FluidSim {
    public:
        const int NUM_X = 100;
        const int NUM_Y = 100;

        FluidSim();

        void update(float dt, const Config& config);

        void addDensity(int x, int y, float strength, int radius);

        void addVelocity(int x, int y, int velX, int velY, int radius);

        void reactToAudio(const AudioData& data, const Config& config, std::mt19937& gen);

        float getDensity(int x, int y);

        float getLifetime(int x, int y);

        int screenToWorldX(int screenX, int screenWidth);

        int screenToWorldY(int screenY, int screenHeight);

    private:
        std::vector<std::vector<float>> vx;
        std::vector<std::vector<float>> vy;
        std::vector<std::vector<float>> density;
        std::vector<std::vector<float>> lifetime;

        void applyDivergence();

        float sampleField(float x, float y, const std::vector<std::vector<float>>& field);

        void applyAdvection(float dt);
};
