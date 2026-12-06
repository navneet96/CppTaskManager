#ifndef STORAGEERROR_H
#define STORAGEERROR_H

#include <stdexcept>
#include <string>

// Thrown when reading or writing persistent data fails (I/O failure or a
// file that is not in the expected format). Business-rule violations use
// std::invalid_argument / std::out_of_range instead, so callers can tell
// "you did something wrong" apart from "the disk misbehaved".
class StorageError : public std::runtime_error
{
public:
    explicit StorageError(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

#endif // STORAGEERROR_H
