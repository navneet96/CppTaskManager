// Integration tests: TaskManager + FileTaskRepository + TaskCsv + the real file
// system, exercised the way a user's sessions would (including "restarts").
#include <filesystem>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "FileTaskRepository.h"
#include "StorageError.h"
#include "TaskCsv.h"
#include "TaskManager.h"
#include "TempDir.h"
#include "TestData.h"

namespace fs = std::filesystem;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
using testsupport::csvFile;
using testsupport::idsOf;
using testsupport::makeDate;
using testsupport::readFile;
using testsupport::withSuffix;
using testsupport::writeFile;

namespace
{
    // One "run of the program": open the data file, load it, work with it.
    // Destroying the Session is the equivalent of closing the program.
    class Session
    {
    public:
        FileTaskRepository repository;
        TaskManager manager;
        std::vector<std::string> startupWarnings;

        explicit Session(const fs::path& dataFile)
            : repository(dataFile), manager(repository), startupWarnings(manager.load())
        {
        }
    };

    class PersistenceWorkflowTest : public testsupport::TempDirTest
    {
    protected:
        fs::path dataFile = dir.file("tasks.csv");
    };

    TEST_F(PersistenceWorkflowTest, FirstRunStartsEmptyAndTheFirstChangeCreatesTheFile)
    {
        {
            Session session(dataFile);
            EXPECT_EQ(session.manager.taskCount(), 0u);
            EXPECT_THAT(session.startupWarnings, IsEmpty());
            EXPECT_FALSE(fs::exists(dataFile));

            session.manager.addTask("First ever", "");
        }

        EXPECT_TRUE(fs::exists(dataFile));
    }

    TEST_F(PersistenceWorkflowTest, EveryKindOfChangeSurvivesARestart)
    {
        {
            Session session(dataFile);
            session.manager.addTask("Persist me", "across runs", Priority::High, makeDate(2026, 9, 9));
            session.manager.addTask("Finish me", "", Priority::Low);
            session.manager.completeTask(2);
            session.manager.addTask("Delete me", "");
            session.manager.deleteTask(3);
            session.manager.updateTask(1, "Persist me (edited)", "edited", Priority::Medium, std::nullopt);
        }

        Session restarted(dataFile);

        EXPECT_THAT(restarted.startupWarnings, IsEmpty());
        EXPECT_EQ(idsOf(restarted.manager.getTasks()), (std::vector<int>{1, 2}));
        const auto first = restarted.manager.getTask(1);
        EXPECT_EQ(first->getTitle(), "Persist me (edited)");
        EXPECT_EQ(first->getDescription(), "edited");
        EXPECT_EQ(first->getPriority(), Priority::Medium);
        EXPECT_FALSE(first->getDueDate().has_value());
        EXPECT_TRUE(restarted.manager.getTask(2)->isCompleted());
    }

    TEST_F(PersistenceWorkflowTest, IdsContinueAfterTheHighestSavedIdOnRestart)
    {
        {
            Session session(dataFile);
            session.manager.addTask("a", "");
            session.manager.addTask("b", "");
            session.manager.addTask("c", "");
            session.manager.deleteTask(2);
        }

        Session restarted(dataFile);

        EXPECT_EQ(restarted.manager.addTask("d", ""), 4);
    }

    TEST_F(PersistenceWorkflowTest, DocumentedLimitation_TheIdOfADeletedHighestTaskIsReusedAfterARestart)
    {
        // Within one session ids are never reused (see TaskManagerTest), but only
        // the *saved* tasks exist after a restart, so the next id is
        // max(saved id) + 1. This test pins that documented behaviour
        // (README "design decisions").
        {
            Session session(dataFile);
            session.manager.addTask("a", "");
            const int highest = session.manager.addTask("b", "");
            session.manager.deleteTask(highest); // id 2 is gone from the file
        }

        Session restarted(dataFile);

        EXPECT_EQ(restarted.manager.addTask("c", ""), 2) << "id 2 is handed out again after a restart";
    }

    TEST_F(PersistenceWorkflowTest, QueriesWorkOnReloadedData)
    {
        {
            Session session(dataFile);
            session.manager.addTask("Write report", "", Priority::Low, makeDate(2026, 3, 1));
            session.manager.addTask("Fix bug", "", Priority::High);
            session.manager.addTask("Report bug", "", Priority::High, makeDate(2026, 1, 1));
            session.manager.completeTask(3);
        }
        Session restarted(dataFile);

        TaskQuery pendingHigh;
        pendingHigh.status = TaskStatus::Pending;
        pendingHigh.priority = Priority::High;
        TaskQuery byDueDate;
        byDueDate.sortKey = SortKey::DueDate;

        EXPECT_EQ(idsOf(restarted.manager.query(pendingHigh)), (std::vector<int>{2}));
        EXPECT_EQ(idsOf(restarted.manager.query(byDueDate)), (std::vector<int>{3, 1, 2}));
        EXPECT_EQ(idsOf(restarted.manager.searchTask("REPORT")), (std::vector<int>{1, 3}));
    }

    TEST_F(PersistenceWorkflowTest, ManyTasksSurviveARestart)
    {
        {
            Session session(dataFile);
            for (int i = 1; i <= 300; ++i)
            {
                session.manager.addTask("Task " + std::to_string(i), "d");
            }
        }

        Session restarted(dataFile);

        EXPECT_EQ(restarted.manager.taskCount(), 300u);
        EXPECT_EQ(restarted.manager.addTask("next", ""), 301);
    }

    // ------------------------------------------------------------------
    // Recovery from damaged data
    // ------------------------------------------------------------------
    TEST_F(PersistenceWorkflowTest, ACorruptedFileIsPreservedAndTheAppKeepsWorking)
    {
        writeFile(dataFile, "this is not a task file\n");
        {
            Session session(dataFile);
            ASSERT_EQ(session.startupWarnings.size(), 1u);
            EXPECT_EQ(session.manager.taskCount(), 0u);

            session.manager.addTask("Fresh start", "");
        }

        Session restarted(dataFile);

        EXPECT_THAT(restarted.startupWarnings, IsEmpty());
        EXPECT_EQ(restarted.manager.taskCount(), 1u);
        EXPECT_EQ(readFile(withSuffix(dataFile, ".corrupt")), "this is not a task file\n");
    }

    TEST_F(PersistenceWorkflowTest, SkippedRecordsAreWarnedAboutAndTheOriginalIsKeptAsBackup)
    {
        const std::string original = csvFile({"1,Good,,pending,High,", "garbage line", "3,Also good,,pending,Low,"});
        writeFile(dataFile, original);
        {
            Session session(dataFile);
            EXPECT_FALSE(session.startupWarnings.empty());
            EXPECT_EQ(idsOf(session.manager.getTasks()), (std::vector<int>{1, 3}));
            session.manager.addTask("New", ""); // triggers a save that drops the bad record
        }

        Session restarted(dataFile);

        EXPECT_THAT(restarted.startupWarnings, IsEmpty()) << "the rewritten file is clean";
        EXPECT_EQ(restarted.manager.taskCount(), 3u);
        EXPECT_EQ(readFile(withSuffix(dataFile, ".bak")), original);
    }

    TEST_F(PersistenceWorkflowTest, AFileWithRepeatedIdsLoadsTheFirstOfEachAndNeverIssuesAClashingId)
    {
        writeFile(dataFile, csvFile({"5,First,,pending,Low,", "5,Second,,pending,Low,", "2,Other,,pending,Low,"}));

        Session session(dataFile);

        EXPECT_EQ(idsOf(session.manager.getTasks()), (std::vector<int>{5, 2}));
        EXPECT_EQ(session.manager.getTask(5)->getTitle(), "First");
        EXPECT_EQ(session.manager.addTask("New", ""), 6);
    }

    TEST_F(PersistenceWorkflowTest, AFileContainingTheLargestIdLoadsButCannotIssueMoreIds)
    {
        writeFile(dataFile, csvFile({"2147483647,Last id,,pending,Low,"}));

        Session session(dataFile);

        EXPECT_EQ(session.manager.taskCount(), 1u);
        EXPECT_THROW(session.manager.addTask("One too many", ""), std::length_error);
    }

    TEST_F(PersistenceWorkflowTest, AFailedSaveKeepsMemoryAndDiskConsistent)
    {
        Session session(dataFile);
        session.manager.addTask("Safe", "");
        const std::string savedBefore = readFile(dataFile);
        fs::create_directory(withSuffix(dataFile, ".tmp")); // makes every save fail

        EXPECT_THROW(session.manager.addTask("Doomed", ""), StorageError);
        EXPECT_THROW(session.manager.deleteTask(1), StorageError);

        EXPECT_EQ(session.manager.taskCount(), 1u);
        EXPECT_EQ(readFile(dataFile), savedBefore);

        fs::remove(withSuffix(dataFile, ".tmp")); // the "disk" recovers
        EXPECT_EQ(session.manager.addTask("Works again", ""), 2) << "failed adds must not skip ids";
        EXPECT_EQ(Session(dataFile).manager.taskCount(), 2u);
    }

    TEST_F(PersistenceWorkflowTest, DocumentedLimitation_TwoSessionsOnOneFileLastSaveWins)
    {
        Session first(dataFile);
        Session second(dataFile);

        first.manager.addTask("From first", "");
        second.manager.addTask("From second", "");

        Session reopened(dataFile);
        EXPECT_EQ(reopened.manager.taskCount(), 1u);
        EXPECT_EQ(reopened.manager.getTask(1)->getTitle(), "From second");
    }

    // ------------------------------------------------------------------
    // Export / import between two independent task lists
    // ------------------------------------------------------------------
    TEST_F(PersistenceWorkflowTest, ExportedTasksCanBeImportedElsewhereWithFreshIds)
    {
        const fs::path exportFile = dir.file("share.csv");
        {
            Session source(dir.file("source.csv"));
            source.manager.addTask("Alpha, with comma", "multi\nline \"quoted\"", Priority::High, makeDate(2026, 8, 8));
            source.manager.addTask("Beta", "", Priority::Low);
            source.manager.completeTask(2);
            TaskCsv::exportToFile(exportFile, source.manager.getTasks());
        }
        {
            Session target(dir.file("target.csv"));
            target.manager.addTask("Already here", "");

            const LoadResult loaded = TaskCsv::importFromFile(exportFile);
            const auto summary = target.manager.importTasks(loaded.tasks);

            EXPECT_EQ(summary.imported, 2u);
            EXPECT_EQ(idsOf(target.manager.getTasks()), (std::vector<int>{1, 2, 3}));
        }

        Session reopened(dir.file("target.csv"));

        ASSERT_EQ(reopened.manager.taskCount(), 3u);
        EXPECT_EQ(reopened.manager.getTask(2)->getTitle(), "Alpha, with comma");
        EXPECT_EQ(reopened.manager.getTask(2)->getDescription(), "multi\nline \"quoted\"");
        EXPECT_EQ(reopened.manager.getTask(2)->getDueDate(), makeDate(2026, 8, 8));
        EXPECT_TRUE(reopened.manager.getTask(3)->isCompleted());
    }

    TEST_F(PersistenceWorkflowTest, ImportingTheSameFileTwiceChangesNothingTheSecondTime)
    {
        const fs::path exportFile = dir.file("share.csv");
        TaskCsv::exportToFile(exportFile, testsupport::sampleTasks());
        Session session(dataFile);
        session.manager.importTasks(TaskCsv::importFromFile(exportFile).tasks);
        const std::string afterFirst = readFile(dataFile);

        const auto second = session.manager.importTasks(TaskCsv::importFromFile(exportFile).tasks);

        EXPECT_EQ(second.imported, 0u);
        EXPECT_EQ(second.duplicatesSkipped, testsupport::sampleTasks().size());
        EXPECT_EQ(readFile(dataFile), afterFirst);
    }

    TEST_F(PersistenceWorkflowTest, ImportOfADamagedFileKeepsTheGoodRecordsAndReportsTheRest)
    {
        const fs::path damaged = dir.file("damaged.csv");
        writeFile(damaged, csvFile({"1,Good,,pending,High,", "2,,no title,pending,High,", "3,Fine,,completed,Low,"}));
        Session session(dataFile);

        const LoadResult loaded = TaskCsv::importFromFile(damaged);
        const auto summary = session.manager.importTasks(loaded.tasks);

        EXPECT_EQ(summary.imported, 2u);
        ASSERT_EQ(loaded.warnings.size(), 1u);
        EXPECT_THAT(loaded.warnings[0], HasSubstr("Title cannot be empty"));
    }
}
