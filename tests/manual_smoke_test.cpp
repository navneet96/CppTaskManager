#include <iostream>
#include <stdexcept>
#include "Task.h"
#include "TaskManager.h"
 
int main()
{
    Task task(
        1,
        "Learn C++20",
        "Practice OOP and STL"
    );
 
    std::cout << "Task ID: "
              << task.getId() << '\n';
 
    std::cout << "Task Title: "
              << task.getTitle() << '\n';
 
    std::cout << "Description: "
              << task.getDescription() << '\n';
 
    std::cout << "Completed: "
              << (task.isCompleted() ? "Yes" : "No")
              << '\n';
 
    task.markCompleted();
 
    std::cout << "Updated Status: "
              << (task.isCompleted() ? "Yes" : "No")
              << '\n';
 
    try
    {
        Task invalidTask(2, "", "This should fail");
    }
    catch (const std::invalid_argument& e)
    {
        std::cout << "Constructor rejected: " << e.what() << '\n';
    }

    for (const std::string badTitle : {"", "   ", "\t\n"})
    {
        try
        {
            task.setTitle(badTitle);
            std::cout << "setTitle ACCEPTED (unexpected)\n";
        }
        catch (const std::invalid_argument& e)
        {
            std::cout << "setTitle rejected: " << e.what() << '\n';
        }
    }

    task.setTitle("  hello  ");
    std::cout << "Accepted with spaces: [" << task.getTitle() << "]\n";
    task.setTitle("Learn C++20");

    std::cout << "Title is still: " << task.getTitle() << '\n';

    // --- TaskManager::addTask ---
    TaskManager manager;

    manager.displayTasks(); // empty-list case

    std::cout << "Added task, id = "
              << manager.addTask("Learn C++20", "Practice OOP and STL") << '\n';
    std::cout << "Added task, id = "
              << manager.addTask("Write TaskManager", "Milestone 2") << '\n';

    try
    {
        manager.addTask("   ", "Blank title should be rejected");
        std::cout << "Blank title ACCEPTED (unexpected)\n";
    }
    catch (const std::invalid_argument& e)
    {
        std::cout << "Rejected: " << e.what() << '\n';
    }

    // Expect id 3: the failed add above must not have consumed an ID.
    std::cout << "Added task, id = "
              << manager.addTask("After failure", "ID should be 3") << '\n';

    manager.displayTasks();

    // --- completeTask / updateTask ---
    manager.completeTask(2);
    std::cout << "After completeTask(2):\n";
    manager.displayTasks();

    try
    {
        manager.completeTask(99);
    }
    catch (const std::out_of_range& e)
    {
        std::cout << "completeTask rejected: " << e.what() << '\n';
    }

    manager.updateTask(1, "Master C++20", "Updated description");
    std::cout << "After updateTask(1):\n";
    manager.displayTasks();

    try
    {
        manager.updateTask(1, "  ", "Should not be applied");
    }
    catch (const std::invalid_argument& e)
    {
        std::cout << "updateTask rejected: " << e.what() << '\n';
    }
    std::cout << "After failed update (task 1 must be unchanged):\n";
    manager.displayTasks();

    // --- deleteTask ---
    manager.deleteTask(2);
    std::cout << "After deleteTask(2):\n";
    manager.displayTasks();

    try
    {
        manager.deleteTask(99);
    }
    catch (const std::out_of_range& e)
    {
        std::cout << "deleteTask rejected: " << e.what() << '\n';
    }

    // Expect id 4: deleted ids are never reused.
    std::cout << "Added task, id = "
              << manager.addTask("After delete", "ID should be 4") << '\n';
    manager.displayTasks();

    // --- searchTask ---
    for (const std::string keyword : {"master", "AFTER", "nothing-matches"})
    {
        const auto results = manager.searchTask(keyword);
        std::cout << "Search \"" << keyword << "\": " << results.size() << " match(es)\n";
        for (const Task* task : results)
        {
            std::cout << "  [" << task->getId() << "] " << task->getTitle() << '\n';
        }
    }

    return 0;
}