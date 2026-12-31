cmake_minimum_required(VERSION 3.24)
project(Adventurers LANGUAGES CXX)

include(CTest)
add_subdirectory(vm)
option(ADVENTURERS_COMPILER "Build the standalone advcc toolchain" ON)
if(ADVENTURERS_COMPILER)
    add_subdirectory(compiler)
endif()
option(ADVENTURERS_CLIENT "Build the raylib desktop client" ON)

add_library(adventure_core STATIC core/battle.cpp core/damage.cpp core/random.cpp
    core/heroes/copper.cpp core/heroes/ice.cpp core/heroes/sunshine_ice.cpp core/heroes/tuning.cpp)
target_include_directories(adventure_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(adventure_core PUBLIC cxx_std_23)
if(WIN32)
    target_link_libraries(adventure_core PRIVATE bcrypt)
endif()
if(MSVC)
    target_compile_options(adventure_core PUBLIC /utf-8)
endif()

add_library(script_match STATIC simulator/script_match.cpp simulator/hero_queries.cpp simulator/script_log.cpp)
target_link_libraries(script_match PUBLIC strategy_vm adventure_core)
target_include_directories(script_match PUBLIC simulator)
target_include_directories(script_match PRIVATE sdk)

configure_file(core/heroes/skills.txt skills.txt COPYONLY)
add_library(training STATIC simulator/training.cpp simulator/legacy.cpp simulator/sunshine.cpp simulator/mixed.cpp)
target_link_libraries(training PUBLIC adventure_core)
target_include_directories(training PUBLIC simulator)
add_executable(simulator simulator/main.cpp)
target_link_libraries(simulator PRIVATE training)
if(ADVENTURERS_COMPILER)
    target_compile_definitions(simulator PRIVATE ADVENTURERS_SCRIPT_HOST)
    target_link_libraries(simulator PRIVATE script_match advcc_runtime)

    add_executable(strategy_bench EXCLUDE_FROM_ALL benchmarks/strategy_bench.cpp)
    target_link_libraries(strategy_bench PRIVATE training script_match advcc_runtime)
    option(ADVENTURERS_VM_TRACE "Instrument the VM for strategy_bench (not for timing)" OFF)
    if(ADVENTURERS_VM_TRACE)
        target_compile_definitions(strategy_vm PRIVATE ADV_VM_TRACE)
        target_compile_definitions(strategy_bench PRIVATE ADV_VM_TRACE)
        if(TARGET vm_test)
            target_compile_definitions(vm_test PRIVATE ADV_VM_TRACE)
        endif()
        if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
            find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
            if(Python3_Interpreter_FOUND)
                set_property(TARGET strategy_bench PROPERTY EXCLUDE_FROM_ALL FALSE)
                add_test(NAME strategy_costs COMMAND "${Python3_EXECUTABLE}" -B
                    "${PROJECT_SOURCE_DIR}/tests/strategy_costs.py"
                    "$<TARGET_FILE_DIR:advcc>" "$<TARGET_FILE:strategy_bench>")
            endif()
        endif()
    endif()
endif()

add_executable(battle_sys_bench EXCLUDE_FROM_ALL benchmarks/battle_sys_bench.cpp)
target_include_directories(battle_sys_bench PRIVATE sdk)
target_link_libraries(battle_sys_bench PRIVATE script_match training)

if(ADVENTURERS_CLIENT OR BUILD_TESTING)
    add_library(strategy_model STATIC client/strategy/model.cpp client/strategy/check.cpp client/strategy/storage.cpp)
    target_include_directories(strategy_model PUBLIC client/strategy PRIVATE third_party/picojson)
    target_compile_features(strategy_model PUBLIC cxx_std_23)
    if(MSVC)
        target_compile_options(strategy_model PUBLIC /utf-8)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(strategy_test tests/strategy_test.cpp)
    target_link_libraries(strategy_test PRIVATE strategy_model)
    add_test(NAME strategy_editor COMMAND strategy_test)
    add_executable(vm_replay_test tests/vm_replay_test.cpp)
    target_link_libraries(vm_replay_test PRIVATE script_match training)
    add_test(NAME vm_replay COMMAND vm_replay_test)
    if(ADVENTURERS_COMPILER)
        add_executable(script_match_test tests/script_match_test.cpp)
        target_link_libraries(script_match_test PRIVATE script_match training advcc_cpp advcc_runtime)
        add_test(NAME script_match COMMAND script_match_test)
        add_executable(hero_queries_test tests/hero_queries_test.cpp)
        target_link_libraries(hero_queries_test PRIVATE script_match training advcc_cpp advcc_runtime)
        target_include_directories(hero_queries_test PRIVATE sdk)
        target_compile_definitions(hero_queries_test PRIVATE PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME hero_queries COMMAND hero_queries_test)
        add_executable(battle_sdk_test tests/battle_sdk_test.cpp)
        target_link_libraries(battle_sdk_test PRIVATE script_match training advcc_cpp advcc_runtime)
        target_compile_definitions(battle_sdk_test PRIVATE PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME battle_sdk COMMAND battle_sdk_test)
        if(NOT CMAKE_CROSSCOMPILING)
            add_test(NAME battle_ts_build COMMAND advtsc -O2
                "${CMAKE_CURRENT_SOURCE_DIR}/sdk/examples/mixed.ts" -o mixed-ts.advm)
            set_tests_properties(battle_ts_build PROPERTIES FIXTURES_SETUP battle_ts_image)
            add_test(NAME battle_ts COMMAND battle_sdk_test mixed-ts.advm)
            set_tests_properties(battle_ts PROPERTIES FIXTURES_REQUIRED battle_ts_image)
            function(add_battle_ts_case case source)
                add_test(NAME battle_ts_${case}_build COMMAND advtsc -O2
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/${source}.ts" -o ${case}-ts.advm)
                set_tests_properties(battle_ts_${case}_build PROPERTIES FIXTURES_SETUP ${case}_ts_image)
                add_test(NAME battle_ts_${case} COMMAND battle_sdk_test ${case}-ts.advm ${case})
                set_tests_properties(battle_ts_${case} PROPERTIES FIXTURES_REQUIRED ${case}_ts_image)
            endfunction()
            add_battle_ts_case(parameters multi_action)
            add_battle_ts_case(arbitration arbitration)
            foreach(hero IN ITEMS ice copper sunshine)
                add_test(NAME ${hero}_template_cpp COMMAND advcc -O2 "-I${PROJECT_SOURCE_DIR}/sdk"
                    "${PROJECT_SOURCE_DIR}/tests/ice_template.cpp" "${PROJECT_SOURCE_DIR}/sdk/templates/${hero}.cpp"
                    "${PROJECT_SOURCE_DIR}/sdk/templates/arbiter.cpp" -o ${hero}-template-cpp.advm)
                add_test(NAME ${hero}_template_ts COMMAND advtsc -O2
                    "${PROJECT_SOURCE_DIR}/tests/${hero}_template.ts" -o ${hero}-template-ts.advm)
            endforeach()
            set_tests_properties(ice_template_cpp ice_template_ts PROPERTIES FIXTURES_SETUP ice_templates)
            add_test(NAME ice_template_match COMMAND ${CMAKE_COMMAND}
                "-DSIMULATOR=$<TARGET_FILE:simulator>" -P "${PROJECT_SOURCE_DIR}/tests/ice_template.cmake")
            set_tests_properties(ice_template_match PROPERTIES FIXTURES_REQUIRED ice_templates)
        endif()
        add_executable(script_log_test tests/script_log_test.cpp)
        target_link_libraries(script_log_test PRIVATE script_match training advcc_cpp advcc_runtime)
        target_include_directories(script_log_test PRIVATE sdk)
        target_compile_definitions(script_log_test PRIVATE PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME script_log COMMAND script_log_test)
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
    set_tests_properties(simulation PROPERTIES PASS_REGULAR_EXPRESSION "红方获胜")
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
        client/strategy/editor.cpp
        client/strategy/manager.cpp
        client/strategy/scripts.cpp
        client/strategy/rules.cpp
        client/strategy/advanced.cpp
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
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/sdk/adv" "$<TARGET_FILE_DIR:adventurers>/sdk/adv"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/sdk/ts" "$<TARGET_FILE_DIR:adventurers>/sdk/ts"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/sdk/templates" "$<TARGET_FILE_DIR:adventurers>/sdk/templates"
        VERBATIM
    )
    add_dependencies(adventurers preview_assets)
    target_link_libraries(adventurers PRIVATE training raylib strategy_model)
endif()
