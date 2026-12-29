find_program(CLANG_FORMAT_EXECUTABLE
        NAMES clang-format
        DOC "clang-format executable"
)

if(NOT CLANG_FORMAT_EXECUTABLE)
    message(WARNING "clang-format not found. Code formatting targets will not be available.")
    return()
endif()

execute_process(
        COMMAND "${CLANG_FORMAT_EXECUTABLE}" --version
        OUTPUT_VARIABLE CLANG_FORMAT_VERSION_OUTPUT
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
)

message(STATUS "Found clang-format: ${CLANG_FORMAT_EXECUTABLE} (${CLANG_FORMAT_VERSION_OUTPUT})")

file(GLOB_RECURSE NEXUSFORCE_FORMAT_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/benchmark/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.hpp"
)

list(FILTER NEXUSFORCE_FORMAT_SOURCES EXCLUDE REGEX ".*/build/.*")

list(LENGTH NEXUSFORCE_FORMAT_SOURCES NUM_SOURCES)
message(STATUS "Found ${NUM_SOURCES} source files for formatting")

if(NUM_SOURCES EQUAL 0)
    message(STATUS "No source files found for formatting. Skipping format targets.")
    return()
endif()

set(FORMAT_COMMANDS "")
foreach(SOURCE_FILE ${NEXUSFORCE_FORMAT_SOURCES})
    list(APPEND FORMAT_COMMANDS
            COMMAND ${CLANG_FORMAT_EXECUTABLE} -style=file -i "${SOURCE_FILE}"
    )
endforeach()

add_custom_target(format
        ${FORMAT_COMMANDS}
        COMMENT "Formatting ${NUM_SOURCES} files with ${CLANG_FORMAT_EXECUTABLE}..."
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM
)
