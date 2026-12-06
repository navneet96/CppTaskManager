#include <cctype>
#include <climits>
#include <string>

#include <gtest/gtest.h>

#include "Date.h"
#include "TestData.h"

using testsupport::makeDate;

namespace
{
    // gtest test names may only contain letters, digits and '_'. The index
    // keeps names unique even if two inputs sanitise to the same text.
    std::string safeName(std::size_t index, const std::string& text)
    {
        std::string name = std::to_string(index) + "_";
        for (const char ch : text)
        {
            name += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
        }
        return name;
    }

    // ------------------------------------------------------------------
    // Date::parse - strings that must be accepted
    // ------------------------------------------------------------------
    struct ValidParseCase
    {
        std::string text;
        int year;
        int month;
        int day;
    };

    class DateParseAcceptsTest : public ::testing::TestWithParam<ValidParseCase>
    {
    };

    TEST_P(DateParseAcceptsTest, ProducesTheExpectedParts)
    {
        const ValidParseCase& expected = GetParam();

        const auto date = Date::parse(expected.text);

        ASSERT_TRUE(date.has_value()) << expected.text;
        EXPECT_EQ(date->year(), expected.year);
        EXPECT_EQ(date->month(), expected.month);
        EXPECT_EQ(date->day(), expected.day);
    }

    INSTANTIATE_TEST_SUITE_P(
        TypicalAndBoundaryDates, DateParseAcceptsTest,
        ::testing::Values(
            ValidParseCase{"2026-12-31", 2026, 12, 31},
            ValidParseCase{"2026-01-05", 2026, 1, 5},
            ValidParseCase{"1900-01-01", 1900, 1, 1},   // earliest allowed year
            ValidParseCase{"9999-12-31", 9999, 12, 31}, // latest allowed date
            ValidParseCase{"2024-02-29", 2024, 2, 29},  // leap day
            ValidParseCase{"2000-02-29", 2000, 2, 29},  // divisible by 400
            ValidParseCase{"2026-04-30", 2026, 4, 30},  // last day of a 30-day month
            ValidParseCase{"2026-02-28", 2026, 2, 28}),
        [](const auto& paramInfo) { return safeName(paramInfo.index, paramInfo.param.text); });

    // ------------------------------------------------------------------
    // Date::parse - strings that must be rejected
    // ------------------------------------------------------------------
    class DateParseRejectsTest : public ::testing::TestWithParam<std::string>
    {
    };

    TEST_P(DateParseRejectsTest, ReturnsNullopt)
    {
        EXPECT_FALSE(Date::parse(GetParam()).has_value()) << "input: '" << GetParam() << "'";
    }

    INSTANTIATE_TEST_SUITE_P(
        MalformedOrImpossible, DateParseRejectsTest,
        ::testing::Values(
            std::string{""},                  // empty
            std::string{"2026-1-1"},          // not zero padded
            std::string{"26-01-01"},          // two digit year
            std::string{"2026/01/01"},        // wrong separator
            std::string{"2026-01-0x"},        // letter instead of digit
            std::string{"+026-01-01"},        // sign character
            std::string{"-026-01-01"},
            std::string{"2026-01-011"},       // too long
            std::string{" 2026-01-01"},       // leading space
            std::string{"2026-01-01 "},       // trailing space
            std::string{"2026-01-01\n"},      // trailing newline
            std::string{"abcd-ef-gh"},
            std::string{"2026-13-01"},        // month 13
            std::string{"2026-00-10"},        // month 0
            std::string{"2026-01-00"},        // day 0
            std::string{"2026-01-32"},        // day 32
            std::string{"2026-04-31"},        // April has 30 days
            std::string{"2023-02-29"},        // not a leap year
            std::string{"1900-02-29"},        // century rule: not a leap year
            std::string{"1899-12-31"},        // below the minimum year
            std::string{"0000-01-01"},
            std::string{"10000-01-01"}),      // five digit year
        [](const auto& paramInfo) { return safeName(paramInfo.index, paramInfo.param); });

    // ------------------------------------------------------------------
    // Date::create - numeric boundaries
    // ------------------------------------------------------------------
    struct CreateCase
    {
        int year;
        int month;
        int day;
        bool valid;
    };

    class DateCreateBoundaryTest : public ::testing::TestWithParam<CreateCase>
    {
    };

    TEST_P(DateCreateBoundaryTest, AcceptsExactlyTheRealCalendarDates)
    {
        const CreateCase& c = GetParam();

        EXPECT_EQ(Date::create(c.year, c.month, c.day).has_value(), c.valid)
            << c.year << '-' << c.month << '-' << c.day;
    }

    INSTANTIATE_TEST_SUITE_P(
        Boundaries, DateCreateBoundaryTest,
        ::testing::Values(
            CreateCase{1899, 12, 31, false}, CreateCase{1900, 1, 1, true},
            CreateCase{9999, 12, 31, true},  CreateCase{10000, 1, 1, false},
            CreateCase{2026, 0, 1, false},   CreateCase{2026, 1, 1, true},
            CreateCase{2026, 12, 1, true},   CreateCase{2026, 13, 1, false},
            CreateCase{2026, 1, 0, false},   CreateCase{2026, 1, 31, true},
            CreateCase{2026, 1, 32, false},  CreateCase{2026, 4, 30, true},
            CreateCase{2026, 4, 31, false},  CreateCase{2026, 2, 28, true},
            CreateCase{2026, 2, 29, false},  CreateCase{2024, 2, 29, true},
            CreateCase{2024, 2, 30, false},  CreateCase{-1, 1, 1, false},
            CreateCase{0, 0, 0, false},      CreateCase{INT_MIN, 1, 1, false},
            CreateCase{INT_MAX, 1, 1, false}, CreateCase{2026, INT_MIN, 1, false},
            CreateCase{2026, INT_MAX, 1, false}, CreateCase{2026, 1, INT_MAX, false}),
        [](const auto& paramInfo)
        {
            return std::to_string(paramInfo.index) + (paramInfo.param.valid ? "_valid" : "_invalid");
        });

    // ------------------------------------------------------------------
    // Leap years (via February 29th)
    // ------------------------------------------------------------------
    struct LeapCase
    {
        int year;
        bool isLeap;
    };

    class DateLeapYearTest : public ::testing::TestWithParam<LeapCase>
    {
    };

    TEST_P(DateLeapYearTest, February29thExistsOnlyInLeapYears)
    {
        EXPECT_EQ(Date::create(GetParam().year, 2, 29).has_value(), GetParam().isLeap)
            << GetParam().year;
    }

    INSTANTIATE_TEST_SUITE_P(
        GregorianRules, DateLeapYearTest,
        ::testing::Values(LeapCase{1904, true}, LeapCase{1900, false}, // /100 but not /400
                          LeapCase{2000, true},                         // /400
                          LeapCase{2023, false}, LeapCase{2024, true},
                          LeapCase{2100, false}, LeapCase{2400, true}, LeapCase{9996, true}),
        [](const auto& paramInfo) { return "year_" + std::to_string(paramInfo.param.year); });

    // ------------------------------------------------------------------
    // Formatting, comparison
    // ------------------------------------------------------------------
    TEST(DateFormatTest, ToStringZeroPadsMonthAndDay)
    {
        EXPECT_EQ(makeDate(2026, 1, 5).toString(), "2026-01-05");
        EXPECT_EQ(makeDate(1900, 1, 1).toString(), "1900-01-01");
        EXPECT_EQ(makeDate(9999, 12, 31).toString(), "9999-12-31");
    }

    TEST(DateFormatTest, ToStringAndParseAreInverse)
    {
        for (const Date& date : {makeDate(1900, 1, 1), makeDate(2024, 2, 29), makeDate(9999, 12, 31)})
        {
            EXPECT_EQ(Date::parse(date.toString()), date);
        }
    }

    TEST(DateComparisonTest, OrdersChronologically)
    {
        EXPECT_LT(makeDate(2026, 1, 5), makeDate(2026, 2, 1));   // month decides
        EXPECT_LT(makeDate(2026, 12, 31), makeDate(2027, 1, 1)); // year dominates
        EXPECT_LT(makeDate(2026, 3, 3), makeDate(2026, 3, 4));   // day decides
        EXPECT_GT(makeDate(2027, 1, 1), makeDate(2026, 12, 31));
    }

    TEST(DateComparisonTest, EqualityIsByValue)
    {
        EXPECT_EQ(makeDate(2026, 3, 3), makeDate(2026, 3, 3));
        EXPECT_NE(makeDate(2026, 3, 3), makeDate(2026, 3, 4));
        EXPECT_LE(makeDate(2026, 3, 3), makeDate(2026, 3, 3));
    }
}
