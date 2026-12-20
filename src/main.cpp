#include <cmath>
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

        void applyDivergence(float dt) {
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
            // track updates values in separate arrays
            std::vector<std::vector<float>> newVX(NUM_X, std::vector<float>(NUM_Y));
            std::vector<std::vector<float>> newVY(NUM_X, std::vector<float>(NUM_Y));
            std::vector<std::vector<float>> newDensity(NUM_X, std::vector<float>(NUM_Y));

            for (int i = 0; i < NUM_X; i++) {
                for (int j = 0; j < NUM_Y; j++) {
                    // get current cell's velocity
                    float thisVX = vx[i][j];
                    float thisVY = vy[i][j];

                    // get previous location of current cell
                    float x = static_cast<float>(i) - dt * thisVX;
                    float y = static_cast<float>(j) - dt * thisVX;

                    newVX[i][j] = sampleField(x, y, vx);
                    newVY[i][j] = sampleField(x, y, vy);
                    newDensity[i][j] = sampleField(x, y, density);
                }
            }

            // copy updated values to original arrays
            vx = newVX;
            vy = newVY;
            density = newDensity;
        }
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
