#include "toast.h"
#include "check.h"

namespace {
std::wstring Xml(const std::wstring& texts, const std::wstring& toast = L"") {
    return L"<toast" + toast + L"><visual><binding>" + texts + L"</binding></visual></toast>";
}
}

int main() {
    const auto t = ParseToast(L"<toast launch=\"a&amp;b\"><visual><binding template=\"ToastGeneric\"><text>One</text>"
                              L"<text> Two\n lines </text><text>Three</text><text placement=\"attribution\">via x</text></binding></visual></toast>");
    CHECK(t && t->header == L"One" && t->text == L"Two lines Three");   // no attribution; a line break is one space
    CHECK(t->opens == Note::Opens::Activator && t->launch == L"a&b");
    const std::wstring bound = L"<toast><visual><binding><text>{title}</text><text>{x}</text></binding></visual></toast>";
    CHECK(ParseToast(bound, {{L"title", L"Ready"}})->header == L"Ready" && ParseToast(bound, {{L"title", L"Ready"}})->text == L"{x}");
    CHECK(ParseToast(L"<toast activationType=\"protocol\" launch=\"mail:1\"><visual><binding><text>x</text></binding></visual></toast>")->opens == Note::Opens::Address);
    for (const wchar_t* no : {L"file:///c:/x.exe", L"C:\\x.exe", L"shell:AppsFolder\\x", L"no address"})
        CHECK(ParseToast(L"<toast activationType=\"protocol\" launch=\"" + std::wstring(no) + L"\"><visual><binding><text>x</text></binding></visual></toast>")->opens == Note::Opens::App);
    CHECK(ParseToast(L"<toast><visual><binding><text>x</text></binding></visual></toast>")->opens == Note::Opens::Activator);   // without arguments
    CHECK(!ParseToast(L"") && !ParseToast(L"<toast") && !ParseToast(L"<tile/>") && !ParseToast(L"<toast><visual/></toast>"));
    CHECK(ParseToast(L"<toast><visual><binding><text>" + std::wstring(5000, L'x') + L"</text></binding></visual></toast>")->header.size() == 200);
    // a scheme's case doesn't matter; an address that doesn't count leaves nothing to launch
    for (const wchar_t* no : {L"FILE:x", L"Shell:x", L"", L" mail:1", L"1a:x", L":x"}) {
        const auto n = ParseToast(Xml(L"<text>x</text>", L" activationType=\"protocol\" launch=\"" + std::wstring(no) + L"\""));
        CHECK(n && n->opens == Note::Opens::App && n->launch.empty());
    }
    CHECK(ParseToast(Xml(L"<text>x</text>", L" activationType=\"protocol\" launch=\"ms-x.y+z:\""))->launch == L"ms-x.y+z:");
    // the other lines are cut too, and no cut is inside a surrogate pair
    const std::wstring pair = L"\xD83D\xDE00", almost(199, L'x');
    CHECK(ParseToast(Xml(L"<text>" + almost + pair + L"</text>"))->header == almost);
    CHECK(ParseToast(Xml(L"<text>h</text><text>" + almost + pair + L"</text>"))->text == almost);
    CHECK(ParseToast(Xml(L"<text>h</text><text>" + std::wstring(150, L'x') + L"</text><text>" + std::wstring(150, L'y') + L"</text>"))->text.size() == 200);
    // lines that say nothing don't count; a value from the data is a line like any other
    CHECK(ParseToast(Xml(L"<text> </text><text>a</text>"))->header == L"a");
    CHECK(!ParseToast(Xml(L"<text> </text><text placement=\"attribution\">via x</text>")));
    CHECK(ParseToast(Xml(L"<text>{k}</text>"), {{L"k", L"a\r\nb"}})->header == L"a b");
    CHECK(!ParseToast(L"<!DOCTYPE toast [<!ENTITY a \"b\">]>" + Xml(L"<text>&a;</text>")));
    // a view that no null ends: what follows it isn't part of it
    const std::wstring longer = Xml(L"<text>x</text>") + L"<garbage";
    CHECK(ParseToast(std::wstring_view(longer).substr(0, longer.size() - 8))->header == L"x");
    // control characters are left out, also a null from a value
    const std::wstring controls{L'\0', L'\x1', L'\x7F'};
    CHECK(!ParseToast(Xml(L"<text>{k}</text>"), {{L"k", controls}}));
    CHECK(ParseToast(Xml(L"<text>{k}</text><text>{k}</text>"), {{L"k", L"wo" + controls + L"rd"}})->header == L"word");
    CHECK(ParseToast(Xml(L"<text>{k}</text><text>{k}</text>"), {{L"k", L"wo" + controls + L"rd"}})->text == L"word");
    // what joins emoji and letters or turns their direction is no control character: it stays
    for (const wchar_t* whole : {L"\xD83D\xDC68\x200D\xD83D\xDC69", L"a\x200F" L"b\x200C" L"c",
                                 L"a\x200E\x202A\x202B\x202C\x202D\x202E\xAD\x2060" L"b"})
        CHECK(ParseToast(Xml(L"<text>{k}</text>"), {{L"k", whole}})->header == whole);
    // only a protocol makes an address: else the launch text is the activator's, as it is
    for (const wchar_t* type : {L"background", L"foreground"}) {
        const auto n = ParseToast(Xml(L"<text>x</text>", L" activationType=\"" + std::wstring(type) + L"\" launch=\"mail:1\""));
        CHECK(n && n->opens == Note::Opens::Activator && n->launch == L"mail:1");
    }

    CHECK(UnixOfFileTime(116444736000000000) == 0 && UnixOfFileTime(116444736010000000) == 1);
    CHECK(UnixOfFileTime(INT64_MIN) < 0);
    Note n{.app = L"Some.App_1!App", .appName = L"Some App"};
    CHECK(BelongsTo(n, L"some.app_1!app", L"Other") && BelongsTo(n, L"D:\\x\\some.exe", L"some app"));
    CHECK(!BelongsTo(n, L"Else_1!App", L"Else") && !BelongsTo(Note{.app = L"a"}, L"b", L""));   // two unknown names aren't the same
    CHECK(!BelongsTo(Note{.app = L"Some.App_1!App"}, L"D:\\x\\some.exe", L"Some App"));   // an app of its own: only its id counts
    const Note site{.app = L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!https://example.org/"};
    CHECK(BelongsTo(site, L"MSEdge", L"Browser") && BelongsTo(site, L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!App", L""));
    CHECK(BelongsTo(Note{.app = L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!App"}, L"MSEdge", L""));
    const Note named{.app = site.app, .appName = L"example.org"};   // Edge's goes to Edge's tile only, whatever its name
    CHECK(!BelongsTo(named, L"Else", L"example.org"));
    // an installed web app's: its own tile, and not Edge's
    const Note web{.app = L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!https://example.org/mail?a=1", .webApp = L"example.org-01234567_x!App"};
    CHECK(BelongsTo(web, L"Example.org-01234567_x!App", L"Mail") && !BelongsTo(web, L"MSEdge", L"Browser"));
    CHECK(!BelongsTo(web, L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!App", L""));
    CHECK(EdgeAddress(web.app) == L"https://example.org/mail?a=1" && EdgeAddress(site.app) == L"https://example.org/");
    // a website's in a tab has a code before its address: no web app has that as its own
    CHECK(EdgeAddress(L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!CgdE_AQ https://example.org/") == L"CgdE_AQ https://example.org/");
    CHECK(EdgeAddress(L"MSEdge").empty() && EdgeAddress(L"Some.App_1!https://example.org/").empty() && EdgeAddress(L"").empty());
}
