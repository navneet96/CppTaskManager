#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "StringUtil.h"

namespace
{
    using StringPair = std::pair<std::string, std::string>; // {input, expected}

    class ToLowerTest : public ::testing::TestWithParam<StringPair>
    {
    };

    TEST_P(ToLowerTest, ConvertsAsciiLettersOnly)
    {
        EXPECT_EQ(StringUtil::toLower(GetParam().first), GetParam().second);
    }

    INSTANTIATE_TEST_SUITE_P(
        Cases, ToLowerTest,
        ::testing::Values(StringPair{"", ""},
                          StringPair{"abc", "abc"},
                          StringPair{"ABC", "abc"},
                          StringPair{"MiXeD 123 !?", "mixed 123 !?"},
                          // Bytes >= 0x80 are negative as `char`; they must pass
                          // through untouched instead of causing undefined behaviour.
                          StringPair{"\xC3\xA9\xFF", "\xC3\xA9\xFF"}));

    class TrimTest : public ::testing::TestWithParam<StringPair>
    {
    };

    TEST_P(TrimTest, RemovesLeadingAndTrailingWhitespaceOnly)
    {
        EXPECT_EQ(StringUtil::trim(GetParam().first), GetParam().second);
    }

    INSTANTIATE_TEST_SUITE_P(
        Cases, TrimTest,
        ::testing::Values(StringPair{"", ""},
                          StringPair{"   ", ""},
                          StringPair{"\t\r\n ", ""},
                          StringPair{"x", "x"},
                          StringPair{"  x", "x"},
                          StringPair{"x  ", "x"},
                          StringPair{" \t two words \n", "two words"},
                          StringPair{"inner  spaces  stay", "inner  spaces  stay"},
                          StringPair{"\xC3\xA9 ", "\xC3\xA9"}));
}
