#include <algorithm>
#include <cmath>
#include <cstring>
#include <ftxui/ftxui.hpp>
#include <vector>
#include "audio_utils.hpp"
#include "FluidSim.hpp"

using namespace ftxui;

int main(int argc, char* argv[]) {

    bool shouldListen = false;

    if (argc < 2) {
        return 1;
    }

    if (std::string(argv[1]) == "--listen" || std::string(argv[1]) == "-l") {
        shouldListen = true;
    }

    AudioContext ctx;
    if (shouldListen) {
        if (!initAudioListener(ctx)) {
            return 1;
        }
    }
    else {
        if (!initAudioPlayer(argv[1], ctx)) {
            return 1;
        }
    }

    AudioData audioData;
    initAudioData(audioData);

    Config config;

    FluidSim* fluidSim = new FluidSim();
    bool isMouseDown = false;
    float prevMouseX = 0.0f;
    float prevMouseY = 0.0f;
    int renderSize = 0;
    const int MAX_RENDER_SIZE = 100;
    std::vector<std::vector<Color>> colors(MAX_RENDER_SIZE, std::vector<Color>(MAX_RENDER_SIZE, Color::Black));

    // initialize random number generator
    std::random_device rd;
    std::mt19937 gen(rd());

    Box bounds;
    auto fluidRenderer = Renderer([&] {
        int numCellsX = std::max(0, bounds.x_max - bounds.x_min + 1);
        int numCellsY = std::max(0, bounds.y_max - bounds.y_min + 1);
        renderSize = std::min(numCellsX, numCellsY * 2);

        // force size to be even
        renderSize = (renderSize / 2) * 2;

        // clamp size
        renderSize = std::clamp(renderSize, 10, MAX_RENDER_SIZE);

        // get color of each pixel
        for (int i = 0; i < renderSize; i++) {
            for (int j = 0; j < renderSize; j++) {
                int x = fluidSim->screenToWorldX(i, renderSize);
                int y = fluidSim->screenToWorldY(j, renderSize);
                float d = fluidSim->getDensity(x, y);
                float hue = std::clamp(100 + fluidSim->getLifetime(x, y) * 30 * config.hueShiftSpeed, 0.0f, 255.0f);
                float saturation = std::clamp(255.0f - std::min(1.0f, sqrtf(d)) * 255.0f, 0.0f, 255.0f);
                float value = std::clamp(sqrtf(d) * 255, 0.0f, 255.0f);
                colors[i][j] = Color::HSV(hue, saturation, value);
            }
        }

        // draw grid
        auto c = Canvas(renderSize * 2, renderSize * 4);
        for (int y = 0; y < renderSize / 2; y++) {
            for (int x = 0; x < renderSize; x++) {
                c.DrawText(x*2, y*4, "▀", [&] (Pixel& p) {
                    p.foreground_color = colors[x][y*2];
                    p.background_color = colors[x][y*2+1];
                });
            }
        }

        return vbox(canvas(std::move(c))) | flex | reflect(bounds);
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
            // mouse coordinates relative to canvas
            int mouseX = m.x - bounds.x_min;
            int mouseY = m.y - bounds.y_min;

            int x = fluidSim->screenToWorldX(mouseX, renderSize);
            int y = fluidSim->screenToWorldX(mouseY * 2, renderSize);
            float velX = -(mouseX - prevMouseX) * 200;
            float velY = -(mouseY - prevMouseY) * 200;
            fluidSim->addDensity(x, y, 1, 1);
            fluidSim->addVelocity(x, y, velX, velY, 1);
            prevMouseX = mouseX;
            prevMouseY = mouseY;
            return true;
        }
        return false;
    });

    // config sidebar
    auto volumeSensitivitySlider = Slider("", &config.volumeSensitivity, 0.0f, 2.0f, 1.0f);
    auto hueShiftSpeedSlider = Slider("", &config.hueShiftSpeed, 0.0f, 2.0f, 1.0f);
    auto densityDecaySlider = Slider("", &config.densityDecay, 0.0f, 2.0f, 1.0f);

    auto configContainer = Container::Vertical({
        volumeSensitivitySlider,
        hueShiftSpeedSlider,
        densityDecaySlider
    });

    auto configRenderer = Renderer(configContainer, [&] {
        return vbox ({
            vbox({ text("Volume Sensitivity"), volumeSensitivitySlider->Render()}),
            separatorEmpty(),
            vbox({ text("Hue Shift Speed"), hueShiftSpeedSlider->Render()}),
            separatorEmpty(),
            vbox({ text("Density Decay"), densityDecaySlider->Render()})
        }) | border | flex;
    });

    auto mainContent = Container::Horizontal({
        configRenderer,
        fluidRenderer
    });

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
        fluidSim->reactToAudio(audioData, config, gen);
        fluidSim->update(dt, config);

        screen.RequestAnimationFrame();
        loop.RunOnce();

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    if (shouldListen) {
        uninitAudioListener(ctx);
    }
    else {
        uninitAudioPlayer(ctx);
    }
    return 0;
}
