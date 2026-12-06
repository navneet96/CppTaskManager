#include "TaskManager.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

#include "StringUtil.h"

namespace
{
    using StringUtil::toLower;

    // Case-insensitive substring test without allocating lowered copies.
    // `loweredNeedle` must already be lower case.
    bool containsLowered(const std::string& haystack, const std::string& loweredNeedle)
    {
        const auto equalIgnoringCase = [](char hay, char needle)
        {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(hay))) == needle;
        };
        return !std::ranges::search(haystack, loweredNeedle, equalIgnoringCase).empty();
    }

    bool matches(const Task& task, const TaskQuery& criteria, const std::string& loweredKeyword)
    {
        if (criteria.status)
        {
            const bool wantCompleted = (*criteria.status == TaskStatus::Completed);
            if (task.isCompleted() != wantCompleted)
            {
                return false;
            }
        }
        if (criteria.priority && task.getPriority() != *criteria.priority)
        {
            return false;
        }
        if (loweredKeyword.empty())
        {
            return true;
        }
        return containsLowered(task.getTitle(), loweredKeyword) ||
               containsLowered(task.getDescription(), loweredKeyword);
    }

    // Strict-weak ordering for the requested key. Ties fall back to id so the
    // result is deterministic.
    bool comesBefore(const Task& a, const Task& b, SortKey key, SortOrder order)
    {
        const bool descending = (order == SortOrder::Descending);

        switch (key)
        {
        case SortKey::Priority:
            if (a.getPriority() != b.getPriority())
            {
                return descending ? a.getPriority() > b.getPriority()
                                  : a.getPriority() < b.getPriority();
            }
            break;

        case SortKey::DueDate:
        {
            const auto& dueA = a.getDueDate();
            const auto& dueB = b.getDueDate();
            if (dueA.has_value() != dueB.has_value())
            {
                return dueA.has_value(); // undated tasks always sort last
            }
            if (dueA && *dueA != *dueB)
            {
                return descending ? *dueA > *dueB : *dueA < *dueB;
            }
            break;
        }

        case SortKey::Id:
            if (descending && a.getId() != b.getId())
            {
                return a.getId() > b.getId();
            }
            break;
        }
        return a.getId() < b.getId();
    }

    // Identity used to detect duplicates on import. The views point into
    // tasks owned by the caller, which must outlive the key.
    using ContentKey = std::tuple<std::string_view, std::string_view, Priority, std::optional<Date>>;

    ContentKey contentKey(const Task& task)
    {
        return {task.getTitle(), task.getDescription(), task.getPriority(), task.getDueDate()};
    }
}

TaskManager::TaskManager(ITaskRepository& repository)
    : m_repository(repository)
{
}

std::vector<Task>::const_iterator TaskManager::findById(int id) const
{
    return std::ranges::find_if(m_tasks, [id](const Task& task)
    {
        return task.getId() == id;
    });
}

void TaskManager::commit(std::vector<Task>&& updated, int nextId)
{
    // Save first. If it throws, m_tasks / m_nextId are untouched (strong guarantee).
    m_repository.save(updated);
    m_tasks = std::move(updated);
    m_nextId = nextId;
}

std::pair<std::vector<Task>, std::size_t> TaskManager::copyWithTask(int id) const
{
    const auto it = findById(id);
    if (it == m_tasks.end())
    {
        throw std::out_of_range("Task not found: " + std::to_string(id));
    }
    return {m_tasks, static_cast<std::size_t>(it - m_tasks.begin())};
}

std::vector<std::string> TaskManager::load()
{
    LoadResult loaded = m_repository.load();

    // The manager owns the id space, so it enforces uniqueness itself instead
    // of trusting every possible repository: getTask/deleteTask would otherwise
    // only ever see the first of two tasks sharing an id. First one wins.
    std::vector<Task> unique;
    unique.reserve(loaded.tasks.size());
    std::set<int> seenIds;
    int highestId = 0;
    for (Task& task : loaded.tasks)
    {
        if (!seenIds.insert(task.getId()).second)
        {
            loaded.warnings.push_back("Duplicate task id " + std::to_string(task.getId()) +
                                      " ignored (kept the first task with that id)");
            continue;
        }
        highestId = std::max(highestId, task.getId());
        unique.push_back(std::move(task));
    }

    m_tasks = std::move(unique);
    // A file may legally contain the largest int as an id; `highestId + 1`
    // would then be signed overflow (undefined behaviour). Saturate instead:
    // addTask()/importTasks() report "id space exhausted" in that case.
    m_nextId = (highestId == std::numeric_limits<int>::max()) ? highestId : highestId + 1;
    return std::move(loaded.warnings);
}

int TaskManager::addTask(const std::string& title,
                         const std::string& description,
                         Priority priority,
                         std::optional<Date> dueDate)
{
    if (m_nextId == std::numeric_limits<int>::max())
    {
        throw std::length_error("Task id space exhausted");
    }

    std::vector<Task> updated = m_tasks;
    // Throws std::invalid_argument for a bad title/description before we save.
    updated.emplace_back(m_nextId, title, description, priority, dueDate);

    const int newId = m_nextId;
    commit(std::move(updated), m_nextId + 1);
    return newId;
}

void TaskManager::completeTask(int id)
{
    auto [updated, index] = copyWithTask(id);
    updated[index].markCompleted();
    commit(std::move(updated), m_nextId);
}

void TaskManager::updateTask(int id,
                             const std::string& title,
                             const std::string& description,
                             Priority priority,
                             std::optional<Date> dueDate)
{
    auto [updated, index] = copyWithTask(id);

    // Edits happen on the copy, so a throwing setter leaves the real list alone.
    Task& task = updated[index];
    task.setTitle(title);
    task.setDescription(description);
    task.setPriority(priority);
    task.setDueDate(dueDate);

    commit(std::move(updated), m_nextId);
}

void TaskManager::deleteTask(int id)
{
    auto [updated, index] = copyWithTask(id);
    updated.erase(updated.begin() + static_cast<std::ptrdiff_t>(index));
    commit(std::move(updated), m_nextId); // ids of deleted tasks are never reused
}

TaskManager::ImportSummary TaskManager::importTasks(const std::vector<Task>& incoming)
{
    ImportSummary summary;
    std::vector<Task> updated = m_tasks;
    int nextId = m_nextId;

    // O(log n) duplicate lookup instead of rescanning every task per row.
    // Views stay valid: m_tasks is not modified and `incoming` is const.
    std::set<ContentKey> known;
    for (const Task& existing : m_tasks)
    {
        known.insert(contentKey(existing));
    }

    for (const Task& source : incoming)
    {
        if (!known.insert(contentKey(source)).second)
        {
            ++summary.duplicatesSkipped; // also catches repeats inside `incoming`
            continue;
        }
        if (nextId == std::numeric_limits<int>::max())
        {
            throw std::length_error("Task id space exhausted");
        }

        Task copy(nextId, source.getTitle(), source.getDescription(),
                  source.getPriority(), source.getDueDate());
        copy.setCompleted(source.isCompleted());
        updated.push_back(std::move(copy));
        ++nextId;
        ++summary.imported;
    }

    if (summary.imported > 0)
    {
        commit(std::move(updated), nextId);
    }
    return summary;
}

std::vector<Task> TaskManager::query(const TaskQuery& criteria) const
{
    const std::string loweredKeyword = toLower(criteria.keyword);

    std::vector<Task> result;
    std::ranges::copy_if(m_tasks, std::back_inserter(result), [&](const Task& task)
    {
        return matches(task, criteria, loweredKeyword);
    });

    std::ranges::stable_sort(result, [&criteria](const Task& a, const Task& b)
    {
        return comesBefore(a, b, criteria.sortKey, criteria.sortOrder);
    });
    return result;
}

std::vector<Task> TaskManager::searchTask(const std::string& keyword) const
{
    TaskQuery criteria;
    criteria.keyword = keyword;
    return query(criteria);
}

std::optional<Task> TaskManager::getTask(int id) const
{
    const auto it = findById(id);
    if (it == m_tasks.end())
    {
        return std::nullopt;
    }
    return *it;
}

const std::vector<Task>& TaskManager::getTasks() const
{
    return m_tasks;
}

std::size_t TaskManager::taskCount() const
{
    return m_tasks.size();
}
