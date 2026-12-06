# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

C++ Task Manager
Project
A beginner-friendly Command-Line Task Manager built using C++20.
Environment
Windows
VS Code
GCC / MSYS2 UCRT64
CMake
Ninja
Claude Code
Coding Requirements
Use C++20.
Follow OOP principles.
Use STL.
Follow RAII.
Use const correctness.
Avoid global mutable variables.
Use meaningful naming conventions.
Separate declarations and implementations.
Enable compiler warnings.
Learning Instructions
Act as my senior C++ mentor.
I want to learn by implementing the project myself.
Explain concepts before implementation.
Give coding exercises.
Review my code.
Explain mistakes.
Suggest better implementations.
Avoid generating the entire project at once.
Keep the application buildable after each milestone.
Ask before making large architectural changes.
Development Milestones
Task class.
TaskManager class.
CRUD operations.
File persistence.
Search and filtering.
Unit testing.
Final code review.

## Commands

The `g++` first on PATH may be an old MinGW 6.3 that cannot build C++20. Put `C:\msys64\ucrt64\bin` first on PATH (or use an MSYS2 UCRT64 shell) before configuring.

```
cmake --preset debug                                     # configure into build/ (presets put ucrt64 g++ first on PATH themselves)
cmake --build --preset debug                             # builds TaskManager, TaskManagerCore and both test executables
ctest --preset debug                                     # runs the "unit" and "integration" ctest entries (or: ctest --preset unit)
cmake --build --preset coverage-report                   # separate build-coverage/ tree: runs all tests, writes build-coverage/coverage/index.html, fails below 80% line coverage
build\TaskManager.exe [data-file]                        # data file defaults to tasks.csv in the CWD
```

The same without presets: `cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++` (then `cmake --build build`, `ctest --test-dir build --output-on-failure`, or the `check` target).

Tests use GoogleTest/GoogleMock 1.17.0, fetched by CMake at configure time (pinned URL + SHA-256, so the first configure needs network; offline: `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=<dir>`). Layout: `tests/unit/` (one class at a time, fakes/mocks, no disk) -> `TaskManagerUnitTests`; `tests/integration/` (real files, scripted stdin/stdout through `ConsoleUI`, the real `TaskManager.exe` as a child process) -> `TaskManagerIntegrationTests`; `tests/support/` has shared helpers (`InMemoryRepository` fake, `MockTaskRepository`, `TempDir`, `ScopedStdio`). Run one test with e.g. `build\tests\TaskManagerUnitTests.exe --gtest_filter=TaskManagerTest.*`. Add a test by writing a `TEST`/`TEST_F`/`TEST_P` in the matching file; a new `.cpp` must be listed in `tests/CMakeLists.txt`. Details and concepts: `TESTING.md`. The coverage build needs `gcovr` (`pacman -S mingw-w64-ucrt-x86_64-gcovr`). The build is expected to stay warning-free under `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`. In `INSTANTIATE_TEST_SUITE_P` name-generator lambdas call the parameter `paramInfo`, not `info`, or `-Wshadow` fires.

`tests/manual_smoke_test.cpp` is obsolete (pre-refactor API, not in CMake).

## Architecture

Dependency direction: `ConsoleUI -> TaskManager -> ITaskRepository <- FileTaskRepository -> TaskCsv`. `main.cpp` is the composition root and the only place that names concrete classes. Everything except `main.cpp` is compiled into the static lib `TaskManagerCore`, which the app and both test executables link.

- **`TaskManager`** is pure business logic: no `std::cout`, no file I/O. It persists only through the injected `ITaskRepository&`. Every mutator uses copy-then-commit: it edits a copy of `m_tasks`, calls `save()`, and only then swaps it in. That gives the strong exception guarantee, and a failed add never consumes an ID. Keep this pattern for new mutators. `load()` also enforces unique IDs itself (first task wins, a warning is returned), whatever the repository hands back.
- **Query path:** filter, sort and search all go through `TaskManager::query(TaskQuery)`, which returns copies, not pointers. Undated tasks always sort last for the due-date sort.
- **Validation lives in the domain types.** `Task` (title and description rules, in its constructor and setters) and `Date` (private constructor, only `create`/`parse`) cannot hold invalid values. This covers UI input, imported rows and loaded files alike.
- **`TaskCsv`** is the single codec for the storage file and for user export/import. Files are opened in binary mode so embedded newlines round-trip on Windows. `read()` skips bad records with warnings and throws `StorageError` only for a bad header. `exportToFile` writes `<file>.tmp` and renames it over the target, retrying the rename for up to ~225 ms because Windows can briefly refuse it ("Permission denied") while a scanner/indexer looks at the new file.
- **`FileTaskRepository::load`** never deletes unreadable data. A file with a bad header is renamed to `<file>.corrupt` and the app starts empty with a warning.
- **Exception types carry meaning:** `std::invalid_argument` is bad input, `std::out_of_range` is an unknown ID, `StorageError` is I/O or format. `ConsoleUI::runAction` turns them into messages. `ConsoleUI` has its own private `InputClosed` exception for EOF on stdin. Do not use `std::runtime_error` for that, because `StorageError` derives from it.
- **IDs** are never reused within a session. After a restart the next ID is `max(saved id) + 1`, so the ID of a deleted highest-numbered task can be reused. This is a documented limitation, and a test asserts it.
- Import assigns fresh IDs and skips tasks identical in title, description, priority and due date.

`README.md` has the architecture diagram, the feature checklist and the full list of design decisions.