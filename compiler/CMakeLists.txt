cmake_minimum_required(VERSION 3.24)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Advcc LANGUAGES CXX)
    include(CTest)
    add_subdirectory(../vm vm)
endif()

function(advcc_target target)
    target_compile_features(${target} PUBLIC cxx_std_23)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /fp:strict)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
            -fno-fast-math -ffp-contract=off)
    endif()
endfunction()

add_library(advcc_ir STATIC src/ir.cpp src/dump.cpp src/backend.cpp src/promote.cpp
    src/optimize.cpp src/simplify.cpp src/image.cpp)
target_include_directories(advcc_ir PUBLIC include)
target_link_libraries(advcc_ir PUBLIC strategy_vm)
advcc_target(advcc_ir)

add_library(advcc_source STATIC src/source.cpp)
target_include_directories(advcc_source PUBLIC include)
advcc_target(advcc_source)

add_library(advcc_cpp STATIC
    src/cpp/types.cpp src/cpp/parser.cpp src/cpp/expressions.cpp src/cpp/numeric.cpp
    src/cpp/values.cpp src/cpp/eval.cpp src/cpp/calls.cpp src/cpp/statements.cpp src/cpp/compile.cpp)
target_link_libraries(advcc_cpp PUBLIC advcc_ir advcc_source)
advcc_target(advcc_cpp)

if(BUILD_TESTING)
    function(advcc_test name library)
        set(target advcc_${name}_test)
        add_executable(${target} tests/${name}_test.cpp)
        target_link_libraries(${target} PRIVATE ${library})
        advcc_target(${target})
        add_test(NAME advcc_${name} COMMAND ${target})
    endfunction()

    advcc_test(source advcc_source)
    advcc_test(cpp advcc_cpp)
    advcc_test(ir advcc_ir)
    advcc_test(simplify advcc_ir)
    advcc_test(image advcc_ir)
    advcc_test(backend advcc_ir)
    advcc_test(promote advcc_ir)
endif()
