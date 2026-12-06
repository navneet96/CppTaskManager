// Integration tests for file storage: FileTaskRepository + TaskCsv working
// against the real file system (a private temporary directory per test).
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "FileTaskRepository.h"
#include "StorageError.h"
#include "TaskCsv.h"
#include "TempDir.h"
#include "TestData.h"

namespace fs = std::filesystem;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
using testsupport::csvFile;
using testsupport::csvHeader;
using testsupport::idsOf;
using testsupport::readFile;
using testsupport::sampleTasks;
using testsupport::withSuffix;
using testsupport::writeFile;

namespace
{
    // Fixture: a scratch directory (from TempDirTest) and a data-file path in it.
    class FileStorageTest : public testsupport::TempDirTest
    {
    protected:
        fs::path path = dir.file("tasks.csv");

        LoadResult loadFromDisk() { return FileTaskRepository(path).load(); }
    };

    // ==================================================================
    // Missing and empty files
    // ==================================================================
    TEST_F(FileStorageTest, MissingFileMeansNoTasksAndNoWarnings)
    {
        const LoadResult result = loadFromDisk();

        EXPECT_THAT(result.tasks, IsEmpty());
        EXPECT_THAT(result.warnings, IsEmpty());
    }

    TEST_F(FileStorageTest, LoadingAMissingFileDoesNotCreateIt)
    {
        loadFromDisk();

        EXPECT_FALSE(fs::exists(path));
    }

    TEST_F(FileStorageTest, ZeroByteFileMeansNoTasksAndNoWarnings)
    {
        writeFile(path, "");

        const LoadResult result = loadFromDisk();

        EXPECT_THAT(result.tasks, IsEmpty());
        EXPECT_THAT(result.warnings, IsEmpty());
        EXPECT_TRUE(fs::exists(path)) << "an empty file is valid and must be left alone";
    }

    TEST_F(FileStorageTest, HeaderOnlyFileMeansNoTasksAndNoWarnings)
    {
        writeFile(path, csvHeader() + "\n");

        const LoadResult result = loadFromDisk();

        EXPECT_THAT(result.tasks, IsEmpty());
        EXPECT_THAT(result.warnings, IsEmpty());
    }

    // ==================================================================
    // Corrupted files: never destroyed, never crash the app
    // ==================================================================
    struct CorruptFileCase
    {
        const char* name;
        std::string content;
    };

    class FileStorageCorruptTest : public FileStorageTest,
                                   public ::testing::WithParamInterface<CorruptFileCase>
    {
    };

    TEST_P(FileStorageCorruptTest, IsMovedAsideAndLoadingContinuesWithAnEmptyList)
    {
        writeFile(path, GetParam().content);

        const LoadResult result = loadFromDisk();

        EXPECT_THAT(result.tasks, IsEmpty());
        ASSERT_EQ(result.warnings.size(), 1u);
        EXPECT_THAT(result.warnings[0], HasSubstr(".corrupt"));
        EXPECT_FALSE(fs::exists(path)) << "the damaged file must not stay in the way";
        EXPECT_EQ(readFile(withSuffix(path, ".corrupt")), GetParam().content)
            << "the user's bytes must be preserved exactly";
    }

    INSTANTIATE_TEST_SUITE_P(
        NotATaskFile, FileStorageCorruptTest,
        ::testing::Values(
            CorruptFileCase{"PlainText", "garbage garbage\n"},
            CorruptFileCase{"BinaryJunk", std::string("\x01\x02\xFF\xFE binary junk\0\0", 20)},
            CorruptFileCase{"Json", "{\"tasks\": []}\n"},
            CorruptFileCase{"WrongHeader", "name,done\nbuy milk,no\n"},
            CorruptFileCase{"TruncatedHeader", "id,tit"},
            CorruptFileCase{"WhitespaceOnly", "\n\n  \n"},
            CorruptFileCase{"HeaderWithUnterminatedQuote", "\"id,title,description,status,priority,due_date\n"}),
        [](const auto& paramInfo) { return std::string(paramInfo.param.name); });

    TEST_F(FileStorageTest, AfterCorruptionTheNextSaveCreatesAFreshValidFile)
    {
        writeFile(path, "garbage\n");
        FileTaskRepository repository(path);
        repository.load();

        repository.save(sampleTasks());

        EXPECT_EQ(repository.load().tasks.size(), sampleTasks().size());
        EXPECT_EQ(readFile(withSuffix(path, ".corrupt")), "garbage\n");
    }

    // ==================================================================
    // Partially damaged files: good records load, original kept as .bak
    // ==================================================================
    TEST_F(FileStorageTest, DamagedRecordsAreSkippedWithWarningsAndGoodOnesLoad)
    {
        writeFile(path, csvFile({"1,Good,,pending,High,", "oops", "3,Also good,,completed,Low,"}));

        const LoadResult result = loadFromDisk();

        EXPECT_EQ(idsOf(result.tasks), (std::vector<int>{1, 3}));
        EXPECT_EQ(result.warnings.size(), 2u) << "one for the bad record, one about the backup";
    }

    TEST_F(FileStorageTest, TheOriginalOfAPartiallyDamagedFileIsBackedUpBeforeItCanBeOverwritten)
    {
        const std::string original = csvFile({"1,Good,,pending,High,", "oops"});
        writeFile(path, original);
        FileTaskRepository repository(path);

        const LoadResult result = repository.load();
        repository.save(result.tasks); // the app's next save drops the bad record

        EXPECT_EQ(readFile(withSuffix(path, ".bak")), original);
        EXPECT_THAT(result.warnings.back(), HasSubstr(".bak"));
        EXPECT_TRUE(FileTaskRepository(path).load().warnings.empty()) << "the rewritten file is clean";
    }

    TEST_F(FileStorageTest, ACleanFileIsNeverBackedUpOrModifiedByLoading)
    {
        const std::string original = csvFile({"1,Good,,pending,High,"});
        writeFile(path, original);

        loadFromDisk();

        EXPECT_FALSE(fs::exists(withSuffix(path, ".bak")));
        EXPECT_FALSE(fs::exists(withSuffix(path, ".corrupt")));
        EXPECT_EQ(readFile(path), original);
    }

    TEST_F(FileStorageTest, RepeatedIdsInTheFileKeepTheFirstRecord)
    {
        writeFile(path, csvFile({"1,First,,pending,Low,", "1,Second,,pending,Low,"}));

        const LoadResult result = loadFromDisk();

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.tasks[0].getTitle(), "First");
        EXPECT_FALSE(result.warnings.empty());
    }

    TEST_F(FileStorageTest, FilesEditedOnWindowsLoadFine)
    {
        writeFile(path, "\xEF\xBB\xBF" + csvHeader() + "\r\n1,Edited in a spreadsheet,,pending,Low,\r\n");

        const LoadResult result = loadFromDisk();

        ASSERT_EQ(result.tasks.size(), 1u);
        EXPECT_THAT(result.warnings, IsEmpty());
    }

    // ==================================================================
    // Paths that are not files
    // ==================================================================
    TEST_F(FileStorageTest, LoadingADirectoryThrowsStorageError)
    {
        EXPECT_THROW(FileTaskRepository(dir.path()).load(), StorageError);
    }

    TEST_F(FileStorageTest, SavingOverADirectoryThrowsStorageErrorAndLeavesNoTempFile)
    {
        fs::create_directories(path);

        EXPECT_THROW(FileTaskRepository(path).save(sampleTasks()), StorageError);

        EXPECT_FALSE(fs::exists(withSuffix(path, ".tmp")));
        EXPECT_TRUE(fs::is_directory(path));
    }

    TEST_F(FileStorageTest, SavingBelowAFileThrowsStorageError)
    {
        writeFile(dir.file("not_a_folder"), "x");

        EXPECT_THROW(FileTaskRepository(dir.file("not_a_folder") / "tasks.csv").save(sampleTasks()),
                     StorageError);
    }

    TEST_F(FileStorageTest, PathAccessorReturnsTheConfiguredPath)
    {
        EXPECT_EQ(FileTaskRepository(path).path(), path);
    }

    // ==================================================================
    // Saving
    // ==================================================================
    TEST_F(FileStorageTest, SaveCreatesMissingFoldersAndLeavesNoTempFile)
    {
        const fs::path nested = dir.file("nested") / "deeper" / "tasks.csv";

        FileTaskRepository(nested).save(sampleTasks());

        EXPECT_TRUE(fs::exists(nested));
        EXPECT_FALSE(fs::exists(withSuffix(nested, ".tmp")));
    }

    TEST_F(FileStorageTest, SaveThenLoadReturnsTheSameTasks)
    {
        FileTaskRepository repository(path);
        const std::vector<Task> original = sampleTasks();

        repository.save(original);
        const LoadResult loaded = repository.load();

        EXPECT_THAT(loaded.warnings, IsEmpty());
        ASSERT_EQ(loaded.tasks.size(), original.size());
        for (std::size_t i = 0; i < original.size(); ++i)
        {
            EXPECT_EQ(loaded.tasks[i].getId(), original[i].getId());
            EXPECT_EQ(loaded.tasks[i].getTitle(), original[i].getTitle());
            EXPECT_EQ(loaded.tasks[i].getDescription(), original[i].getDescription());
            EXPECT_EQ(loaded.tasks[i].isCompleted(), original[i].isCompleted());
            EXPECT_EQ(loaded.tasks[i].getPriority(), original[i].getPriority());
            EXPECT_EQ(loaded.tasks[i].getDueDate(), original[i].getDueDate());
        }
    }

    TEST_F(FileStorageTest, SaveReplacesThePreviousContent)
    {
        FileTaskRepository repository(path);
        repository.save(sampleTasks());

        repository.save({});

        EXPECT_THAT(repository.load().tasks, IsEmpty());
        EXPECT_EQ(readFile(path), csvHeader() + "\n");
    }

    TEST_F(FileStorageTest, LineBreaksInsideTextAreWrittenByteForByte)
    {
        std::vector<Task> tasks;
        tasks.emplace_back(1, "Windows text", "line one\r\nline two");

        FileTaskRepository(path).save(tasks);

        // Binary mode: the CRLF is kept as-is instead of becoming "\r\r\n".
        EXPECT_THAT(readFile(path), HasSubstr("\"line one\r\nline two\""));
    }

    TEST_F(FileStorageTest, AFailedSaveLeavesTheExistingFileUntouched)
    {
        FileTaskRepository repository(path);
        repository.save(sampleTasks());
        const std::string before = readFile(path);
        fs::create_directory(withSuffix(path, ".tmp")); // the temp file can no longer be created

        EXPECT_THROW(repository.save({}), StorageError);

        EXPECT_EQ(readFile(path), before) << "saving is atomic: old data survives a failed save";
    }

#ifdef _WIN32
    // Windows can refuse to replace a file that another program (virus scanner,
    // search indexer, backup tool) has open. These tests reproduce that
    // deterministically by holding the data file open with sharing disabled.
    class ExclusiveFileLock
    {
    private:
        HANDLE m_handle;

    public:
        explicit ExclusiveFileLock(const fs::path& file)
            : m_handle(CreateFileW(file.c_str(), GENERIC_READ, /*share nothing*/ 0, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr))
        {
        }
        ~ExclusiveFileLock() { release(); }
        ExclusiveFileLock(const ExclusiveFileLock&) = delete;
        ExclusiveFileLock& operator=(const ExclusiveFileLock&) = delete;

        bool locked() const { return m_handle != INVALID_HANDLE_VALUE; }

        void release()
        {
            if (locked())
            {
                CloseHandle(m_handle);
                m_handle = INVALID_HANDLE_VALUE;
            }
        }
    };

    TEST_F(FileStorageTest, SaveWaitsOutAShortLockOnTheDataFile)
    {
        FileTaskRepository repository(path);
        repository.save({Task(1, "old", "")});
        ExclusiveFileLock lock(path);
        ASSERT_TRUE(lock.locked());
        // Another "program" lets go after 40 ms; the retry budget is ~225 ms.
        // (jthread joins on scope exit, even if an assertion below fails.)
        std::jthread unlocker([&lock] {
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            lock.release();
        });

        EXPECT_NO_THROW(repository.save(sampleTasks()));

        unlocker.join();
        EXPECT_EQ(repository.load().tasks.size(), sampleTasks().size());
    }

    TEST_F(FileStorageTest, SaveGivesUpCleanlyWhenTheDataFileStaysLocked)
    {
        FileTaskRepository repository(path);
        repository.save({Task(1, "old", "")});
        {
            ExclusiveFileLock lock(path); // never released inside this scope
            ASSERT_TRUE(lock.locked());

            EXPECT_THROW(repository.save(sampleTasks()), StorageError);
            EXPECT_FALSE(fs::exists(withSuffix(path, ".tmp"))) << "no temp file may be left behind";
        }

        // Lock released: the old data must be intact, and saving works again.
        ASSERT_EQ(repository.load().tasks.size(), 1u);
        EXPECT_EQ(repository.load().tasks[0].getTitle(), "old");
        EXPECT_NO_THROW(repository.save(sampleTasks()));
    }
#endif

    TEST_F(FileStorageTest, FiveThousandTasksRoundTrip)
    {
        std::vector<Task> tasks;
        for (int id = 1; id <= 5000; ++id)
        {
            tasks.emplace_back(id, "Task number " + std::to_string(id), "details, with comma");
        }
        FileTaskRepository repository(path);

        repository.save(tasks);
        const LoadResult loaded = repository.load();

        EXPECT_EQ(loaded.tasks.size(), 5000u);
        EXPECT_THAT(loaded.warnings, IsEmpty());
    }

    // ==================================================================
    // TaskCsv file helpers used for export / import
    // ==================================================================
    TEST_F(FileStorageTest, ExportThenImportRoundTrips)
    {
        const fs::path file = dir.file("export.csv");

        TaskCsv::exportToFile(file, sampleTasks());
        const LoadResult imported = TaskCsv::importFromFile(file);

        EXPECT_EQ(imported.tasks.size(), sampleTasks().size());
        EXPECT_THAT(imported.warnings, IsEmpty());
        EXPECT_FALSE(fs::exists(withSuffix(file, ".tmp")));
    }

    TEST_F(FileStorageTest, ExportReplacesAnExistingFileAndCreatesFolders)
    {
        const fs::path file = dir.file("out") / "sub" / "export.csv";
        TaskCsv::exportToFile(file, sampleTasks());

        TaskCsv::exportToFile(file, {});

        EXPECT_EQ(readFile(file), csvHeader() + "\n");
    }

    TEST_F(FileStorageTest, ImportOfAMissingFileThrowsStorageError)
    {
        EXPECT_THROW(TaskCsv::importFromFile(dir.file("nope.csv")), StorageError);
    }

    TEST_F(FileStorageTest, ImportOfADirectoryThrowsStorageError)
    {
        EXPECT_THROW(TaskCsv::importFromFile(dir.path()), StorageError);
    }

    TEST_F(FileStorageTest, ImportOfAFileWithAnUnknownHeaderThrowsStorageError)
    {
        writeFile(path, "not,a,task,file\n1,2,3,4\n");

        EXPECT_THROW(TaskCsv::importFromFile(path), StorageError);
    }

    TEST_F(FileStorageTest, ImportOfAnEmptyFileGivesNothing)
    {
        writeFile(path, "");

        const LoadResult result = TaskCsv::importFromFile(path);

        EXPECT_THAT(result.tasks, IsEmpty());
        EXPECT_THAT(result.warnings, IsEmpty());
    }

    TEST_F(FileStorageTest, ImportKeepsGoodRecordsAndWarnsAboutBadOnes)
    {
        writeFile(path, csvFile({"1,Good one,,pending,High,", "2,,broken,pending,High,"}));

        const LoadResult result = TaskCsv::importFromFile(path);

        EXPECT_EQ(result.tasks.size(), 1u);
        EXPECT_EQ(result.warnings.size(), 1u);
    }

    TEST_F(FileStorageTest, ImportRefusesFilesLargerThanTheSizeLimit)
    {
        constexpr std::size_t kLimit = 16u * 1024u * 1024u;

        writeFile(path, std::string(kLimit + 1, 'x'));

        EXPECT_THROW(TaskCsv::importFromFile(path), StorageError);
    }

    TEST_F(FileStorageTest, ExportBelowAFileThrowsStorageError)
    {
        writeFile(dir.file("not_a_folder"), "x");

        EXPECT_THROW(TaskCsv::exportToFile(dir.file("not_a_folder") / "x.csv", sampleTasks()), StorageError);
    }
}
