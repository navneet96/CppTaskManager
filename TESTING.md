# Testing guide

A beginner-friendly tour of how this project is tested, and of the ideas behind it.

## 1. Commands you will actually use

Run these from the project folder (PowerShell works; the presets put the right `g++` first on PATH for you).

| What | Command |
|------|---------|
| Configure + build | `cmake --preset debug` then `cmake --build --preset debug` |
| Run **all** tests | `ctest --preset debug` |
| Run only unit / only integration tests | `ctest --preset unit` / `ctest --preset integration` |
| Run **one** test or group | `build\tests\TaskManagerUnitTests.exe --gtest_filter=TaskManagerTest.AddTask*` |
| List every test name | `build\tests\TaskManagerUnitTests.exe --gtest_list_tests` |
| Coverage report | `cmake --preset coverage` then `cmake --build --preset coverage-report` |

The coverage run prints a summary table, writes `build-coverage/coverage/index.html` (open it in a browser, click a file, red lines were never executed), and **fails** if line coverage of `src/` + `include/` is below 80 % (`-DTASKMANAGER_COVERAGE_MIN_LINE=...` changes that).

The first configure downloads GoogleTest (pinned version, checked against a SHA-256 hash). Offline? Download `googletest-1.17.0` once and configure with `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=C:/path/to/googletest-1.17.0`.

Coverage needs `gcovr`: `pacman -S mingw-w64-ucrt-x86_64-gcovr` in an MSYS2 shell.

## 2. The ideas

### Unit test
Checks **one small piece of code in isolation**: one class, one behaviour. It must be fast and must not depend on the disk, the network or the clock. If it fails, you know *which class* is broken.
Example: `tests/unit/DateTest.cpp` asks "is 2023-02-29 a valid date?" (no, 2023 is not a leap year) and never touches a file.

### Integration test
Checks that **several real pieces work together**: real files, the real menu loop, even the real `.exe`. Slower and less precise about *where* a bug is, but it finds the bugs that live *between* the pieces (e.g. "each class is fine, but the file the repository writes is not what the parser expects").
Examples: `tests/integration/FileStorageTest.cpp` (real files in a temp folder), `ConsoleUiTest.cpp` (types into the real menu), `CliProcessTest.cpp` (starts `TaskManager.exe`).

A good suite has **many unit tests and fewer integration tests**: the unit tests pin bugs down, the integration tests prove the pieces fit.

### Test doubles: fakes and mocks
`TaskManager` should be tested without touching the disk, so we give it a *stand-in* for the repository. A stand-in is called a **test double**. Two kinds are used here (both in `tests/support/Repositories.h`):

* **Fake** (`InMemoryRepository`): a simple but *working* replacement that keeps tasks in a vector. You run the code, then **inspect the result**: "what did you end up saving?" Used in `TaskManagerTest.cpp`.
* **Mock** (`MockTaskRepository`, from GoogleMock): a replacement that **records and verifies the conversation**. You state up front what you expect: `EXPECT_CALL(repository, save(...)).Times(1)` means "`save` must be called exactly once with these tasks", and the test fails if reality differs. A *strict* mock fails on **any** call you did not expect, which is how `TaskManagerMockTest.cpp` proves "invalid input never reaches the repository".

Rule of thumb: fakes check **state** (the outcome), mocks check **interaction** (the calls). Prefer fakes; use mocks when the call itself is the behaviour you care about.

This only works because of a design choice in the app itself: `TaskManager` depends on the `ITaskRepository` *interface*, not on the file class. That is the "D" in SOLID, and it is what makes the code testable.

### Fixture
Most tests in a group need the same set-up (a manager, a fake repository, a few tasks). A **fixture** is a class that does this set-up for you, so each test body only contains what is special about it. GoogleTest creates a **fresh fixture object for every test**, so tests cannot affect one another.

```cpp
class TaskManagerTest : public ::testing::Test {   // the fixture
protected:
    InMemoryRepository repository;                 // rebuilt for every test
    TaskManager manager{repository};
};

TEST_F(TaskManagerTest, DeleteRemovesOnlyThatTask) {   // TEST_F = "test using a Fixture"
    addSample("a"); const int b = addSample("b");      // Arrange
    manager.deleteTask(b);                             // Act
    EXPECT_EQ(idsOf(manager.getTasks()), (Ids{1}));    // Assert
}
```
Every test follows **Arrange -> Act -> Assert**: set things up, do the one thing under test, check the outcome. `tests/support/TempDir.h` is a fixture helper that gives each test a private folder and deletes it afterwards (RAII again).

### Parameterized test
When the *same check* applies to many inputs, write the check once and the inputs as a table (`TEST_P` + `INSTANTIATE_TEST_SUITE_P`). Each row becomes its own named test, so one bad row does not hide the others. Example: `DateTest.cpp` lists 22 malformed date strings that must all be rejected. This is also where **boundary conditions** live: 100 vs 101 characters, 1899 vs 1900, 2147483647 vs 2147483648. Bugs love boundaries.

### Positive and negative tests
A *positive* test checks that valid input works ("a 100-character title is accepted"). A *negative* test checks that invalid input is **rejected properly** ("a 101-character title throws `std::invalid_argument` and nothing is saved"). Both are needed; programs usually break on the negative cases.

### Assertions: `EXPECT` vs `ASSERT`
`EXPECT_*` records a failure and keeps going. `ASSERT_*` records it and **stops the test**: use it when the next line would be meaningless or unsafe if the check failed (e.g. `ASSERT_EQ(result.size(), 1u)` before `result[0]`).

### Code coverage
Coverage measures **which lines of production code ran while the tests ran**. The compiler adds counters (`--coverage`), the program writes them to `.gcda` files when it exits, and `gcovr` turns them into the table and the HTML report.

* **Line coverage**: % of lines executed at least once. (This is the 80 % target.)
* **Function coverage**: % of functions called at least once.
* **Branch coverage**: % of `if`/`?:`/loop decisions taken *both* ways. Stricter. (Branches that only exist for exceptions are excluded to reduce noise.)

**Coverage tells you what is *not* tested; it cannot tell you the tests are *good*.** A test with no assertions can reach 100 %. So also ask "would this test fail if the code were wrong?" A quick way to check is a **mutation check**: deliberately break production code (e.g. flip a `<` to `>`), run the tests, and confirm something goes red, then undo the change. Do this occasionally on important logic.

## 3. What is where

| File | Kind | What it checks |
|------|------|----------------|
| `unit/DateTest.cpp` | unit, parameterized | parsing, leap years, ranges, ordering |
| `unit/PriorityTest.cpp`, `unit/StringUtilTest.cpp` | unit | enum text conversion, `trim`/`toLower` (incl. non-ASCII bytes) |
| `unit/TaskTest.cpp` | unit, fixture + parameterized | title/description rules and boundaries, setters keep old value on failure |
| `unit/TaskCsvTest.cpp` | unit (in-memory streams) | quoting, round trips, bad headers, 24 kinds of bad records, **duplicate ids**, truncation |
| `unit/TaskManagerTest.cpp` | unit, fixture + fake | create/read/update/delete, **duplicate ids**, invalid input, failed saves change nothing, import, filter/sort/search |
| `unit/TaskManagerMockTest.cpp` | unit, mock | exact `save`/`load` conversation with the repository |
| `integration/FileStorageTest.cpp` | integration (real files) | **missing / empty / corrupted** files, backups, atomic save, size limit |
| `integration/PersistenceWorkflowTest.cpp` | integration | whole sessions with restarts, recovery, export/import between lists |
| `integration/ConsoleUiTest.cpp` | integration (scripted keyboard) | every menu option, prompts that repeat on bad input, error messages |
| `integration/CliProcessTest.cpp` | integration (real `.exe`) | start-up, exit codes, `main()` |

## 4. Not covered, and why

The remaining uncovered lines are error paths that need the operating system to misbehave: the disk filling up in the middle of a write, access being denied on a file the program tries to read, and the `default:` branch of the menu `switch` that is unreachable by design. They are hard to trigger portably, and faking them would mean changing production code only to please the tests. They are listed in the coverage report as red lines so the gap stays visible.

## 5. Adding a test

1. Pick the file whose class you are testing (or create `tests/unit/XyzTest.cpp` and add it to `tests/CMakeLists.txt`).
2. Write a `TEST` (no set-up), `TEST_F` (needs the fixture) or `TEST_P` (a table of inputs).
3. Name it as a sentence: `ClassName` + `WhatItDoesInWhichSituation`.
4. Run just that test with `--gtest_filter=...`; make it fail first if you can (to prove it can fail), then pass.
5. Run everything with `ctest --preset debug`.

Troubleshooting: if configure picks up an old MinGW `g++` and fails on C++20, use the presets (they set PATH), or put `C:\msys64\ucrt64\bin` first on PATH.
