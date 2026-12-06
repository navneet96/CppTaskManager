#ifndef SCOPEDSTDIO_H
#define SCOPEDSTDIO_H

#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>

namespace testsupport
{
    // Temporarily replaces std::cin / std::cout with in-memory streams so a
    // console program can be "typed at" and its output captured. Everything is
    // restored in the destructor (RAII), even if the test fails early.
    class ScopedStdio
    {
    private:
        std::istringstream m_input;
        std::ostringstream m_output;
        std::streambuf* m_oldIn;
        std::streambuf* m_oldOut;

    public:
        explicit ScopedStdio(const std::string& input)
            : m_input(input),
              m_oldIn(std::cin.rdbuf(m_input.rdbuf())),
              m_oldOut(std::cout.rdbuf(m_output.rdbuf()))
        {
        }

        ~ScopedStdio()
        {
            std::cin.rdbuf(m_oldIn);
            std::cout.rdbuf(m_oldOut);
            std::cin.clear(); // reading to EOF leaves failbit set
        }

        ScopedStdio(const ScopedStdio&) = delete;
        ScopedStdio& operator=(const ScopedStdio&) = delete;

        std::string output() const { return m_output.str(); }
    };

    // Changes the working directory for one scope (some code writes to
    // relative paths such as "tasks_export.csv").
    class ScopedCurrentPath
    {
    private:
        std::filesystem::path m_previous;

    public:
        explicit ScopedCurrentPath(const std::filesystem::path& newPath)
            : m_previous(std::filesystem::current_path())
        {
            std::filesystem::current_path(newPath);
        }

        ~ScopedCurrentPath()
        {
            std::error_code ignored;
            std::filesystem::current_path(m_previous, ignored);
        }

        ScopedCurrentPath(const ScopedCurrentPath&) = delete;
        ScopedCurrentPath& operator=(const ScopedCurrentPath&) = delete;
    };
}

#endif // SCOPEDSTDIO_H
