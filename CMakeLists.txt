cmake_minimum_required(VERSION 3.16)
project(SkyWatch VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)

qt_add_executable(SkyWatch src/main.cpp src/odid.h src/radar.h src/sensors.h src/fx.h)
target_link_libraries(SkyWatch PRIVATE Qt6::Widgets Qt6::DBus)
target_compile_options(SkyWatch PRIVATE -Wall -Wextra)
