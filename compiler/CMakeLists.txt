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
    src/optimize.cpp src/simplify.cpp src/inline.cpp src/cfg.cpp src/licm.cpp src/scalarize.cpp src/combine.cpp src/image.cpp)
target_include_directories(advcc_ir PUBLIC include)
target_link_libraries(advcc_ir PUBLIC strategy_vm)
advcc_target(advcc_ir)

add_library(advcc_source STATIC src/source.cpp)
target_include_directories(advcc_source PUBLIC include)
advcc_target(advcc_source)

add_library(advcc_cpp STATIC
    src/cpp/types.cpp src/cpp/parser.cpp src/cpp/names.cpp src/cpp/templates.cpp src/cpp/deduction.cpp src/cpp/decltype.cpp src/cpp/classes.cpp src/cpp/expressions.cpp src/cpp/numeric.cpp src/cpp/constexpr.cpp
    src/cpp/inheritance.cpp src/cpp/objects.cpp src/cpp/lifetime.cpp src/cpp/values.cpp src/cpp/eval.cpp src/cpp/calls.cpp src/cpp/lists.cpp src/cpp/lambda.cpp src/cpp/range.cpp src/cpp/statements.cpp src/cpp/compile.cpp)
target_link_libraries(advcc_cpp PUBLIC advcc_ir advcc_source)
advcc_target(advcc_cpp)

add_library(advcc_runtime STATIC src/runtime.cpp)
target_link_libraries(advcc_runtime PUBLIC advcc_ir)
advcc_target(advcc_runtime)

add_executable(advcc src/main.cpp)
target_link_libraries(advcc PRIVATE advcc_cpp advcc_runtime)
target_compile_definitions(advcc PRIVATE ADVCC_STDLIB="${CMAKE_CURRENT_SOURCE_DIR}/stdlib")
advcc_target(advcc)
install(TARGETS advcc RUNTIME DESTINATION bin)
install(DIRECTORY stdlib/ DESTINATION share/advcc/include)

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
    advcc_test(diagnostics advcc_cpp)
    advcc_test(ir advcc_ir)
    advcc_test(simplify advcc_ir)
    advcc_test(image advcc_ir)
    advcc_test(backend advcc_ir)
    advcc_test(promote advcc_ir)
    advcc_test(inline advcc_ir)
    advcc_test(combine advcc_ir)
    advcc_test(cfg advcc_ir)
    advcc_test(licm advcc_ir)
    advcc_test(scalarize advcc_ir)
    advcc_test(runtime advcc_runtime)
    add_executable(advcc_bench bench/advcc_bench.cpp)
    target_link_libraries(advcc_bench PRIVATE advcc_cpp advcc_runtime)
    advcc_target(advcc_bench)
    add_test(NAME advcc_bench_check COMMAND advcc_bench --check)
    if(NOT CMAKE_CROSSCOMPILING)
        find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME advcc_cli COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.py" --advcc $<TARGET_FILE:advcc>)
            if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
                add_test(NAME advcc_differential COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/differential.py"
                    --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}"
                    --suite basic --suite numeric --suite chibicc --suite data --suite preprocessor
                    --suite objects --suite aggregates --suite construction --suite methods
                    --suite operators --suite lifetime --suite destruction
                    --suite inheritance --suite dispatch --suite virtuals --suite constants --suite control
                    --suite function_templates --suite class_templates --suite stdlib --suite range --suite library
                    --suite advanced --suite lambda --suite numeric_library --suite modern --suite initializer_list
                    --suite decltype --suite move --suite forwarding)
            endif()
        endif()
    endif()
endif()
