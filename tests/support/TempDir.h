#ifndef TEMPDIR_H
#define TEMPDIR_H

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <system_error>

#include <gtest/gtest.h>

namespace testsupport
{
    // A private scratch directory that deletes itself (RAII). The name comes
    // from the running test plus a random suffix, so parallel test processes
    // never collide and a crashed run cannot poison the next one.
    class TempDir
    {
    private:
        std::filesystem::path m_path;

        static std::string uniqueName()
        {
            std::string name = "taskmgr_gtest_";
            if (const auto* info = ::testing::UnitTest::GetInstance()->current_test_info())
            {
                name += std::string(info->test_suite_name()) + "_" + info->name() + "_";
            }
            for (char& ch : name)
            {
                if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' ||
                    ch == '<' || ch == '>' || ch == '|')
                {
                    ch = '_';
                }
            }
            std::random_device device;
            std::ostringstream suffix;
            suffix << std::hex << device() << device();
            return name + suffix.str();
        }

    public:
        TempDir()
            : m_path(std::filesystem::temp_directory_path() / uniqueName())
        {
            std::filesystem::create_directories(m_path);
        }

        ~TempDir()
        {
            std::error_code ignored;
            std::filesystem::remove_all(m_path, ignored);
        }

        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        const std::filesystem::path& path() const { return m_path; }
        std::filesystem::path file(const std::string& name) const { return m_path / name; }
    };

    // Binary mode, so "\r\n" and embedded newlines are written/read untouched.
    inline void writeFile(const std::filesystem::path& path, const std::string& content)
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << content;
    }

    inline std::string readFile(const std::filesystem::path& path)
    {
        std::ifstream in(path, std::ios::binary);
        std::ostringstream buffer;
        buffer << in.rdbuf();
        return buffer.str();
    }

    inline std::filesystem::path withSuffix(std::filesystem::path path, const std::string& suffix)
    {
        path += suffix;
        return path;
    }

    // Base class for fixtures that need a scratch directory:
    //   class MyTest : public TempDirTest {};
    // SetUp/TearDown are automatic because TempDir lives as a member.
    class TempDirTest : public ::testing::Test
    {
    protected:
        TempDir dir;
    };
}

#endif // TEMPDIR_H
