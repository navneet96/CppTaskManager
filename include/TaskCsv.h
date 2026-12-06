#ifndef TASKCSV_H
#define TASKCSV_H

#include <filesystem>
#include <iosfwd>
#include <vector>

#include "ITaskRepository.h"
#include "Task.h"

// CSV encoding of tasks (RFC 4180 style quoting, so titles/descriptions may
// contain commas, quotes and line breaks). The same format is used for the
// storage file and for user-facing export/import, so a data file can always
// be opened in a spreadsheet and re-imported.
//
//   id,title,description,status,priority,due_date
//   1,"Buy milk, eggs",,pending,High,2026-12-31
namespace TaskCsv
{
    extern const char* const kHeader;

    void write(std::ostream& out, const std::vector<Task>& tasks);

    // Reads tasks, skipping (with a warning) every malformed record.
    // An empty stream yields an empty result.
    // Throws StorageError if the first record is not the expected header.
    LoadResult read(std::istream& in);

    // File-level helpers. Throw StorageError when the file cannot be
    // opened/written. exportToFile is atomic: it writes a temporary file and
    // renames it over the target, so a failure never truncates existing data.
    void exportToFile(const std::filesystem::path& path, const std::vector<Task>& tasks);
    LoadResult importFromFile(const std::filesystem::path& path);
}

#endif // TASKCSV_H
