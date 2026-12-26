# Fuzzing targets for Container System
# Requires Clang with -fsanitize=fuzzer support

# Check if we're using Clang
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    option(BUILD_FUZZING "Build fuzz targets" OFF)

    if(BUILD_FUZZING)
        message(STATUS "Building fuzz targets with libFuzzer")

        # Add fuzzer and sanitizer flags
        set(FUZZ_COMPILE_FLAGS "-fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer")
        set(FUZZ_LINK_FLAGS "-fsanitize=fuzzer,address,undefined")

        # Instrument the parser implementation, not only the thin harnesses.
        # Keep libFuzzer's main confined to the two fuzz executables.
        target_compile_options(container_system PRIVATE
            -fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer)
        target_link_options(container_system INTERFACE -fsanitize=address,undefined)

        # Fuzz target for value deserialization
        # Note: ${CMAKE_SOURCE_DIR}/internal was removed in the source migration
        # (issue #533). Internal headers now ship under include/kcenon/container/internal/
        # and are picked up via the public include directory of container_system.
        add_executable(fuzz_deserialize fuzz_deserialize.cpp)
        target_link_libraries(fuzz_deserialize PRIVATE container_system)
        target_include_directories(fuzz_deserialize PRIVATE
            ${CMAKE_SOURCE_DIR}/include
        )
        set_target_properties(fuzz_deserialize PROPERTIES
            COMPILE_FLAGS "${FUZZ_COMPILE_FLAGS}"
            LINK_FLAGS "${FUZZ_LINK_FLAGS}"
        )

        # Fuzz target for container deserialization
        add_executable(fuzz_container_deserialize fuzz_container_deserialize.cpp)
        target_link_libraries(fuzz_container_deserialize PRIVATE container_system)
        target_include_directories(fuzz_container_deserialize PRIVATE
            ${CMAKE_SOURCE_DIR}/include
        )
        set_target_properties(fuzz_container_deserialize PROPERTIES
            COMPILE_FLAGS "${FUZZ_COMPILE_FLAGS}"
            LINK_FLAGS "${FUZZ_LINK_FLAGS}"
        )

        # Fuzz target for MessagePack deserialization
        add_executable(fuzz_msgpack_deserialize fuzz_msgpack_deserialize.cpp)
        target_link_libraries(fuzz_msgpack_deserialize PRIVATE container_system)
        target_include_directories(fuzz_msgpack_deserialize PRIVATE
            ${CMAKE_SOURCE_DIR}/include
        )
        set_target_properties(fuzz_msgpack_deserialize PROPERTIES
            COMPILE_FLAGS "${FUZZ_COMPILE_FLAGS}"
            LINK_FLAGS "${FUZZ_LINK_FLAGS}"
        )

        # Fuzz target for JSON, XML, binary, and auto-detect deserialization
        add_executable(fuzz_formats_deserialize fuzz_formats_deserialize.cpp)
        target_link_libraries(fuzz_formats_deserialize PRIVATE container_system)
        target_include_directories(fuzz_formats_deserialize PRIVATE
            ${CMAKE_SOURCE_DIR}/include
        )
        set_target_properties(fuzz_formats_deserialize PROPERTIES
            COMPILE_FLAGS "${FUZZ_COMPILE_FLAGS}"
            LINK_FLAGS "${FUZZ_LINK_FLAGS}"
        )

        # Create corpus directories
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/corpus/deserialize)
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/corpus/container)
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/corpus/msgpack)
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/corpus/formats)

        # Copy seed corpus if it exists
        if(EXISTS ${CMAKE_SOURCE_DIR}/fuzz/corpus)
            file(COPY ${CMAKE_SOURCE_DIR}/fuzz/corpus DESTINATION ${CMAKE_BINARY_DIR})
        endif()
    endif()
else()
    message(STATUS "Fuzzing targets require Clang compiler - skipping")
endif()
