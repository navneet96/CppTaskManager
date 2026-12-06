#include <exception>
#include <iostream>
#include <string>

#include "ConsoleUI.h"
#include "FileTaskRepository.h"
#include "TaskManager.h"

// Composition root: the only place that knows which concrete classes are used.
int main(int argc, char* argv[])
{
    try
    {
        // Optional argument: path of the data file (default: tasks.csv in the
        // current directory).
        const std::string dataFile = (argc > 1) ? argv[1] : "tasks.csv";

        FileTaskRepository repository(dataFile);
        TaskManager manager(repository);

        for (const std::string& warning : manager.load())
        {
            std::cout << "Warning: " << warning << '\n';
        }
        std::cout << "Loaded " << manager.taskCount() << " task(s) from '" << dataFile << "'.\n\n";

        ConsoleUI ui(manager);
        ui.run();
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Fatal error: " << e.what() << '\n';
        return 1;
    }
}
