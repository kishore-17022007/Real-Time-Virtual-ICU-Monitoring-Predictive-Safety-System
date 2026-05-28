cmake_minimum_required(VERSION 3.16)
project(VirtualICUMonitor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(include)

add_executable(virtual_icu
    src/main.cpp
    src/Device.cpp
    src/Patient.cpp
    src/PredictionEngine.cpp
    src/ICUManager.cpp
    src/Logger.cpp
)

if(UNIX)
    target_link_libraries(virtual_icu pthread)
endif()
