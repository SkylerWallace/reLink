#pragma once
#include <cstddef>

namespace reflection {
// Only ASCII letters in property identifiers are interchangeable. Preserve
// separators, number suffixes, and all other bytes regardless of locale.
inline bool SameProperty(const char* a, const char* b, std::size_t length)
{
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : int(c); };
    for (std::size_t i = 0; i < length; ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}
}
