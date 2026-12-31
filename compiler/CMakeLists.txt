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

add_library(advcc_ir STATIC
    src/backend.cpp
    src/cfg.cpp
    src/combine.cpp
    src/dump.cpp
    src/image.cpp
    src/object_io.cpp
    src/inline.cpp
    src/ir.cpp
    src/licm.cpp
    src/memory.cpp
    src/optimize.cpp
    src/promote.cpp
    src/link.cpp
    src/propagate.cpp
    src/prune.cpp
    src/ranges.cpp
    src/scalarize.cpp
    src/simplify.cpp
    src/unroll.cpp
)
target_include_directories(advcc_ir PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
target_link_libraries(advcc_ir PUBLIC strategy_vm)
advcc_target(advcc_ir)

add_library(advcc_source STATIC src/source.cpp src/literals.cpp)
target_include_directories(advcc_source PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
advcc_target(advcc_source)

add_library(advcc_cpp STATIC
    src/cpp/arrays.cpp
    src/cpp/attributes.cpp
    src/cpp/callbacks.cpp
    src/cpp/bindings.cpp
    src/cpp/calls.cpp
    src/cpp/classes.cpp
    src/cpp/compile.cpp
    src/cpp/constexpr.cpp
    src/cpp/constraints.cpp
    src/cpp/ctad.cpp
    src/cpp/decltype.cpp
    src/cpp/deduction.cpp
    src/cpp/eval.cpp
    src/cpp/expressions.cpp
    src/cpp/inheritance.cpp
    src/cpp/lambda.cpp
    src/cpp/lifetime.cpp
    src/cpp/member_pointer.cpp
    src/cpp/method_pointer.cpp
    src/cpp/lists.cpp
    src/cpp/names.cpp
    src/cpp/numeric.cpp
    src/cpp/object_file.cpp
    src/cpp/objects.cpp
    src/cpp/overload.cpp
    src/cpp/packs.cpp
    src/cpp/parser.cpp
    src/cpp/range.cpp
    src/cpp/statements.cpp
    src/cpp/storage.cpp
    src/cpp/template_head.cpp
    src/cpp/template_order.cpp
    src/cpp/templates.cpp
    src/cpp/traits.cpp
    src/cpp/types.cpp
    src/cpp/values.cpp
)
target_link_libraries(advcc_cpp PUBLIC advcc_ir advcc_source)
advcc_target(advcc_cpp)

add_library(advcc_runtime STATIC src/runtime.cpp)
target_link_libraries(advcc_runtime PUBLIC advcc_ir)
advcc_target(advcc_runtime)

add_executable(advcc src/main.cpp)
add_executable(advar src/ar.cpp)
target_link_libraries(advar PRIVATE advcc_ir)
advcc_target(advar)
if(MINGW)
    target_link_options(advcc PRIVATE -municode)
    target_link_options(advar PRIVATE -municode)
endif()
target_link_libraries(advcc PRIVATE advcc_cpp advcc_runtime)
target_compile_definitions(advcc PRIVATE ADVCC_STDLIB="${CMAKE_CURRENT_SOURCE_DIR}/stdlib")
advcc_target(advcc)

# ADVO and ADVA are host-independent. Cross builds can reuse a native
# toolchain without executing any target binaries during the build.
set(ADVCC_HOST_TOOLS "" CACHE PATH "Directory containing native advcc and advar for cross builds")
if(NOT CMAKE_CROSSCOMPILING OR ADVCC_HOST_TOOLS)
    if(CMAKE_CROSSCOMPILING)
        set(script_cc "${ADVCC_HOST_TOOLS}/advcc")
        set(script_ar "${ADVCC_HOST_TOOLS}/advar")
        if(CMAKE_HOST_WIN32)
            string(APPEND script_cc ".exe")
            string(APPEND script_ar ".exe")
        endif()
        set_property(TARGET advcc APPEND PROPERTY LINK_DEPENDS "${script_cc}" "${script_ar}")
    else()
        add_dependencies(advcc advar)
        set(script_cc "$<TARGET_FILE:advcc>")
        set(script_ar "$<TARGET_FILE:advar>")
        set_property(TARGET advcc APPEND PROPERTY LINK_DEPENDS "${script_ar}")
    endif()
    set(libdir "$<TARGET_FILE_DIR:advcc>/lib")
    # One archive member per replaceable operator. Keep the heap last so
    # it initializes first, and only when the selected members need it.
    set(new_objects)
    set_property(TARGET advcc APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/stdlib/new")
    foreach(member IN ITEMS new_array delete_array new delete heap)
        set(source "${CMAKE_CURRENT_SOURCE_DIR}/lib/${member}.cpp")
        set_property(TARGET advcc APPEND PROPERTY LINK_DEPENDS "${source}")
        list(APPEND new_objects "${libdir}/${member}.o")
        add_custom_command(TARGET advcc POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${libdir}"
            COMMAND "${script_cc}" -nostdinc++ "-I${CMAKE_CURRENT_SOURCE_DIR}/stdlib"
                -c "${source}" -o "${libdir}/${member}.o"
            VERBATIM)
    endforeach()
    add_custom_command(TARGET advcc POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E rm -f "${libdir}/libnew.a"
        COMMAND "${script_ar}" rcs "${libdir}/libnew.a" ${new_objects}
        VERBATIM)
    install(FILES "${libdir}/libnew.a" DESTINATION share/advcc/lib COMPONENT advcc)
else()
    message(STATUS "Skipping libnew.a in cross build without ADVCC_HOST_TOOLS")
endif()
# Offer the same host targets from a checkout and a relocated installation.
# Script headers must never enter the native compiler's include search path.
foreach(part IN ITEMS source ir cpp runtime)
    set_target_properties(advcc_${part} PROPERTIES EXPORT_NAME ${part})
    add_library(advcc::${part} ALIAS advcc_${part})
endforeach()
set_target_properties(strategy_vm PROPERTIES EXPORT_NAME vm)
add_library(advcc::vm ALIAS strategy_vm)
add_executable(advcc::advcc ALIAS advcc)
install(TARGETS advcc advar advcc_source advcc_ir advcc_cpp advcc_runtime strategy_vm
    EXPORT advccTargets
    RUNTIME DESTINATION bin COMPONENT advcc
    ARCHIVE DESTINATION lib COMPONENT advcc)
install(DIRECTORY include/advcc DESTINATION include COMPONENT advcc PATTERN ts.hpp EXCLUDE)
install(FILES ../vm/vm.hpp ../vm/opcodes.hpp ../vm/computations.inc ../vm/floating.hpp
    DESTINATION include/advcc/vm COMPONENT advcc)
install(DIRECTORY stdlib/ DESTINATION share/advcc/include COMPONENT advcc)
# Keep each project beside its private headers. The embedded
# consumer is usable directly from a relocated SDK, without this checkout.
install(DIRECTORY examples/embedded examples/lineup examples/rescue examples/salvo examples/team
    DESTINATION share/advcc/examples COMPONENT advcc
    FILES_MATCHING PATTERN "CMakeLists.txt" PATTERN "*.cpp" PATTERN "*.hpp")
install(EXPORT advccTargets NAMESPACE advcc:: FILE advcc-targets.cmake
    DESTINATION lib/cmake/advcc COMPONENT advcc)
install(FILES cmake/advcc-config.cmake DESTINATION lib/cmake/advcc COMPONENT advcc)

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
    if(MINGW)
        # Exercise recursion diagnostics on a 1 MiB Windows stack, even
        # when the linker would normally reserve twice as much.
        target_link_options(advcc_diagnostics_test PRIVATE "$<$<CONFIG:Release>:-Wl,--stack,1048576>")
    endif()
    advcc_test(ir advcc_ir)
    advcc_test(simplify advcc_ir)
    advcc_test(image advcc_ir)
    advcc_test(backend advcc_ir)
    advcc_test(promote advcc_ir)
    advcc_test(inline advcc_ir)
    advcc_test(combine advcc_ir)
    advcc_test(cfg advcc_ir)
    advcc_test(licm advcc_ir)
    advcc_test(unroll advcc_ir)
    advcc_test(memory advcc_ir)
    advcc_test(ranges advcc_ir)
    advcc_test(link advcc_ir)
    advcc_test(object advcc_cpp)
    target_link_libraries(advcc_object_test PRIVATE advcc_runtime)
    advcc_test(prune advcc_cpp)
    advcc_test(propagate advcc_cpp)
    advcc_test(dispatch advcc_cpp)
    advcc_test(scalarize advcc_ir)
    advcc_test(runtime advcc_runtime)
    add_executable(advcc_corpus tests/corpus.cpp)
    target_link_libraries(advcc_corpus PRIVATE advcc_cpp advcc_runtime)
    add_dependencies(advcc_corpus advcc)
    advcc_target(advcc_corpus)
    add_executable(advcc_host examples/host.cpp)
    target_link_libraries(advcc_host PRIVATE advcc_cpp advcc_runtime)
    advcc_target(advcc_host)
    add_test(NAME advcc_host_check COMMAND advcc_host --check)
    add_executable(advcc_bench bench/advcc_bench.cpp)
    target_link_libraries(advcc_bench PRIVATE advcc_cpp advcc_runtime)
    advcc_target(advcc_bench)
    add_test(NAME advcc_bench_check COMMAND advcc_bench --check)
    if(NOT CMAKE_CROSSCOMPILING)
        set(install_test_args
            "-Dbuild=${CMAKE_CURRENT_BINARY_DIR}" "-Dconfig=$<CONFIG>"
            "-Dgenerator=${CMAKE_GENERATOR}" "-Dplatform=${CMAKE_GENERATOR_PLATFORM}"
            "-Dtoolset=${CMAKE_GENERATOR_TOOLSET}" "-Dcompiler=${CMAKE_CXX_COMPILER}"
            "-Dflags=${CMAKE_CXX_FLAGS}" "-Dlink_flags=${CMAKE_EXE_LINKER_FLAGS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/installed.cmake")
        add_test(NAME advcc_installed COMMAND "${CMAKE_COMMAND}" ${install_test_args})
        add_test(NAME advtsc_installed COMMAND "${CMAKE_COMMAND}" -Dmanaged=ON ${install_test_args})
        find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME advcc_bench_images COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/bench_images.py" $<TARGET_FILE:advcc_bench>)
            add_test(NAME advcc_corpus_cli COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/corpus_cli.py" $<TARGET_FILE:advcc_corpus>)
            add_test(NAME advcc_archive COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/archive.py" --advcc $<TARGET_FILE:advcc> --advar $<TARGET_FILE:advar>)
            add_test(NAME advcc_compact_tree COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/compact_tree.py" --advcc $<TARGET_FILE:advcc> --advar $<TARGET_FILE:advar>)
            add_test(NAME advcc_codegen COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/codegen.py" --advcc $<TARGET_FILE:advcc>)
            add_test(NAME advcc_stdlib_costs COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/bench/stdlib/costs.py" $<TARGET_FILE:advcc>
                --case vector --case inplace_vector --case fold --check-vector --check-fold)
            add_test(NAME advcc_cli COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.py" --advcc $<TARGET_FILE:advcc>)
            add_test(NAME advcc_differential_runner COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/differential_test.py")
            add_test(NAME advcc_gcc_compile_runner COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/gcc_compile_test.py")
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/test-advcc-targets.py")
                add_test(NAME advcc_corpus_costs COMMAND "${Python3_EXECUTABLE}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/corpus_costs_test.py")
                add_test(NAME advcc_targets_runner COMMAND "${Python3_EXECUTABLE}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/targets_test.py")
            endif()
            add_test(NAME advcc_clang_diagnostics COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/clang_diagnostics.py" --advcc $<TARGET_FILE:advcc>)
            if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
                add_test(NAME advcc_native_diagnostics COMMAND "${Python3_EXECUTABLE}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/clang_diagnostics.py" --cxx "${CMAKE_CXX_COMPILER}")
                add_test(NAME advcc_trait_differential COMMAND "${Python3_EXECUTABLE}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/trait_differential.py"
                    --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}" --check-headers)
                add_test(NAME advcc_differential COMMAND "${Python3_EXECUTABLE}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/differential.py"
                    --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}"
                    --suite all --check-headers)
                set_tests_properties(advcc_differential PROPERTIES PROCESSORS 4)
                include(CMakePushCheckState)
                include(CheckCXXSourceCompiles)
                cmake_push_check_state(RESET)
                set(CMAKE_REQUIRED_FLAGS "-fsanitize=undefined")
                set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=undefined")
                check_cxx_source_compiles("int main() { return 0; }" ADVCC_HAS_UBSAN)
                cmake_pop_check_state()
                if(ADVCC_HAS_UBSAN)
                    add_test(NAME advcc_strategy_differential COMMAND "${Python3_EXECUTABLE}" -B
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/strategy_differential.py"
                        --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}")
                    add_test(NAME advcc_alias_differential COMMAND "${Python3_EXECUTABLE}" -B
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/alias_differential.py"
                        --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}")
                    add_test(NAME advcc_float_differential COMMAND "${Python3_EXECUTABLE}" -B
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/float_differential.py"
                        --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}")
                    add_test(NAME advcc_remainder_differential COMMAND "${Python3_EXECUTABLE}" -B
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/remainder_differential.py"
                        --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}")
                    add_test(NAME advcc_union_differential COMMAND "${Python3_EXECUTABLE}" -B
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/union_differential.py"
                        --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}")
                    add_test(NAME advcc_link_differential COMMAND "${Python3_EXECUTABLE}" -B
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/link_differential.py"
                        --advcc $<TARGET_FILE:advcc> --cxx "${CMAKE_CXX_COMPILER}")
                endif()
            endif()
        endif()
    endif()
endif()

add_subdirectory(src/ts)
