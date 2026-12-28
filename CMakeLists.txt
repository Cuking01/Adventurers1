cmake_minimum_required(VERSION 3.24)
project(Adventurers LANGUAGES CXX)

include(CTest)
add_subdirectory(vm)
option(ADVENTURERS_COMPILER "Build the standalone advcc toolchain" ON)
if(ADVENTURERS_COMPILER)
    add_subdirectory(compiler)
endif()
option(ADVENTURERS_CLIENT "Build the raylib desktop client" ON)

add_library(adventure_core STATIC core/battle.cpp core/damage.cpp
    core/heroes/copper.cpp core/heroes/ice.cpp core/heroes/sunshine_ice.cpp core/heroes/tuning.cpp)
target_include_directories(adventure_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(adventure_core PUBLIC cxx_std_23)
if(MSVC)
    target_compile_options(adventure_core PUBLIC /utf-8)
endif()

add_library(script_match STATIC simulator/script_match.cpp)
target_link_libraries(script_match PUBLIC strategy_vm adventure_core)
target_include_directories(script_match PUBLIC simulator)

configure_file(core/heroes/skills.txt skills.txt COPYONLY)
add_library(training STATIC simulator/training.cpp simulator/legacy.cpp simulator/sunshine.cpp simulator/mixed.cpp)
target_link_libraries(training PUBLIC adventure_core)
target_include_directories(training PUBLIC simulator)
add_executable(simulator simulator/main.cpp)
target_link_libraries(simulator PRIVATE training)

if(BUILD_TESTING)
    add_executable(vm_replay_test tests/vm_replay_test.cpp)
    target_link_libraries(vm_replay_test PRIVATE script_match training)
    add_test(NAME vm_replay COMMAND vm_replay_test)
    if(ADVENTURERS_COMPILER)
        add_executable(script_match_test tests/script_match_test.cpp)
        target_link_libraries(script_match_test PRIVATE script_match training advcc_cpp advcc_runtime)
        add_test(NAME script_match COMMAND script_match_test)
    endif()
    add_executable(heroes_test tests/heroes_test.cpp)
    target_link_libraries(heroes_test PRIVATE training)
    add_test(NAME heroes COMMAND heroes_test)
    add_test(NAME legacy_match COMMAND simulator --legacy --first red --seed 1)
    set_tests_properties(legacy_match PROPERTIES PASS_REGULAR_EXPRESSION "战气罡风")
    add_test(NAME sunshine_match COMMAND simulator --sunshine 10002 --copper 00012 --size 3 --first red)
    set_tests_properties(sunshine_match PROPERTIES PASS_REGULAR_EXPRESSION "猎物阵亡")
    add_executable(battle_test tests/battle_test.cpp)
    target_link_libraries(battle_test PRIVATE training)
    add_test(NAME battle COMMAND battle_test)
    add_test(NAME simulation COMMAND simulator --seed 1)
    set_tests_properties(simulation PROPERTIES PASS_REGULAR_EXPRESSION "蓝方获胜")
    add_executable(skill_points_test tests/skill_points_test.cpp)
    target_link_libraries(skill_points_test PRIVATE adventure_core)
    add_test(NAME skill_points COMMAND skill_points_test)
    add_executable(match_test tests/match_test.cpp client/match.cpp)
    target_include_directories(match_test PRIVATE client)
    target_link_libraries(match_test PRIVATE training)
    add_test(NAME match COMMAND match_test)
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
        client/match.cpp
        client/match_view.cpp
        client/effects/common.cpp
        client/effects/copper.cpp
        client/effects/ice_stick.cpp
        client/effects/sunshine_ice.cpp
    )
    add_custom_target(preview_assets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:adventurers>/assets"
        VERBATIM
    )
    add_dependencies(adventurers preview_assets)
    target_link_libraries(adventurers PRIVATE training raylib)
endif()
