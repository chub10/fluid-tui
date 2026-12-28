#include "FluidSim.hpp"
#include <algorithm>
#include <random>

FluidSim::FluidSim() :
    vx(NUM_X, std::vector<float>(NUM_Y)),
    vy(NUM_X, std::vector<float>(NUM_Y)),
    density(NUM_X, std::vector<float>(NUM_Y)),
    lifetime(NUM_X, std::vector<float>(NUM_Y))
{}

void FluidSim::update(float dt, const Config& config) {
    applyDivergence();
    applyAdvection(dt);

    for (int i = 0; i < NUM_X; i++) {
        for (int j = 0; j < NUM_Y; j++) {
            // gradually remove density
            density[i][j] *= std::max(0.0f, 1.0f - (6.0f * config.densityDecay * dt));
            // increment lifetime
            lifetime[i][j] += dt;
            // reset lifetime if density becomes very low
            if (density[i][j] < 1e-6f) {
                lifetime[i][j] = 0.0f;
            }
        }
    }
}

void FluidSim::addDensity(int x, int y, float strength, int radius) {
    radius = std::max(1, radius);
    const int maxDist = radius * 3;
    for(int offsetX = -maxDist; offsetX <= maxDist; offsetX++) {
        for (int offsetY = -maxDist; offsetY <= maxDist; offsetY++) {
            // ensure radius stays in bounds
            if (x + offsetX >= 0 && x + offsetX < NUM_X && y + offsetY >= 0 && y + offsetY < NUM_Y) {
                // add less to cells further from center
                float weight = exp(-(offsetX*offsetX + offsetY*offsetY) / (2 * radius*radius));
                density[x+offsetX][y+offsetY] += strength * weight;
                if (weight * strength > 0.2f) {
                    lifetime[x+offsetX][y+offsetY] = 0.0f;
                }
            }
        }
    }
}

void FluidSim::addVelocity(int x, int y, int velX, int velY, int radius) {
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

void FluidSim::reactToAudio(const AudioData& data, const Config& config, std::mt19937& gen) {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);

    float totalPower = 0.0f;
    for (int i = 0; i < data.NUM_FREQ_BANDS; i++) {
        totalPower += (data.leftBands[i] + data.rightBands[i]) * config.volumeSensitivity;
    }
    for (int i = 0; i < data.NUM_FREQ_BANDS; i++) {
        float width = data.stereoWidth[i];
        float pan = data.panning[i];
        float power = (data.leftBands[i] + data.rightBands[i]) * config.volumeSensitivity;
        float speed = power * 100.0f;
        float density = power * 1.5f;
        float angle = dist(gen) * 2 * std::numbers::pi;
        // always point lowest frequencies upwards
        if (i == 0) {
            angle = std::numbers::pi + dist(gen) * std::numbers::pi;
        }
        float velRadius = power * 0.5f + totalPower * 0.5f;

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
        addVelocity(x, y, velX, velY, velRadius);
    }
}

float FluidSim::getDensity(int x, int y) {
    return density[x][y];
}

float FluidSim::getLifetime(int x, int y) {
    return lifetime[x][y];
}

int FluidSim::screenToWorldX(int screenX, int screenWidth) {
    int result = static_cast<float>(screenX) / screenWidth * NUM_X + 0.5f;
    return std::clamp(result, 0, NUM_X - 1);
}
int FluidSim::screenToWorldY(int screenY, int screenHeight) {
    int result = static_cast<float>(screenY) / screenHeight * NUM_Y + 0.5f;
    return std::clamp(result, 0, NUM_Y - 1);
}

void FluidSim::applyDivergence() {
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

float FluidSim::sampleField(float x, float y, const std::vector<std::vector<float>>& field) {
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

void FluidSim::applyAdvection(float dt) {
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
            newLifetime[i][j] = sampleField(x, y, lifetime);
        }
    }

    // copy updated values to original arrays
    vx = newVX;
    vy = newVY;
    density = newDensity;
    lifetime = newLifetime;
}
