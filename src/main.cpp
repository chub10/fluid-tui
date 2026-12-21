#include <algorithm>
#include <cmath>
#include <cstring>
#include <ftxui/ftxui.hpp>
#include <random>
#include <vector>
#include "miniaudio/miniaudio.h"
#include "audio_utils.hpp"

using namespace ftxui;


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
