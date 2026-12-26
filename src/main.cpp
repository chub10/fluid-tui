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

    if (std::string(argv[1]) == "--listen") {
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

    ma_device_start(&ctx.device);

    FluidSim* fluidSim = new FluidSim();
    bool isMouseDown = false;
    float prevMouseX = 0.0f;
    float prevMouseY = 0.0f;
    int renderSize = 0;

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
        fluidSim->reactToAudio(audioData, gen);
        fluidSim->update(dt);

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
