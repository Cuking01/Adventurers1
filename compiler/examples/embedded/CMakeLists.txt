cmake_minimum_required(VERSION 3.24)
project(EmbeddedStrategy LANGUAGES CXX)

find_package(advcc CONFIG REQUIRED OPTIONAL_COMPONENTS ts)
add_executable(strategy main.cpp)
target_link_libraries(strategy PRIVATE advcc::cpp advcc::runtime)

enable_testing()
add_test(NAME in_memory_team COMMAND strategy)
add_test(NAME installed_cli COMMAND advcc::advcc --help)
if(advcc_ts_FOUND)
    add_executable(managed managed.cpp)
    target_link_libraries(managed PRIVATE advcc::ts advcc::runtime)
    foreach(bits IN ITEMS 16 32)
        add_test(NAME in_memory_gc${bits} COMMAND managed "libgc${bits}.a")
        set_tests_properties(in_memory_gc${bits} PROPERTIES WORKING_DIRECTORY
            "$<TARGET_FILE_DIR:advcc::advtsc>/../share/advcc/lib")
    endforeach()
endif()
