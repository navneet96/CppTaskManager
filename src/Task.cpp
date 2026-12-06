#include "Task.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

#include "StringUtil.h"

namespace
{
    using StringUtil::trim;

    bool hasControlCharacter(const std::string& text, bool allowWhitespaceControls)
    {
        return std::ranges::any_of(text, [allowWhitespaceControls](char ch)
        {
            if (allowWhitespaceControls && (ch == '\n' || ch == '\r' || ch == '\t'))
            {
                return false;
            }
            return std::iscntrl(static_cast<unsigned char>(ch)) != 0;
        });
    }

    // Returns the normalised (trimmed) title or throws.
    std::string validateTitle(const std::string& title)
    {
        std::string trimmed = trim(title);
        if (trimmed.empty())
        {
            throw std::invalid_argument("Title cannot be empty or blank");
        }
        if (trimmed.size() > Task::kMaxTitleLength)
        {
            throw std::invalid_argument("Title is too long (max " +
                                        std::to_string(Task::kMaxTitleLength) + " characters)");
        }
        if (hasControlCharacter(trimmed, false))
        {
            throw std::invalid_argument("Title must be a single line without control characters");
        }
        return trimmed;
    }

    void validateDescription(const std::string& description)
    {
        if (description.size() > Task::kMaxDescriptionLength)
        {
            throw std::invalid_argument("Description is too long (max " +
                                        std::to_string(Task::kMaxDescriptionLength) + " characters)");
        }
        if (hasControlCharacter(description, true))
        {
            throw std::invalid_argument("Description contains control characters");
        }
    }
}

Task::Task(int id,
           const std::string& title,
           const std::string& description,
           Priority priority,
           std::optional<Date> dueDate)
    : m_id(id),
      m_title(validateTitle(title)),
      m_description(description),
      m_completed(false),
      m_priority(priority),
      m_dueDate(dueDate)
{
    validateDescription(description);
}

int Task::getId() const { return m_id; }
const std::string& Task::getTitle() const { return m_title; }
const std::string& Task::getDescription() const { return m_description; }
bool Task::isCompleted() const { return m_completed; }
Priority Task::getPriority() const { return m_priority; }
const std::optional<Date>& Task::getDueDate() const { return m_dueDate; }

void Task::setTitle(const std::string& title)
{
    m_title = validateTitle(title);
}

void Task::setDescription(const std::string& description)
{
    validateDescription(description);
    m_description = description;
}

void Task::setPriority(Priority priority) { m_priority = priority; }
void Task::setDueDate(std::optional<Date> dueDate) { m_dueDate = dueDate; }
void Task::markCompleted() { m_completed = true; }
void Task::setCompleted(bool completed) { m_completed = completed; }
