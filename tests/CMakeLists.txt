# Container System Tests CMakeLists.txt

cmake_minimum_required(VERSION 3.16)

# Test configuration
enable_testing()

# Message serialization tests exercise JSON deserialization unconditionally.
# Supply the implementation dependency in test builds instead of relying on an
# incidental system include path. Keep it private to the build, not the export.
find_package(nlohmann_json QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(
        nlohmann_json
        URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
        URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    )
    FetchContent_MakeAvailable(nlohmann_json)
endif()
target_include_directories(container_system SYSTEM PRIVATE
    $<TARGET_PROPERTY:nlohmann_json::nlohmann_json,INTERFACE_INCLUDE_DIRECTORIES>)

# Find required packages for testing
find_package(GTest QUIET)
if(NOT GTest_FOUND)
    # If GTest is not found, try to use FetchContent to download it
    include(FetchContent)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.17.0
    )
    FetchContent_MakeAvailable(googletest)
    set(GTEST_LIBRARIES gtest gtest_main)
    set(GTEST_INCLUDE_DIRS ${googletest_SOURCE_DIR}/googletest/include)
else()
    set(GTEST_LIBRARIES GTest::gtest GTest::gtest_main)
    set(GTEST_INCLUDE_DIRS "")
endif()

# Find benchmark library for performance tests
find_package(benchmark QUIET)
if(NOT benchmark_FOUND)
    # Try pkg-config as fallback
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(BENCHMARK QUIET benchmark)
        if(BENCHMARK_FOUND)
            set(BENCHMARK_LIBRARIES ${BENCHMARK_LIBRARIES})
            set(BENCHMARK_INCLUDE_DIRS ${BENCHMARK_INCLUDE_DIRS})
        endif()
    endif()
endif()

if(benchmark_FOUND)
    set(BENCHMARK_LIBRARIES benchmark::benchmark)
    set(BENCHMARK_INCLUDE_DIRS "")
elseif(BENCHMARK_FOUND)
    # Use pkg-config results
else()
    # Fallback to system library
    find_library(BENCHMARK_LIBRARIES NAMES benchmark)
    find_path(BENCHMARK_INCLUDE_DIRS benchmark/benchmark.h)
endif()

# Test source files
set(TEST_SOURCES
    unit_tests.cpp
    deserialization_limits_tests.cpp
    test_messaging_integration.cpp
    performance_tests.cpp
    thread_safety_tests.cpp
    test_long_range_checking.cpp
    variant_value_factory_tests.cpp
    formatter_tests.cpp
    memory_pool_tests.cpp
    simd_tests.cpp
    simd_policies_tests.cpp
    schema_tests.cpp
    error_codes_tests.cpp
    result_api_tests.cpp
    msgpack_tests.cpp
    storage_policy_tests.cpp
    policy_container_tests.cpp
    fast_parser_integration_tests.cpp
    serializer_factory_tests.cpp
    iterator_tests.cpp
    allocator_adapter_tests.cpp
    message_container_serialization_tests.cpp
    tier1_regression_tests.cpp
)

# Add async tests if coroutines are enabled
if(CONTAINER_ENABLE_COROUTINES)
    list(APPEND TEST_SOURCES async_tests.cpp thread_pool_executor_tests.cpp)
    message(STATUS "Container: Async coroutine tests enabled")
endif()

# Only add benchmark tests if benchmark library is available
if(benchmark_FOUND OR BENCHMARK_FOUND)
    # list(APPEND TEST_SOURCES benchmark_tests.cpp)  # TODO: REACT-003 - requires legacy API migration

    # Add memory pool benchmark executable
    add_executable(memory_pool_benchmark memory_pool_benchmark.cpp)

    target_link_libraries(memory_pool_benchmark
        container_system
        ${BENCHMARK_LIBRARIES}
        Threads::Threads
    )

    if(BENCHMARK_INCLUDE_DIRS)
        target_include_directories(memory_pool_benchmark PRIVATE ${BENCHMARK_INCLUDE_DIRS})
    endif()

    # Set compile definitions
    if(ENABLE_MESSAGING_FEATURES)
        target_compile_definitions(memory_pool_benchmark PRIVATE HAS_MESSAGING_FEATURES)
    endif()

    if(ENABLE_PERFORMANCE_METRICS)
        target_compile_definitions(memory_pool_benchmark PRIVATE HAS_PERFORMANCE_METRICS)
    endif()

    message(STATUS "Memory pool benchmarks will be built")
endif()

# Create test executables
foreach(TEST_SOURCE ${TEST_SOURCES})
    get_filename_component(TEST_NAME ${TEST_SOURCE} NAME_WE)

    add_executable(${TEST_NAME} ${TEST_SOURCE})

    # Link with container system library
    target_link_libraries(${TEST_NAME}
        container_system
        ${GTEST_LIBRARIES}
        Threads::Threads
    )

    # Add benchmark library for benchmark tests
    if(${TEST_NAME} STREQUAL "benchmark_tests" AND BENCHMARK_LIBRARIES)
        target_link_libraries(${TEST_NAME} ${BENCHMARK_LIBRARIES})
        if(BENCHMARK_INCLUDE_DIRS)
            target_include_directories(${TEST_NAME} PRIVATE ${BENCHMARK_INCLUDE_DIRS})
        endif()
    endif()

    # Include directories
    # Note: container_system already provides necessary include paths via target_link_libraries
    target_include_directories(${TEST_NAME} PRIVATE
        ${GTEST_INCLUDE_DIRS}
    )

    # Set compile definitions based on features
    if(ENABLE_MESSAGING_FEATURES)
        target_compile_definitions(${TEST_NAME} PRIVATE HAS_MESSAGING_FEATURES)
    endif()

    if(ENABLE_PERFORMANCE_METRICS)
        target_compile_definitions(${TEST_NAME} PRIVATE HAS_PERFORMANCE_METRICS)
    endif()

    if(ENABLE_EXTERNAL_INTEGRATION)
        target_compile_definitions(${TEST_NAME} PRIVATE HAS_EXTERNAL_INTEGRATION)
    endif()

    # Add as CTest
    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})

    # Set test properties
    set_tests_properties(${TEST_NAME} PROPERTIES
        TIMEOUT 300
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )
endforeach()

set_tests_properties(deserialization_limits_tests PROPERTIES LABELS "security;regression")

# Exercise the fallback even on hosts with full std::format support. This is a
# header-only test: do not link a library built with the other formatter mode.
add_executable(formatter_fallback_tests formatter_tests.cpp)
target_compile_definitions(formatter_fallback_tests PRIVATE UTILITY_MODULE_HAS_STD_FORMAT=0)
target_include_directories(formatter_fallback_tests PRIVATE
    ${PROJECT_SOURCE_DIR} ${GTEST_INCLUDE_DIRS})
target_link_libraries(formatter_fallback_tests PRIVATE ${GTEST_LIBRARIES} Threads::Threads)
add_test(NAME formatter_fallback_tests COMMAND formatter_fallback_tests)
set_tests_properties(formatter_fallback_tests PROPERTIES TIMEOUT 300)

# Special configuration for performance tests
if(TARGET performance_tests)
    set_tests_properties(performance_tests PROPERTIES
        TIMEOUT 600  # Longer timeout for performance tests
        LABELS "performance"
    )
endif()

# Create individual test runners (thread_system style)
add_executable(container_base_unit
    unit_tests.cpp
)

add_executable(container_messaging_unit
    test_messaging_integration.cpp
)

# Create a combined test runner for compatibility
add_executable(all_tests
    unit_tests.cpp
    test_messaging_integration.cpp
)

# Link individual test runners
target_link_libraries(container_base_unit
    container_system
    ${GTEST_LIBRARIES}
    Threads::Threads
)

target_include_directories(container_base_unit PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../
    ${GTEST_INCLUDE_DIRS}
)

target_link_libraries(container_messaging_unit
    container_system
    ${GTEST_LIBRARIES}
    Threads::Threads
)

target_include_directories(container_messaging_unit PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../
    ${GTEST_INCLUDE_DIRS}
)

# Link combined test runner
target_link_libraries(all_tests
    container_system
    ${GTEST_LIBRARIES}
    Threads::Threads
)

target_include_directories(all_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../
    ${GTEST_INCLUDE_DIRS}
)

# Set compile definitions for individual tests
if(ENABLE_MESSAGING_FEATURES)
    target_compile_definitions(container_base_unit PRIVATE HAS_MESSAGING_FEATURES)
    target_compile_definitions(container_messaging_unit PRIVATE HAS_MESSAGING_FEATURES)
    target_compile_definitions(all_tests PRIVATE HAS_MESSAGING_FEATURES)
endif()

if(ENABLE_PERFORMANCE_METRICS)
    target_compile_definitions(container_base_unit PRIVATE HAS_PERFORMANCE_METRICS)
    target_compile_definitions(container_messaging_unit PRIVATE HAS_PERFORMANCE_METRICS)
    target_compile_definitions(all_tests PRIVATE HAS_PERFORMANCE_METRICS)
endif()

if(ENABLE_EXTERNAL_INTEGRATION)
    target_compile_definitions(container_base_unit PRIVATE HAS_EXTERNAL_INTEGRATION)
    target_compile_definitions(container_messaging_unit PRIVATE HAS_EXTERNAL_INTEGRATION)
    target_compile_definitions(all_tests PRIVATE HAS_EXTERNAL_INTEGRATION)
endif()

# Add individual tests
add_test(NAME container_base_unit COMMAND container_base_unit)
add_test(NAME container_messaging_unit COMMAND container_messaging_unit)
add_test(NAME all_tests COMMAND all_tests)

# Test coverage configuration (if supported)
option(ENABLE_COVERAGE "Enable coverage reporting" OFF)

if(ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(all_tests PRIVATE --coverage)
    target_link_options(all_tests PRIVATE --coverage)

    foreach(TEST_SOURCE ${TEST_SOURCES})
        get_filename_component(TEST_NAME ${TEST_SOURCE} NAME_WE)
        if(TARGET ${TEST_NAME})
            target_compile_options(${TEST_NAME} PRIVATE --coverage)
            target_link_options(${TEST_NAME} PRIVATE --coverage)
        endif()
    endforeach()
endif()

# Custom test targets
add_custom_target(run_unit_tests
    COMMAND ${CMAKE_CTEST_COMMAND} -L unit -V
    DEPENDS unit_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Running unit tests"
)

add_custom_target(run_integration_tests
    COMMAND ${CMAKE_CTEST_COMMAND} -L integration -V
    DEPENDS test_messaging_integration
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Running integration tests"
)

add_custom_target(run_performance_tests
    COMMAND ${CMAKE_CTEST_COMMAND} -L performance -V
    DEPENDS performance_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Running performance tests"
)

add_custom_target(run_all_tests
    COMMAND ${CMAKE_CTEST_COMMAND} -V
    DEPENDS ${TEST_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Running all tests"
)

# Test configuration summary
message(STATUS "Container System Tests Configuration:")
message(STATUS "  GTest found: ${GTest_FOUND}")
message(STATUS "  Test sources: ${TEST_SOURCES}")
message(STATUS "  Coverage enabled: ${ENABLE_COVERAGE}")
if(ENABLE_MESSAGING_FEATURES)
    message(STATUS "  Messaging features tests: ON")
endif()
if(ENABLE_PERFORMANCE_METRICS)
    message(STATUS "  Performance metrics tests: ON")
endif()
if(ENABLE_EXTERNAL_INTEGRATION)
    message(STATUS "  External integration tests: ON")
endif()
