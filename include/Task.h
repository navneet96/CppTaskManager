#ifndef TASK_H
#define TASK_H

#include <cstddef>
#include <optional>
#include <string>

#include "Date.h"
#include "Priority.h"

// A single to-do item. Invariants enforced here (so no other layer can
// create an invalid Task): title is non-blank, single-line and at most
// kMaxTitleLength chars; description is at most kMaxDescriptionLength chars.
class Task
{
public:
    static constexpr std::size_t kMaxTitleLength = 100;
    static constexpr std::size_t kMaxDescriptionLength = 500;

private:
    int m_id;
    std::string m_title;
    std::string m_description;
    bool m_completed;
    Priority m_priority;
    std::optional<Date> m_dueDate;

public:
    // Throws std::invalid_argument if title/description break the rules above.
    // The title is stored with leading/trailing whitespace removed.
    Task(int id,
         const std::string& title,
         const std::string& description,
         Priority priority = Priority::Medium,
         std::optional<Date> dueDate = std::nullopt);

    int getId() const;
    const std::string& getTitle() const;
    const std::string& getDescription() const;
    bool isCompleted() const;
    Priority getPriority() const;
    const std::optional<Date>& getDueDate() const;

    void setTitle(const std::string& title);
    void setDescription(const std::string& description);
    void setPriority(Priority priority);
    void setDueDate(std::optional<Date> dueDate);
    void markCompleted();
    void setCompleted(bool completed); // used when restoring saved tasks
};

#endif // TASK_H
