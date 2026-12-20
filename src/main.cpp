#include <ftxui/ftxui.hpp>
#include <vector>
using namespace ftxui;

class FluidSim {
    public:
        const int NUM_X = 100;
        const int NUM_Y = 100;

        FluidSim() :
            vx(NUM_X, std::vector<float>(NUM_Y)),
            vy(NUM_X, std::vector<float>(NUM_Y)),
            density(NUM_X, std::vector<float>(NUM_Y)) {}
    private:
        std::vector<std::vector<float>> vx;
        std::vector<std::vector<float>> vy;
        std::vector<std::vector<float>> density;
};

int main() {

    Box bounds;
    auto fluidRenderer = Renderer([&] {
        int numCellsX = std::max(0, bounds.x_max - bounds.x_min + 1);
        int numCellsY = std::max(0, bounds.y_max - bounds.y_min + 1);
        int size = std::min(numCellsX, numCellsY * 2);

        // force size to be even
        size = (size / 2) * 2;

        // clamp size
        size = std::clamp(size, 10, 100);

        // get color of each pixel
        std::vector<std::vector<Color>> colors(size, std::vector<Color>(size, Color::Black));

        // draw grid
        Elements rows;
        for (int r = 0; r < size / 2; r++) {
            Elements thisRow;
            for (int c = 0; c < size; c++) {
                thisRow.push_back(text("▀") | color(colors[c][r*2]) | bgcolor(colors[c][r*2+1]));
            }
            rows.push_back(hbox(std::move(thisRow)));
        }

        return vbox(rows | center) | flex | reflect(bounds);
    });

    auto mainContent = Container::Horizontal({fluidRenderer});

    auto renderer = Renderer(mainContent, [&] { return mainContent->Render(); });

    auto screen = ScreenInteractive::Fullscreen();
    screen.Loop(renderer);

    return 0;
}
