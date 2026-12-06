#ifndef DATE_H
#define DATE_H

#include <compare>
#include <optional>
#include <string>
#include <string_view>

// Immutable calendar date (no time of day). Always valid once constructed:
// the only ways to obtain one are the validating factory functions below.
class Date
{
private:
    int m_year;
    int m_month;
    int m_day;

    Date(int year, int month, int day);

public:
    // Returns nullopt unless the values form a real calendar date
    // (leap years included, year limited to 1900..9999).
    static std::optional<Date> create(int year, int month, int day);

    // Parses strictly "YYYY-MM-DD". Returns nullopt on any deviation.
    static std::optional<Date> parse(std::string_view text);

    int year() const;
    int month() const;
    int day() const;

    // "YYYY-MM-DD"
    std::string toString() const;

    // Chronological ordering; also gives ==, !=, <, ... for free.
    auto operator<=>(const Date&) const = default;
};

#endif // DATE_H
