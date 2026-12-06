// Integration tests for the console front end. A real ConsoleUI and a real
// TaskManager are driven by *scripted keyboard input* (std::cin is replaced by
// a string) and everything printed is captured (std::cout likewise). Only the
// repository is faked, except in export/import tests which use real files.
#include <climits>
#include <filesystem>
#include <initializer_list>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "ConsoleUI.h"
#include "Repositories.h"
#include "ScopedStdio.h"
#include "TaskCsv.h"
#include "TaskManager.h"
#include "TempDir.h"
#include "TestData.h"

namespace fs = std::filesystem;
using ::testing::HasSubstr;
using ::testing::Not;
using testsupport::makeDate;
using testsupport::readFile;
using testsupport::writeFile;

namespace
{
    using Ids = std::vector<int>;

    class ConsoleUiTest : public testsupport::TempDirTest
    {
    protected:
        testsupport::InMemoryRepository repository;
        TaskManager manager{repository};

        // Types each line followed by Enter, then "0" (Exit), and returns the
        // complete screen output.
        std::string run(std::initializer_list<std::string> lines)
        {
            std::string input;
            for (const std::string& line : lines)
            {
                input += line + "\n";
            }
            return runRaw(input + "0\n");
        }

        // Exact keyboard input, no automatic exit: used to simulate Ctrl+Z.
        std::string runRaw(const std::string& input)
        {
            testsupport::ScopedStdio io(input);
            ConsoleUI ui(manager);
            ui.run();
            return io.output();
        }

        //  id  title         description  priority  due         done
        //  1   Write report  quarterly    Medium    2026-03-10  no
        //  2   Buy milk      (none)       Low       2026-01-05  yes
        //  3   Fix bug       crash        High      (none)      no
        void seedThreeTasks()
        {
            manager.addTask("Write report", "quarterly", Priority::Medium, makeDate(2026, 3, 10));
            manager.addTask("Buy milk", "", Priority::Low, makeDate(2026, 1, 5));
            manager.addTask("Fix bug", "crash", Priority::High);
            manager.completeTask(2);
        }

        std::string quoted(const fs::path& path) const { return "\"" + path.string() + "\""; }
    };

    // Ids of the tasks printed in the output, in order of appearance.
    // Task lines look like "[12] [ ] [High] Title"; the regex needs digits right
    // after '[', which no prompt or menu text has.
    Ids listedIds(const std::string& output)
    {
        static const std::regex taskLine(R"(\[(\d+)\] \[)");
        Ids ids;
        for (std::sregex_iterator it(output.begin(), output.end(), taskLine), end; it != end; ++it)
        {
            ids.push_back(std::stoi((*it)[1]));
        }
        return ids;
    }

    // ==================================================================
    // Menu and input handling
    // ==================================================================
    TEST_F(ConsoleUiTest, ShowsTheMenuAndSaysGoodbyeOnExit)
    {
        const std::string output = run({});

        EXPECT_THAT(output, HasSubstr("C++ TASK MANAGER"));
        EXPECT_THAT(output, HasSubstr("Goodbye!"));
    }

    TEST_F(ConsoleUiTest, MenuOffersEveryFeature)
    {
        const std::string output = run({});

        for (const char* entry : {"1. Add Task", "2. View All Tasks", "3. Update Task", "4. Delete Task",
                                  "5. Mark Task Completed", "6. Search Task", "7. Filter Tasks",
                                  "8. Sort Tasks", "9. Export Tasks to CSV", "10. Import Tasks from CSV",
                                  "0. Exit"})
        {
            EXPECT_THAT(output, HasSubstr(entry));
        }
    }

    TEST_F(ConsoleUiTest, SpacesAroundTheMenuChoiceAreIgnored)
    {
        EXPECT_THAT(runRaw("   0   \n"), HasSubstr("Goodbye!"));
    }

    TEST_F(ConsoleUiTest, EndOfInputExitsGracefullyInsteadOfLoopingForever)
    {
        EXPECT_THAT(runRaw(""), HasSubstr("Input closed. Exiting."));
    }

    TEST_F(ConsoleUiTest, EndOfInputInTheMiddleOfAddingTaskAddsNothing)
    {
        const std::string output = runRaw("1\nHalf typed title\n");

        EXPECT_THAT(output, HasSubstr("Input closed. Exiting."));
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    class ConsoleUiBadMenuChoiceTest : public ConsoleUiTest,
                                       public ::testing::WithParamInterface<std::pair<std::string, std::string>>
    {
    };

    TEST_P(ConsoleUiBadMenuChoiceTest, IsRejectedWithAMessageAndTheMenuReturns)
    {
        const std::string output = run({GetParam().first});

        EXPECT_THAT(output, HasSubstr(GetParam().second));
        EXPECT_THAT(output, HasSubstr("Goodbye!"));
    }

    INSTANTIATE_TEST_SUITE_P(
        InvalidChoices, ConsoleUiBadMenuChoiceTest,
        ::testing::Values(std::pair<std::string, std::string>{"abc", "Invalid number"},
                          std::pair<std::string, std::string>{"", "Invalid number"},
                          std::pair<std::string, std::string>{"1.5", "Invalid number"},
                          std::pair<std::string, std::string>{"1 2", "Invalid number"},
                          std::pair<std::string, std::string>{"99999999999", "Invalid number"},
                          std::pair<std::string, std::string>{"-1", "between 0 and 10"},
                          std::pair<std::string, std::string>{"11", "between 0 and 10"},
                          std::pair<std::string, std::string>{"100", "between 0 and 10"}),
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    // ==================================================================
    // Add
    // ==================================================================
    TEST_F(ConsoleUiTest, AddCreatesATaskFromTheTypedFields)
    {
        const std::string output = run({"1", "Buy milk", "2 litres", "high", "2030-01-02"});

        EXPECT_THAT(output, HasSubstr("Task added successfully! (ID: 1)"));
        const auto task = manager.getTask(1);
        ASSERT_TRUE(task.has_value());
        EXPECT_EQ(task->getTitle(), "Buy milk");
        EXPECT_EQ(task->getDescription(), "2 litres");
        EXPECT_EQ(task->getPriority(), Priority::High);
        EXPECT_EQ(task->getDueDate(), makeDate(2030, 1, 2));
    }

    TEST_F(ConsoleUiTest, BlankPriorityAndDueDateMeanMediumAndNone)
    {
        run({"1", "Title", "", "", ""});

        EXPECT_EQ(manager.getTask(1)->getPriority(), Priority::Medium);
        EXPECT_FALSE(manager.getTask(1)->getDueDate().has_value());
    }

    class ConsoleUiPriorityInputTest : public ConsoleUiTest,
                                       public ::testing::WithParamInterface<std::pair<std::string, Priority>>
    {
    };

    TEST_P(ConsoleUiPriorityInputTest, EveryAcceptedSpellingSelectsTheRightPriority)
    {
        run({"1", "Title", "", GetParam().first, ""});

        EXPECT_EQ(manager.getTask(1)->getPriority(), GetParam().second);
    }

    INSTANTIATE_TEST_SUITE_P(
        Spellings, ConsoleUiPriorityInputTest,
        ::testing::Values(std::pair{std::string{"1"}, Priority::Low}, std::pair{std::string{"l"}, Priority::Low},
                          std::pair{std::string{"low"}, Priority::Low}, std::pair{std::string{"LOW"}, Priority::Low},
                          std::pair{std::string{"2"}, Priority::Medium}, std::pair{std::string{"m"}, Priority::Medium},
                          std::pair{std::string{"Medium"}, Priority::Medium},
                          std::pair{std::string{"3"}, Priority::High}, std::pair{std::string{"h"}, Priority::High},
                          std::pair{std::string{" high "}, Priority::High}),
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    TEST_F(ConsoleUiTest, InvalidPriorityIsAskedAgain)
    {
        const std::string output = run({"1", "Title", "", "banana", "4", "high", ""});

        EXPECT_THAT(output, HasSubstr("Invalid priority"));
        EXPECT_EQ(manager.getTask(1)->getPriority(), Priority::High);
    }

    TEST_F(ConsoleUiTest, InvalidDueDateIsAskedAgain)
    {
        const std::string output = run({"1", "Title", "", "", "2026-02-30", "31/12/2026", "2026-02-28"});

        EXPECT_THAT(output, HasSubstr("Invalid date"));
        EXPECT_EQ(manager.getTask(1)->getDueDate(), makeDate(2026, 2, 28));
    }

    TEST_F(ConsoleUiTest, BlankTitleShowsAnErrorAndAddsNothing)
    {
        const std::string output = run({"1", "   ", "desc", "", ""});

        EXPECT_THAT(output, HasSubstr("Error: Title cannot be empty or blank"));
        EXPECT_THAT(output, Not(HasSubstr("Task added")));
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    TEST_F(ConsoleUiTest, TooLongTitleShowsAnError)
    {
        const std::string output = run({"1", std::string(Task::kMaxTitleLength + 1, 'x'), "", "", ""});

        EXPECT_THAT(output, HasSubstr("Title is too long"));
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    TEST_F(ConsoleUiTest, AStorageFailureIsReportedAndNothingChanges)
    {
        repository.failSaves = true;

        const std::string output = run({"1", "Title", "", "", ""});

        EXPECT_THAT(output, HasSubstr("Storage error: disk full"));
        EXPECT_THAT(output, HasSubstr("Nothing was changed."));
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    // ==================================================================
    // View
    // ==================================================================
    TEST_F(ConsoleUiTest, ViewOnAnEmptyListSaysSo)
    {
        EXPECT_THAT(run({"2"}), HasSubstr("No tasks found."));
    }

    TEST_F(ConsoleUiTest, ViewListsEveryTaskWithItsDetails)
    {
        seedThreeTasks();

        const std::string output = run({"2"});

        EXPECT_THAT(output, HasSubstr("[1] [ ] [Medium] Write report (due 2026-03-10) - quarterly"));
        EXPECT_THAT(output, HasSubstr("[2] [x] [Low] Buy milk (due 2026-01-05)"));
        EXPECT_THAT(output, HasSubstr("[3] [ ] [High] Fix bug - crash"));
        EXPECT_EQ(listedIds(output), (Ids{1, 2, 3}));
    }

    // ==================================================================
    // Update
    // ==================================================================
    TEST_F(ConsoleUiTest, UpdateChangesEveryTypedField)
    {
        seedThreeTasks();

        const std::string output = run({"3", "1", "New title", "New desc", "low", "2031-05-05"});

        EXPECT_THAT(output, HasSubstr("Current: [1] [ ] [Medium] Write report"));
        EXPECT_THAT(output, HasSubstr("Task updated successfully!"));
        const auto task = manager.getTask(1);
        EXPECT_EQ(task->getTitle(), "New title");
        EXPECT_EQ(task->getDescription(), "New desc");
        EXPECT_EQ(task->getPriority(), Priority::Low);
        EXPECT_EQ(task->getDueDate(), makeDate(2031, 5, 5));
    }

    TEST_F(ConsoleUiTest, UpdateWithEveryFieldBlankKeepsTheCurrentValues)
    {
        seedThreeTasks();

        const std::string output = run({"3", "1", "", "", "", ""});

        EXPECT_THAT(output, HasSubstr("Task updated successfully!"));
        const auto task = manager.getTask(1);
        EXPECT_EQ(task->getTitle(), "Write report");
        EXPECT_EQ(task->getDescription(), "quarterly");
        EXPECT_EQ(task->getPriority(), Priority::Medium);
        EXPECT_EQ(task->getDueDate(), makeDate(2026, 3, 10));
    }

    TEST_F(ConsoleUiTest, TypingNoneClearsTheDueDate)
    {
        seedThreeTasks();

        run({"3", "1", "", "", "", "NONE"});

        EXPECT_FALSE(manager.getTask(1)->getDueDate().has_value());
    }

    TEST_F(ConsoleUiTest, AnInvalidNewDueDateIsAskedAgain)
    {
        seedThreeTasks();

        const std::string output = run({"3", "1", "", "", "", "not-a-date", "2027-07-07"});

        EXPECT_THAT(output, HasSubstr("Invalid date"));
        EXPECT_EQ(manager.getTask(1)->getDueDate(), makeDate(2027, 7, 7));
    }

    TEST_F(ConsoleUiTest, UpdateOfAnUnknownIdReportsItAndAsksNothingElse)
    {
        seedThreeTasks();

        const std::string output = run({"3", "99"});

        EXPECT_THAT(output, HasSubstr("Task not found: 99"));
        EXPECT_THAT(output, Not(HasSubstr("Enter New Title")));
    }

    TEST_F(ConsoleUiTest, UpdateWithAnInvalidNewTitleShowsAnErrorAndKeepsTheTask)
    {
        seedThreeTasks();

        const std::string output = run({"3", "1", std::string(Task::kMaxTitleLength + 1, 'x'), "", "", ""});

        EXPECT_THAT(output, HasSubstr("Title is too long"));
        EXPECT_EQ(manager.getTask(1)->getTitle(), "Write report");
    }

    TEST_F(ConsoleUiTest, TaskIdsMustBePositiveNumbers)
    {
        seedThreeTasks();

        const std::string output = run({"4", "0", "-5", "abc", "1"});

        EXPECT_THAT(output, HasSubstr("between 1 and"));
        EXPECT_THAT(output, HasSubstr("Invalid number"));
        EXPECT_FALSE(manager.getTask(1).has_value()) << "the valid id at the end was used";
    }

    // ==================================================================
    // Delete / complete
    // ==================================================================
    TEST_F(ConsoleUiTest, DeleteRemovesTheChosenTask)
    {
        seedThreeTasks();

        const std::string output = run({"4", "2"});

        EXPECT_THAT(output, HasSubstr("Task deleted successfully!"));
        EXPECT_EQ(testsupport::idsOf(manager.getTasks()), (Ids{1, 3}));
    }

    TEST_F(ConsoleUiTest, DeleteOfAnUnknownIdReportsAnError)
    {
        seedThreeTasks();

        EXPECT_THAT(run({"4", "7"}), HasSubstr("Task not found: 7"));
        EXPECT_EQ(manager.taskCount(), 3u);
    }

    TEST_F(ConsoleUiTest, CompleteMarksTheChosenTask)
    {
        seedThreeTasks();

        const std::string output = run({"5", "3"});

        EXPECT_THAT(output, HasSubstr("Task marked as completed!"));
        EXPECT_TRUE(manager.getTask(3)->isCompleted());
    }

    TEST_F(ConsoleUiTest, CompleteOfAnUnknownIdReportsAnError)
    {
        EXPECT_THAT(run({"5", "3"}), HasSubstr("Task not found: 3"));
    }

    TEST_F(ConsoleUiTest, AStorageFailureWhileCompletingIsReported)
    {
        seedThreeTasks();
        repository.failSaves = true;

        const std::string output = run({"5", "3"});

        EXPECT_THAT(output, HasSubstr("Storage error"));
        EXPECT_FALSE(manager.getTask(3)->isCompleted());
    }

    // ==================================================================
    // Search
    // ==================================================================
    TEST_F(ConsoleUiTest, SearchFindsMatchesIgnoringCase)
    {
        seedThreeTasks();

        EXPECT_EQ(listedIds(run({"6", "MILK"})), (Ids{2}));
        EXPECT_EQ(listedIds(run({"6", "crash"})), (Ids{3}));
    }

    TEST_F(ConsoleUiTest, SearchWithNoMatchSaysSo)
    {
        seedThreeTasks();

        const std::string output = run({"6", "zebra"});

        EXPECT_THAT(output, HasSubstr("No matching tasks found."));
        EXPECT_TRUE(listedIds(output).empty());
    }

    // ==================================================================
    // Filter and sort (table driven)
    // ==================================================================
    struct FilterCase
    {
        std::string statusChoice;   // 1 = any, 2 = pending, 3 = completed
        std::string priorityAnswer; // blank = any
        Ids expected;
    };

    class ConsoleUiFilterTest : public ConsoleUiTest, public ::testing::WithParamInterface<FilterCase>
    {
    };

    TEST_P(ConsoleUiFilterTest, ListsOnlyMatchingTasks)
    {
        seedThreeTasks();

        const std::string output = run({"7", GetParam().statusChoice, GetParam().priorityAnswer});

        EXPECT_EQ(listedIds(output), GetParam().expected);
        if (GetParam().expected.empty())
        {
            EXPECT_THAT(output, HasSubstr("No tasks found."));
        }
    }

    INSTANTIATE_TEST_SUITE_P(
        StatusAndPriority, ConsoleUiFilterTest,
        ::testing::Values(FilterCase{"1", "", {1, 2, 3}}, FilterCase{"2", "", {1, 3}},
                          FilterCase{"3", "", {2}}, FilterCase{"1", "high", {3}},
                          FilterCase{"2", "medium", {1}}, FilterCase{"3", "low", {2}},
                          FilterCase{"2", "3", {3}}, FilterCase{"3", "high", {}}),
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    TEST_F(ConsoleUiTest, FilterAsksAgainForAnInvalidStatusChoice)
    {
        seedThreeTasks();

        const std::string output = run({"7", "9", "abc", "3", ""});

        EXPECT_THAT(output, HasSubstr("between 1 and 3"));
        EXPECT_EQ(listedIds(output), (Ids{2}));
    }

    struct SortCase
    {
        std::string keyChoice;   // 1 = priority, 2 = due date
        std::string orderChoice; // 1 = high/earliest first, 2 = low/latest first
        Ids expected;
    };

    class ConsoleUiSortTest : public ConsoleUiTest, public ::testing::WithParamInterface<SortCase>
    {
    };

    TEST_P(ConsoleUiSortTest, ListsTasksInTheRequestedOrder)
    {
        seedThreeTasks();

        const std::string output = run({"8", GetParam().keyChoice, GetParam().orderChoice});

        EXPECT_EQ(listedIds(output), GetParam().expected);
    }

    INSTANTIATE_TEST_SUITE_P(
        PriorityAndDueDate, ConsoleUiSortTest,
        ::testing::Values(SortCase{"1", "1", {3, 1, 2}},  // priority, High first
                          SortCase{"1", "2", {2, 1, 3}},  // priority, Low first
                          SortCase{"2", "1", {2, 1, 3}},  // due date, earliest first, undated last
                          SortCase{"2", "2", {1, 2, 3}}), // due date, latest first, undated last
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    TEST_F(ConsoleUiTest, SortAsksAgainForInvalidChoices)
    {
        seedThreeTasks();

        const std::string output = run({"8", "5", "1", "9", "1"});

        EXPECT_THAT(output, HasSubstr("between 1 and 2"));
        EXPECT_EQ(listedIds(output), (Ids{3, 1, 2}));
    }

    // ==================================================================
    // Export
    // ==================================================================
    TEST_F(ConsoleUiTest, ExportWritesAFileThatTaskCsvCanReadBack)
    {
        seedThreeTasks();
        const fs::path file = dir.file("out.csv");

        const std::string output = run({"9", file.string()});

        EXPECT_THAT(output, HasSubstr("Exported 3 task(s)"));
        EXPECT_EQ(TaskCsv::importFromFile(file).tasks.size(), 3u);
    }

    TEST_F(ConsoleUiTest, ExportAcceptsAPathWrappedInQuotes)
    {
        seedThreeTasks();
        const fs::path file = dir.file("dragged and dropped.csv");

        run({"9", quoted(file)});

        EXPECT_TRUE(fs::exists(file));
    }

    TEST_F(ConsoleUiTest, ExportWithABlankPathUsesTheDefaultFileNameInTheCurrentFolder)
    {
        seedThreeTasks();
        const testsupport::ScopedCurrentPath inScratchDir(dir.path());

        const std::string output = run({"9", ""});

        EXPECT_THAT(output, HasSubstr("tasks_export.csv"));
        EXPECT_TRUE(fs::exists(dir.file("tasks_export.csv")));
    }

    TEST_F(ConsoleUiTest, ExportAsksBeforeOverwritingAndCancelsOnNo)
    {
        seedThreeTasks();
        const fs::path file = dir.file("existing.csv");
        writeFile(file, "precious");

        const std::string output = run({"9", file.string(), "n"});

        EXPECT_THAT(output, HasSubstr("Overwrite?"));
        EXPECT_THAT(output, HasSubstr("Export cancelled."));
        EXPECT_EQ(readFile(file), "precious");
    }

    TEST_F(ConsoleUiTest, ExportOverwritesAfterYesAndRepeatsTheQuestionOnUnclearAnswers)
    {
        seedThreeTasks();
        const fs::path file = dir.file("existing.csv");
        writeFile(file, "old content");

        const std::string output = run({"9", file.string(), "maybe", "", "YES"});

        EXPECT_THAT(output, HasSubstr("Please answer y or n."));
        EXPECT_THAT(output, HasSubstr("Exported 3 task(s)"));
        EXPECT_EQ(TaskCsv::importFromFile(file).tasks.size(), 3u);
    }

    TEST_F(ConsoleUiTest, ExportToAnImpossiblePathReportsAStorageError)
    {
        writeFile(dir.file("a_file"), "x");

        const std::string output = run({"9", (dir.file("a_file") / "out.csv").string()});

        EXPECT_THAT(output, HasSubstr("Storage error"));
    }

    // ==================================================================
    // Import
    // ==================================================================
    TEST_F(ConsoleUiTest, ImportAddsTheTasksFromAFile)
    {
        const fs::path file = dir.file("in.csv");
        TaskCsv::exportToFile(file, testsupport::sampleTasks());

        const std::string output = run({"10", file.string()});

        EXPECT_THAT(output, HasSubstr("Imported 4 task(s); 0 duplicate(s) skipped; 0 damaged record(s) ignored."));
        EXPECT_EQ(manager.taskCount(), 4u);
    }

    TEST_F(ConsoleUiTest, ImportingTheSameFileAgainReportsDuplicates)
    {
        const fs::path file = dir.file("in.csv");
        TaskCsv::exportToFile(file, testsupport::sampleTasks());
        run({"10", file.string()});

        const std::string output = run({"10", quoted(file)});

        EXPECT_THAT(output, HasSubstr("Imported 0 task(s); 4 duplicate(s) skipped"));
        EXPECT_EQ(manager.taskCount(), 4u);
    }

    TEST_F(ConsoleUiTest, ImportShowsWarningsForDamagedRecords)
    {
        const fs::path file = dir.file("damaged.csv");
        writeFile(file, testsupport::csvFile({"1,Good,,pending,Low,", "broken"}));

        const std::string output = run({"10", file.string()});

        EXPECT_THAT(output, HasSubstr("Warning: Record 3 skipped"));
        EXPECT_THAT(output, HasSubstr("Imported 1 task(s); 0 duplicate(s) skipped; 1 damaged record(s) ignored."));
    }

    TEST_F(ConsoleUiTest, ImportOfAMissingFileReportsAnErrorAndChangesNothing)
    {
        const std::string output = run({"10", dir.file("nope.csv").string()});

        EXPECT_THAT(output, HasSubstr("File not found"));
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    TEST_F(ConsoleUiTest, ImportWithABlankPathDoesNothing)
    {
        EXPECT_THAT(run({"10", "   "}), HasSubstr("No file given."));
    }

    TEST_F(ConsoleUiTest, ImportOfAFileThatIsNotATaskFileReportsAStorageError)
    {
        const fs::path file = dir.file("junk.csv");
        writeFile(file, "hello\nworld\n");

        const std::string output = run({"10", file.string()});

        EXPECT_THAT(output, HasSubstr("Storage error"));
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    TEST_F(ConsoleUiTest, AFailedSaveDuringImportLeavesTheListUnchanged)
    {
        const fs::path file = dir.file("in.csv");
        TaskCsv::exportToFile(file, testsupport::sampleTasks());
        repository.failSaves = true;

        const std::string output = run({"10", file.string()});

        EXPECT_THAT(output, HasSubstr("Storage error"));
        EXPECT_EQ(manager.taskCount(), 0u);
    }
}
