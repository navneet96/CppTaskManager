#ifndef TASKMANAGER_H
#define TASKMANAGER_H

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ITaskRepository.h"
#include "Task.h"
#include "TaskQuery.h"

// Business logic only: no console I/O and no file handling. Persistence is
// delegated to the injected ITaskRepository, and every mutating operation
// is saved immediately.
//
// Exception guarantee for mutators (strong): if validation or saving fails,
// the in-memory list is exactly as it was before the call.
//   std::invalid_argument -> bad input      std::out_of_range -> unknown id
//   StorageError          -> save failed
//
// Thread safety: none. A TaskManager (and the repository it uses) must be
// confined to one thread, or externally synchronised. Two processes sharing
// one data file are not coordinated either: the last save wins.
class TaskManager
{
private:
    ITaskRepository& m_repository; // not owned; must outlive the manager
    std::vector<Task> m_tasks;
    int m_nextId{1};

    std::vector<Task>::const_iterator findById(int id) const;

    // Saves `updated` and, only if that succeeds, makes it the current state.
    void commit(std::vector<Task>&& updated, int nextId);

    // Returns a mutable copy of the current tasks together with the position
    // of task `id` in it. Throws std::out_of_range for an unknown id.
    std::pair<std::vector<Task>, std::size_t> copyWithTask(int id) const;

public:
    struct ImportSummary
    {
        std::size_t imported{0};
        std::size_t duplicatesSkipped{0};
    };

    explicit TaskManager(ITaskRepository& repository);

    // Loads saved tasks (call once at start-up). Returns warnings about
    // anything that could not be restored. Throws StorageError if the
    // storage is unreadable.
    std::vector<std::string> load();

    // Creates a task with a fresh unique ID (never reused) and returns it.
    int addTask(const std::string& title,
                const std::string& description,
                Priority priority = Priority::Medium,
                std::optional<Date> dueDate = std::nullopt);

    void completeTask(int id);

    void updateTask(int id,
                    const std::string& title,
                    const std::string& description,
                    Priority priority,
                    std::optional<Date> dueDate);

    void deleteTask(int id);

    // Imports tasks (e.g. from a file). They receive fresh IDs; tasks identical
    // to an existing one (title, description, priority, due date) are skipped,
    // which makes re-importing the same file harmless.
    ImportSummary importTasks(const std::vector<Task>& incoming);

    // Filtering, searching and sorting in one place. Returns copies, so the
    // result stays valid after later changes to the manager.
    std::vector<Task> query(const TaskQuery& criteria) const;

    // Convenience: keyword search only (case-insensitive).
    std::vector<Task> searchTask(const std::string& keyword) const;

    // Copy of the task with this id, or nullopt if there is none.
    std::optional<Task> getTask(int id) const;

    const std::vector<Task>& getTasks() const;
    std::size_t taskCount() const;
};

#endif // TASKMANAGER_H
