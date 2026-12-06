// These tests use a GoogleMock *mock* repository. Unlike the in-memory fake
// used in TaskManagerTest.cpp, a mock has no behaviour of its own: each test
// states which calls it expects (EXPECT_CALL) and what to answer, and gMock
// fails the test if the real interaction differs.
#include <stdexcept>
#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "Repositories.h"
#include "StorageError.h"
#include "TaskManager.h"
#include "TestData.h"

using ::testing::_;
using ::testing::AllOf;
using ::testing::ElementsAre;
using ::testing::InSequence;
using ::testing::IsEmpty;
using ::testing::Property;
using ::testing::Return;
using ::testing::StrictMock;
using ::testing::Throw;
using testsupport::MockTaskRepository;

namespace
{
    // Matches a Task by id and title: Property(&Class::getter, expected).
    auto taskWith(int id, const std::string& title)
    {
        return AllOf(Property(&Task::getId, id), Property(&Task::getTitle, title));
    }

    LoadResult storedTasks(std::initializer_list<std::pair<int, const char*>> tasks)
    {
        LoadResult result;
        for (const auto& [id, title] : tasks)
        {
            result.tasks.emplace_back(id, title, "");
        }
        return result;
    }

    // StrictMock = any call without a matching EXPECT_CALL fails the test.
    // That is what lets us assert "the repository was NOT touched".
    class TaskManagerMockTest : public ::testing::Test
    {
    protected:
        StrictMock<MockTaskRepository> repository;
        TaskManager manager{repository};

        void loadStored(std::initializer_list<std::pair<int, const char*>> tasks)
        {
            EXPECT_CALL(repository, load()).WillOnce(Return(storedTasks(tasks)));
            manager.load();
        }
    };

    // ------------------------------------------------------------------
    // load()
    // ------------------------------------------------------------------
    TEST_F(TaskManagerMockTest, LoadAsksTheRepositoryExactlyOnceAndForwardsItsWarnings)
    {
        LoadResult stored = storedTasks({{1, "A"}});
        stored.warnings = {"skipped a record"};
        EXPECT_CALL(repository, load()).Times(1).WillOnce(Return(stored));

        const auto warnings = manager.load();

        EXPECT_THAT(warnings, ElementsAre("skipped a record"));
        EXPECT_EQ(manager.taskCount(), 1u);
    }

    TEST_F(TaskManagerMockTest, LoadPropagatesStorageErrorsAndKeepsTheManagerEmpty)
    {
        EXPECT_CALL(repository, load()).WillOnce(Throw(StorageError("cannot read")));

        EXPECT_THROW(manager.load(), StorageError);
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    // ------------------------------------------------------------------
    // save() is called with the full new list - once per successful change
    // ------------------------------------------------------------------
    TEST_F(TaskManagerMockTest, AddSavesTheWholeListContainingTheNewTask)
    {
        EXPECT_CALL(repository, save(ElementsAre(taskWith(1, "Write tests")))).Times(1);

        manager.addTask("Write tests", "");
    }

    TEST_F(TaskManagerMockTest, EachChangeSavesTheCompleteStateInOrder)
    {
        InSequence ordered;
        EXPECT_CALL(repository, save(ElementsAre(taskWith(1, "A"))));
        EXPECT_CALL(repository, save(ElementsAre(taskWith(1, "A"), taskWith(2, "B"))));
        EXPECT_CALL(repository, save(ElementsAre(taskWith(1, "A"), taskWith(2, "B2"))));
        EXPECT_CALL(repository, save(ElementsAre(taskWith(2, "B2"))));

        manager.addTask("A", "");
        manager.addTask("B", "");
        manager.updateTask(2, "B2", "", Priority::Medium, std::nullopt);
        manager.deleteTask(1);
    }

    TEST_F(TaskManagerMockTest, CompleteSavesTheTaskAsCompleted)
    {
        loadStored({{1, "A"}});
        EXPECT_CALL(repository, save(ElementsAre(AllOf(taskWith(1, "A"), Property(&Task::isCompleted, true)))));

        manager.completeTask(1);
    }

    TEST_F(TaskManagerMockTest, DeletingTheLastTaskSavesAnEmptyList)
    {
        loadStored({{1, "A"}});
        EXPECT_CALL(repository, save(IsEmpty())).Times(1);

        manager.deleteTask(1);
    }

    // ------------------------------------------------------------------
    // Failures from the repository
    // ------------------------------------------------------------------
    TEST_F(TaskManagerMockTest, AFailedSaveIsReportedOnceNotRetriedAndNothingIsKept)
    {
        EXPECT_CALL(repository, save(_)).Times(1).WillOnce(Throw(StorageError("disk full")));

        EXPECT_THROW(manager.addTask("A", ""), StorageError);
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    TEST_F(TaskManagerMockTest, ARetryAfterAFailedSaveReusesTheSameId)
    {
        EXPECT_CALL(repository, save(_))
            .WillOnce(Throw(StorageError("disk full")))
            .WillOnce(Return());

        EXPECT_THROW(manager.addTask("A", ""), StorageError);
        EXPECT_EQ(manager.addTask("A", ""), 1);
    }

    TEST_F(TaskManagerMockTest, UnexpectedExceptionTypesAlsoLeaveTheStateUntouched)
    {
        loadStored({{1, "A"}});
        EXPECT_CALL(repository, save(_)).WillOnce(Throw(std::runtime_error("boom")));

        EXPECT_THROW(manager.deleteTask(1), std::runtime_error);
        EXPECT_EQ(manager.taskCount(), 1u);
    }

    // ------------------------------------------------------------------
    // Things that must NOT reach the repository at all
    // ------------------------------------------------------------------
    TEST_F(TaskManagerMockTest, InvalidInputNeverTouchesTheRepository)
    {
        // No EXPECT_CALL exists, and the mock is strict: any call fails the test.
        EXPECT_THROW(manager.addTask("", ""), std::invalid_argument);
        EXPECT_THROW(manager.addTask("ok", std::string(Task::kMaxDescriptionLength + 1, 'x')),
                     std::invalid_argument);
        EXPECT_THROW(manager.completeTask(5), std::out_of_range);
        EXPECT_THROW(manager.deleteTask(5), std::out_of_range);
        EXPECT_THROW(manager.updateTask(5, "t", "d", Priority::Low, std::nullopt), std::out_of_range);
    }

    TEST_F(TaskManagerMockTest, ReadOnlyOperationsNeverTouchTheRepository)
    {
        loadStored({{1, "Alpha"}, {2, "Beta"}});

        // No further calls are expected after load(); strictness enforces it.
        manager.getTask(1);
        manager.getTasks();
        manager.taskCount();
        manager.query({});
        manager.searchTask("alpha");
    }

    TEST_F(TaskManagerMockTest, ImportingOnlyDuplicatesDoesNotSave)
    {
        loadStored({{1, "Alpha"}});

        const auto summary = manager.importTasks({Task(9, "Alpha", "")});

        EXPECT_EQ(summary.duplicatesSkipped, 1u);
    }

    TEST_F(TaskManagerMockTest, ImportSavesOnceForTheWholeBatch)
    {
        loadStored({{1, "Alpha"}});
        EXPECT_CALL(repository, save(ElementsAre(taskWith(1, "Alpha"), taskWith(2, "Beta"), taskWith(3, "Gamma"))))
            .Times(1);

        manager.importTasks({Task(40, "Beta", ""), Task(41, "Gamma", "")});
    }
}
