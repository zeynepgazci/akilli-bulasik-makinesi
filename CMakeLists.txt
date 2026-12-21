cmake_minimum_required(VERSION 3.14)
project(AkilliBulasikMakinesi VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
    add_compile_options(/W4 /utf-8 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Kontrol çekirdeği: arayüzden bağımsız, test edilebilir kütüphane
add_library(dishwasher_core STATIC
    src/Types.cpp
    src/WashProgram.cpp
    src/SimulatedHardware.cpp
    src/Logger.cpp
    src/Dishwasher.cpp
    src/UsageHistory.cpp
)
target_include_directories(dishwasher_core PUBLIC include)

# Konsol uygulaması
find_package(Threads REQUIRED)
add_executable(bulasik src/main.cpp)
target_link_libraries(bulasik PRIVATE dishwasher_core Threads::Threads)

# Testler
enable_testing()
add_executable(bulasik_tests tests/test_main.cpp)
target_link_libraries(bulasik_tests PRIVATE dishwasher_core)
add_test(NAME bulasik_tests COMMAND bulasik_tests)
