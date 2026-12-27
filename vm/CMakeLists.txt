add_library(strategy_vm STATIC vm.cpp validate.cpp)
target_include_directories(strategy_vm PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<INSTALL_INTERFACE:include/advcc/vm>")
target_compile_features(strategy_vm PUBLIC cxx_std_23)
if(MSVC)
    target_compile_options(strategy_vm PRIVATE /fp:strict /W4)
else()
    target_compile_options(strategy_vm PRIVATE -fno-fast-math -ffp-contract=off -frounding-math
        -Wall -Wextra -Wpedantic)
endif()

if(BUILD_TESTING)
    foreach(test IN ITEMS vm vm_float)
        add_executable(${test}_test ../tests/${test}_test.cpp)
        target_link_libraries(${test}_test PRIVATE strategy_vm)
        add_test(NAME ${test} COMMAND ${test}_test)
    endforeach()
endif()

add_executable(vm_bench EXCLUDE_FROM_ALL ../benchmarks/vm_bench.cpp)
target_link_libraries(vm_bench PRIVATE strategy_vm)

add_executable(vm_cache_bench EXCLUDE_FROM_ALL ../benchmarks/vm_cache_bench.cpp)
target_link_libraries(vm_cache_bench PRIVATE strategy_vm)
