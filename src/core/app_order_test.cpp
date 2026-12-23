// app_order_test.cpp
#include "app_order.h"
#include "check.h"

namespace {
std::vector<std::wstring> Titles(const std::vector<AppSection>& s) {
    std::vector<std::wstring> t;
    for (const AppSection& x : s) t.push_back(x.title);
    return t;
}
}   // namespace

int main() {
    const std::vector<AppEntry> names = {{L"Zoom"}, {L"7-Zip"}, {L"calculator"}, {L"Edge"}, {L"\u00C9clair"}, {L"Camera"}, {L"\u041F\u0440\u043E"}, {L"App 10"}, {L"App 9"}};
    auto s = SortApps(names, AppSort::Name, 0);
    CHECK(Titles(s) == std::vector<std::wstring>{L"#", L"A", L"C", L"E", L"Z", L"Other"});
    CHECK(s[1].apps == std::vector<size_t>{8, 7});   // 9 before 10
    CHECK(s[2].apps == std::vector<size_t>{2, 5});   // upper and lower case don't matter
    CHECK(s[3].apps == std::vector<size_t>{4, 3});   // nor does an accent
    CHECK(s[5].apps == std::vector<size_t>{6});
    CHECK(SortApps({}, AppSort::Name, 0).empty());
    CHECK(SortApps({{L""}}, AppSort::Name, 0)[0].title == L"#");

    // the first visible character counts, past spaces and invisible marks
    for (const wchar_t* lead : {L" ", L"  ", L"\u00A0", L"\u200B", L"\u200C", L"\u200D", L"\u200E", L"\u200F", L"\uFEFF", L" \u200E "}) {
        CHECK(SortApps({{lead + std::wstring(L"Edge")}}, AppSort::Name, 0)[0].title == L"E");
        CHECK(SortApps({{lead}}, AppSort::Name, 0)[0].title == L"#");   // nothing visible at all
    }
    CHECK(SortApps({{L"\U00020000"}}, AppSort::Name, 0)[0].title == L"Other");      // a letter outside the basic plane (CJK)
    CHECK(SortApps({{L"\u200E\U00010400"}}, AppSort::Name, 0)[0].title == L"Other");   // ... also behind a mark (Deseret)
    CHECK(SortApps({{L"\U0001F600 Fun"}}, AppSort::Name, 0)[0].title == L"#");       // an emoji is no letter
    CHECK(SortApps({{L"\xD840"}}, AppSort::Name, 0)[0].title == L"#");              // half a character

    const int today = 20000;
    s = SortApps({{L"a", today}, {L"b", today - 3}, {L"c", today - 20}, {L"d", 19000}, {L"e", 0}, {L"f", today - 1}, {L"g", today - 3}, {L"h", today + 1}},
                 AppSort::Date, today);
    CHECK(Titles(s) == std::vector<std::wstring>{L"Today", L"This week", L"This month", L"Earlier"});
    CHECK(s[0].apps == std::vector<size_t>{7, 0});      // a day ahead (another clock) is today
    CHECK(s[1].apps == std::vector<size_t>{5, 1, 6});   // newest first; the same day by name
    CHECK(s[3].apps == std::vector<size_t>{3, 4});      // unknown last
    CHECK(SortApps({{L"a", today - 6}}, AppSort::Date, today)[0].title == L"This week");
    CHECK(SortApps({{L"a", today - 7}}, AppSort::Date, today)[0].title == L"This month");
    CHECK(SortApps({{L"a", today - 30}}, AppSort::Date, today)[0].title == L"Earlier");

    CHECK(AppRows(960) == 13 && AppRows(600) == 6 && AppRows(200) == 2);
    AppPlaces p = PlaceApps({3, 1}, 4);
    CHECK(p.headings == std::vector<AppCell>{{0, 0}, {1, 0}});
    CHECK(p.apps[0] == std::vector<AppCell>{{0, 1}, {0, 2}, {0, 3}} && p.apps[1] == std::vector<AppCell>{{1, 1}});
    CHECK(p.columns == 2);
    p = PlaceApps({2, 1}, 4);   // the second heading would be the last in its column
    CHECK(p.headings[1] == (AppCell{1, 0}) && p.apps[1][0] == (AppCell{1, 1}));
    p = PlaceApps({5}, 4);      // a section goes on in the next column without a heading
    CHECK(p.apps[0][3] == (AppCell{1, 0}) && p.apps[0][4] == (AppCell{1, 1}));
    p = PlaceApps({1, 1}, 4);
    CHECK(p.headings[1] == (AppCell{0, 2}) && p.columns == 1);
    CHECK(PlaceApps({}, 4).columns == 0);

    CHECK(LetterRows(28, 70, 1536, 864) == 8 && LetterRows(4, 310, 1536, 864) == 8);   // what fits in height
    CHECK(LetterRows(28, 70, 1920, 1080) == 10 && LetterRows(28, 70, 617, 1097) == 10);
    CHECK(LetterRows(28, 70, 784, 441) == 4);   // two rows would need 14 columns, and 8 fit
    CHECK(LetterRows(0, 70, 1536, 864) == 8 && LetterRows(4, 310, 300, 200) == 4);
}
