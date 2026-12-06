#include <stdexcept>
#include <string>

#include <gtest/gtest.h>

#include "Task.h"
#include "TestData.h"

using testsupport::makeDate;

namespace
{
    const std::string kLongDescription(Task::kMaxDescriptionLength, 'd');

    // Fixture: every test starts from the same known, valid task.
    class TaskTest : public ::testing::Test
    {
    protected:
        Task task{7, "Write tests", "Cover the Task class", Priority::High, makeDate(2026, 6, 1)};
    };

    // ------------------------------------------------------------------
    // Construction
    // ------------------------------------------------------------------
    TEST_F(TaskTest, ConstructorStoresEveryField)
    {
        EXPECT_EQ(task.getId(), 7);
        EXPECT_EQ(task.getTitle(), "Write tests");
        EXPECT_EQ(task.getDescription(), "Cover the Task class");
        EXPECT_EQ(task.getPriority(), Priority::High);
        EXPECT_EQ(task.getDueDate(), makeDate(2026, 6, 1));
    }

    TEST_F(TaskTest, NewTaskIsNotCompleted)
    {
        EXPECT_FALSE(task.isCompleted());
    }

    TEST(TaskDefaultsTest, PriorityDefaultsToMediumAndDueDateToNone)
    {
        const Task task(1, "Only a title", "");

        EXPECT_EQ(task.getPriority(), Priority::Medium);
        EXPECT_FALSE(task.getDueDate().has_value());
    }

    TEST(TaskCopyTest, CopiesAreIndependent)
    {
        Task original(1, "Original", "desc");
        Task copy = original;

        copy.setTitle("Changed");
        copy.markCompleted();

        EXPECT_EQ(original.getTitle(), "Original");
        EXPECT_FALSE(original.isCompleted());
    }

    // ------------------------------------------------------------------
    // Title rules (parameterized: one table, many boundary cases)
    // ------------------------------------------------------------------
    struct TitleCase
    {
        const char* name;
        std::string title;
        bool valid;
        std::string stored; // what getTitle() should return when valid
    };

    class TaskTitleTest : public ::testing::TestWithParam<TitleCase>
    {
    };

    TEST_P(TaskTitleTest, ConstructorAppliesTheTitleRules)
    {
        const TitleCase& c = GetParam();

        if (c.valid)
        {
            const Task created(1, c.title, "");
            EXPECT_EQ(created.getTitle(), c.stored);
        }
        else
        {
            EXPECT_THROW(Task(1, c.title, ""), std::invalid_argument);
        }
    }

    TEST_P(TaskTitleTest, SetterAppliesTheSameRulesAndKeepsOldValueOnFailure)
    {
        const TitleCase& c = GetParam();
        Task task(1, "Original", "");

        if (c.valid)
        {
            task.setTitle(c.title);
            EXPECT_EQ(task.getTitle(), c.stored);
        }
        else
        {
            EXPECT_THROW(task.setTitle(c.title), std::invalid_argument);
            EXPECT_EQ(task.getTitle(), "Original"); // untouched by the failed call
        }
    }

    INSTANTIATE_TEST_SUITE_P(
        Boundaries, TaskTitleTest,
        ::testing::Values(
            TitleCase{"EmptyIsRejected", "", false, ""},
            TitleCase{"OnlySpacesIsRejected", "     ", false, ""},
            TitleCase{"OnlyWhitespaceCharsIsRejected", " \t\r\n ", false, ""},
            TitleCase{"OneCharacterIsAccepted", "x", true, "x"},
            TitleCase{"ExactlyMaxLengthIsAccepted", std::string(Task::kMaxTitleLength, 'x'), true,
                      std::string(Task::kMaxTitleLength, 'x')},
            TitleCase{"OneOverMaxLengthIsRejected", std::string(Task::kMaxTitleLength + 1, 'x'),
                      false, ""},
            TitleCase{"PaddingDoesNotCountTowardsTheLimit",
                      "  " + std::string(Task::kMaxTitleLength, 'x') + "  ", true,
                      std::string(Task::kMaxTitleLength, 'x')},
            TitleCase{"SurroundingWhitespaceIsTrimmed", "  Learn C++  ", true, "Learn C++"},
            TitleCase{"InnerSpacesAreKept", "two  words", true, "two  words"},
            TitleCase{"NewlineIsRejected", "two\nlines", false, ""},
            TitleCase{"CarriageReturnInsideIsRejected", "a\rb", false, ""},
            TitleCase{"TabInsideIsRejected", "a\tb", false, ""},
            TitleCase{"BellCharacterIsRejected", "ring\a", false, ""},
            TitleCase{"DeleteCharacterIsRejected", std::string("a\x7F" "b"), false, ""},
            TitleCase{"EmbeddedNulIsRejected", std::string("a\0b", 3), false, ""},
            TitleCase{"Utf8TextIsAccepted", "Caf\xC3\xA9 \xE2\x9C\x93", true,
                      "Caf\xC3\xA9 \xE2\x9C\x93"},
            TitleCase{"PunctuationIsAccepted", "Buy: milk, eggs & \"bread\"", true,
                      "Buy: milk, eggs & \"bread\""}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    TEST(TaskTitleLimitTest, LengthIsMeasuredInBytesNotCharacters)
    {
        // Documented current behaviour: "e-acute" is 2 bytes in UTF-8, so 51 of
        // them (102 bytes) exceed the 100 limit although there are only 51 characters.
        std::string fiftyChars;
        for (int i = 0; i < 50; ++i) fiftyChars += "\xC3\xA9";
        EXPECT_NO_THROW(Task(1, fiftyChars, ""));
        EXPECT_THROW(Task(1, fiftyChars + "\xC3\xA9", ""), std::invalid_argument);
    }

    // ------------------------------------------------------------------
    // Description rules
    // ------------------------------------------------------------------
    struct DescriptionCase
    {
        const char* name;
        std::string description;
        bool valid;
    };

    class TaskDescriptionTest : public ::testing::TestWithParam<DescriptionCase>
    {
    };

    TEST_P(TaskDescriptionTest, ConstructorAppliesTheDescriptionRules)
    {
        const DescriptionCase& c = GetParam();

        if (c.valid)
        {
            const Task created(1, "Title", c.description);
            EXPECT_EQ(created.getDescription(), c.description); // stored verbatim, not trimmed
        }
        else
        {
            EXPECT_THROW(Task(1, "Title", c.description), std::invalid_argument);
        }
    }

    TEST_P(TaskDescriptionTest, SetterAppliesTheSameRulesAndKeepsOldValueOnFailure)
    {
        const DescriptionCase& c = GetParam();
        Task task(1, "Title", "before");

        if (c.valid)
        {
            task.setDescription(c.description);
            EXPECT_EQ(task.getDescription(), c.description);
        }
        else
        {
            EXPECT_THROW(task.setDescription(c.description), std::invalid_argument);
            EXPECT_EQ(task.getDescription(), "before");
        }
    }

    INSTANTIATE_TEST_SUITE_P(
        Boundaries, TaskDescriptionTest,
        ::testing::Values(
            DescriptionCase{"EmptyIsAccepted", "", true},
            DescriptionCase{"ExactlyMaxLengthIsAccepted", kLongDescription, true},
            DescriptionCase{"OneOverMaxLengthIsRejected",
                            std::string(Task::kMaxDescriptionLength + 1, 'd'), false},
            DescriptionCase{"WhitespaceIsKeptVerbatim", "  padded  ", true},
            DescriptionCase{"NewlinesAndTabsAreAllowed", "line1\nline2\r\nline3\tTabbed", true},
            DescriptionCase{"BellCharacterIsRejected", "ding\a", false},
            DescriptionCase{"UnitSeparatorIsRejected", std::string("x\x1F" "y"), false},
            DescriptionCase{"EmbeddedNulIsRejected", std::string("x\0y", 3), false},
            DescriptionCase{"CommasAndQuotesAreAllowed", "a, \"b\", c", true}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    // ------------------------------------------------------------------
    // Mutators
    // ------------------------------------------------------------------
    TEST_F(TaskTest, SetPriorityChangesOnlyThePriority)
    {
        task.setPriority(Priority::Low);

        EXPECT_EQ(task.getPriority(), Priority::Low);
        EXPECT_EQ(task.getTitle(), "Write tests");
    }

    TEST_F(TaskTest, SetDueDateReplacesAndClears)
    {
        task.setDueDate(makeDate(2030, 1, 1));
        EXPECT_EQ(task.getDueDate(), makeDate(2030, 1, 1));

        task.setDueDate(std::nullopt);
        EXPECT_FALSE(task.getDueDate().has_value());
    }

    TEST_F(TaskTest, MarkCompletedSetsTheFlagAndIsIdempotent)
    {
        task.markCompleted();
        EXPECT_TRUE(task.isCompleted());

        task.markCompleted();
        EXPECT_TRUE(task.isCompleted());
    }

    TEST_F(TaskTest, SetCompletedCanRestoreBothStates)
    {
        task.setCompleted(true);
        EXPECT_TRUE(task.isCompleted());

        task.setCompleted(false);
        EXPECT_FALSE(task.isCompleted());
    }

    TEST_F(TaskTest, FailedSetTitleDoesNotDisturbOtherFields)
    {
        EXPECT_THROW(task.setTitle("   "), std::invalid_argument);

        EXPECT_EQ(task.getTitle(), "Write tests");
        EXPECT_EQ(task.getDescription(), "Cover the Task class");
        EXPECT_EQ(task.getPriority(), Priority::High);
    }
}
