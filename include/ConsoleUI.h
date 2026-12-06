#ifndef CONSOLEUI_H
#define CONSOLEUI_H

#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "Priority.h"
#include "Task.h"
#include "TaskManager.h"

// Console front end. Owns no task data and does no file handling: it only
// talks to a TaskManager (and to TaskCsv for user-chosen export/import files).
class ConsoleUI
{
private:
    // Thrown when stdin ends (Ctrl+Z / Ctrl+D or closed pipe).
    class InputClosed : public std::runtime_error
    {
    public:
        InputClosed() : std::runtime_error("Input closed") {}
    };

    TaskManager& m_manager; // reference: the UI must not outlive the manager

    void printMenu() const;
    static void printTasks(const std::vector<Task>& tasks);

    // --- validated input helpers (all re-prompt until the input is valid) ---
    std::string readLine(const std::string& prompt) const;
    int readIntInRange(const std::string& prompt, int minValue, int maxValue) const;
    int readTaskId(const std::string& prompt) const;
    bool readYesNo(const std::string& prompt) const;
    std::optional<Priority> readOptionalPriority(const std::string& prompt) const;
    std::optional<Date> readOptionalDate(const std::string& prompt) const;

    // Runs a manager operation and turns exceptions into friendly messages.
    static void runAction(const std::function<void()>& action);

    void handleAdd();
    void handleView() const;
    void handleUpdate();
    void handleDelete();
    void handleComplete();
    void handleSearch() const;
    void handleFilter() const;
    void handleSort() const;
    void handleExport() const;
    void handleImport();

public:
    explicit ConsoleUI(TaskManager& manager);

    // Runs the menu loop until the user chooses 0 or input ends.
    void run();
};

#endif // CONSOLEUI_H
