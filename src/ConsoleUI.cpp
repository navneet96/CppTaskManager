#include "ConsoleUI.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <iostream>
#include <limits>
#include <system_error>

#include "StorageError.h"
#include "StringUtil.h"
#include "TaskCsv.h"

namespace
{
    constexpr int kLineWidth = 32;
    // Must match what a data file may contain, or such tasks could not be
    // selected in the UI at all.
    constexpr int kMaxTaskId = std::numeric_limits<int>::max();
    constexpr const char* kDefaultExportFile = "tasks_export.csv";

    using StringUtil::toLower;
    using StringUtil::trim;

    // Parses the whole string as an int (no trailing junk, no overflow).
    bool tryParseInt(const std::string& text, int& value)
    {
        const char* first = text.data();
        const char* last = first + text.size();
        const auto [ptr, ec] = std::from_chars(first, last, value);
        return ec == std::errc{} && ptr == last;
    }

    // Drag-and-drop in a terminal often wraps paths in quotes.
    std::string stripQuotes(std::string text)
    {
        if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        {
            text = text.substr(1, text.size() - 2);
        }
        return text;
    }

    std::string formatTask(const Task& task)
    {
        std::string line = "[" + std::to_string(task.getId()) + "] " +
                           (task.isCompleted() ? "[x] " : "[ ] ") +
                           "[" + toString(task.getPriority()) + "] " +
                           task.getTitle();
        if (task.getDueDate())
        {
            line += " (due " + task.getDueDate()->toString() + ")";
        }
        if (!task.getDescription().empty())
        {
            line += " - " + task.getDescription();
        }
        return line;
    }
}

ConsoleUI::ConsoleUI(TaskManager& manager)
    : m_manager(manager)
{
}

void ConsoleUI::printMenu() const
{
    const std::string border(kLineWidth, '=');

    std::cout << border << '\n'
              << "       C++ TASK MANAGER\n"
              << border << "\n\n"
              << " 1. Add Task\n"
              << " 2. View All Tasks\n"
              << " 3. Update Task\n"
              << " 4. Delete Task\n"
              << " 5. Mark Task Completed\n"
              << " 6. Search Task\n"
              << " 7. Filter Tasks (status / priority)\n"
              << " 8. Sort Tasks (priority / due date)\n"
              << " 9. Export Tasks to CSV\n"
              << "10. Import Tasks from CSV\n"
              << " 0. Exit\n\n";
}

void ConsoleUI::printTasks(const std::vector<Task>& tasks)
{
    if (tasks.empty())
    {
        std::cout << "No tasks found.\n";
        return;
    }
    for (const Task& task : tasks)
    {
        std::cout << formatTask(task) << '\n';
    }
}

std::string ConsoleUI::readLine(const std::string& prompt) const
{
    std::cout << prompt;

    std::string line;
    // getline (not cin >>) so spaces are kept and no '\n' is left behind.
    if (!std::getline(std::cin, line))
    {
        throw InputClosed();
    }
    return line;
}

int ConsoleUI::readIntInRange(const std::string& prompt, int minValue, int maxValue) const
{
    while (true)
    {
        const std::string line = trim(readLine(prompt));

        int value{};
        if (!tryParseInt(line, value))
        {
            std::cout << "Invalid number. Please try again.\n";
        }
        else if (value < minValue || value > maxValue)
        {
            std::cout << "Please enter a number between " << minValue
                      << " and " << maxValue << ".\n";
        }
        else
        {
            return value;
        }
    }
}

int ConsoleUI::readTaskId(const std::string& prompt) const
{
    return readIntInRange(prompt, 1, kMaxTaskId);
}

bool ConsoleUI::readYesNo(const std::string& prompt) const
{
    while (true)
    {
        const std::string answer = toLower(trim(readLine(prompt + " (y/n): ")));
        if (answer == "y" || answer == "yes")
        {
            return true;
        }
        if (answer == "n" || answer == "no")
        {
            return false;
        }
        std::cout << "Please answer y or n.\n";
    }
}

std::optional<Priority> ConsoleUI::readOptionalPriority(const std::string& prompt) const
{
    while (true)
    {
        const std::string answer = toLower(trim(readLine(prompt)));
        if (answer.empty())
        {
            return std::nullopt;
        }
        if (answer == "1" || answer == "l")
        {
            return Priority::Low;
        }
        if (answer == "2" || answer == "m")
        {
            return Priority::Medium;
        }
        if (answer == "3" || answer == "h")
        {
            return Priority::High;
        }
        if (const auto parsed = parsePriority(answer))
        {
            return parsed;
        }
        std::cout << "Invalid priority. Use low/medium/high (or 1/2/3).\n";
    }
}

std::optional<Date> ConsoleUI::readOptionalDate(const std::string& prompt) const
{
    while (true)
    {
        const std::string answer = trim(readLine(prompt));
        if (answer.empty())
        {
            return std::nullopt;
        }
        if (const auto date = Date::parse(answer))
        {
            return date;
        }
        std::cout << "Invalid date. Use YYYY-MM-DD (a real calendar date).\n";
    }
}

void ConsoleUI::runAction(const std::function<void()>& action)
{
    try
    {
        action();
    }
    catch (const StorageError& e)
    {
        std::cout << "\nStorage error: " << e.what()
                  << "\nNothing was changed.\n\n";
    }
    catch (const std::exception& e) // invalid_argument, out_of_range, ...
    {
        std::cout << "\nError: " << e.what() << "\n\n";
    }
}

void ConsoleUI::handleAdd()
{
    std::cout << '\n';
    const std::string title = readLine("Enter Title: ");
    const std::string description = readLine("Enter Description: ");
    const Priority priority =
        readOptionalPriority("Priority [low/medium/high, blank = medium]: ").value_or(Priority::Medium);
    const std::optional<Date> due = readOptionalDate("Due date [YYYY-MM-DD, blank = none]: ");

    runAction([&]
    {
        const int id = m_manager.addTask(title, description, priority, due);
        std::cout << "\nTask added successfully! (ID: " << id << ")\n\n";
    });
}

void ConsoleUI::handleView() const
{
    std::cout << '\n';
    printTasks(m_manager.getTasks());
    std::cout << '\n';
}

void ConsoleUI::handleUpdate()
{
    std::cout << '\n';
    const int id = readTaskId("Enter Task ID: ");

    const std::optional<Task> current = m_manager.getTask(id);
    if (!current)
    {
        std::cout << "\nError: Task not found: " << id << "\n\n";
        return;
    }

    std::cout << "Current: " << formatTask(*current) << "\n(leave a field blank to keep it)\n";

    std::string title = readLine("Enter New Title: ");
    if (trim(title).empty())
    {
        title = current->getTitle();
    }

    std::string description = readLine("Enter New Description: ");
    if (description.empty())
    {
        description = current->getDescription();
    }

    const Priority priority =
        readOptionalPriority("New Priority [low/medium/high]: ").value_or(current->getPriority());

    std::optional<Date> due = current->getDueDate();
    while (true)
    {
        const std::string answer = trim(readLine("New Due date [YYYY-MM-DD, 'none' to clear]: "));
        if (answer.empty())
        {
            break; // keep
        }
        if (toLower(answer) == "none")
        {
            due.reset();
            break;
        }
        if (const auto parsed = Date::parse(answer))
        {
            due = parsed;
            break;
        }
        std::cout << "Invalid date. Use YYYY-MM-DD (a real calendar date).\n";
    }

    runAction([&]
    {
        m_manager.updateTask(id, title, description, priority, due);
        std::cout << "\nTask updated successfully!\n\n";
    });
}

void ConsoleUI::handleDelete()
{
    std::cout << '\n';
    const int id = readTaskId("Enter Task ID: ");

    runAction([&]
    {
        m_manager.deleteTask(id);
        std::cout << "\nTask deleted successfully!\n\n";
    });
}

void ConsoleUI::handleComplete()
{
    std::cout << '\n';
    const int id = readTaskId("Enter Task ID: ");

    runAction([&]
    {
        m_manager.completeTask(id);
        std::cout << "\nTask marked as completed!\n\n";
    });
}

void ConsoleUI::handleSearch() const
{
    std::cout << '\n';
    const std::string keyword = readLine("Enter keyword: ");

    const auto results = m_manager.searchTask(keyword);
    std::cout << '\n';
    if (results.empty())
    {
        std::cout << "No matching tasks found.\n\n";
        return;
    }
    printTasks(results);
    std::cout << '\n';
}

void ConsoleUI::handleFilter() const
{
    std::cout << "\nStatus: 1) Any  2) Pending  3) Completed\n";
    const int statusChoice = readIntInRange("Choose status: ", 1, 3);

    TaskQuery criteria;
    if (statusChoice == 2)
    {
        criteria.status = TaskStatus::Pending;
    }
    else if (statusChoice == 3)
    {
        criteria.status = TaskStatus::Completed;
    }
    criteria.priority = readOptionalPriority("Priority [low/medium/high, blank = any]: ");

    std::cout << '\n';
    printTasks(m_manager.query(criteria));
    std::cout << '\n';
}

void ConsoleUI::handleSort() const
{
    std::cout << "\nSort by: 1) Priority  2) Due date\n";
    const int keyChoice = readIntInRange("Choose sort key: ", 1, 2);

    TaskQuery criteria;
    if (keyChoice == 1)
    {
        criteria.sortKey = SortKey::Priority;
        std::cout << "Order: 1) High first  2) Low first\n";
        const int order = readIntInRange("Choose order: ", 1, 2);
        criteria.sortOrder = (order == 1) ? SortOrder::Descending : SortOrder::Ascending;
    }
    else
    {
        criteria.sortKey = SortKey::DueDate;
        std::cout << "Order: 1) Earliest first  2) Latest first\n";
        const int order = readIntInRange("Choose order: ", 1, 2);
        criteria.sortOrder = (order == 1) ? SortOrder::Ascending : SortOrder::Descending;
    }

    std::cout << '\n';
    printTasks(m_manager.query(criteria));
    std::cout << '\n';
}

void ConsoleUI::handleExport() const
{
    std::cout << '\n';
    std::string path = stripQuotes(trim(
        readLine(std::string("Export file [blank = ") + kDefaultExportFile + "]: ")));
    if (path.empty())
    {
        path = kDefaultExportFile;
    }

    // error_code overload: the throwing overload would escape run() and
    // terminate the whole application over a bad path.
    std::error_code existsError;
    if (std::filesystem::exists(path, existsError) && !readYesNo("'" + path + "' exists. Overwrite?"))
    {
        std::cout << "\nExport cancelled.\n\n";
        return;
    }

    runAction([&]
    {
        TaskCsv::exportToFile(path, m_manager.getTasks());
        std::cout << "\nExported " << m_manager.taskCount() << " task(s) to '" << path << "'.\n\n";
    });
}

void ConsoleUI::handleImport()
{
    std::cout << '\n';
    const std::string path = stripQuotes(trim(readLine("Import file: ")));
    if (path.empty())
    {
        std::cout << "\nNo file given.\n\n";
        return;
    }

    runAction([&]
    {
        const LoadResult loaded = TaskCsv::importFromFile(path);
        for (const std::string& warning : loaded.warnings)
        {
            std::cout << "Warning: " << warning << '\n';
        }

        const auto summary = m_manager.importTasks(loaded.tasks);
        std::cout << "\nImported " << summary.imported << " task(s); "
                  << summary.duplicatesSkipped << " duplicate(s) skipped; "
                  << loaded.warnings.size() << " damaged record(s) ignored.\n\n";
    });
}

void ConsoleUI::run()
{
    try
    {
        int choice = -1;
        while (choice != 0)
        {
            printMenu();
            choice = readIntInRange("Enter your choice: ", 0, 10);

            switch (choice)
            {
            case 1:  handleAdd();      break;
            case 2:  handleView();     break;
            case 3:  handleUpdate();   break;
            case 4:  handleDelete();   break;
            case 5:  handleComplete(); break;
            case 6:  handleSearch();   break;
            case 7:  handleFilter();   break;
            case 8:  handleSort();     break;
            case 9:  handleExport();   break;
            case 10: handleImport();   break;
            case 0:  std::cout << "\nGoodbye!\n"; break;
            default: break; // unreachable: readIntInRange limits the range
            }
        }
    }
    catch (const InputClosed&)
    {
        // Input stream ended: leave the loop quietly.
        std::cout << "\nInput closed. Exiting.\n";
    }
}
