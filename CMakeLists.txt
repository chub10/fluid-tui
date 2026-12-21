cmake_minimum_required(VERSION 3.20)
project(fluid_tui)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(ftxui
    GIT_REPOSITORY https://github.com/ArthurSonzogni/ftxui
    GIT_TAG v7.0.3
)
FetchContent_MakeAvailable(ftxui)

add_executable(a.out
    src/main.cpp
    src/miniaudio/miniaudio.c
    src/kiss_fft/kiss_fft.c
    src/kiss_fft/kiss_fftr.c
    src/audio_utils.cpp
    src/FluidSim.cpp
)

FetchContent_MakeAvailable(ftxui)
target_link_libraries(a.out PRIVATE
    ftxui::screen
    ftxui::dom
    ftxui::component
)
