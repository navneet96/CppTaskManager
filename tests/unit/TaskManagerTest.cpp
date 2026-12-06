#include <climits>
#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "Repositories.h"
#include "StorageError.h"
#include "TaskManager.h"
#include "TestData.h"

using ::testing::ElementsAre;
using ::testing::IsEmpty;
using ::testing::SizeIs;
using testsupport::idsOf;
using testsupport::InMemoryRepository;
using testsupport::makeDate;

namespace
{
    using Ids = std::vector<int>;

    // Fixture: a manager wired to a fake repository, ready to use.
    // gtest builds a *fresh* fixture object for every TEST_F, so tests can
    // never influence each other.
    class TaskManagerTest : public ::testing::Test
    {
    protected:
        InMemoryRepository repository;
        TaskManager manager{repository};

        int addSample(const std::string& title = "Sample")
        {
            return manager.addTask(title, "description");
        }
    };

    // ==================================================================
    // Create
    // ==================================================================
    TEST_F(TaskManagerTest, StartsEmpty)
    {
        EXPECT_EQ(manager.taskCount(), 0u);
        EXPECT_THAT(manager.getTasks(), IsEmpty());
    }

    TEST_F(TaskManagerTest, AddTaskReturnsSequentialIdsStartingAtOne)
    {
        EXPECT_EQ(addSample("a"), 1);
        EXPECT_EQ(addSample("b"), 2);
        EXPECT_EQ(addSample("c"), 3);
    }

    TEST_F(TaskManagerTest, AddTaskStoresEveryField)
    {
        const int id = manager.addTask("  Title  ", "Details", Priority::High, makeDate(2026, 5, 1));

        const auto task = manager.getTask(id);
        ASSERT_TRUE(task.has_value());
        EXPECT_EQ(task->getTitle(), "Title");
        EXPECT_EQ(task->getDescription(), "Details");
        EXPECT_EQ(task->getPriority(), Priority::High);
        EXPECT_EQ(task->getDueDate(), makeDate(2026, 5, 1));
        EXPECT_FALSE(task->isCompleted());
    }

    TEST_F(TaskManagerTest, AddTaskUsesMediumPriorityAndNoDueDateByDefault)
    {
        const int id = manager.addTask("t", "d");

        EXPECT_EQ(manager.getTask(id)->getPriority(), Priority::Medium);
        EXPECT_FALSE(manager.getTask(id)->getDueDate().has_value());
    }

    TEST_F(TaskManagerTest, EveryAddIsSavedImmediately)
    {
        addSample("a");
        addSample("b");

        EXPECT_EQ(repository.saveCount, 2);
        EXPECT_EQ(idsOf(repository.saved), (Ids{1, 2}));
    }

    TEST_F(TaskManagerTest, AcceptsTitleAndDescriptionAtTheirMaximumLength)
    {
        EXPECT_NO_THROW(manager.addTask(std::string(Task::kMaxTitleLength, 't'),
                                        std::string(Task::kMaxDescriptionLength, 'd')));
        EXPECT_EQ(manager.taskCount(), 1u);
    }

    // --- invalid input (parameterized) --------------------------------
    struct BadAddCase
    {
        const char* name;
        std::string title;
        std::string description;
    };

    class TaskManagerBadAddTest : public ::testing::TestWithParam<BadAddCase>
    {
    protected:
        InMemoryRepository repository;
        TaskManager manager{repository};
    };

    TEST_P(TaskManagerBadAddTest, ThrowsInvalidArgumentWithoutSavingOrConsumingAnId)
    {
        EXPECT_THROW(manager.addTask(GetParam().title, GetParam().description), std::invalid_argument);

        EXPECT_EQ(manager.taskCount(), 0u);
        EXPECT_EQ(repository.saveCount, 0);
        EXPECT_EQ(manager.addTask("valid", ""), 1); // the failed attempt did not burn id 1
    }

    INSTANTIATE_TEST_SUITE_P(
        InvalidInput, TaskManagerBadAddTest,
        ::testing::Values(
            BadAddCase{"EmptyTitle", "", ""},
            BadAddCase{"BlankTitle", "   ", "x"},
            BadAddCase{"MultiLineTitle", "a\nb", ""},
            BadAddCase{"TitleOneOverLimit", std::string(Task::kMaxTitleLength + 1, 'x'), ""},
            BadAddCase{"DescriptionOneOverLimit", "ok", std::string(Task::kMaxDescriptionLength + 1, 'x')},
            BadAddCase{"DescriptionWithControlCharacter", "ok", "bell\a"}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    TEST_F(TaskManagerTest, FailedSaveOnAddThrowsStorageErrorAndLeavesNoTrace)
    {
        repository.failSaves = true;

        EXPECT_THROW(addSample(), StorageError);
        EXPECT_EQ(manager.taskCount(), 0u);

        repository.failSaves = false;
        EXPECT_EQ(addSample(), 1) << "a failed add must not consume an id";
    }

    TEST_F(TaskManagerTest, RunsOutOfIdsInsteadOfOverflowing)
    {
        repository.initial.tasks.emplace_back(INT_MAX, "Last possible id", "");
        manager.load();

        EXPECT_THROW(addSample(), std::length_error);
        EXPECT_EQ(manager.taskCount(), 1u);
    }

    // ==================================================================
    // Read
    // ==================================================================
    TEST_F(TaskManagerTest, GetTaskReturnsACopyNotAReference)
    {
        const int id = addSample("original");

        auto copy = manager.getTask(id);
        copy->setTitle("changed outside");

        EXPECT_EQ(manager.getTask(id)->getTitle(), "original");
    }

    class TaskManagerMissingIdTest : public ::testing::TestWithParam<int>
    {
    protected:
        InMemoryRepository repository;
        TaskManager manager{repository};
    };

    TEST_P(TaskManagerMissingIdTest, EveryOperationReportsAnUnknownId)
    {
        manager.addTask("only task", "");
        const int id = GetParam();

        EXPECT_FALSE(manager.getTask(id).has_value());
        EXPECT_THROW(manager.completeTask(id), std::out_of_range);
        EXPECT_THROW(manager.deleteTask(id), std::out_of_range);
        EXPECT_THROW(manager.updateTask(id, "t", "d", Priority::Low, std::nullopt), std::out_of_range);

        EXPECT_EQ(manager.taskCount(), 1u);
        EXPECT_EQ(repository.saveCount, 1) << "unknown ids must never trigger a save";
    }

    INSTANTIATE_TEST_SUITE_P(
        Ids, TaskManagerMissingIdTest, ::testing::Values(0, -1, 2, 99, INT_MAX, INT_MIN),
        [](const auto& paramInfo) { return "id" + std::to_string(paramInfo.index); });

    TEST_F(TaskManagerTest, GetTasksKeepsInsertionOrder)
    {
        addSample("c");
        addSample("a");
        addSample("b");

        EXPECT_EQ(idsOf(manager.getTasks()), (Ids{1, 2, 3}));
        EXPECT_EQ(manager.getTasks()[0].getTitle(), "c");
    }

    // ==================================================================
    // Load
    // ==================================================================
    TEST_F(TaskManagerTest, LoadOnAnEmptyRepositoryGivesNoTasksAndNoWarnings)
    {
        EXPECT_THAT(manager.load(), IsEmpty());
        EXPECT_EQ(manager.taskCount(), 0u);
        EXPECT_EQ(addSample(), 1);
    }

    TEST_F(TaskManagerTest, LoadRestoresTasksAndForwardsWarnings)
    {
        repository.initial.tasks.emplace_back(10, "Old", "d");
        repository.initial.tasks.emplace_back(4, "Older", "d");
        repository.initial.warnings = {"something odd"};

        const auto warnings = manager.load();

        EXPECT_THAT(warnings, ElementsAre("something odd"));
        EXPECT_EQ(idsOf(manager.getTasks()), (Ids{10, 4}));
    }

    TEST_F(TaskManagerTest, NewIdsContinueAfterTheHighestLoadedId)
    {
        repository.initial.tasks.emplace_back(10, "Old", "d");
        repository.initial.tasks.emplace_back(4, "Older", "d");
        manager.load();

        EXPECT_EQ(addSample(), 11);
    }

    TEST_F(TaskManagerTest, LoadReplacesWhateverWasInMemory)
    {
        addSample("stale");
        repository.initial.tasks.emplace_back(50, "Fresh", "");

        manager.load();

        EXPECT_EQ(idsOf(manager.getTasks()), (Ids{50}));
    }

    TEST_F(TaskManagerTest, LoadDoesNotWriteToTheRepository)
    {
        repository.initial.tasks.emplace_back(1, "x", "");

        manager.load();

        EXPECT_EQ(repository.saveCount, 0);
    }

    // ==================================================================
    // Update
    // ==================================================================
    TEST_F(TaskManagerTest, UpdateReplacesAllEditableFieldsButKeepsIdAndCompletion)
    {
        const int id = manager.addTask("Old", "old", Priority::Low, makeDate(2026, 1, 1));
        manager.completeTask(id);

        manager.updateTask(id, "New", "new", Priority::High, makeDate(2027, 2, 2));

        const auto task = manager.getTask(id);
        EXPECT_EQ(task->getId(), id);
        EXPECT_EQ(task->getTitle(), "New");
        EXPECT_EQ(task->getDescription(), "new");
        EXPECT_EQ(task->getPriority(), Priority::High);
        EXPECT_EQ(task->getDueDate(), makeDate(2027, 2, 2));
        EXPECT_TRUE(task->isCompleted());
    }

    TEST_F(TaskManagerTest, UpdateCanClearTheDueDate)
    {
        const int id = manager.addTask("t", "d", Priority::Low, makeDate(2026, 1, 1));

        manager.updateTask(id, "t", "d", Priority::Low, std::nullopt);

        EXPECT_FALSE(manager.getTask(id)->getDueDate().has_value());
    }

    TEST_F(TaskManagerTest, UpdateIsPersistedAndOnlyTouchesTheTargetTask)
    {
        const int first = addSample("first");
        addSample("second");
        const int savesBefore = repository.saveCount;

        manager.updateTask(first, "renamed", "d", Priority::Low, std::nullopt);

        EXPECT_EQ(repository.saveCount, savesBefore + 1);
        EXPECT_EQ(repository.saved[0].getTitle(), "renamed");
        EXPECT_EQ(repository.saved[1].getTitle(), "second");
    }

    TEST_F(TaskManagerTest, UpdateWithABadTitleChangesNothingAndDoesNotSave)
    {
        const int id = manager.addTask("Keep me", "keep", Priority::High, makeDate(2026, 1, 1));
        const int savesBefore = repository.saveCount;

        EXPECT_THROW(manager.updateTask(id, "  ", "x", Priority::Low, std::nullopt), std::invalid_argument);

        const auto task = manager.getTask(id);
        EXPECT_EQ(task->getTitle(), "Keep me");
        EXPECT_EQ(task->getDescription(), "keep");
        EXPECT_EQ(task->getPriority(), Priority::High);
        EXPECT_EQ(repository.saveCount, savesBefore);
    }

    TEST_F(TaskManagerTest, UpdateIsAllOrNothingWhenALaterFieldIsInvalid)
    {
        // The title is valid and applied *first*; the description then fails.
        // Because edits happen on a copy, the valid title must not leak through.
        const int id = manager.addTask("Original title", "original", Priority::Low);

        EXPECT_THROW(manager.updateTask(id, "New title", std::string(Task::kMaxDescriptionLength + 1, 'x'),
                                        Priority::High, std::nullopt),
                     std::invalid_argument);

        EXPECT_EQ(manager.getTask(id)->getTitle(), "Original title");
        EXPECT_EQ(manager.getTask(id)->getPriority(), Priority::Low);
    }

    // ==================================================================
    // Complete
    // ==================================================================
    TEST_F(TaskManagerTest, CompleteMarksOnlyThatTaskAndIsPersisted)
    {
        const int first = addSample("first");
        const int second = addSample("second");

        manager.completeTask(second);

        EXPECT_FALSE(manager.getTask(first)->isCompleted());
        EXPECT_TRUE(manager.getTask(second)->isCompleted());
        EXPECT_TRUE(repository.saved[1].isCompleted());
        EXPECT_FALSE(repository.saved[0].isCompleted());
    }

    TEST_F(TaskManagerTest, CompletingTwiceIsHarmless)
    {
        const int id = addSample();

        manager.completeTask(id);
        EXPECT_NO_THROW(manager.completeTask(id));

        EXPECT_TRUE(manager.getTask(id)->isCompleted());
    }

    // ==================================================================
    // Delete
    // ==================================================================
    TEST_F(TaskManagerTest, DeleteRemovesOnlyThatTaskAndIsPersisted)
    {
        addSample("a");
        const int middle = addSample("b");
        addSample("c");

        manager.deleteTask(middle);

        EXPECT_EQ(idsOf(manager.getTasks()), (Ids{1, 3}));
        EXPECT_FALSE(manager.getTask(middle).has_value());
        EXPECT_EQ(idsOf(repository.saved), (Ids{1, 3}));
    }

    TEST_F(TaskManagerTest, DeletingTheSameTaskTwiceFailsTheSecondTime)
    {
        const int id = addSample();

        manager.deleteTask(id);

        EXPECT_THROW(manager.deleteTask(id), std::out_of_range);
    }

    TEST_F(TaskManagerTest, IdsOfDeletedTasksAreNotReusedWithinASession)
    {
        addSample("a");
        const int last = addSample("b");

        manager.deleteTask(last);

        EXPECT_EQ(addSample("c"), 3);
    }

    TEST_F(TaskManagerTest, CanDeleteEverythingAndKeepWorking)
    {
        const int a = addSample();
        const int b = addSample();

        manager.deleteTask(a);
        manager.deleteTask(b);

        EXPECT_EQ(manager.taskCount(), 0u);
        EXPECT_THAT(repository.saved, IsEmpty());
        EXPECT_EQ(addSample(), 3);
    }

    // ==================================================================
    // Duplicate task ids
    // ==================================================================
    TEST_F(TaskManagerTest, NeverIssuesTheSameIdTwiceAcrossAddsDeletesAndImports)
    {
        std::set<int> issued;
        for (int i = 0; i < 50; ++i)
        {
            EXPECT_TRUE(issued.insert(addSample("task " + std::to_string(i))).second);
        }
        for (int id = 1; id <= 50; id += 3)
        {
            manager.deleteTask(id);
        }
        std::vector<Task> incoming;
        for (int i = 0; i < 10; ++i)
        {
            incoming.emplace_back(1, "imported " + std::to_string(i), ""); // all claim id 1
        }
        manager.importTasks(incoming);
        for (int i = 0; i < 10; ++i)
        {
            EXPECT_TRUE(issued.insert(addSample("later " + std::to_string(i))).second);
        }

        const std::vector<int> ids = idsOf(manager.getTasks());
        EXPECT_EQ(std::set<int>(ids.begin(), ids.end()).size(), ids.size()) << "ids must be unique";
    }

    TEST_F(TaskManagerTest, LoadKeepsTheFirstTaskWhenARepositoryReturnsRepeatedIds)
    {
        repository.initial.tasks.emplace_back(3, "First with id 3", "");
        repository.initial.tasks.emplace_back(3, "Second with id 3", "");
        repository.initial.tasks.emplace_back(4, "Unique", "");

        const auto warnings = manager.load();

        EXPECT_EQ(idsOf(manager.getTasks()), (Ids{3, 4}));
        EXPECT_EQ(manager.getTask(3)->getTitle(), "First with id 3");
        ASSERT_THAT(warnings, SizeIs(1)); // ASSERT: stop here, the next line indexes the vector
        EXPECT_THAT(warnings[0], ::testing::HasSubstr("3"));
    }

    TEST_F(TaskManagerTest, DeleteRemovesTheTaskForGoodEvenAfterALoadWithRepeatedIds)
    {
        repository.initial.tasks.emplace_back(3, "A", "");
        repository.initial.tasks.emplace_back(3, "B", "");
        manager.load();

        manager.deleteTask(3);

        EXPECT_FALSE(manager.getTask(3).has_value());
        EXPECT_EQ(manager.taskCount(), 0u);
    }

    // ==================================================================
    // Atomicity: a failed save changes nothing (strong exception guarantee)
    // ==================================================================
    struct MutatorCase
    {
        const char* name;
        std::function<void(TaskManager&)> mutate;
    };

    class TaskManagerFailedSaveTest : public ::testing::TestWithParam<MutatorCase>
    {
    protected:
        InMemoryRepository repository;
        TaskManager manager{repository};
    };

    TEST_P(TaskManagerFailedSaveTest, LeavesInMemoryStateExactlyAsItWas)
    {
        manager.addTask("First", "one", Priority::High, makeDate(2026, 1, 1));
        manager.addTask("Second", "two");
        const std::vector<Task> before = manager.getTasks();
        repository.failSaves = true;

        EXPECT_THROW(GetParam().mutate(manager), StorageError);

        ASSERT_EQ(manager.getTasks().size(), before.size());
        for (std::size_t i = 0; i < before.size(); ++i)
        {
            const Task& expected = before[i];
            const Task& actual = manager.getTasks()[i];
            EXPECT_EQ(actual.getId(), expected.getId());
            EXPECT_EQ(actual.getTitle(), expected.getTitle());
            EXPECT_EQ(actual.getDescription(), expected.getDescription());
            EXPECT_EQ(actual.getPriority(), expected.getPriority());
            EXPECT_EQ(actual.getDueDate(), expected.getDueDate());
            EXPECT_EQ(actual.isCompleted(), expected.isCompleted());
        }
    }

    INSTANTIATE_TEST_SUITE_P(
        EveryMutator, TaskManagerFailedSaveTest,
        ::testing::Values(
            MutatorCase{"Add", [](TaskManager& m) { m.addTask("New", ""); }},
            MutatorCase{"Complete", [](TaskManager& m) { m.completeTask(1); }},
            MutatorCase{"Update", [](TaskManager& m)
                        { m.updateTask(1, "Changed", "x", Priority::Low, std::nullopt); }},
            MutatorCase{"Delete", [](TaskManager& m) { m.deleteTask(2); }},
            MutatorCase{"Import", [](TaskManager& m)
                        { m.importTasks({Task(9, "Imported", "")}); }}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    // ==================================================================
    // Import
    // ==================================================================
    TEST_F(TaskManagerTest, ImportGivesFreshIdsAndKeepsEverythingElse)
    {
        addSample("existing");
        std::vector<Task> incoming;
        incoming.emplace_back(42, "Imported", "from file", Priority::High, makeDate(2026, 8, 8));
        incoming.back().setCompleted(true);
        incoming.emplace_back(42, "Second", "", Priority::Low);

        const auto summary = manager.importTasks(incoming);

        EXPECT_EQ(summary.imported, 2u);
        EXPECT_EQ(summary.duplicatesSkipped, 0u);
        EXPECT_EQ(idsOf(manager.getTasks()), (Ids{1, 2, 3}));
        const auto imported = manager.getTask(2);
        EXPECT_EQ(imported->getTitle(), "Imported");
        EXPECT_EQ(imported->getPriority(), Priority::High);
        EXPECT_EQ(imported->getDueDate(), makeDate(2026, 8, 8));
        EXPECT_TRUE(imported->isCompleted());
        EXPECT_EQ(repository.saved.size(), 3u) << "import must be persisted";
    }

    TEST_F(TaskManagerTest, ImportSkipsTasksIdenticalToExistingOnes)
    {
        manager.addTask("Same", "d", Priority::High, makeDate(2026, 1, 1));

        const auto summary = manager.importTasks({Task(7, "Same", "d", Priority::High, makeDate(2026, 1, 1))});

        EXPECT_EQ(summary.imported, 0u);
        EXPECT_EQ(summary.duplicatesSkipped, 1u);
        EXPECT_EQ(manager.taskCount(), 1u);
    }

    class TaskManagerImportNearDuplicateTest : public ::testing::TestWithParam<Task>
    {
    protected:
        InMemoryRepository repository;
        TaskManager manager{repository};
    };

    TEST_P(TaskManagerImportNearDuplicateTest, DifferingInAnyContentFieldIsNotADuplicate)
    {
        manager.addTask("Same", "d", Priority::High, makeDate(2026, 1, 1));

        const auto summary = manager.importTasks({GetParam()});

        EXPECT_EQ(summary.imported, 1u);
        EXPECT_EQ(manager.taskCount(), 2u);
    }

    INSTANTIATE_TEST_SUITE_P(
        OneFieldDiffers, TaskManagerImportNearDuplicateTest,
        ::testing::Values(Task(1, "Different", "d", Priority::High, makeDate(2026, 1, 1)),
                          Task(1, "Same", "different", Priority::High, makeDate(2026, 1, 1)),
                          Task(1, "Same", "d", Priority::Low, makeDate(2026, 1, 1)),
                          Task(1, "Same", "d", Priority::High, makeDate(2026, 1, 2)),
                          Task(1, "Same", "d", Priority::High)),
        [](const auto& paramInfo) { return "case" + std::to_string(paramInfo.index); });

    TEST_F(TaskManagerTest, ImportCollapsesRepeatsInsideTheIncomingBatch)
    {
        const auto summary = manager.importTasks({Task(1, "Twin", ""), Task(2, "Twin", ""), Task(3, "Other", "")});

        EXPECT_EQ(summary.imported, 2u);
        EXPECT_EQ(summary.duplicatesSkipped, 1u);
    }

    TEST_F(TaskManagerTest, ImportingTheSameBatchTwiceIsHarmlessAndSavesOnlyOnce)
    {
        const std::vector<Task> batch{Task(1, "A", ""), Task(2, "B", "")};
        manager.importTasks(batch);
        const int savesAfterFirst = repository.saveCount;

        const auto again = manager.importTasks(batch);

        EXPECT_EQ(again.imported, 0u);
        EXPECT_EQ(again.duplicatesSkipped, 2u);
        EXPECT_EQ(repository.saveCount, savesAfterFirst);
    }

    TEST_F(TaskManagerTest, ImportingNothingDoesNotSave)
    {
        const auto summary = manager.importTasks({});

        EXPECT_EQ(summary.imported, 0u);
        EXPECT_EQ(repository.saveCount, 0);
    }

    TEST_F(TaskManagerTest, ImportFailsCleanlyWhenIdsAreExhausted)
    {
        repository.initial.tasks.emplace_back(INT_MAX - 1, "Almost the last id", "");
        manager.load(); // next id is INT_MAX, which is reserved

        EXPECT_THROW(manager.importTasks({Task(1, "Needs an id", "")}), std::length_error);
        EXPECT_EQ(manager.taskCount(), 1u);
    }

    // ==================================================================
    // Query: filter, sort, search (one seeded data set, many questions)
    // ==================================================================
    //   id  title            description          priority  due         done
    //   1   Write report     quarterly numbers    Medium    2026-03-10  no
    //   2   Buy GROCERIES    milk                 Low       2026-01-05  no
    //   3   Fix bug          crash in parser      High      (none)      no
    //   4   Call mom         birthday report?     High      2026-02-01  yes
    //   5   Old chore        done already         Low       2026-01-05  yes
    class TaskManagerQueryTest : public ::testing::Test
    {
    protected:
        InMemoryRepository repository;
        TaskManager manager{repository};

        void SetUp() override
        {
            manager.addTask("Write report", "quarterly numbers", Priority::Medium, makeDate(2026, 3, 10));
            manager.addTask("Buy GROCERIES", "milk", Priority::Low, makeDate(2026, 1, 5));
            manager.addTask("Fix bug", "crash in parser", Priority::High);
            manager.addTask("Call mom", "birthday report?", Priority::High, makeDate(2026, 2, 1));
            manager.addTask("Old chore", "done already", Priority::Low, makeDate(2026, 1, 5));
            manager.completeTask(5);
            manager.completeTask(4);
        }
    };

    struct QueryCase
    {
        const char* name;
        TaskQuery query;
        Ids expectedIds;
    };

    TaskQuery makeQuery(std::optional<TaskStatus> status = std::nullopt,
                        std::optional<Priority> priority = std::nullopt, std::string keyword = "",
                        SortKey key = SortKey::Id, SortOrder order = SortOrder::Ascending)
    {
        TaskQuery query;
        query.status = status;
        query.priority = priority;
        query.keyword = std::move(keyword);
        query.sortKey = key;
        query.sortOrder = order;
        return query;
    }

    class TaskManagerQueryCaseTest : public TaskManagerQueryTest,
                                     public ::testing::WithParamInterface<QueryCase>
    {
    };

    TEST_P(TaskManagerQueryCaseTest, ReturnsTheExpectedTasksInTheExpectedOrder)
    {
        EXPECT_EQ(idsOf(manager.query(GetParam().query)), GetParam().expectedIds);
    }

    constexpr auto kAsc = SortOrder::Ascending;
    constexpr auto kDesc = SortOrder::Descending;

    INSTANTIATE_TEST_SUITE_P(
        FilterSortSearch, TaskManagerQueryCaseTest,
        ::testing::Values(
            // --- no criteria ---
            QueryCase{"EverythingInCreationOrder", makeQuery(), {1, 2, 3, 4, 5}},
            // --- status ---
            QueryCase{"OnlyCompleted", makeQuery(TaskStatus::Completed), {4, 5}},
            QueryCase{"OnlyPending", makeQuery(TaskStatus::Pending), {1, 2, 3}},
            // --- priority ---
            QueryCase{"OnlyHigh", makeQuery(std::nullopt, Priority::High), {3, 4}},
            QueryCase{"OnlyMedium", makeQuery(std::nullopt, Priority::Medium), {1}},
            QueryCase{"OnlyLow", makeQuery(std::nullopt, Priority::Low), {2, 5}},
            QueryCase{"HighAndPending", makeQuery(TaskStatus::Pending, Priority::High), {3}},
            QueryCase{"MediumAndCompletedMatchesNothing", makeQuery(TaskStatus::Completed, Priority::Medium), {}},
            // --- sort by priority (ties broken by id) ---
            QueryCase{"PriorityHighFirst", makeQuery(std::nullopt, std::nullopt, "", SortKey::Priority, kDesc),
                      {3, 4, 1, 2, 5}},
            QueryCase{"PriorityLowFirst", makeQuery(std::nullopt, std::nullopt, "", SortKey::Priority, kAsc),
                      {2, 5, 1, 3, 4}},
            // --- sort by due date: undated tasks are always last ---
            QueryCase{"DueDateEarliestFirst", makeQuery(std::nullopt, std::nullopt, "", SortKey::DueDate, kAsc),
                      {2, 5, 4, 1, 3}},
            QueryCase{"DueDateLatestFirst", makeQuery(std::nullopt, std::nullopt, "", SortKey::DueDate, kDesc),
                      {1, 4, 2, 5, 3}},
            // --- sort by id ---
            QueryCase{"IdDescending", makeQuery(std::nullopt, std::nullopt, "", SortKey::Id, kDesc),
                      {5, 4, 3, 2, 1}},
            // --- search: case-insensitive, title or description ---
            QueryCase{"KeywordInTitleLowerCase", makeQuery(std::nullopt, std::nullopt, "groceries"), {2}},
            QueryCase{"KeywordInTitleUpperCase", makeQuery(std::nullopt, std::nullopt, "GROCERIES"), {2}},
            QueryCase{"KeywordInDescription", makeQuery(std::nullopt, std::nullopt, "parser"), {3}},
            QueryCase{"KeywordInTitleOrDescription", makeQuery(std::nullopt, std::nullopt, "REPORT"), {1, 4}},
            QueryCase{"KeywordMatchesInTheMiddleOfAWord", makeQuery(std::nullopt, std::nullopt, "rocer"), {2}},
            QueryCase{"KeywordIsLiteralNotARegex", makeQuery(std::nullopt, std::nullopt, "report?"), {4}},
            QueryCase{"KeywordWithNoMatch", makeQuery(std::nullopt, std::nullopt, "zzz-nothing"), {}},
            QueryCase{"EmptyKeywordMatchesAll", makeQuery(std::nullopt, std::nullopt, ""), {1, 2, 3, 4, 5}},
            QueryCase{"KeywordLongerThanAnyText",
                      makeQuery(std::nullopt, std::nullopt, std::string(1000, 'x')), {}},
            // --- criteria combine with AND, then sort ---
            QueryCase{"KeywordAndStatus", makeQuery(TaskStatus::Pending, std::nullopt, "report"), {1}},
            QueryCase{"KeywordAndPriority", makeQuery(std::nullopt, Priority::High, "Report"), {4}},
            QueryCase{"KeywordThenSortedByDueDate",
                      makeQuery(std::nullopt, std::nullopt, "report", SortKey::DueDate, kAsc), {4, 1}}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    TEST_F(TaskManagerQueryTest, SearchTaskIsAShortcutForAKeywordQuery)
    {
        EXPECT_EQ(idsOf(manager.searchTask("report")), (Ids{1, 4}));
        EXPECT_EQ(manager.searchTask("").size(), 5u);
        EXPECT_THAT(manager.searchTask("nothing like this"), IsEmpty());
    }

    TEST_F(TaskManagerQueryTest, ResultsAreCopiesThatDoNotChangeWhenTheManagerDoes)
    {
        const std::vector<Task> snapshot = manager.query({});

        manager.deleteTask(1);
        manager.completeTask(2);

        EXPECT_EQ(snapshot.size(), 5u);
        EXPECT_FALSE(snapshot[1].isCompleted());
    }

    TEST_F(TaskManagerQueryTest, QueryNeverModifiesOrSavesAnything)
    {
        const int savesBefore = repository.saveCount;

        manager.query(makeQuery(TaskStatus::Pending, Priority::High, "bug", SortKey::DueDate, kDesc));

        EXPECT_EQ(repository.saveCount, savesBefore);
        EXPECT_EQ(manager.taskCount(), 5u);
    }

    TEST(TaskManagerEmptyQueryTest, QueryOnAnEmptyManagerReturnsNothing)
    {
        InMemoryRepository repository;
        TaskManager manager(repository);

        EXPECT_THAT(manager.query({}), IsEmpty());
        EXPECT_THAT(manager.searchTask("anything"), IsEmpty());
    }

    TEST(TaskManagerSortStabilityTest, TasksWithEqualDueDatesAreOrderedById)
    {
        InMemoryRepository repository;
        TaskManager manager(repository);
        for (int i = 0; i < 6; ++i)
        {
            manager.addTask("t" + std::to_string(i), "", Priority::Medium, makeDate(2026, 5, 5));
        }

        EXPECT_EQ(idsOf(manager.query(makeQuery(std::nullopt, std::nullopt, "", SortKey::DueDate, kDesc))),
                  (Ids{1, 2, 3, 4, 5, 6}));
    }
}
