cmake_minimum_required(VERSION 3.24)
project(EmbeddedStrategy LANGUAGES CXX)

find_package(advcc CONFIG REQUIRED)
add_executable(strategy main.cpp)
target_link_libraries(strategy PRIVATE advcc::cpp advcc::runtime)

enable_testing()
add_test(NAME in_memory_team COMMAND strategy)
add_test(NAME installed_cli COMMAND advcc::advcc --help)
