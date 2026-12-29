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
if(managed)
    run("${CMAKE_COMMAND}" --install "${build}" --component advtsc --prefix "${root}/original" ${config_args})
endif()
file(RENAME "${root}/original" "${prefix}")
set(examples "${prefix}/share/advcc/examples")

function(test_consumer)
    set(generator_args -G "${generator}")
    if(platform)
        list(APPEND generator_args -A "${platform}")
    endif()
    if(toolset)
        list(APPEND generator_args -T "${toolset}")
    endif()
    run("${CMAKE_COMMAND}" -S "${examples}/embedded" -B "${root}/consumer"
        ${generator_args} "-Dadvcc_DIR=${prefix}/lib/cmake/advcc"
        "-DCMAKE_CXX_COMPILER=${compiler}" "-DCMAKE_CXX_FLAGS=${flags}"
        "-DCMAKE_EXE_LINKER_FLAGS=${link_flags}" "-DCMAKE_BUILD_TYPE=${config}")
    if(managed)
        set(target --target managed)
        set(filter -R "^in_memory_gc")
    endif()
    run("${CMAKE_COMMAND}" --build "${root}/consumer" ${config_args} ${target})
    run("${CMAKE_CTEST_COMMAND}" --test-dir "${root}/consumer" ${test_config} ${filter}
        --output-on-failure --no-tests=error)
endfunction()

if(managed)
    set(ts "${prefix}/bin/advtsc")
    if(CMAKE_HOST_WIN32)
        string(APPEND ts ".exe")
    endif()
    foreach(mode IN ITEMS compact wide)
        set(args)
        if(mode STREQUAL "wide")
            set(args -lgc32 --words 70000)
        endif()
        execute_process(COMMAND "${ts}" -O2 --run "${examples}/ts/combat.ts" --repeat 3 ${args}
            WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY
            OUTPUT_VARIABLE observed OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(NOT observed STREQUAL "141\n132\n123")
            message(FATAL_ERROR "Unexpected result from the relocated advtsc driver: ${observed}")
        endif()
    endforeach()
    test_consumer()
    file(REMOVE_RECURSE "${root}")
    return()
endif()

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

file(WRITE "${root}/heap.cpp" "#include <new>\nint main(){return *new int(42);}")
execute_process(COMMAND "${cli}" --run "${root}/heap.cpp" -lnew
    WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY
    OUTPUT_VARIABLE observed OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT observed STREQUAL "42")
    message(FATAL_ERROR "Cannot load relocated libnew.a")
endif()

# The SDK carries complete, runnable multi-file projects. Compile them
# from outside their directories, then execute only the saved images.
function(check_team name expected)
    set(image "${root}/${name}.advm")
    file(GLOB sources "${examples}/${name}/*.cpp")
    list(FILTER sources EXCLUDE REGEX "/direct[.]cpp$")
    run("${cli}" -O2 -o "${image}" ${sources})
    execute_process(COMMAND "${cli}" --run --repeat 3 ${ARGN} "${image}"
        WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY
        OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "Unexpected result from installed ${name}: ${actual}")
    endif()
endfunction()
check_team(team "10802\n10904\n21106" --arg 5)
check_team(lineup "31\n32\n11" --arg 5)
check_team(rescue "140\n0\n314")
check_team(salvo "107\n308\n0")

test_consumer()
file(REMOVE_RECURSE "${root}")
