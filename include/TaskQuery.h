#ifndef TASKQUERY_H
#define TASKQUERY_H

#include <optional>
#include <string>

#include "Priority.h"

enum class TaskStatus
{
    Pending,
    Completed
};

enum class SortKey
{
    Id,       // creation order (default)
    Priority, // Ascending = Low..High, Descending = High first
    DueDate   // Ascending = earliest first; tasks without a due date are always last
};

enum class SortOrder
{
    Ascending,
    Descending
};

// Describes which tasks to list and in what order. Every criterion is
// optional and they combine with AND.
struct TaskQuery
{
    std::optional<TaskStatus> status;     // unset = any status
    std::optional<Priority> priority;     // unset = any priority
    std::string keyword;                  // case-insensitive in title/description; empty = all
    SortKey sortKey{SortKey::Id};
    SortOrder sortOrder{SortOrder::Ascending};
};

#endif // TASKQUERY_H
