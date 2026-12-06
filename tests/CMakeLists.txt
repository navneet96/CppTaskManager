# ---------------------------------------------------------------------------
# GoogleTest (includes GoogleMock). Downloaded at configure time from a pinned
# release and verified against a SHA-256 hash, so every machine tests against
# exactly the same version. Offline? Point CMake at a local copy instead:
#   cmake ... -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=C:/path/to/googletest-1.17.0
# ---------------------------------------------------------------------------
include(FetchContent)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW) # archive timestamps = extraction time
endif()

FetchContent_Declare(googletest
    URL      https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
    URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK   ON  CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE) # only matters for MSVC
FetchContent_MakeAvailable(googletest)

# ---------------------------------------------------------------------------
# Test executables
#   unit/         one class at a time, collaborators faked or mocked, no disk
#   integration/  real files, real UI loop, real executable
# ---------------------------------------------------------------------------
function(taskmanager_add_test_suite target label)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE TaskManagerCore GTest::gmock_main)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/support)
    taskmanager_enable_warnings(${target})

    add_test(NAME ${label} COMMAND ${target})
    set_tests_properties(${label} PROPERTIES LABELS ${label})
endfunction()

taskmanager_add_test_suite(TaskManagerUnitTests unit
    unit/DateTest.cpp
    unit/PriorityTest.cpp
    unit/StringUtilTest.cpp
    unit/TaskTest.cpp
    unit/TaskCsvTest.cpp
    unit/TaskManagerTest.cpp
    unit/TaskManagerMockTest.cpp
)

taskmanager_add_test_suite(TaskManagerIntegrationTests integration
    integration/FileStorageTest.cpp
    integration/PersistenceWorkflowTest.cpp
    integration/ConsoleUiTest.cpp
    integration/CliProcessTest.cpp
)
# The CLI test launches the real executable, so it must be built first.
add_dependencies(TaskManagerIntegrationTests TaskManager)
target_compile_definitions(TaskManagerIntegrationTests PRIVATE
    TASKMANAGER_EXE="$<TARGET_FILE:TaskManager>")

# ---------------------------------------------------------------------------
# Repeatable commands
#   cmake --build build --target check      build everything, run every test
#   cmake --build build --target coverage   (coverage builds only) + HTML report
# ---------------------------------------------------------------------------
add_custom_target(check
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    DEPENDS TaskManagerUnitTests TaskManagerIntegrationTests TaskManager
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running all tests"
    USES_TERMINAL
)

if(TASKMANAGER_ENABLE_COVERAGE)
    find_program(GCOVR_EXECUTABLE gcovr)
    if(NOT GCOVR_EXECUTABLE)
        message(WARNING "gcovr not found: the 'coverage' target is unavailable. "
                        "MSYS2: pacman -S mingw-w64-ucrt-x86_64-gcovr")
    else()
        set(COVERAGE_DIR ${CMAKE_BINARY_DIR}/coverage)
        add_custom_target(coverage
            # 1. forget counters from earlier runs so the numbers are reproducible
            COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR}
                    -P ${PROJECT_SOURCE_DIR}/cmake/ResetCoverageCounters.cmake
            COMMAND ${CMAKE_COMMAND} -E make_directory ${COVERAGE_DIR}
            # 2. run all tests (writes .gcda counter files)
            COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
            # 3. turn counters into reports; fail below the minimum line coverage
            COMMAND ${GCOVR_EXECUTABLE}
                    --root ${PROJECT_SOURCE_DIR}
                    --object-directory ${CMAKE_BINARY_DIR}
                    --filter ${PROJECT_SOURCE_DIR}/src/
                    --filter ${PROJECT_SOURCE_DIR}/include/
                    --exclude-throw-branches
                    --print-summary
                    --txt ${COVERAGE_DIR}/summary.txt
                    --html-details ${COVERAGE_DIR}/index.html
                    --xml ${COVERAGE_DIR}/coverage.xml
                    --fail-under-line ${TASKMANAGER_COVERAGE_MIN_LINE}
            COMMAND ${CMAKE_COMMAND} -E cat ${COVERAGE_DIR}/summary.txt
            DEPENDS TaskManagerUnitTests TaskManagerIntegrationTests TaskManager
            WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
            COMMENT "Running tests and generating coverage report in ${COVERAGE_DIR}"
            USES_TERMINAL
        )
    endif()
endif()
