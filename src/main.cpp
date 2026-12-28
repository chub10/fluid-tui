#include <algorithm>
#include <cmath>
#include <cstring>
#include <ftxui/ftxui.hpp>
#include <iostream>
#include <vector>
#include "audio_utils.hpp"
#include "FluidSim.hpp"

using namespace ftxui;

int main(int argc, char* argv[]) {

    bool hasAudio = false;
    bool isListeningToSystemAudio = false;
    AudioData audioData;
    AudioContext ctx;
    std::string infoText = "";

    if (argc > 1) {
        hasAudio = true;
        if (std::string(argv[1]) == "--listen" || std::string(argv[1]) == "-l") {
            // listen to system audio
            isListeningToSystemAudio = true;
            infoText = "Listening for system audio";
            if (!initAudioListener(ctx)) {
                std::cerr << "Failed to initialize audio device.\n";
                return 1;
            }
        }
        else {
            // listen to audio file
            infoText = "Now playing: " + std::string(argv[1]);
            if (!initAudioPlayer(argv[1], ctx)) {
                std::cerr << "Failed to initialize audio device.\n";
                return 1;
            }
        }
        initAudioData(audioData);
    }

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
    Box canvasBounds;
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
                float hueDiff = config.endHue - config.startHue;
                float rawHue = config.startHue + fluidSim->getLifetime(x, y) * hueDiff * 0.3f * config.hueShiftSpeed;
                rawHue = std::clamp(rawHue, std::min(config.startHue, config.endHue), std::max(config.startHue, config.endHue));
                float hue = std::fmod(rawHue, 255.0f);
                float saturation = std::clamp(255.0f - std::min(1.0f, sqrtf(d)) * 255.0f, 0.0f, 255.0f);
                float value = std::clamp(sqrtf(d) * 255, 0.0f, 255.0f);
                colors[i][j] = Color::HSV(hue, saturation, value);
            }
        }

        // draw grid
        auto c = Canvas(renderSize * 2, renderSize * 2);
        for (int y = 0; y < renderSize / 2; y++) {
            for (int x = 0; x < renderSize; x++) {
                c.DrawText(x*2, y*4, "▀", [&] (Pixel& p) {
                    p.foreground_color = colors[x][y*2];
                    p.background_color = colors[x][y*2+1];
                });
            }
        }

        return canvas(std::move(c)) | reflect(canvasBounds) | center | flex | reflect(bounds) | bgcolor(Color::RGB(0, 0, 0));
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
            int mouseX = m.x - canvasBounds.x_min;
            int mouseY = m.y - canvasBounds.y_min;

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
    auto startHueSlider = Slider("", &config.startHue, 0.0f, 510.0f, 100.0f);
    auto endHueSlider = Slider("", &config.endHue, 0.0f, 510.0f, 255.0f);

    auto configContainer = Container::Vertical({
        volumeSensitivitySlider,
            densityDecaySlider,
            startHueSlider,
            endHueSlider,
            hueShiftSpeedSlider
    });

    auto configRenderer = Renderer(configContainer, [&] {
        return vbox ({
            vbox({ text("Volume Sensitivity"), volumeSensitivitySlider->Render()}),
                separatorEmpty(),
                vbox({ text("Density Decay"), densityDecaySlider->Render()}),
                separatorEmpty(),
                vbox({ text("Start Hue"), startHueSlider->Render()}),
                separatorEmpty(),
                vbox({ text("End Hue"), endHueSlider->Render()}),
                separatorEmpty(),
                vbox({ text("Hue Shift Speed"), hueShiftSpeedSlider->Render()}),
                filler(),
                text(infoText)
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

        // update simulation
        if (hasAudio && !ctx.isFinished) {
            processAudioData(ctx, audioData);
            fluidSim->reactToAudio(audioData, config, gen);
        }

        fluidSim->update(dt, config);

        screen.RequestAnimationFrame();
        loop.RunOnce();

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    if (hasAudio) {
        if (isListeningToSystemAudio) {
            uninitAudioListener(ctx);
        }
        else {
            uninitAudioPlayer(ctx);
        }
    }

    return 0;
}
