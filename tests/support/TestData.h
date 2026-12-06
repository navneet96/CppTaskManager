#ifndef TESTDATA_H
#define TESTDATA_H

#include <stdexcept>
#include <string>
#include <vector>

#include "Date.h"
#include "Task.h"
#include "TaskCsv.h"

// Small builders shared by the test suites. Keeping them in one place means a
// test body can say *what* it needs ("a High priority task due on ...") rather
// than repeating how to construct it.
namespace testsupport
{
    // Date::create returns an optional; tests only ever pass real dates.
    inline Date makeDate(int year, int month, int day)
    {
        const auto date = Date::create(year, month, day);
        if (!date)
        {
            throw std::logic_error("test bug: invalid date");
        }
        return *date;
    }

    inline std::vector<int> idsOf(const std::vector<Task>& tasks)
    {
        std::vector<int> ids;
        ids.reserve(tasks.size());
        for (const Task& task : tasks)
        {
            ids.push_back(task.getId());
        }
        return ids;
    }

    // Tasks chosen to be awkward for a CSV file: commas, quotes, line breaks,
    // CRLF, leading/trailing spaces, gaps in the ids.
    inline std::vector<Task> sampleTasks()
    {
        std::vector<Task> tasks;
        tasks.emplace_back(1, "Buy milk, eggs", "He said \"hurry\"", Priority::High,
                           makeDate(2026, 12, 31));
        tasks.emplace_back(2, "Plain", "", Priority::Low);
        tasks.emplace_back(5, "Multi", "line one\nline two\r\nline three", Priority::Medium,
                           makeDate(2027, 1, 2));
        tasks.back().setCompleted(true);
        tasks.emplace_back(7, "Spaces", " lead and trail ");
        return tasks;
    }

    inline std::string csvHeader()
    {
        return TaskCsv::kHeader;
    }

    // Header line plus the given record lines, each terminated by '\n'.
    inline std::string csvFile(const std::vector<std::string>& recordLines)
    {
        std::string text = csvHeader() + "\n";
        for (const std::string& line : recordLines)
        {
            text += line + "\n";
        }
        return text;
    }
}

#endif // TESTDATA_H
