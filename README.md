# C++ Task Manager

A command-line task manager written in C++20 with persistent storage, input
validation, sorting, filtering, search and CSV import/export.

## Features

| # | Feature | Status |
|---|---------|--------|
| 1 | Add / view / update / delete / complete tasks | Done |
| 2 | Persistent storage with `std::fstream` (CSV file) | Done |
| 3 | Tasks load automatically at start-up | Done |
| 4 | Auto-save after add, update, delete, complete, import | Done |
| 5 | Missing data file -> starts empty | Done |
| 6 | Empty data file -> starts empty | Done |
| 7 | Corrupted data file -> backed up to `*.corrupt`, starts empty, warning shown | Done |
| 8 | Partially damaged file -> good records kept, bad ones skipped with a warning | Done |
| 9 | Input validation (title, description, ids, dates, priority, menu choices) | Done |
| 10 | Business logic separated from file storage (`ITaskRepository`) | Done |
| 11 | Priority (Low/Medium/High) and optional due date | Done |
| 12 | Sort by priority and by due date (either direction) | Done |
| 13 | Filter by status and priority (combinable) | Done |
| 14 | Search in title/description (case-insensitive, combinable with filter/sort in the API) | Done |
| 15 | Export to CSV / import from CSV (duplicates skipped, damaged rows reported) | Done |
| 16 | Automated tests: GoogleTest unit + integration suites, gcov coverage report (see `TESTING.md`) | Done |
| 17 | Compiles warning-free with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` | Done |

## Build instructions

Requirements: a C++20 compiler (tested with MSYS2 UCRT64 GCC 16.2), CMake >= 3.20, Ninja.

```powershell
# From an MSYS2 UCRT64 shell, or with C:\msys64\ucrt64\bin on PATH:
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build

# Run the tests (GoogleTest is downloaded automatically on first configure)
ctest --test-dir build --output-on-failure      # or: cmake --build build --target check

# Or, with the presets (they also put the right g++ first on PATH):
cmake --preset debug && cmake --build --preset debug && ctest --preset debug

# Run the app (data file defaults to tasks.csv in the current directory)
build\TaskManager.exe
build\TaskManager.exe C:\path\to\my_tasks.csv   # custom data file
```

> If `g++ --version` reports an old compiler (e.g. MinGW 6.3), put
> `C:\msys64\ucrt64\bin` first on `PATH`; C++20 needs a modern GCC.

## Using the app

```
 1. Add Task                       6. Search Task
 2. View All Tasks                 7. Filter Tasks (status / priority)
 3. Update Task                    8. Sort Tasks (priority / due date)
 4. Delete Task                    9. Export Tasks to CSV
 5. Mark Task Completed           10. Import Tasks from CSV
 0. Exit
```

* Priority accepts `low` / `medium` / `high` (or `1/2/3`, `l/m/h`). Blank = Medium.
* Due dates use `YYYY-MM-DD` and must be real calendar dates (leap years handled). Blank = none.
* In *Update*, leave a field blank to keep it; type `none` at the due-date prompt to clear it.
* Every input is re-asked until valid; Ctrl+Z / Ctrl+D (end of input) exits cleanly.

## Architecture

```mermaid
flowchart TD
    main["main.cpp<br/>(composition root)"] --> UI
    main --> Repo
    main --> Mgr

    subgraph Presentation
        UI["ConsoleUI<br/>menus, prompts, formatting"]
    end

    subgraph "Business logic (no I/O)"
        Mgr["TaskManager<br/>CRUD, query: filter/sort/search,<br/>import merge, strong exception safety"]
        Query["TaskQuery<br/>(status, priority, keyword, sort)"]
        Domain["Task, Priority, Date<br/>(self-validating domain types)"]
    end

    subgraph "Storage (swappable)"
        IRepo["&laquo;interface&raquo;<br/>ITaskRepository<br/>load() / save()"]
        Repo["FileTaskRepository<br/>std::fstream, atomic save,<br/>corrupt-file backup"]
        Csv["TaskCsv<br/>CSV read / write /<br/>export / import"]
        Err["StorageError"]
    end

    UI --> Mgr
    UI -. "export / import files" .-> Csv
    Mgr --> Query
    Mgr --> Domain
    Mgr -- "depends on abstraction" --> IRepo
    Repo -- implements --> IRepo
    Repo --> Csv
    Csv --> Domain
    Csv --> Err
```

Plain-text version of the dependency direction (arrows = "uses"):

```
ConsoleUI ──> TaskManager ──> ITaskRepository <── FileTaskRepository ──> TaskCsv
     │             │                                                        │
     │             └──> Task / Priority / Date / TaskQuery  <───────────────┘
     └──────────────────────────────────────> TaskCsv (user export/import)
```

### Folder structure

```
include/   public headers (one class per header)
src/       implementations (headers and .cpp files are separated)
tests/     unit/ and integration/ GoogleTest suites, support/ shared helpers (see TESTING.md)
cmake/     helper script used by the coverage target
CMakeLists.txt   TaskManagerCore (static lib) + TaskManager (app); tests/CMakeLists.txt adds the test suites
CMakePresets.json   one-command debug and coverage builds for Windows + MSYS2 UCRT64
```

### File format

The storage file and export files are the same plain CSV (RFC 4180 quoting), so
they open in Excel and can be re-imported:

```
id,title,description,status,priority,due_date
1,"Buy milk, eggs","He said ""hurry""",pending,High,2026-12-31
```

## Design decisions

1. **`ITaskRepository` between logic and storage (Dependency Inversion / Single Responsibility).**
   `TaskManager` only knows `load()`/`save()`. It never opens a file, so the
   logic can be tested with an in-memory fake (`InMemoryRepository`) or a
   GoogleMock mock (`MockTaskRepository`) in the tests
   and a database could replace the file with no change to the manager.

2. **`TaskManager` has no `std::cout`.** The old `displayTasks()` printed from
   the business layer; formatting moved to `ConsoleUI`. The manager returns data.

3. **Strong exception guarantee via copy-then-commit.** Each mutator edits a
   *copy* of the task list, saves it, and only then replaces the real list. If
   validation or the disk write fails, memory and file still agree and no id is
   consumed. Task lists are small, so the copy cost is irrelevant; the
   correctness gain is big.

4. **Self-validating domain types.** `Task` rejects blank/too-long/multiline
   titles and over-long descriptions in its constructor and setters; `Date` can
   only be created through `create`/`parse`, so an invalid date cannot exist.
   Validation lives in one place and applies equally to UI input, imports and
   loaded files.

5. **Custom `Date` instead of `std::chrono::year_month_day`.** Needs only
   parse, compare and print; a ~60-line value type with a defaulted `<=>` is
   simple, strictly validates `YYYY-MM-DD`, and is independent of library
   support. (`std::chrono` calendar types would be the next step if arithmetic
   such as "due in 3 days" is added.)

6. **CSV for both storage and exchange.** One codec (`TaskCsv`) serves
   persistence and import/export, so there is a single format to test and
   maintain, and the user can inspect/edit their data. Files are opened in
   binary mode so embedded newlines round-trip identically on Windows.

7. **Atomic saves.** Data is written to `<file>.tmp` and renamed over the
   target. A crash or full disk mid-write cannot destroy the previous good file.

8. **Three tiers of damaged-file handling.**
   *Missing/empty* -> normal first run. *Bad records* -> skipped, each reported as a
   warning with its record number, the rest still loads. *Bad header / not our
   file* -> renamed to `<file>.corrupt` (never deleted) and the app starts empty
   with a warning. The app never overwrites unreadable data silently.

9. **Distinct exception types.** `std::invalid_argument` (bad input),
   `std::out_of_range` (unknown id), `StorageError` (I/O or format). The UI
   handles each appropriately; `main` has a last-resort `catch` for fatal start-up errors.

10. **One `TaskQuery` + `TaskManager::query()` for filter, sort and search.**
    Criteria combine with AND, then a stable sort with an id tie-breaker gives
    deterministic output. Undated tasks always sort last for due-date sort,
    because "no deadline" should never look more urgent than a real one.
    Results are copies so they cannot dangle after a later delete (the old
    `searchTask` returned raw pointers).

11. **Import gives fresh ids and skips duplicates.** File ids are untrusted and
    may clash; reassigning avoids collisions. Skipping tasks identical in
    title/description/priority/due date makes re-importing idempotent.

12. **RAII everywhere.** `std::fstream` objects close in destructors, the test
    `TempDir` cleans up after itself, no raw `new`/`delete`, no mutable globals (the
    only namespace-scope state is `constexpr` constants).

13. **Composition root.** Only `main.cpp` knows the concrete classes and wires
    them together; everything else receives its dependencies by reference.

14. **Core library + app + two test executables.** `TaskManagerCore`
    (everything but `main`) is linked by the app and by both test executables
    (`TaskManagerUnitTests`, `TaskManagerIntegrationTests`) so the tests exercise
    the real code with no duplicated build lists.

## Known limitations

* After a restart ids are recomputed as `max(saved id) + 1`, so if the
  highest-numbered task was deleted, its id can be reused later. Within a
  session ids are never reused. (Fix, if needed: store the next id in the file.)
* A save rewrites the whole file: fine for personal-scale lists, not for huge ones.
* Single-user: no file locking between two running instances.
* `tests/manual_smoke_test.cpp` is an obsolete pre-refactor file (not built); it
  can be deleted.
