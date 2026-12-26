cmake_minimum_required(VERSION 3.24)
project(Adventurers LANGUAGES CXX)

include(CTest)
option(ADVENTURERS_CLIENT "Build the raylib desktop client" ON)

add_library(adventure_core INTERFACE)
target_include_directories(adventure_core INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(adventure_core INTERFACE cxx_std_23)

if(BUILD_TESTING)
    add_executable(skill_points_test tests/skill_points_test.cpp)
    target_link_libraries(skill_points_test PRIVATE adventure_core)
    add_test(NAME skill_points COMMAND skill_points_test)
    add_executable(exchange_test tests/exchange_test.cpp)
    target_include_directories(exchange_test PRIVATE client)
    target_link_libraries(exchange_test PRIVATE adventure_core)
    add_test(NAME exchange COMMAND exchange_test)
endif()

if(ADVENTURERS_CLIENT)
    enable_language(C)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF)
    FetchContent_Declare(raylib
        URL https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/6.2
        URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
    )
    FetchContent_MakeAvailable(raylib)

    add_executable(adventurers
        client/main.cpp
        client/preview.cpp
        client/effects/common.cpp
        client/effects/ice_stick.cpp
        client/effects/sunshine_ice.cpp
    )
    add_custom_target(preview_assets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:adventurers>/assets"
        VERBATIM
    )
    add_dependencies(adventurers preview_assets)
    target_link_libraries(adventurers PRIVATE adventure_core raylib)
endif()
