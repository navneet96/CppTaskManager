#include "TaskCsv.h"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>

#include "StorageError.h"
#include "StringUtil.h"

namespace TaskCsv
{
    const char* const kHeader = "id,title,description,status,priority,due_date";

    namespace
    {
        constexpr std::uintmax_t kMaxFileBytes = 16u * 1024u * 1024u;
        constexpr std::size_t kFieldCount = 6;

        enum class RecordStatus
        {
            Ok,
            Eof,
            Unterminated // file ended inside a quoted field
        };

        struct Record
        {
            std::vector<std::string> fields;
            bool malformed{false}; // e.g. junk after a closing quote
        };

        using StringUtil::toLower;

        std::string quoteIfNeeded(const std::string& field)
        {
            const bool needsQuotes =
                field.find_first_of(",\"\r\n") != std::string::npos ||
                (!field.empty() && (field.front() == ' ' || field.back() == ' '));
            if (!needsQuotes)
            {
                return field;
            }

            std::string quoted = "\"";
            for (const char ch : field)
            {
                if (ch == '"')
                {
                    quoted += '"'; // escape by doubling
                }
                quoted += ch;
            }
            quoted += '"';
            return quoted;
        }

        // Reads one logical record (which may span several physical lines
        // when a quoted field contains line breaks). Blank lines are skipped.
        RecordStatus readRecord(std::istream& in, Record& record)
        {
            record = Record{};
            std::string field;
            bool inQuotes = false;
            bool fieldWasQuoted = false;
            bool sawAnything = false;

            const auto isBlankRecord = [&]
            {
                return record.fields.empty() && field.empty() && !fieldWasQuoted;
            };

            char ch{};
            while (in.get(ch))
            {
                if (inQuotes)
                {
                    if (ch == '"')
                    {
                        if (in.peek() == '"')
                        {
                            in.get(ch);
                            field += '"';
                        }
                        else
                        {
                            inQuotes = false;
                        }
                    }
                    else
                    {
                        field += ch;
                    }
                    continue;
                }

                if (ch == '\r')
                {
                    continue; // tolerate CRLF files
                }
                if (ch == '\n')
                {
                    if (isBlankRecord())
                    {
                        continue; // skip empty lines
                    }
                    record.fields.push_back(std::move(field));
                    return RecordStatus::Ok;
                }
                sawAnything = true;

                if (ch == ',')
                {
                    record.fields.push_back(std::move(field));
                    field.clear();
                    fieldWasQuoted = false;
                }
                else if (ch == '"' && field.empty() && !fieldWasQuoted)
                {
                    inQuotes = true;
                    fieldWasQuoted = true;
                }
                else if (fieldWasQuoted)
                {
                    record.malformed = true; // text after a closing quote
                }
                else
                {
                    field += ch; // includes a stray quote inside an unquoted field
                }
            }

            if (inQuotes)
            {
                return RecordStatus::Unterminated;
            }
            if (!sawAnything || isBlankRecord())
            {
                return RecordStatus::Eof;
            }
            record.fields.push_back(std::move(field));
            return RecordStatus::Ok;
        }

        // Converts one CSV record into a Task or throws std::invalid_argument
        // with a human-readable reason.
        Task recordToTask(const Record& record)
        {
            if (record.malformed)
            {
                throw std::invalid_argument("malformed quoting");
            }
            if (record.fields.size() != kFieldCount)
            {
                throw std::invalid_argument("expected " + std::to_string(kFieldCount) +
                                            " fields but found " +
                                            std::to_string(record.fields.size()));
            }

            const auto& f = record.fields;

            int id{};
            const auto [ptr, ec] = std::from_chars(f[0].data(), f[0].data() + f[0].size(), id);
            if (ec != std::errc{} || ptr != f[0].data() + f[0].size() || id <= 0)
            {
                throw std::invalid_argument("invalid id '" + f[0] + "'");
            }

            const std::string status = toLower(f[3]);
            if (status != "pending" && status != "completed")
            {
                throw std::invalid_argument("invalid status '" + f[3] + "'");
            }

            const auto priority = parsePriority(f[4]);
            if (!priority)
            {
                throw std::invalid_argument("invalid priority '" + f[4] + "'");
            }

            std::optional<Date> due;
            if (!f[5].empty())
            {
                due = Date::parse(f[5]);
                if (!due)
                {
                    throw std::invalid_argument("invalid due date '" + f[5] + "'");
                }
            }

            Task task(id, f[1], f[2], *priority, due); // validates title/description
            task.setCompleted(status == "completed");
            return task;
        }

        // Renames `from` over `to`. On Windows the freshly written file can be
        // locked for a few milliseconds by a virus scanner or search indexer
        // inspecting it, which makes the rename fail with "Permission denied".
        // That is transient, so retry briefly (at most ~225 ms in total) before
        // giving up. A directory in the way is a permanent problem: fail at once.
        void replaceFile(const std::filesystem::path& from, const std::filesystem::path& to,
                         std::error_code& ec)
        {
            constexpr int kMaxAttempts = 10;
            for (int attempt = 1;; ++attempt)
            {
                std::filesystem::rename(from, to, ec);

                std::error_code ignored;
                if (!ec || ec != std::errc::permission_denied || attempt == kMaxAttempts ||
                    std::filesystem::is_directory(to, ignored))
                {
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5 * attempt));
            }
        }

        void removeUtf8Bom(std::istream& in)
        {
            if (in.peek() == 0xEF)
            {
                char bom[3]{};
                in.read(bom, 3);
                const bool isBom = in.gcount() == 3 &&
                                   static_cast<unsigned char>(bom[1]) == 0xBB &&
                                   static_cast<unsigned char>(bom[2]) == 0xBF;
                if (!isBom)
                {
                    in.clear();
                    in.seekg(0);
                }
            }
        }
    }

    void write(std::ostream& out, const std::vector<Task>& tasks)
    {
        out << kHeader << '\n';
        for (const Task& task : tasks)
        {
            out << task.getId() << ','
                << quoteIfNeeded(task.getTitle()) << ','
                << quoteIfNeeded(task.getDescription()) << ','
                << (task.isCompleted() ? "completed" : "pending") << ','
                << toString(task.getPriority()) << ','
                << (task.getDueDate() ? task.getDueDate()->toString() : std::string{})
                << '\n';
        }
    }

    LoadResult read(std::istream& in)
    {
        LoadResult result;
        removeUtf8Bom(in);

        Record record;
        RecordStatus status = readRecord(in, record);
        if (status == RecordStatus::Eof)
        {
            return result; // empty file
        }
        if (status == RecordStatus::Unterminated || record.malformed ||
            record.fields.size() != kFieldCount ||
            record.fields[0] != "id" || record.fields[1] != "title")
        {
            throw StorageError("File is not a valid task file (missing or damaged header)");
        }

        std::set<int> seenIds;
        std::size_t recordNumber = 1; // header is record 1, like row 1 in a spreadsheet

        while ((status = readRecord(in, record)) != RecordStatus::Eof)
        {
            ++recordNumber;
            if (status == RecordStatus::Unterminated)
            {
                result.warnings.push_back("Record " + std::to_string(recordNumber) +
                                          ": unterminated quoted field; rest of file ignored");
                break;
            }

            try
            {
                Task task = recordToTask(record);
                if (!seenIds.insert(task.getId()).second)
                {
                    throw std::invalid_argument("duplicate id " + std::to_string(task.getId()));
                }
                result.tasks.push_back(std::move(task));
            }
            catch (const std::invalid_argument& e)
            {
                result.warnings.push_back("Record " + std::to_string(recordNumber) +
                                          " skipped: " + e.what());
            }
        }
        return result;
    }

    void exportToFile(const std::filesystem::path& path, const std::vector<Task>& tasks)
    {
        namespace fs = std::filesystem;

        std::error_code ec;
        if (path.has_parent_path())
        {
            fs::create_directories(path.parent_path(), ec);
            if (ec)
            {
                throw StorageError("Cannot create directory '" + path.parent_path().string() +
                                   "': " + ec.message());
            }
        }

        fs::path temp = path;
        temp += ".tmp";

        {
            // RAII: the stream closes (and flushes) when this scope ends.
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out)
            {
                throw StorageError("Cannot open '" + temp.string() + "' for writing");
            }
            write(out, tasks);
            out.flush();
            if (!out)
            {
                out.close();
                fs::remove(temp, ec);
                throw StorageError("Failed while writing '" + temp.string() + "' (disk full?)");
            }
        }

        replaceFile(temp, path, ec); // replaces an existing target
        if (ec)
        {
            std::error_code ignored;
            fs::remove(temp, ignored);
            throw StorageError("Cannot replace '" + path.string() + "': " + ec.message());
        }
    }

    LoadResult importFromFile(const std::filesystem::path& path)
    {
        namespace fs = std::filesystem;

        std::error_code ec;
        if (!fs::is_regular_file(path, ec))
        {
            throw StorageError("File not found: '" + path.string() + "'");
        }
        if (fs::file_size(path, ec) > kMaxFileBytes)
        {
            throw StorageError("File is too large to import: '" + path.string() + "'");
        }

        std::ifstream in(path, std::ios::binary);
        if (!in)
        {
            throw StorageError("Cannot open '" + path.string() + "' for reading");
        }
        return read(in);
    }
}
