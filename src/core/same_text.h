#pragma once
#include <windows.h>
#include <string_view>

// Equal, ignoring case (ordinal, as Windows compares file names and app IDs).
inline bool SameText(std::wstring_view a, std::wstring_view b) {
    return CompareStringOrdinal(a.data(), int(a.size()), b.data(), int(b.size()), TRUE) == CSTR_EQUAL;
}
