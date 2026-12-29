add_library(advcc_ts STATIC lexer.cpp parser.cpp check.cpp lower.cpp runtime.cpp types.cpp layout.cpp managed.cpp)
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
install(TARGETS advtsc RUNTIME DESTINATION bin COMPONENT advtsc)
install(DIRECTORY ../../examples/ts DESTINATION share/advcc/examples COMPONENT advtsc)
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME advtsc_cli COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ts/check.py" $<TARGET_FILE:advtsc> --advcc $<TARGET_FILE:advcc>)
        find_program(ADVTS_TSC NAMES tsc)
        find_program(ADVTS_NODE NAMES node)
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
    else()
        set_property(TARGET advtsc APPEND PROPERTY LINK_DEPENDS "${script_cc}" "${script_ar}")
    endif()
    set(gc_source "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/ts_gc.cpp")
    set_property(TARGET advtsc APPEND PROPERTY LINK_DEPENDS "${gc_source}")
    set(dir "$<TARGET_FILE_DIR:advtsc>/lib")
    foreach(bits IN ITEMS 16 32)
        set(obj "${dir}/gc${bits}.o")
        set(lib "${dir}/libgc${bits}.a")
        add_custom_command(TARGET advtsc POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
            COMMAND "${script_cc}" "-DADVTS_BITS=${bits}" -c "${gc_source}" -o "${obj}"
            COMMAND "${CMAKE_COMMAND}" -E rm -f "${lib}"
            COMMAND "${script_ar}" rcs "${lib}" "${obj}"
            VERBATIM)
        install(FILES "${lib}" DESTINATION share/advcc/lib COMPONENT advtsc)
    endforeach()
endif()
