#include <ftxui/ftxui.hpp>
using namespace ftxui;

int main() {

    Box canvasBounds;
    auto canvasRenderer = Renderer([&] {
        int numCellsX = std::max(0, canvasBounds.x_max - canvasBounds.x_min + 1);
        int numCellsY = std::max(0, canvasBounds.y_max - canvasBounds.y_min + 1);
        int size = std::min(numCellsX, numCellsY * 2);

        // force size to be even
        size = (size / 2) * 2;

        // cap size at 100
        size = std::min(100, size);

        // draw grid
        Elements rows;
        for (int r = 0; r < size / 2; r++) {
            Elements thisRow;
            for (int c = 0; c < size; c++) {
                thisRow.push_back(text("#") | bgcolor(Color::HSV(0, 0, c)));
            }
            rows.push_back(hbox(std::move(thisRow)));
        }

        return vbox(rows | center) | flex | reflect(canvasBounds);
    });

    auto mainContent = Container::Horizontal({canvasRenderer});

    auto renderer = Renderer(mainContent, [&] { return mainContent->Render(); });

    auto screen = ScreenInteractive::Fullscreen();
    screen.Loop(renderer);

    return 0;
}
