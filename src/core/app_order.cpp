#include "app_order.h"
#include <windows.h>
#include <algorithm>
#include <numeric>

namespace {
constexpr int kOtherRank = 27;   // by name: 0 is "#", 1 to 26 are A to Z

// The heading an app's name goes under: its first letter without its accent.
int LetterRank(const std::wstring& name) {
    if (name.empty()) return 0;
    wchar_t parts[8] = {};   // the letter, then its accents
    const wchar_t c = FoldStringW(MAP_COMPOSITE, name.data(), 1, parts, ARRAYSIZE(parts)) > 0 ? parts[0] : name[0];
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
