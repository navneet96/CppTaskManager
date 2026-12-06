#include "Priority.h"

#include "StringUtil.h"

std::string toString(Priority priority)
{
    switch (priority)
    {
    case Priority::Low:    return "Low";
    case Priority::Medium: return "Medium";
    case Priority::High:   return "High";
    }
    return "Medium"; // unreachable for valid enum values
}

std::optional<Priority> parsePriority(std::string_view text)
{
    const std::string lowered = StringUtil::toLower(std::string(text));

    if (lowered == "low")    return Priority::Low;
    if (lowered == "medium") return Priority::Medium;
    if (lowered == "high")   return Priority::High;
    return std::nullopt;
}
