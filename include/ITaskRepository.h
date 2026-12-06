#ifndef ITASKREPOSITORY_H
#define ITASKREPOSITORY_H

#include <string>
#include <vector>

#include "Task.h"

// Result of loading tasks. A damaged file does not abort loading: every
// readable task is returned and each problem is described in `warnings`.
struct LoadResult
{
    std::vector<Task> tasks;
    std::vector<std::string> warnings;
};

// Abstraction the business layer depends on (Dependency Inversion).
// TaskManager never knows whether tasks live in a file, a database or memory.
class ITaskRepository
{
public:
    virtual ~ITaskRepository() = default;

    // Throws StorageError if the storage cannot be read at all.
    // A missing or empty store is NOT an error: it yields no tasks.
    virtual LoadResult load() = 0;

    // Replaces the stored tasks. Throws StorageError on failure, in which
    // case the previously stored data must remain intact.
    virtual void save(const std::vector<Task>& tasks) = 0;
};

#endif // ITASKREPOSITORY_H
