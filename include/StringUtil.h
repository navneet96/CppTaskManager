#ifndef STRINGUTIL_H
#define STRINGUTIL_H

#include <algorithm>
#include <cctype>
#include <string>

// Small ASCII string helpers shared by several translation units.
// Every <cctype> call goes through unsigned char: passing a negative char
// (any byte >= 0x80 on platforms where char is signed) is undefined behaviour.
namespace StringUtil
{
    // Takes the string by value: we need our own copy to modify anyway.
    inline std::string toLower(std::string text)
    {
        std::ranges::transform(text, text.begin(), [](unsigned char ch)
        {
            return static_cast<char>(std::tolower(ch));
        });
        return text;
    }

    // Removes leading and trailing whitespace.
    inline std::string trim(const std::string& text)
    {
        const auto isSpace = [](unsigned char ch) { return std::isspace(ch) != 0; };
        const auto first = std::find_if_not(text.begin(), text.end(), isSpace);
        const auto last = std::find_if_not(text.rbegin(), text.rend(), isSpace).base();
        return first < last ? std::string(first, last) : std::string{};
    }
}

#endif // STRINGUTIL_H
