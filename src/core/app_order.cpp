#include "app_order.h"
#include <windows.h>
#include <winrt/Windows.Data.Text.h>
#include <algorithm>
#include <cwctype>
#include <numeric>

namespace {
constexpr int kOtherRank = 27;   // by name: 0 is "#", 1 to 26 are A to Z

// What a name can start with that doesn't show: spaces, zero width and direction marks.
bool Unseen(wchar_t c) { return iswspace(c) || (c >= 0x200B && c <= 0x200F) || c == 0xFEFF; }

// The heading an app's name goes under: its first visible letter without its accent.
int LetterRank(const std::wstring& name) {
    size_t i = 0;
    while (i < name.size() && Unseen(name[i])) ++i;
    if (i == name.size()) return 0;
    if (i + 1 < name.size() && IS_SURROGATE_PAIR(name[i], name[i + 1])) {   // outside the basic plane: IsCharAlphaW can't tell
        const uint32_t point = 0x10000 + ((name[i] - 0xD800u) << 10) + (name[i + 1] - 0xDC00u);
        return winrt::Windows::Data::Text::UnicodeCharacters::IsAlphabetic(point) ? kOtherRank : 0;
    }
    wchar_t parts[8] = {};   // the letter, then its accents
    const wchar_t c = FoldStringW(MAP_COMPOSITE, name.data() + i, 1, parts, ARRAYSIZE(parts)) > 0 ? parts[0] : name[i];
    if (c >= L'a' && c <= L'z') return c - L'a' + 1;
    if (c >= L'A' && c <= L'Z') return c - L'A' + 1;
    return IsCharAlphaW(c) ? kOtherRank : 0;
}

int DateRank(int day, int today) {
    if (day == 0) return 3;
    const int age = today - day;   // below 0: another clock's tomorrow
    return age <= 0 ? 0 : age < 7 ? 1 : age < 30 ? 2 : 3;
}

int CompareNames(const std::wstring& a, const std::wstring& b) {
    return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS, a.data(), int(a.size()),
                           b.data(), int(b.size()), nullptr, nullptr, 0) - CSTR_EQUAL;
}
}   // namespace

std::vector<AppSection> SortApps(const std::vector<AppEntry>& apps, AppSort sort, int today) {
    std::vector<int> rank;
    for (const AppEntry& a : apps) rank.push_back(sort == AppSort::Name ? LetterRank(a.name) : DateRank(a.day, today));
    std::vector<size_t> order(apps.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        if (rank[a] != rank[b]) return rank[a] < rank[b];
        if (sort == AppSort::Date && apps[a].day != apps[b].day) return apps[a].day > apps[b].day;
        return CompareNames(apps[a].name, apps[b].name) < 0;
    });
    static constexpr const wchar_t* kDates[] = {L"Today", L"This week", L"This month", L"Earlier"};
    std::vector<AppSection> sections;
    for (size_t i = 0; i < order.size(); ++i) {
        const int r = rank[order[i]];
        if (i == 0 || r != rank[order[i - 1]]) {
            std::wstring title = sort == AppSort::Date ? kDates[r]
                               : r == 0                ? L"#"
                               : r == kOtherRank       ? L"Other"
                                                       : std::wstring(1, wchar_t(L'A' + r - 1));
            sections.push_back({std::move(title), {}});
        }
        sections.back().apps.push_back(order[i]);
    }
    return sections;
}

int AppRows(float heightDip) { return (std::max)(2, int((heightDip - 150 - 80) / 56)); }

AppPlaces PlaceApps(const std::vector<size_t>& counts, int rows) {
    AppPlaces p;
    int next = 0;   // counted down the columns
    const auto take = [&] {
        const AppCell c{next / rows, next % rows};
        ++next;
        p.columns = c.column + 1;
        return c;
    };
    for (const size_t count : counts) {
        if (next % rows == rows - 1) ++next;
        p.headings.push_back(take());
        auto& cells = p.apps.emplace_back();
        for (size_t i = 0; i < count; ++i) cells.push_back(take());
    }
    return p;
}

int LetterRows(int count, float squareDip, float widthDip, float heightDip) {
    constexpr float gap = 10, pitch = 70 + gap;
    const int across = (std::max)(1, int((widthDip - 120 + gap) / (squareDip + gap)));
    // ponytail: under 460 DIP of height (1080 pixels at more than 230%) the last ones can end below the screen
    return (std::max)({1, int((heightDip - 150 - 80 + gap) / pitch), (count + across - 1) / across});
}
