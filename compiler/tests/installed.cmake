# Build an unrelated consumer against the moved install tree. Use a private
# directory so a package left over from an earlier run cannot mask a missing file.
string(RANDOM LENGTH 12 token)
set(root "${build}/installed-test-${token}")
set(prefix "${root}/moved package")
set(config_args)
set(test_config)
if(config)
    set(config_args --config "${config}")
    set(test_config -C "${config}")
endif()
function(run)
    execute_process(COMMAND ${ARGV} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

run("${CMAKE_COMMAND}" --install "${build}" --component advcc --prefix "${root}/original" ${config_args})
file(RENAME "${root}/original" "${prefix}")

# Compile through the moved driver without -I. This fixture uses <algorithm>
# and its private headers in both a static assertion and a VM entry point.
set(cli "${prefix}/bin/advcc")
if(CMAKE_HOST_WIN32)
    string(APPEND cli ".exe")
endif()
execute_process(COMMAND "${cli}" -O2 --run "${CMAKE_CURRENT_LIST_DIR}/corpus/modern/constexpr_ordered.cpp"
    WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY
    OUTPUT_VARIABLE observed OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT observed STREQUAL "14")
    message(FATAL_ERROR "Unexpected result from the relocated advcc driver: ${observed}")
endif()

set(generator_args -G "${generator}")
if(platform)
    list(APPEND generator_args -A "${platform}")
endif()
if(toolset)
    list(APPEND generator_args -T "${toolset}")
endif()
run("${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_LIST_DIR}/../examples/embedded" -B "${root}/consumer"
    ${generator_args} "-Dadvcc_DIR=${prefix}/lib/cmake/advcc"
    "-DCMAKE_CXX_COMPILER=${compiler}" "-DCMAKE_CXX_FLAGS=${flags}"
    "-DCMAKE_EXE_LINKER_FLAGS=${link_flags}" "-DCMAKE_BUILD_TYPE=${config}")
run("${CMAKE_COMMAND}" --build "${root}/consumer" ${config_args})
run("${CMAKE_CTEST_COMMAND}" --test-dir "${root}/consumer" ${test_config} --output-on-failure --no-tests=error)
file(REMOVE_RECURSE "${root}")
