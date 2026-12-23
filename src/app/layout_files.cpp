#include "layout_files.h"
#include <unknwn.h>   // before C++/WinRT, so it can use classic COM interfaces
#include <shobjidl.h>
#include <winrt/base.h>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include "files.h"
#include "start.h"
#include "start_layout.h"
#include "start_view.h"
#include "ui.h"

namespace {
constexpr uintmax_t kMaxBytes = 1024 * 1024;   // no layout is this big: a tile takes about 100 bytes [C]

enum class Outcome { Done, NotSaved, NotRead, NotALayout, TooManyTiles, Read };   // Done: exported, or cancelled
struct Result {
    Outcome outcome = Outcome::Done;
    StartLayout layout;   // what was Read
};

DWORD g_thread = 0;   // the open dialog's, until OnLayoutFile; 0: none
std::mutex g_lock;
Result g_result;      // the last dialog's, until OnLayoutFile takes it

// Shows Windows' dialog of this kind. The file the user chose, or nullopt if they cancelled. Throws winrt::hresult_error.
std::optional<std::filesystem::path> AskForFile(const CLSID& kind) {
    const auto dialog = winrt::create_instance<IFileDialog>(kind);
    // the open dialog shows the start.json.bak an import makes too
    const COMDLG_FILTERSPEC json{L"JSON files", kind == CLSID_FileOpenDialog ? L"*.json;*.bak" : L"*.json"};
    winrt::check_hresult(dialog->SetFileTypes(1, &json));
    winrt::check_hresult(dialog->SetDefaultExtension(L"json"));   // for a name typed without one
    if (kind == CLSID_FileSaveDialog) winrt::check_hresult(dialog->SetFileName(L"metro11 Start layout.json"));
    FILEOPENDIALOGOPTIONS options{};
    winrt::check_hresult(dialog->GetOptions(&options));
    winrt::check_hresult(dialog->SetOptions(options | FOS_FORCEFILESYSTEM));   // only what has a path
    const HRESULT shown = dialog->Show(nullptr);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    winrt::check_hresult(shown);
    winrt::com_ptr<IShellItem> item;
    winrt::check_hresult(dialog->GetResult(item.put()));
    PWSTR path = nullptr;
    winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
    const std::filesystem::path file = path;
    CoTaskMemFree(path);
    return file;
}

// Runs `work`, which asks for the file, on a thread of its own. `failed` is the outcome if it throws. Quitting doesn't
// wait for it: the thread ends with the process.
void Run(HWND notify, Outcome failed, std::function<Result()> work) {
    std::thread worker([notify, failed, work = std::move(work)] {
        Result result{failed};
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);   // the dialogs need an STA thread
            result = work();
        } catch (const winrt::hresult_error& e) {
            Log("layout file: the dialog failed (0x%08lx)", static_cast<unsigned long>(e.code()));
        } catch (...) {   // the file is out of reach, or out of memory (std::bad_alloc)
            Log("layout file: can't read or write it");
        }
        {
            const std::lock_guard lock(g_lock);
            g_result = std::move(result);
        }
        PostMessageW(notify, kLayoutFileMessage, 0, 0);
        winrt::uninit_apartment();
    });
    g_thread = GetThreadId(worker.native_handle());
    worker.detach();
}

bool BringForward() {   // the open dialog, or the question it is asking. False: none is open
    if (!g_thread) return false;
    EnumThreadWindows(
        g_thread,
        [](HWND w, LPARAM) -> BOOL {
            if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
            ui::Activate(GetLastActivePopup(w));
            return FALSE;
        },
        0);
    return true;
}
}   // namespace

bool ExportLayout(HWND notify) {
    if (BringForward()) return true;
    if (!HasTiles(Layout())) return false;   // start.json couldn't be read, say: an empty file could replace a good export
    Run(notify, Outcome::NotSaved, [text = LayoutToJson(Layout())]() -> Result {
        const auto file = AskForFile(CLSID_FileSaveDialog);
        if (!file) return {};
        if (!WriteFileAtomic(*file, text)) return {Outcome::NotSaved};
        Log("layout file: exported");
        return {};
    });
    return true;
}

void ImportLayout(HWND notify) {
    if (BringForward()) return;
    Run(notify, Outcome::NotRead, []() -> Result {
        const auto file = AskForFile(CLSID_FileOpenDialog);
        if (!file) return {};
        if (std::filesystem::file_size(*file) > kMaxBytes) return {Outcome::NotALayout};
        const auto text = ReadWholeFile(*file);
        if (!text) return {Outcome::NotRead};
        auto layout = LayoutFromJson(*text);
        if (!layout || !HasTiles(*layout)) return {Outcome::NotALayout};   // any JSON object without groups is an empty layout
        if (TooManyTiles(*layout)) return {Outcome::TooManyTiles};
        return {Outcome::Read, std::move(*layout)};
    });
}

const wchar_t* OnLayoutFile(bool modeOn) {
    g_thread = 0;
    Result result;
    {
        const std::lock_guard lock(g_lock);
        result = std::exchange(g_result, {});
    }
    switch (result.outcome) {
    case Outcome::Done: return nullptr;
    case Outcome::NotSaved: return L"metro11 couldn't save the file.";
    case Outcome::NotRead: return L"metro11 couldn't read the file, so nothing changed.";
    case Outcome::NotALayout: return L"That file isn't a Start layout, so nothing changed.";
    case Outcome::TooManyTiles: return L"That Start layout has more than 2,000 tiles, so nothing changed.";
    case Outcome::Read: break;
    }
    if (!modeOn) return L"Windows 8 mode is off now, so nothing changed.";
    return ImportStartLayout(std::move(result.layout)) ? nullptr : L"metro11 couldn't save the new layout, so nothing changed.";
}
