add_library(advcc_ts STATIC
    lexer.cpp parser.cpp check.cpp lower.cpp runtime.cpp types.cpp layout.cpp managed.cpp
    builtins.cpp closures.cpp callbacks.cpp optional.cpp unions.cpp generics.cpp library.cpp
    calls.cpp flow.cpp array.cpp literals.cpp utility.cpp)
set(collections "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/ts/collections.ts")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${collections}")
file(READ "${collections}" ADVTS_COLLECTIONS)
configure_file(collections.hpp.in advts-collections.hpp @ONLY)
target_include_directories(advcc_ts PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(advcc_ts PUBLIC advcc_ir advcc_source)
advcc_target(advcc_ts)
add_executable(advtsc ../main.cpp)
advcc_target(advtsc)
target_link_libraries(advtsc PRIVATE advcc_ts advcc_runtime)
target_compile_definitions(advtsc PRIVATE ADVCC_TS_DRIVER)
set_target_properties(advtsc PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/../..")
if(MINGW)
    target_link_options(advtsc PRIVATE -municode)
endif()
set_target_properties(advcc_ts PROPERTIES EXPORT_NAME ts)
add_library(advcc::ts ALIAS advcc_ts)
add_executable(advcc::advtsc ALIAS advtsc)
install(TARGETS advtsc advcc_ts EXPORT advtscTargets
    RUNTIME DESTINATION bin COMPONENT advtsc
    ARCHIVE DESTINATION lib COMPONENT advtsc)
install(FILES ../../include/advcc/ts.hpp DESTINATION include/advcc COMPONENT advtsc)
install(EXPORT advtscTargets NAMESPACE advcc:: FILE advtsc-targets.cmake
    DESTINATION lib/cmake/advcc COMPONENT advtsc)
install(FILES "${collections}" DESTINATION share/advcc/lib/ts COMPONENT advtsc)
install(DIRECTORY ../../examples/ts DESTINATION share/advcc/examples COMPONENT advtsc)
if(BUILD_TESTING)
    add_executable(advcc_ts_system_test ../../tests/ts/system.cpp)
    target_link_libraries(advcc_ts_system_test PRIVATE advcc_ts advcc_runtime)
    advcc_target(advcc_ts_system_test)
    set_target_properties(advcc_ts_system_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/../..")
    add_dependencies(advcc_ts_system_test advtsc)
endif()
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME advcc_ts_system COMMAND advcc_ts_system_test
        "$<TARGET_FILE_DIR:advtsc>/lib/libgc16.a" "$<TARGET_FILE_DIR:advtsc>/lib/libgc32.a")
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME advtsc_cli COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ts/check.py" $<TARGET_FILE:advtsc> --advcc $<TARGET_FILE:advcc>)
        find_program(ADVTS_TSC NAMES tsc)
        find_program(ADVTS_NODE NAMES node)
        if(ADVTS_TSC)
            add_test(NAME advtsc_visibility COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ts/visibility.py"
                --advtsc $<TARGET_FILE:advtsc> --tsc "${ADVTS_TSC}")
        endif()
        if(ADVTS_TSC AND ADVTS_NODE)
            add_test(NAME advtsc_differential COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ts/differential.py"
                $<TARGET_FILE:advtsc> --tsc "${ADVTS_TSC}" --node "${ADVTS_NODE}")
        endif()
    endif()
endif()

# Archives contain VM objects produced by the same host tools as libnew.
# Their object header widths differ. Both implement the identical TS ABI.
if(NOT CMAKE_CROSSCOMPILING OR ADVCC_HOST_TOOLS)
    if(NOT CMAKE_CROSSCOMPILING)
        add_dependencies(advtsc advcc advar)
    endif()
    # Target ordering alone does not regenerate the archives when only
    # the native C++ compiler or archiver changed.
    set_property(TARGET advtsc APPEND PROPERTY LINK_DEPENDS "${script_cc}" "${script_ar}")
    set(runtime "${CMAKE_CURRENT_SOURCE_DIR}/../../lib")
    set(script_headers "${CMAKE_CURRENT_SOURCE_DIR}/../../stdlib")
    set(gc_source "${runtime}/ts_gc.cpp")
    set_property(TARGET advtsc APPEND PROPERTY LINK_DEPENDS
        "${gc_source}" "${runtime}/ts_math.cpp" "${runtime}/ts_text.hpp"
        "${script_headers}/cmath" "${script_headers}/bit"
        "${script_headers}/__adv_bit_cast" "${script_headers}/cstdint")
    set(dir "$<TARGET_FILE_DIR:advtsc>/lib")
    add_custom_command(TARGET advtsc POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
        COMMAND "${script_cc}" -nostdinc++ "-I${script_headers}"
            -c "${runtime}/ts_math.cpp" -o "${dir}/ts_math.o"
        VERBATIM)
    # Keep unused string operations out of unoptimized images too.
    set(text_objects)
    foreach(name IN ITEMS ts_text ts_pad ts_split ts_replace)
        set(source "${runtime}/${name}.cpp")
        set_property(TARGET advtsc APPEND PROPERTY LINK_DEPENDS "${source}")
        add_custom_command(TARGET advtsc POST_BUILD
            COMMAND "${script_cc}" -c "${source}" -o "${dir}/${name}.o" VERBATIM)
        list(APPEND text_objects "${dir}/${name}.o")
    endforeach()
    foreach(bits IN ITEMS 16 32)
        set(obj "${dir}/gc${bits}.o")
        set(lib "${dir}/libgc${bits}.a")
        add_custom_command(TARGET advtsc POST_BUILD
            COMMAND "${script_cc}" "-DADVTS_BITS=${bits}" -c "${gc_source}" -o "${obj}"
            COMMAND "${CMAKE_COMMAND}" -E rm -f "${lib}"
            COMMAND "${script_ar}" rcs "${lib}" "${dir}/ts_math.o" ${text_objects} "${obj}"
            VERBATIM)
        install(FILES "${lib}" DESTINATION share/advcc/lib COMPONENT advtsc)
    endforeach()
endif()
