#include "FileTaskRepository.h"

#include <fstream>
#include <system_error>

#include "StorageError.h"
#include "TaskCsv.h"

FileTaskRepository::FileTaskRepository(std::filesystem::path path)
    : m_path(std::move(path))
{
}

const std::filesystem::path& FileTaskRepository::path() const
{
    return m_path;
}

LoadResult FileTaskRepository::load()
{
    namespace fs = std::filesystem;

    std::error_code ec;
    const fs::file_status status = fs::status(m_path, ec);
    if (status.type() == fs::file_type::not_found)
    {
        return {}; // first run: nothing saved yet
    }
    if (ec)
    {
        // E.g. access denied. Treating this as "no file" would let the next
        // save silently overwrite data we merely failed to look at.
        throw StorageError("Cannot access '" + m_path.string() + "': " + ec.message());
    }
    if (status.type() != fs::file_type::regular)
    {
        throw StorageError("'" + m_path.string() + "' is not a regular file");
    }

    std::ifstream in(m_path, std::ios::binary);
    if (!in)
    {
        throw StorageError("Cannot open '" + m_path.string() + "' for reading");
    }

    try
    {
        LoadResult result = TaskCsv::read(in);
        if (!result.warnings.empty())
        {
            // Skipped records would vanish on the next save (which rewrites
            // the whole file), so keep the original bytes for recovery.
            in.close();
            fs::path backup = m_path;
            backup += ".bak";
            fs::copy_file(m_path, backup, fs::copy_options::overwrite_existing, ec);
            result.warnings.push_back(ec
                ? "Could not back up the original file (" + ec.message() + ")."
                : "Skipped records are only kept in the backup '" + backup.string() + "'.");
        }
        return result;
    }
    catch (const StorageError& e)
    {
        // Damaged beyond recovery. Keep the bytes for the user, start fresh.
        in.close();
        fs::path backup = m_path;
        backup += ".corrupt";
        fs::rename(m_path, backup, ec);

        LoadResult result;
        result.warnings.push_back(std::string(e.what()) + ". " +
            (ec ? "Could not back it up (" + ec.message() + ")."
                : "Original saved as '" + backup.string() + "'.") +
            " Starting with an empty task list.");
        return result;
    }
}

void FileTaskRepository::save(const std::vector<Task>& tasks)
{
    TaskCsv::exportToFile(m_path, tasks);
}
