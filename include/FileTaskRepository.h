#ifndef FILETASKREPOSITORY_H
#define FILETASKREPOSITORY_H

#include <filesystem>

#include "ITaskRepository.h"

// Persists tasks to a single CSV file using std::fstream (see TaskCsv).
class FileTaskRepository : public ITaskRepository
{
private:
    std::filesystem::path m_path;

public:
    explicit FileTaskRepository(std::filesystem::path path);

    // Missing file -> no tasks. Empty file -> no tasks.
    // Unrecognised/corrupted header -> the file is renamed to "<name>.corrupt"
    // (so no user data is destroyed), a warning is returned and the result is empty.
    // Individually damaged records are skipped with a warning.
    LoadResult load() override;

    // Atomic: writes a temp file and renames it over the real one.
    void save(const std::vector<Task>& tasks) override;

    const std::filesystem::path& path() const;
};

#endif // FILETASKREPOSITORY_H
