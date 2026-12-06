// Black-box tests: the real TaskManager executable is started as a separate
// process, "typed at" through a redirected stdin, and judged only by what it
// prints, its exit code and the files it leaves behind. This is the only place
// where main() and the command-line handling are exercised.
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "ScopedStdio.h"
#include "TempDir.h"
#include "TestData.h"

#ifndef TASKMANAGER_EXE
#error "TASKMANAGER_EXE must be defined by CMake (path of the TaskManager executable)"
#endif

namespace fs = std::filesystem;
using ::testing::HasSubstr;
using testsupport::readFile;
using testsupport::withSuffix;
using testsupport::writeFile;

namespace
{
    struct CliResult
    {
        int exitCode;
        std::string output; // stdout and stderr together
    };

    std::string quote(const std::string& text)
    {
        return "\"" + text + "\"";
    }

    class CliProcessTest : public testsupport::TempDirTest
    {
    protected:
        fs::path dataFile = dir.file("data.csv");

        // Declared after `dir` (in the base class) so it is destroyed first:
        // the working directory is restored before the folder is deleted.
        testsupport::ScopedCurrentPath inScratchDir{dir.path()};

        CliResult run(const std::vector<std::string>& args, const std::string& input)
        {
            const fs::path inputFile = dir.file("cli_input.txt");
            const fs::path outputFile = dir.file("cli_output.txt");
            writeFile(inputFile, input);

            std::string command = quote(fs::path(TASKMANAGER_EXE).make_preferred().string());
            for (const std::string& arg : args)
            {
                command += " " + quote(arg);
            }
            command += " < " + quote(inputFile.string()) + " > " + quote(outputFile.string()) + " 2>&1";
#ifdef _WIN32
            command = quote(command); // cmd.exe strips one outer pair of quotes
#endif
            const int status = std::system(command.c_str());
#ifdef _WIN32
            const int exitCode = status;
#else
            const int exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
            return {exitCode, readFile(outputFile)};
        }
    };

    TEST_F(CliProcessTest, StartsShowsTheMenuAndExitsWithCodeZero)
    {
        const CliResult result = run({dataFile.string()}, "0\n");

        EXPECT_EQ(result.exitCode, 0);
        EXPECT_THAT(result.output, HasSubstr("Loaded 0 task(s)"));
        EXPECT_THAT(result.output, HasSubstr("C++ TASK MANAGER"));
        EXPECT_THAT(result.output, HasSubstr("Goodbye!"));
    }

    TEST_F(CliProcessTest, TasksAddedInOneRunAreLoadedByTheNextRun)
    {
        const CliResult first = run({dataFile.string()}, "1\nCLI task\ndesc\nhigh\n2030-01-02\n0\n");
        ASSERT_EQ(first.exitCode, 0);
        ASSERT_TRUE(fs::exists(dataFile));

        const CliResult second = run({dataFile.string()}, "2\n0\n");

        EXPECT_EQ(second.exitCode, 0);
        EXPECT_THAT(second.output, HasSubstr("Loaded 1 task(s)"));
        EXPECT_THAT(second.output, HasSubstr("[1] [ ] [High] CLI task (due 2030-01-02) - desc"));
    }

    TEST_F(CliProcessTest, WithoutAnArgumentTheDataFileIsTasksCsvInTheWorkingDirectory)
    {
        const CliResult result = run({}, "1\nDefault location\n\n\n\n0\n");

        EXPECT_EQ(result.exitCode, 0);
        EXPECT_THAT(result.output, HasSubstr("'tasks.csv'"));
        EXPECT_TRUE(fs::exists(dir.file("tasks.csv")));
    }

    TEST_F(CliProcessTest, ACorruptedDataFileIsBackedUpAndTheAppStillStarts)
    {
        writeFile(dataFile, "this is not a task file\n");

        const CliResult result = run({dataFile.string()}, "0\n");

        EXPECT_EQ(result.exitCode, 0);
        EXPECT_THAT(result.output, HasSubstr("Warning:"));
        EXPECT_THAT(result.output, HasSubstr("Loaded 0 task(s)"));
        EXPECT_EQ(readFile(withSuffix(dataFile, ".corrupt")), "this is not a task file\n");
    }

    TEST_F(CliProcessTest, DamagedRecordsAreReportedAtStartup)
    {
        writeFile(dataFile, testsupport::csvFile({"1,Good,,pending,Low,", "broken"}));

        const CliResult result = run({dataFile.string()}, "0\n");

        EXPECT_EQ(result.exitCode, 0);
        EXPECT_THAT(result.output, HasSubstr("Warning: Record 3 skipped"));
        EXPECT_THAT(result.output, HasSubstr("Loaded 1 task(s)"));
    }

    TEST_F(CliProcessTest, ADataFilePathThatIsADirectoryIsAFatalErrorWithExitCodeOne)
    {
        fs::create_directories(dataFile);

        const CliResult result = run({dataFile.string()}, "0\n");

        EXPECT_EQ(result.exitCode, 1);
        EXPECT_THAT(result.output, HasSubstr("Fatal error"));
    }

    TEST_F(CliProcessTest, ClosingStandardInputEndsTheProgramCleanly)
    {
        const CliResult result = run({dataFile.string()}, "");

        EXPECT_EQ(result.exitCode, 0);
        EXPECT_THAT(result.output, HasSubstr("Input closed. Exiting."));
    }
}
