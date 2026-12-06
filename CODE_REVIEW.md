# Code Review Report: C++ Task Manager

**Scope:** all 11 headers and 9 source files under `include/` and `src/`, plus `CMakeLists.txt` and `tests/test_main.cpp`.
**Toolchain:** GCC 16.2 (MSYS2 UCRT64), C++20, `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`.
**Baseline:** warning-free build, 162 checks passing.
**After the fixes:** warning-free build, 169 checks passing.

## Verdict

This is a well-structured codebase. Layering is clean (`ConsoleUI -> TaskManager -> ITaskRepository <- FileTaskRepository -> TaskCsv`), validation lives in the domain types, and the copy-then-commit pattern gives a real strong exception guarantee. There is no manual memory management at all: no `new`/`delete`, no raw owning pointers, and all file handles are RAII streams. Memory leaks and ownership problems are therefore not a concern here.

The issues found were two undefined-behaviour/robustness bugs on untrusted input, a data-loss edge case, and some performance and maintainability debt. All Critical, High and Medium findings are fixed. There are no Critical findings.

## Findings

| # | Severity | Area | Finding | Status |
|---|----------|------|---------|--------|
| A1 | **High** | Undefined behaviour | `TaskManager::load()` computed `highestId + 1`. A data file containing id `2147483647` (accepted by the CSV reader) causes signed overflow. | Fixed |
| A2 | **High** | Exception safety | `ConsoleUI::handleExport` called the throwing `std::filesystem::exists(path)` outside `runAction`. A filesystem error escaped `run()` and terminated the app with "Fatal error". | Fixed |
| A3 | Medium | Exception safety / data loss | `FileTaskRepository::load` ignored the `error_code` from `exists()`. An access-denied was treated as "first run", so the next save overwrote a file that was only unreadable. | Fixed |
| A4 | Medium | Data loss | Records skipped with a warning vanished on the next save, because the whole file is rewritten. Only the bad-header case kept a backup. | Fixed |
| B1 | Medium | Performance | `importTasks` did a linear duplicate scan per incoming row, so cost was O(n x m). A 16 MB import (the allowed maximum) means about 10^10 string comparisons. | Fixed |
| C2 | Medium | Maintainability (DRY) | `toLower` was hand-copied in 4 files and `trim` in 2, each carrying the `unsigned char` UB guard. | Fixed |
| B2 | Low | Performance | `query()` allocated two lower-cased copies of title and description per task for every keyword search. | Fixed |
| B3 | Low | Correctness | The UI capped task ids at 10^9, but files may contain ids up to `INT_MAX`. Those tasks could not be selected for update, delete or complete. | Fixed |
| C1 | Low | Header dependencies | Symbols used without a direct include (`std::pair`, `std::size_t`, `std::uintmax_t`, `std::back_inserter`). They compiled only through transitive includes. | Fixed |
| C3 | Low | Thread safety | The threading contract was undocumented. | Fixed (documented) |

## What changed and why

**Group A: correctness and safety** (`TaskManager.cpp`, `ConsoleUI.cpp`, `FileTaskRepository.cpp`)

- **A1:** `m_nextId` now saturates at `INT_MAX` instead of overflowing. `addTask`/`importTasks` already throw `length_error` ("id space exhausted") at that value, so the behaviour is now defined and reported cleanly.
- **A2:** Switched to the `error_code` overload, which cannot throw. The overwrite prompt simply does not appear if the path cannot be examined, and the real error is then reported by `runAction` during the export.
- **A3:** Uses `fs::status(path, ec)`. Only a genuine `not_found` means "first run". Any other error throws `StorageError`.
- **A4:** If a load produced warnings, the original file is copied to `<file>.bak` before it can be overwritten, and a warning tells the user so. A clean file creates no backup. A failed backup is reported but does not block start-up.

**Group B: performance** (`TaskManager.cpp`)

- **B1:** Duplicate detection uses a `std::set` of `(title, description, priority, dueDate)` keys, built from `string_view`s. The views are safe because `m_tasks` is not modified during the loop and `incoming` is `const`, so there is no reallocation to invalidate them. This also still catches duplicates inside the incoming batch.
- **B2:** Keyword matching uses `std::ranges::search` with a case-folding predicate, so there are no per-task allocations.
- **B3:** `kMaxTaskId` is now `std::numeric_limits<int>::max()`.

**Group C: hygiene** (new `include/StringUtil.h`, plus 5 translation units)

- **C2:** `StringUtil::toLower` and `StringUtil::trim` replace the copies in `Task.cpp`, `TaskManager.cpp`, `TaskCsv.cpp`, `ConsoleUI.cpp` and `Priority.cpp`. This is behaviour-neutral. It is a small header-only utility, not an architectural change.
- **C1, C3:** Added the missing direct includes. Added a thread-safety note to `TaskManager.h`.

**Tests:** added `testReviewRegressions` covering A1 (max id does not overflow and `addTask` throws `length_error`) and A4 (backup created with exact original bytes; no backup for a clean file). The existing import and search tests cover B1 and B2.

## Reviewed and found sound

- **Ownership and lifetime:** `TaskManager` holds `ITaskRepository&` and `ConsoleUI` holds `TaskManager&`. Both are documented as non-owning, and `main` constructs them in the correct order, so nothing dangles. `query()` returns copies, so callers never hold pointers into a vector that a later mutation could reallocate.
- **Exception safety:** every mutator is copy-then-commit with a strong guarantee, and `exportToFile` is atomic (temp file plus rename). `Task` and `Date` cannot hold invalid values.
- **UB guards:** all `<cctype>` calls cast to `unsigned char`, and numeric parsing uses `std::from_chars` with full-consumption checks.
- **SOLID:** dependency inversion through `ITaskRepository` is genuine, `TaskManager` is I/O-free, and the exception taxonomy is meaningful.
- **Build:** warnings are enabled, the C++20 standard is required and extensions are off.

## Open items (not changed)

These are real but were left alone, either because they are design trade-offs or because `CLAUDE.md` asks for confirmation before architectural changes.

| Severity | Item | Recommendation |
|----------|------|----------------|
| Low | **`ConsoleUI` depends on the concrete `TaskCsv`** for export and import, so the UI does file-path handling and format work. It is a minor SRP/DIP blemish. | Introduce an `ITaskExporter` or an `ImportExportService` injected from `main`. This needs your go-ahead as an architecture change. |
| Low | **Every mutation copies the task vector and rewrites the whole file**, so it is O(n) per operation. This is the price of the strong guarantee and is fine at realistic sizes. | Keep as is. If it ever matters, use an append-only log or SQLite. |
| Low | **No multi-process locking.** Two instances on the same file lose updates (last save wins). | Acceptable for a single-user CLI. A lock file would fix it. |
| Low | **CSV formula injection:** a title such as `=cmd(...)` is exported verbatim and a spreadsheet may evaluate it. Escaping would break the exact round trip. | Optional "spreadsheet-safe" export flag. |
| Low | **Unbounded warnings:** a 16 MB file of garbage produces one warning string per bad record. `load()` also has no file-size cap (only import does). | Cap the stored warnings (for example 100, then "and N more"). |
| Low | **`load()` overwrites an existing `<file>.corrupt` or `<file>.bak`** from an earlier incident. | Use a timestamped suffix. |
| Low | **Title and description limits count bytes, not characters**, so non-ASCII text hits the limit sooner than the message implies. | Reword the message, or count code points. |
| Low | **Style:** getters mix `getX()` (`Task`) with `x()` (`Date`). `TaskCsv::kHeader` could be `inline constexpr std::string_view`. `[[nodiscard]]` is absent on factories and queries (`Date::parse`, `query`). `Task` constructors could take strings by value and move. | Pick one convention and apply it in a single sweep. |
| Info | `tests/manual_smoke_test.cpp` is obsolete (pre-refactor API, not in CMake). | Delete it. |
| Info | There is no sanitizer run, because GCC on MSYS2/Windows does not ship ASan/UBSan. | Run the suite under `-fsanitize=address,undefined` on Linux/WSL or CI to back up the manual UB review. |
