#pragma once
#include <string>
#include <vector>

// All Apps: its sections, their order and where the rows go.
struct AppEntry {
    std::wstring name;
    int day = 0;   // installed on this day (days since 1970, local time); 0: unknown
};
enum class AppSort { Name, Date };
struct AppSection {
    std::wstring title;
    std::vector<size_t> apps;   // indices, in order; never empty
};
// By name: "#", A to Z, "Other"; as Windows sorts words, numbers by their value. By date: "Today", "This week",
// "This month", "Earlier"; newest first, then by name; an unknown day comes last.
std::vector<AppSection> SortApps(const std::vector<AppEntry>& apps, AppSort sort, int today);

struct AppCell {
    int column = 0, row = 0;
    bool operator==(const AppCell&) const = default;
};
struct AppPlaces {
    std::vector<AppCell> headings;             // one per section
    std::vector<std::vector<AppCell>> apps;    // one per app of each section
    int columns = 0;
};
int AppRows(float heightDip);   // rows of 56 DIP between 150 from the top and 80 from the bottom, at least 2
// Down each column, then the next. A heading takes a row, and never the last one of a column.
AppPlaces PlaceApps(const std::vector<size_t>& counts, int rows);

// The letters, a square for each heading: so many go down each column. They are 70 DIP high and `squareDip` wide with 10
// between, from 120 DIP from the left; as high as the rows reach, or lower if the columns wouldn't fit beside each other.
int LetterRows(int count, float squareDip, float widthDip, float heightDip);
