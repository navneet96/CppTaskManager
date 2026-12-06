#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "Priority.h"

namespace
{
    TEST(PriorityToStringTest, NamesEachLevel)
    {
        EXPECT_EQ(toString(Priority::Low), "Low");
        EXPECT_EQ(toString(Priority::Medium), "Medium");
        EXPECT_EQ(toString(Priority::High), "High");
    }

    TEST(PriorityToStringTest, OutOfRangeValueFallsBackToMedium)
    {
        // Defensive branch: an enum can hold values nobody named.
        EXPECT_EQ(toString(static_cast<Priority>(99)), "Medium");
    }

    TEST(PriorityOrderingTest, LowIsLessThanMediumIsLessThanHigh)
    {
        EXPECT_LT(Priority::Low, Priority::Medium);
        EXPECT_LT(Priority::Medium, Priority::High);
    }

    // ------------------------------------------------------------------
    class PriorityParseAcceptsTest
        : public ::testing::TestWithParam<std::pair<std::string, Priority>>
    {
    };

    TEST_P(PriorityParseAcceptsTest, IsCaseInsensitive)
    {
        const auto& [text, expected] = GetParam();
        EXPECT_EQ(parsePriority(text), expected) << text;
    }

    INSTANTIATE_TEST_SUITE_P(
        AllSpellings, PriorityParseAcceptsTest,
        ::testing::Values(std::pair{std::string{"low"}, Priority::Low},
                          std::pair{std::string{"LOW"}, Priority::Low},
                          std::pair{std::string{"Low"}, Priority::Low},
                          std::pair{std::string{"medium"}, Priority::Medium},
                          std::pair{std::string{"MeDiUm"}, Priority::Medium},
                          std::pair{std::string{"high"}, Priority::High},
                          std::pair{std::string{"HIGH"}, Priority::High}));

    class PriorityParseRejectsTest : public ::testing::TestWithParam<std::string>
    {
    };

    TEST_P(PriorityParseRejectsTest, ReturnsNullopt)
    {
        EXPECT_FALSE(parsePriority(GetParam()).has_value()) << "'" << GetParam() << "'";
    }

    INSTANTIATE_TEST_SUITE_P(
        NotAPriority, PriorityParseRejectsTest,
        ::testing::Values(std::string{""}, std::string{" "}, std::string{"urgent"},
                          std::string{"1"}, std::string{" low"}, std::string{"low "},
                          std::string{"lowx"}, std::string{"hig"}, std::string{"mediu m"}));

    TEST(PriorityRoundTripTest, ToStringThenParseGivesTheSameValue)
    {
        for (const Priority priority : {Priority::Low, Priority::Medium, Priority::High})
        {
            EXPECT_EQ(parsePriority(toString(priority)), priority);
        }
    }
}
