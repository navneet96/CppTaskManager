cmake_minimum_required(VERSION 3.20)

project(CppTaskManager
    VERSION 2.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TASKMANAGER_BUILD_TESTS "Build the GoogleTest unit and integration tests" ON)
option(TASKMANAGER_ENABLE_COVERAGE "Instrument the code for gcov/gcovr coverage (GCC or Clang)" OFF)
set(TASKMANAGER_COVERAGE_MIN_LINE 80 CACHE STRING
    "The 'coverage' target fails if line coverage of src/ is below this percentage")

# ---------------------------------------------------------------------------
# Coverage instrumentation. Only our own code is instrumented (via the core
# library below), not GoogleTest. -O0 keeps the line numbers honest.
# ---------------------------------------------------------------------------
add_library(TaskManagerCoverageFlags INTERFACE)
if(TASKMANAGER_ENABLE_COVERAGE)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(TaskManagerCoverageFlags INTERFACE --coverage -O0 -g)
        target_link_options(TaskManagerCoverageFlags INTERFACE --coverage)
    else()
        message(FATAL_ERROR "TASKMANAGER_ENABLE_COVERAGE needs GCC or Clang (gcov-compatible).")
    endif()
endif()

# Everything except main(): shared by the application and the tests.
add_library(TaskManagerCore STATIC
    src/Date.cpp
    src/Priority.cpp
    src/Task.cpp
    src/TaskCsv.cpp
    src/FileTaskRepository.cpp
    src/TaskManager.cpp
    src/ConsoleUI.cpp
)

target_include_directories(TaskManagerCore
    PUBLIC
        ${PROJECT_SOURCE_DIR}/include
)
target_link_libraries(TaskManagerCore PUBLIC TaskManagerCoverageFlags)

add_executable(TaskManager src/main.cpp)
target_link_libraries(TaskManager PRIVATE TaskManagerCore)

# Warnings are enabled on our targets only (not on third-party GoogleTest).
function(taskmanager_enable_warnings target)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()

taskmanager_enable_warnings(TaskManagerCore)
taskmanager_enable_warnings(TaskManager)

if(TASKMANAGER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
