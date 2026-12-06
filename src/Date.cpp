#include "Date.h"

#include <array>
#include <charconv>
#include <cstdio>

namespace
{
    constexpr int kMinYear = 1900;
    constexpr int kMaxYear = 9999;

    constexpr bool isLeapYear(int year)
    {
        return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    }

    constexpr int daysInMonth(int year, int month)
    {
        constexpr std::array<int, 12> days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        return (month == 2 && isLeapYear(year)) ? 29 : days[static_cast<std::size_t>(month - 1)];
    }

    // Parses exactly `text` as a non-negative integer (digits only).
    bool parseDigits(std::string_view text, int& value)
    {
        for (const char ch : text)
        {
            if (ch < '0' || ch > '9')
            {
                return false;
            }
        }
        const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
        return ec == std::errc{} && ptr == text.data() + text.size();
    }
}

Date::Date(int year, int month, int day)
    : m_year(year), m_month(month), m_day(day)
{
}

std::optional<Date> Date::create(int year, int month, int day)
{
    if (year < kMinYear || year > kMaxYear || month < 1 || month > 12 ||
        day < 1 || day > daysInMonth(year, month))
    {
        return std::nullopt;
    }
    return Date(year, month, day);
}

std::optional<Date> Date::parse(std::string_view text)
{
    // Exactly "YYYY-MM-DD": 10 characters, dashes at positions 4 and 7.
    if (text.size() != 10 || text[4] != '-' || text[7] != '-')
    {
        return std::nullopt;
    }

    int year{};
    int month{};
    int day{};
    if (!parseDigits(text.substr(0, 4), year) ||
        !parseDigits(text.substr(5, 2), month) ||
        !parseDigits(text.substr(8, 2), day))
    {
        return std::nullopt;
    }
    return create(year, month, day);
}

int Date::year() const { return m_year; }
int Date::month() const { return m_month; }
int Date::day() const { return m_day; }

std::string Date::toString() const
{
    std::array<char, 16> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%04d-%02d-%02d", m_year, m_month, m_day);
    return buffer.data();
}
