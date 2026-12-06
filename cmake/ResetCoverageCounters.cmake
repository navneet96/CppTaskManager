# Deletes every gcov counter file (*.gcda) below BUILD_DIR so that a coverage
# run starts from zero. Counters accumulate across runs otherwise.
# Usage: cmake -DBUILD_DIR=<dir> -P ResetCoverageCounters.cmake
if(NOT DEFINED BUILD_DIR)
    message(FATAL_ERROR "BUILD_DIR is not set")
endif()

file(GLOB_RECURSE counter_files "${BUILD_DIR}/*.gcda")
if(counter_files)
    file(REMOVE ${counter_files})
endif()
list(LENGTH counter_files removed)
message(STATUS "Reset coverage counters (${removed} file(s) removed)")
