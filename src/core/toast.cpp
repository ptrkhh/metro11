#include "toast.h"
#include <windows.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <cwctype>
#include "same_text.h"

using namespace winrt::Windows::Data::Xml::Dom;

namespace {
constexpr size_t kMostText = 200;
constexpr std::wstring_view kEdge = L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!";   // then EdgeAddress

// `line` behind `to`, with one space for each run of spaces and line breaks, and none at the ends.
void Add(std::wstring& to, std::wstring_view line) {
    bool space = !to.empty();
    for (const wchar_t c : line) {
        if (std::iswspace(c)) {
            space = !to.empty();
            continue;
        }
        if (c < 0x20 || (c >= 0x7F && c <= 0x9F)) continue;   // controls, a value can bring a null; not iswcntrl: it takes joiners too
        if (space) to += L' ';
        space = false;
        to += c;
    }
}

void Cut(std::wstring& s) {
    if (s.size() <= kMostText) return;
    s.resize(kMostText);
    if (IS_HIGH_SURROGATE(s.back())) s.pop_back();
}

// An address that may be opened: it has a scheme, and not one that reaches files or the shell. One letter is a drive.
bool MayOpen(std::wstring_view address) {
    const size_t colon = address.find(L':');
    if (colon == std::wstring_view::npos || colon < 2 || !iswascii(address[0]) || !iswalpha(address[0])) return false;
    const std::wstring_view scheme = address.substr(0, colon);
    for (const wchar_t c : scheme)
        if (!iswascii(c) || !(iswalnum(c) || c == L'+' || c == L'-' || c == L'.')) return false;
    return !SameText(scheme, L"file") && !SameText(scheme, L"shell");
}
}   // namespace

std::optional<Note> ParseToast(std::wstring_view xml, const NoteData& data) {
    try {
        XmlDocument doc;
        doc.LoadXml(winrt::hstring(xml));   // a copy: a reference must end with a null, else the process aborts
        const XmlElement toast = doc.DocumentElement();
        if (toast.TagName() != L"toast") return std::nullopt;
        const auto bindings = toast.GetElementsByTagName(L"binding");
        if (!bindings.Size()) return std::nullopt;
        Note note;
        for (const IXmlNode& node : bindings.GetAt(0).as<XmlElement>().GetElementsByTagName(L"text")) {
            if (node.as<XmlElement>().GetAttribute(L"placement") == L"attribution") continue;
            std::wstring line{node.InnerText()};
            if (line.size() > 2 && line.front() == L'{' && line.back() == L'}')
                if (const auto value = data.find(line.substr(1, line.size() - 2)); value != data.end()) line = value->second;
            Add(note.header.empty() ? note.header : note.text, line);
            if (note.text.size() > kMostText) break;   // the rest would be cut off
        }
        if (note.header.empty()) return std::nullopt;
        Cut(note.header);
        Cut(note.text);
        const std::wstring launch{toast.GetAttribute(L"launch")};
        if (toast.GetAttribute(L"activationType") != L"protocol") {
            note.opens = Note::Opens::Activator;
            note.launch = launch;
        } else if (MayOpen(launch)) {
            note.opens = Note::Opens::Address;
            note.launch = launch;
        }
        return note;
    } catch (...) {   // no XML (hresult_error), or too much of it (bad_alloc)
        return std::nullopt;
    }
}

int64_t UnixOfFileTime(int64_t fileTime) { return fileTime / 10'000'000 - 11'644'473'600; }   // in this order nothing overflows

std::wstring_view EdgeAddress(std::wstring_view sender) {
    return SameText(sender.substr(0, kEdge.size()), kEdge) ? sender.substr(kEdge.size()) : std::wstring_view();
}

bool BelongsTo(const Note& note, std::wstring_view tileApp, std::wstring_view tileName) {
    if (!note.webApp.empty()) return SameText(note.webApp, tileApp);
    if (SameText(note.app, tileApp)) return true;
    if (!EdgeAddress(note.app).empty())
        return SameText(tileApp, L"MSEdge") || SameText(tileApp, std::wstring(kEdge) + L"App");
    return !note.appName.empty() && SameText(note.appName, tileName);
}
