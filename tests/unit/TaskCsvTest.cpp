#include <climits>
#include <sstream>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "StorageError.h"
#include "Task.h"
#include "TaskCsv.h"
#include "TestData.h"

using ::testing::HasSubstr;
using testsupport::csvFile;
using testsupport::csvHeader;
using testsupport::makeDate;
using testsupport::sampleTasks;

namespace
{
    LoadResult parse(const std::string& text)
    {
        std::istringstream in(text);
        return TaskCsv::read(in);
    }

    std::string serialize(const std::vector<Task>& tasks)
    {
        std::ostringstream out;
        TaskCsv::write(out, tasks);
        return out.str();
    }

    void expectSameTask(const Task& expected, const Task& actual)
    {
        EXPECT_EQ(actual.getId(), expected.getId());
        EXPECT_EQ(actual.getTitle(), expected.getTitle());
        EXPECT_EQ(actual.getDescription(), expected.getDescription());
        EXPECT_EQ(actual.isCompleted(), expected.isCompleted());
        EXPECT_EQ(actual.getPriority(), expected.getPriority());
        EXPECT_EQ(actual.getDueDate(), expected.getDueDate());
    }

    // ==================================================================
    // Writing
    // ==================================================================
    TEST(TaskCsvWriteTest, EmptyListWritesOnlyTheHeader)
    {
        EXPECT_EQ(serialize({}), csvHeader() + "\n");
    }

    TEST(TaskCsvWriteTest, HeaderIsTheDocumentedColumnList)
    {
        EXPECT_EQ(csvHeader(), "id,title,description,status,priority,due_date");
    }

    TEST(TaskCsvWriteTest, ProducesExactlyTheDocumentedFormat)
    {
        std::vector<Task> tasks;
        tasks.emplace_back(1, "Buy milk, eggs", "He said \"hurry\"", Priority::High,
                           makeDate(2026, 12, 31));
        tasks.emplace_back(2, "Done", "", Priority::Low);
        tasks.back().setCompleted(true);

        EXPECT_EQ(serialize(tasks),
                  csvHeader() + "\n"
                  "1,\"Buy milk, eggs\",\"He said \"\"hurry\"\"\",pending,High,2026-12-31\n"
                  "2,Done,,completed,Low,\n");
    }

    struct QuotingCase
    {
        const char* name;
        std::string description;
        std::string encoded; // how it must appear in the file
    };

    class TaskCsvQuotingTest : public ::testing::TestWithParam<QuotingCase>
    {
    };

    TEST_P(TaskCsvQuotingTest, DescriptionIsQuotedOnlyWhenNecessary)
    {
        const QuotingCase& c = GetParam();
        const std::vector<Task> tasks{Task(1, "T", c.description)};

        EXPECT_EQ(serialize(tasks), csvHeader() + "\n1,T," + c.encoded + ",pending,Medium,\n");
    }

    INSTANTIATE_TEST_SUITE_P(
        Rules, TaskCsvQuotingTest,
        ::testing::Values(
            QuotingCase{"Empty", "", ""},
            QuotingCase{"PlainText", "plain words", "plain words"},
            QuotingCase{"Comma", "a,b", "\"a,b\""},
            QuotingCase{"Quote", "say \"hi\"", "\"say \"\"hi\"\"\""},
            QuotingCase{"OnlyAQuote", "\"", "\"\"\"\""},
            QuotingCase{"Newline", "one\ntwo", "\"one\ntwo\""},
            QuotingCase{"CarriageReturn", "one\rtwo", "\"one\rtwo\""},
            QuotingCase{"LeadingSpace", " lead", "\" lead\""},
            QuotingCase{"TrailingSpace", "trail ", "\"trail \""},
            QuotingCase{"InnerSpaceOnly", "a b", "a b"}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    // ==================================================================
    // Round trip (write -> read gives back the same tasks)
    // ==================================================================
    TEST(TaskCsvRoundTripTest, SampleTasksSurvive)
    {
        const std::vector<Task> original = sampleTasks();

        const LoadResult loaded = parse(serialize(original));

        EXPECT_THAT(loaded.warnings, ::testing::IsEmpty());
        ASSERT_EQ(loaded.tasks.size(), original.size());
        for (std::size_t i = 0; i < original.size(); ++i)
        {
            SCOPED_TRACE("task index " + std::to_string(i));
            expectSameTask(original[i], loaded.tasks[i]);
        }
    }

    class TaskCsvTrickyTextTest : public ::testing::TestWithParam<std::string>
    {
    };

    TEST_P(TaskCsvTrickyTextTest, DescriptionRoundTripsByteForByte)
    {
        const std::vector<Task> original{Task(1, "T", GetParam())};

        const LoadResult loaded = parse(serialize(original));

        ASSERT_EQ(loaded.tasks.size(), 1u);
        EXPECT_EQ(loaded.tasks[0].getDescription(), GetParam());
        EXPECT_TRUE(loaded.warnings.empty());
    }

    INSTANTIATE_TEST_SUITE_P(
        AwkwardStrings, TaskCsvTrickyTextTest,
        ::testing::Values(std::string{""}, std::string{"plain"}, std::string{"a,b,c"},
                          std::string{"\"quoted\""}, std::string{"\""}, std::string{"\"\""},
                          std::string{",,,"}, std::string{"line1\nline2"},
                          std::string{"crlf\r\nline"}, std::string{"\n"}, std::string{"\r\n"},
                          std::string{" leading"}, std::string{"trailing "},
                          std::string{"  "}, std::string{"tab\tinside"},
                          std::string{"caf\xC3\xA9 \xE2\x9C\x93"},
                          std::string{"comma, quote\" and\nnewline"},
                          std::string{"1,2,3,pending,High,2026-01-01"}),
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    // Titles are single-line and trimmed, so they get their own list of
    // strings that are valid titles.
    class TaskCsvTrickyTitleTest : public ::testing::TestWithParam<std::string>
    {
    };

    TEST_P(TaskCsvTrickyTitleTest, TitleRoundTripsByteForByte)
    {
        const std::vector<Task> original{Task(1, GetParam(), "")};

        const LoadResult loaded = parse(serialize(original));

        ASSERT_EQ(loaded.tasks.size(), 1u);
        EXPECT_EQ(loaded.tasks[0].getTitle(), GetParam());
        EXPECT_TRUE(loaded.warnings.empty());
    }

    INSTANTIATE_TEST_SUITE_P(
        AwkwardTitles, TaskCsvTrickyTitleTest,
        ::testing::Values(std::string{"plain"}, std::string{"a,b,c"}, std::string{"\"quoted\""},
                          std::string{"\""}, std::string{"\"\""}, std::string{",,,"},
                          std::string{"inner  spaces"}, std::string{"caf\xC3\xA9 \xE2\x9C\x93"},
                          std::string{"comma, quote\" and more"},
                          std::string{"1,2,3,pending,High,2026-01-01"}),
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    TEST(TaskCsvRoundTripTest, ThousandTasksSurvive)
    {
        std::vector<Task> original;
        for (int id = 1; id <= 1000; ++id)
        {
            original.emplace_back(id, "Task " + std::to_string(id), "d, " + std::to_string(id),
                                  static_cast<Priority>(id % 3));
        }

        const LoadResult loaded = parse(serialize(original));

        EXPECT_TRUE(loaded.warnings.empty());
        ASSERT_EQ(loaded.tasks.size(), 1000u);
        expectSameTask(original.front(), loaded.tasks.front());
        expectSameTask(original.back(), loaded.tasks.back());
    }

    // ==================================================================
    // Reading: empty and tolerated formats
    // ==================================================================
    TEST(TaskCsvReadTest, EmptyInputYieldsNothingAndNoError)
    {
        const LoadResult result = parse("");

        EXPECT_TRUE(result.tasks.empty());
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvReadTest, OnlyBlankLinesBehaveLikeAnEmptyFile)
    {
        const LoadResult result = parse("\n\n\r\n\n");

        EXPECT_TRUE(result.tasks.empty());
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvReadTest, HeaderOnlyYieldsNothingAndNoWarning)
    {
        const LoadResult result = parse(csvHeader() + "\n");

        EXPECT_TRUE(result.tasks.empty());
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvReadTest, ToleratesCrlfLineEndings)
    {
        const LoadResult result = parse(csvHeader() + "\r\n1,Windows,,pending,Low,\r\n");

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getTitle(), "Windows");
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvReadTest, ToleratesAUtf8ByteOrderMark)
    {
        const LoadResult result = parse("\xEF\xBB\xBF" + csvHeader() + "\n1,Bom,,pending,Low,\n");

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvReadTest, LastRecordNeedsNoTrailingNewline)
    {
        const LoadResult result = parse(csvHeader() + "\n1,Last,,pending,Low,");

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getTitle(), "Last");
    }

    TEST(TaskCsvReadTest, BlankLinesBetweenRecordsAreSkipped)
    {
        const LoadResult result =
            parse(csvHeader() + "\n\n1,A,,pending,Low,\n\n\n2,B,,pending,Low,\n\n");

        EXPECT_EQ(result.tasks.size(), 2u);
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvReadTest, QuotedFieldsMayContainCommasQuotesAndLineBreaks)
    {
        const LoadResult result = parse(
            csvHeader() + "\n1,\"A, B\",\"say \"\"hi\"\"\nsecond line\",pending,High,2026-05-06\n");

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getTitle(), "A, B");
        EXPECT_EQ(result.tasks[0].getDescription(), "say \"hi\"\nsecond line");
        EXPECT_EQ(result.tasks[0].getPriority(), Priority::High);
        EXPECT_EQ(result.tasks[0].getDueDate(), makeDate(2026, 5, 6));
    }

    TEST(TaskCsvReadTest, StatusAndPriorityAreCaseInsensitive)
    {
        const LoadResult result = parse(csvFile({"1,A,,COMPLETED,HIGH,", "2,B,,Pending,low,"}));

        ASSERT_EQ(result.tasks.size(), 2u);
        EXPECT_TRUE(result.tasks[0].isCompleted());
        EXPECT_EQ(result.tasks[0].getPriority(), Priority::High);
        EXPECT_FALSE(result.tasks[1].isCompleted());
        EXPECT_EQ(result.tasks[1].getPriority(), Priority::Low);
    }

    TEST(TaskCsvReadTest, AStrayQuoteInsideAnUnquotedFieldIsKeptLiterally)
    {
        const LoadResult result = parse(csvFile({"1,Say \"hi\",,pending,Low,"}));

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getTitle(), "Say \"hi\"");
    }

    TEST(TaskCsvReadTest, ExplicitlyEmptyQuotedFieldsAreAccepted)
    {
        const LoadResult result = parse(csvFile({"1,T,\"\",pending,Low,\"\""}));

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getDescription(), "");
        EXPECT_FALSE(result.tasks[0].getDueDate().has_value());
    }

    // ==================================================================
    // Reading: a bad header means "this is not a task file"
    // ==================================================================
    struct BadHeaderCase
    {
        const char* name;
        std::string content;
    };

    class TaskCsvBadHeaderTest : public ::testing::TestWithParam<BadHeaderCase>
    {
    };

    TEST_P(TaskCsvBadHeaderTest, ThrowsStorageError)
    {
        EXPECT_THROW(parse(GetParam().content), StorageError);
    }

    INSTANTIATE_TEST_SUITE_P(
        NotATaskFile, TaskCsvBadHeaderTest,
        ::testing::Values(
            BadHeaderCase{"PlainText", "this is not a task file\nnope\n"},
            BadHeaderCase{"BinaryJunk", std::string("\x01\x02\xFF\xFE binary junk", 16)},
            BadHeaderCase{"TooFewColumns", "id,title\n1,x\n"},
            BadHeaderCase{"TooManyColumns", csvHeader() + ",extra\n"},
            BadHeaderCase{"WrongColumnOrder", "title,id,description,status,priority,due_date\n"},
            BadHeaderCase{"WrongCase", "ID,TITLE,description,status,priority,due_date\n"},
            BadHeaderCase{"TaskRowInsteadOfHeader", "1,Task,,pending,Low,\n"},
            BadHeaderCase{"UnterminatedQuoteInHeader", "\"id,title,description,status,priority,due_date\n"},
            BadHeaderCase{"JunkAfterQuoteInHeader", "\"id\"x,title,description,status,priority,due_date\n"},
            BadHeaderCase{"WhitespaceLine", "\n\n  \n"},
            BadHeaderCase{"LoneFirstByteOfABom", "\xEF"},
            BadHeaderCase{"PartialBom", "\xEF\xBB"},
            BadHeaderCase{"FakeBom", "\xEF\xAA\xBB" + csvHeader() + "\n"},
            BadHeaderCase{"OnlyABomThenGarbage", "\xEF\xBB\xBF" "garbage\n"}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    // ==================================================================
    // Reading: a bad record is skipped, the good ones survive
    // ==================================================================
    struct BadRecordCase
    {
        const char* name;
        std::string record;
        std::string warningContains;
    };

    class TaskCsvBadRecordTest : public ::testing::TestWithParam<BadRecordCase>
    {
    };

    TEST_P(TaskCsvBadRecordTest, IsSkippedWithAWarningAndNeighboursSurvive)
    {
        const BadRecordCase& c = GetParam();
        const std::string text = csvFile({"500,Before,,pending,Low,", c.record, "900,After,,pending,Low,"});

        const LoadResult result = parse(text);

        EXPECT_EQ(testsupport::idsOf(result.tasks), (std::vector<int>{500, 900}));
        ASSERT_EQ(result.warnings.size(), 1u);
        EXPECT_THAT(result.warnings[0], HasSubstr(c.warningContains));
    }

    INSTANTIATE_TEST_SUITE_P(
        Damage, TaskCsvBadRecordTest,
        ::testing::Values(
            // --- id ---
            BadRecordCase{"IdNotANumber", "abc,Bad id,,pending,High,", "invalid id"},
            BadRecordCase{"IdEmpty", ",No id,,pending,High,", "invalid id"},
            BadRecordCase{"IdZero", "0,Zero,,pending,Low,", "invalid id"},
            BadRecordCase{"IdNegative", "-4,Negative,,pending,Low,", "invalid id"},
            BadRecordCase{"IdOverflowsInt", "2147483648,Overflow,,pending,Low,", "invalid id"},
            BadRecordCase{"IdHasTrailingJunk", "1x,Junk,,pending,Low,", "invalid id"},
            BadRecordCase{"IdHasLeadingSpace", " 1,Space,,pending,Low,", "invalid id"},
            BadRecordCase{"IdIsADecimal", "1.5,Decimal,,pending,Low,", "invalid id"},
            // --- field count ---
            BadRecordCase{"TooFewFields", "2,Too,few", "expected 6 fields but found 3"},
            BadRecordCase{"TooManyFields", "2,Too,many,pending,Low,,extra", "expected 6 fields but found 7"},
            BadRecordCase{"OnlyOneField", "lonely", "expected 6 fields but found 1"},
            // --- title / description rules enforced by Task ---
            BadRecordCase{"BlankTitle", "3,,blank title,pending,Low,", "Title cannot be empty"},
            BadRecordCase{"SpacesTitle", "3,   ,blank title,pending,Low,", "Title cannot be empty"},
            BadRecordCase{"TitleTooLong", "3," + std::string(Task::kMaxTitleLength + 1, 'x') + ",,pending,Low,",
                          "Title is too long"},
            BadRecordCase{"TitleWithControlCharacter", "3,bell\a,,pending,Low,", "single line"},
            BadRecordCase{"DescriptionTooLong",
                          "3,T," + std::string(Task::kMaxDescriptionLength + 1, 'x') + ",pending,Low,",
                          "Description is too long"},
            // --- status / priority / date ---
            BadRecordCase{"StatusUnknown", "4,Bad status,,maybe,Low,", "invalid status"},
            BadRecordCase{"StatusEmpty", "4,Bad status,,,Low,", "invalid status"},
            BadRecordCase{"PriorityUnknown", "5,Bad prio,,pending,Urgent,", "invalid priority"},
            BadRecordCase{"PriorityEmpty", "5,Bad prio,,pending,,", "invalid priority"},
            BadRecordCase{"DateImpossible", "6,Bad date,,pending,Low,2026-02-30", "invalid due date"},
            BadRecordCase{"DateNotPadded", "6,Bad date,,pending,Low,2026-1-5", "invalid due date"},
            BadRecordCase{"DateGarbage", "6,Bad date,,pending,Low,tomorrow", "invalid due date"},
            // --- quoting ---
            BadRecordCase{"TextAfterClosingQuote", "8,\"Quoted\"junk,,pending,Low,", "malformed quoting"}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    TEST(TaskCsvReadTest, WarningsNumberRecordsLikeSpreadsheetRowsWithTheHeaderAsRowOne)
    {
        const LoadResult result = parse(csvFile({"1,Good,,pending,Low,", "oops"}));

        ASSERT_EQ(result.warnings.size(), 1u);
        EXPECT_THAT(result.warnings[0], HasSubstr("Record 3"));
    }

    TEST(TaskCsvReadTest, EveryKindOfDamageInOneFileIsReportedIndividually)
    {
        const LoadResult result = parse(csvFile({
            "1,Good,,pending,High,2026-01-01", "abc,Bad id,,pending,High,", "2,Too,few",
            "3,,blank title,pending,Low,", "4,Bad status,,maybe,Low,", "5,Bad prio,,pending,Urgent,",
            "6,Bad date,,pending,Low,2026-02-30", "1,Duplicate id,,pending,Low,",
            "-4,Negative,,pending,Low,", "8,\"Quoted\"junk,,pending,Low,", "9,Fine,,completed,Medium,"}));

        EXPECT_EQ(testsupport::idsOf(result.tasks), (std::vector<int>{1, 9}));
        EXPECT_EQ(result.warnings.size(), 9u);
        EXPECT_TRUE(result.tasks[1].isCompleted());
    }

    // ==================================================================
    // Duplicate task IDs
    // ==================================================================
    TEST(TaskCsvDuplicateIdTest, SecondRecordWithTheSameIdIsSkippedAndTheFirstWins)
    {
        const LoadResult result = parse(csvFile({"1,First,,pending,Low,", "1,Second,,completed,High,"}));

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getTitle(), "First");
        ASSERT_EQ(result.warnings.size(), 1u);
        EXPECT_THAT(result.warnings[0], HasSubstr("duplicate id 1"));
    }

    TEST(TaskCsvDuplicateIdTest, EveryRepeatIsReported)
    {
        const LoadResult result =
            parse(csvFile({"7,A,,pending,Low,", "7,B,,pending,Low,", "7,C,,pending,Low,", "8,D,,pending,Low,"}));

        EXPECT_EQ(testsupport::idsOf(result.tasks), (std::vector<int>{7, 8}));
        EXPECT_EQ(result.warnings.size(), 2u);
    }

    TEST(TaskCsvDuplicateIdTest, SameContentWithDifferentIdsIsNotADuplicate)
    {
        const LoadResult result = parse(csvFile({"1,Same,,pending,Low,", "2,Same,,pending,Low,"}));

        EXPECT_EQ(result.tasks.size(), 2u);
        EXPECT_TRUE(result.warnings.empty());
    }

    // ==================================================================
    // Boundary ids and lengths that must still be accepted
    // ==================================================================
    TEST(TaskCsvBoundaryTest, SmallestAndLargestIdsAreAccepted)
    {
        const LoadResult result =
            parse(csvFile({"1,Smallest,,pending,Low,", "2147483647,Largest,,pending,Low,"}));

        EXPECT_EQ(testsupport::idsOf(result.tasks), (std::vector<int>{1, INT_MAX}));
        EXPECT_TRUE(result.warnings.empty());
    }

    TEST(TaskCsvBoundaryTest, MaximumTitleAndDescriptionLengthsAreAccepted)
    {
        const std::string record = "1," + std::string(Task::kMaxTitleLength, 't') + "," +
                                   std::string(Task::kMaxDescriptionLength, 'd') + ",pending,Low,";

        const LoadResult result = parse(csvFile({record}));

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_TRUE(result.warnings.empty());
    }

    // ==================================================================
    // Truncated files
    // ==================================================================
    TEST(TaskCsvTruncationTest, UnterminatedQuoteKeepsEarlierRecordsAndIgnoresTheRest)
    {
        const LoadResult result = parse(csvHeader() + "\n"
                                        "1,Good,,pending,High,\n"
                                        "2,\"never closed,,pending,Low,\n"
                                        "3,Lost,,pending,Low,\n");

        EXPECT_EQ(testsupport::idsOf(result.tasks), (std::vector<int>{1}));
        ASSERT_EQ(result.warnings.size(), 1u);
        EXPECT_THAT(result.warnings[0], HasSubstr("unterminated"));
    }

    TEST(TaskCsvTruncationTest, FileCutOffInTheMiddleOfARecordWarnsOnlyForThatRecord)
    {
        const LoadResult result = parse(csvFile({"1,Good,,pending,High,"}) + "2,Cut o");

        EXPECT_EQ(testsupport::idsOf(result.tasks), (std::vector<int>{1}));
        EXPECT_EQ(result.warnings.size(), 1u);
    }
}
