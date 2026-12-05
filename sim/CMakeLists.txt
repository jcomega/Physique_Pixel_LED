cmake_minimum_required(VERSION 3.16)
project(pixel_led_sim CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(pixel_sim sim_main.cpp)
target_include_directories(pixel_sim PRIVATE
    ${CMAKE_SOURCE_DIR}/../lib/PixelCore
    ${CMAKE_SOURCE_DIR}/../lib/Games)

# Fenêtre SDL2 si disponible (macOS : brew install sdl2), sinon mode headless (images PPM).
find_package(SDL2 QUIET)
if(SDL2_FOUND)
    target_compile_definitions(pixel_sim PRIVATE HAVE_SDL2)
    target_link_libraries(pixel_sim PRIVATE SDL2::SDL2)
    message(STATUS "SDL2 trouvé : fenêtre interactive activée")
else()
    message(STATUS "SDL2 absent : mode headless uniquement (--headless N)")
endif()
