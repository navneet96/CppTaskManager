#ifndef PRIORITY_H
#define PRIORITY_H

#include <optional>
#include <string>
#include <string_view>

enum class Priority
{
    Low = 0,
    Medium = 1,
    High = 2
};

// "Low" / "Medium" / "High"
std::string toString(Priority priority);

// Case-insensitive; returns nullopt for anything else.
std::optional<Priority> parsePriority(std::string_view text);

#endif // PRIORITY_H
