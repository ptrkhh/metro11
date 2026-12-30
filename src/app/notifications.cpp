#include "notifications.h"
#include <NotificationActivationCallback.h>
#include <appmodel.h>
#include <propkey.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <winsqlite/winsqlite3.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Notifications.Management.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <format>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <thread>
#include <utility>
#include "apps.h"
#include "files.h"
#include "launch.h"
#include "same_text.h"
#include "tile_color.h"

namespace {
using Clock = std::chrono::steady_clock;
using winrt::Windows::UI::Notifications::Management::UserNotificationListener;
constexpr auto kLookEvery = std::chrono::seconds(1);
constexpr auto kAnswerTime = std::chrono::milliseconds(5000);     // an app's, when one of its notifications is opened
constexpr auto kLookTime = std::chrono::milliseconds(500);        // then we look what has come of it, if that can be seen
constexpr auto kLookAgainTime = std::chrono::milliseconds(1500);  // and here, if the app had no window yet
constexpr int kBusyMs = 5;                              // the database's, while Windows writes to it
constexpr int kMostNotes = 1000;

struct Sender {   // what Windows knows of a program or website that sends notifications
    std::wstring name;
    std::optional<CLSID> activator;   // the program that is told which of them was tapped
};

// The UI thread's and the watching thread's, and only ever held to copy.
std::mutex g_lock;
std::condition_variable g_wake;
HWND g_app = nullptr;
bool g_on = false, g_begin = false;   // Start watches; it has just begun to
bool g_told = false;                  // kNotesMessage is under way
std::vector<Note> g_notes;
std::vector<uint32_t> g_removing;     // in no list until RemoveNotification has returned: an earlier look would bring them back
// By id, each looked up once: a program that gets its activator later has it after metro11's next start.
std::map<std::wstring, Sender> g_senders;

double MsSince(Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }

void Tell() {   // g_notes has changed
    HWND app;
    {
        const std::lock_guard lock(g_lock);
        if (std::exchange(g_told, true)) return;
        app = g_app;
    }
    if (PostMessageW(app, kNotesMessage, 0, 0)) return;
    const std::lock_guard lock(g_lock);
    g_told = false;   // the next change tries again
}

void Publish(std::vector<Note> notes) {
    {
        const std::lock_guard lock(g_lock);
        std::erase_if(notes, [](const Note& n) { return std::ranges::find(g_removing, n.id) != g_removing.end(); });
        if (notes == g_notes) return;
        g_notes.swap(notes);
    }
    Tell();
}

std::optional<CLSID> ToClsid(std::wstring s) {   // with or without braces. Not CLSIDFromString: that takes a class's name too
    if (!s.starts_with(L'{')) s = L'{' + s + L'}';
    CLSID id{};
    return SUCCEEDED(IIDFromString(s.c_str(), &id)) ? std::optional(id) : std::nullopt;
}

struct Activator {
    std::wstring app;
    CLSID id{};
};
std::vector<Activator> ShortcutActivators() {   // of the Start menu's shortcuts: only they say it, the Apps folder doesn't pass it on
    std::vector<Activator> all;
    for (const std::filesystem::path& file : StartMenuShortcuts()) {
        winrt::com_ptr<IPersistFile> link;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(link.put())))) break;
        if (FAILED(link->Load(file.c_str(), STGM_READ))) continue;   // a .url, say
        const auto store = link.try_as<IPropertyStore>();
        if (!store) continue;
        PROPVARIANT app{}, id{};
        if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &app)) && app.vt == VT_LPWSTR && app.pwszVal &&
            SUCCEEDED(store->GetValue(PKEY_AppUserModel_ToastActivatorCLSID, &id)) && id.vt == VT_CLSID && id.puuid)
            all.push_back({app.pwszVal, *id.puuid});
        PropVariantClear(&app);
        PropVariantClear(&id);
    }
    return all;
}

std::optional<CLSID> PackageActivator(const std::wstring& sender) {   // <family name>!<app>
    const size_t bang = sender.find(L'!');
    if (bang == std::wstring::npos) return std::nullopt;
    const std::wstring family = sender.substr(0, bang);
    UINT32 count = 0, length = 0;
    FindPackagesByPackageFamily(family.c_str(), PACKAGE_FILTER_HEAD, &count, nullptr, &length, nullptr, nullptr);
    std::vector<PWSTR> names(count);
    std::wstring buffer(length, L'\0');
    if (!count || FindPackagesByPackageFamily(family.c_str(), PACKAGE_FILTER_HEAD, &count, names.data(), &length, buffer.data(),
                                              nullptr) != ERROR_SUCCESS)
        return std::nullopt;
    const auto xml = PackageManifest(names[0]);
    const auto id = xml ? ManifestToastActivator(*xml, std::wstring_view(sender).substr(bang + 1)) : std::nullopt;
    return id ? ToClsid(*id) : std::nullopt;
}

// `shortcuts` are only read if one needs them: 0.1 s or more.
Sender LookUp(const std::wstring& id, std::optional<std::vector<Activator>>& shortcuts) {
    Sender sender;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, (L"AppUserModelId\\" + id).c_str(), 0, KEY_READ, &key) == ERROR_SUCCESS) {
        wchar_t text[512] = L"", name[512] = L"";
        DWORD size = sizeof text;
        if (RegGetValueW(key, nullptr, L"DisplayName", RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS &&
            SUCCEEDED(SHLoadIndirectString(text, name, ARRAYSIZE(name), nullptr)))   // Windows' own is in a program's resources
            sender.name = name;
        size = sizeof text;
        if (RegGetValueW(key, nullptr, L"CustomActivator", RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS) sender.activator = ToClsid(text);
        RegCloseKey(key);
    }
    if (!sender.activator) {
        if (!shortcuts) shortcuts = ShortcutActivators();
        const auto its = std::ranges::find_if(*shortcuts, [&](const Activator& a) { return SameText(a.app, id); });
        if (its != shortcuts->end()) sender.activator = its->id;
    }
    if (!sender.activator) sender.activator = PackageActivator(id);
    return sender;
}

// Runs `sql` and hands over each row; `row` says whether its values are of the types they should be. An SQLite result, 0: all well.
int Query(sqlite3* db, const std::string& sql, const std::function<bool(sqlite3_stmt*)>& row) {
    sqlite3_stmt* s = nullptr;
    int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &s, nullptr);
    const std::unique_ptr<sqlite3_stmt, int(SQLITE_APICALL*)(sqlite3_stmt*)> end(s, sqlite3_finalize);   // and with it its lock
    while (rc == SQLITE_OK && (rc = sqlite3_step(s)) == SQLITE_ROW) rc = row(s) ? SQLITE_OK : SQLITE_MISMATCH;
    return rc == SQLITE_DONE ? SQLITE_OK : rc;
}

std::wstring Text(sqlite3_stmt* s, int column) {   // UTF-8 in both kinds of value
    const void* bytes = sqlite3_column_type(s, column) == SQLITE_TEXT ? sqlite3_column_text(s, column) : sqlite3_column_blob(s, column);
    const int size = sqlite3_column_bytes(s, column);
    std::wstring text(MultiByteToWideChar(CP_UTF8, 0, static_cast<const char*>(bytes), size, nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, static_cast<const char*>(bytes), size, text.data(), int(text.size()));
    return text;
}

int64_t FileTimeNow() {
    FILETIME t{};
    GetSystemTimeAsFileTime(&t);
    return int64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime;
}

// The watching thread's: what it has open, and what it saw last.
class Watcher {
public:
    void Close() {
        sqlite3_close(db_);
        db_ = nullptr;
        Forget();
    }
    void Forget() { seen_ = false; }   // the next look reads the list, changed or not
    void Look(bool begin) {
        const Clock::time_point start = Clock::now();
        if (begin || !allowed_) allowed_ = Allowed();   // as the user signs in it can fail at first
        if (!allowed_) return Publish({});
        int rc = SQLITE_OK;
        HRESULT hr = S_OK;
        try {
            rc = Read();
        } catch (...) {   // ours, not the database's: out of memory (std::bad_alloc), say
            hr = winrt::to_hresult();
        }
        const int kind = rc & 0xFF;
        if (kind == SQLITE_BUSY || kind == SQLITE_LOCKED) return;   // the old list stays until the next second
        if (rc != SQLITE_OK || FAILED(hr)) {
            Close();   // the next second tries again: Windows may be making it anew
            if (rc != SQLITE_OK && !std::exchange(failed_, true)) Log("notes: can't read Windows' notifications (SQLite's error %d)", rc);
            if (FAILED(hr) && !std::exchange(threw_, true))
                Log("notes: can't take in the notifications (0x%08lx)", static_cast<unsigned long>(hr));
            return Publish({});
        }
        if (begin) Log("notes: %zu of %zu senders, in %.0f ms", count_, senders_, MsSince(start));
    }

private:
    bool Allowed() {   // Windows' setting. Only looked at: to ask the user is not ours
        int status = -1;
        HRESULT hr = S_OK;
        try {
            status = int(UserNotificationListener::Current().GetAccessStatus());
        } catch (...) {   // also std::bad_alloc, as which C++/WinRT throws E_OUTOFMEMORY
            hr = winrt::to_hresult();
        }
        const bool allowed = status == int(winrt::Windows::UI::Notifications::Management::UserNotificationListenerAccessStatus::Allowed);
        if (!allowed && !std::exchange(refused_, true))
            Log("notes: Windows doesn't let us read the notifications (status %d, 0x%08lx)", status, static_cast<unsigned long>(hr));
        return allowed;
    }

    int Read() {
        if (!db_) {
            const std::u8string file =
                (std::filesystem::path(KnownFolder(FOLDERID_LocalAppData)) / L"Microsoft\\Windows\\Notifications\\wpndatabase.db").u8string();
            if (const int rc = sqlite3_open_v2(reinterpret_cast<const char*>(file.c_str()), &db_, SQLITE_OPEN_READONLY, nullptr)) return rc;
            sqlite3_busy_timeout(db_, kBusyMs);
        }
        // Before the list: what changes while that is read is seen at the next look.
        int64_t version = 0;
        if (const int rc = Query(db_, "PRAGMA data_version", [&](sqlite3_stmt* s) {
                version = sqlite3_column_int64(s, 0);
                return sqlite3_column_type(s, 0) == SQLITE_INTEGER;
            }))
            return rc;
        const auto apps = Apps();
        const int64_t now = FileTimeNow();
        if (seen_ && version == version_ && now < ends_ && apps_.lock() == apps) return SQLITE_OK;

        struct Row {
            uint32_t id = 0;
            std::wstring sender, xml;
            int64_t arrived = 0;
        };
        std::vector<Row> rows;
        int64_t ends = INT64_MAX;
        if (const int rc = Query(db_, std::format("SELECT n.Id, h.PrimaryId, n.Payload, n.ArrivalTime, n.ExpiryTime FROM Notification n "
                                                  "JOIN NotificationHandler h ON h.RecordId = n.HandlerId "
                                                  "WHERE n.Type = 'toast' AND (n.ExpiryTime = 0 OR n.ExpiryTime > {}) "
                                                  "ORDER BY n.ArrivalTime DESC, n.Id DESC LIMIT {}", now, kMostNotes),
                [&](sqlite3_stmt* s) {
                    const int payload = sqlite3_column_type(s, 2);
                    if (sqlite3_column_type(s, 0) != SQLITE_INTEGER || sqlite3_column_type(s, 1) != SQLITE_TEXT ||
                        (payload != SQLITE_BLOB && payload != SQLITE_TEXT && payload != SQLITE_NULL) ||
                        sqlite3_column_type(s, 3) != SQLITE_INTEGER || sqlite3_column_type(s, 4) != SQLITE_INTEGER)
                        return false;
                    rows.push_back({uint32_t(sqlite3_column_int64(s, 0)), Text(s, 1), Text(s, 2), sqlite3_column_int64(s, 3)});
                    if (const int64_t end = sqlite3_column_int64(s, 4)) ends = std::min(ends, end);
                    return true;
                }))
            return rc;
        std::map<uint32_t, NoteData> data;
        if (const int rc = Query(db_, "SELECT NotificationId, Key, Value FROM NotificationData WHERE Value IS NOT NULL", [&](sqlite3_stmt* s) {
                if (sqlite3_column_type(s, 0) != SQLITE_INTEGER || sqlite3_column_type(s, 1) != SQLITE_TEXT ||
                    sqlite3_column_type(s, 2) != SQLITE_TEXT)
                    return false;
                data[uint32_t(sqlite3_column_int64(s, 0))][Text(s, 1)] = Text(s, 2);
                return true;
            }))
            return rc;

        std::vector<Note> notes;
        std::set<std::wstring> senders;
        std::optional<std::vector<Activator>> shortcuts;
        for (const Row& row : rows) {
            std::optional<Note> note = ParseToast(row.xml, data[row.id]);
            if (!note) continue;
            const Sender& sender = SenderOf(row.sender, shortcuts);
            note->id = row.id;
            note->app = row.sender;
            if (!FindApp(*apps, row.sender)) note->appName = sender.name;
            if (const std::wstring_view address = EdgeAddress(row.sender); !address.empty())
                if (const auto its = std::ranges::find_if(*apps, [&](const App& a) { return a.webAddress == address; }); its != apps->end())
                    note->webApp = its->id;
            note->arrived = UnixOfFileTime(row.arrived);
            if (note->opens == Note::Opens::Activator && !sender.activator) {   // nobody to tell
                note->opens = Note::Opens::App;
                note->launch.clear();
            }
            senders.insert(row.sender);
            notes.push_back(std::move(*note));
        }
        count_ = notes.size();
        senders_ = senders.size();
        Publish(std::move(notes));
        seen_ = true;
        version_ = version;
        ends_ = ends;
        apps_ = apps;
        return SQLITE_OK;
    }

    static const Sender& SenderOf(const std::wstring& id, std::optional<std::vector<Activator>>& shortcuts) {
        // Only this thread adds to g_senders, and nothing is ever taken out: so it needs the lock only to add.
        if (const auto known = g_senders.find(id); known != g_senders.end()) return known->second;
        Sender sender = LookUp(id, shortcuts);
        const std::lock_guard lock(g_lock);
        return g_senders.emplace(id, std::move(sender)).first->second;
    }

    sqlite3* db_ = nullptr;
    bool allowed_ = false;
    bool refused_ = false, failed_ = false, threw_ = false;   // the log has it
    bool seen_ = false;       // the rest is true: at
    int64_t version_ = 0;     // this data_version, which changes when another program writes,
    int64_t ends_ = 0;        // until the first of the list expires, a FILETIME,
    std::weak_ptr<const std::vector<App>> apps_;   // and with this app list
    size_t count_ = 0, senders_ = 0;               // for the log
};

bool Remove(uint32_t id) {
    try {
        UserNotificationListener::Current().RemoveNotification(id);
        return true;
    } catch (...) {
        Log("notes: can't remove one (0x%08lx)", static_cast<unsigned long>(winrt::to_hresult()));
        return false;
    }
}

// Quitting doesn't wait for this thread: it ends with the process, wherever it is (RunApp's _exit).
void Run() {
    winrt::init_apartment();
    Watcher watcher;
    Clock::time_point next{};
    bool on = false;   // at the last turn: then the database may be open, and one more turn closes it
    std::unique_lock lock(g_lock);
    for (;;) {
        const auto news = [] { return g_begin || !g_removing.empty(); };
        if (g_on || on) g_wake.wait_until(lock, next, news);
        else g_wake.wait(lock, news);
        on = g_on;
        const bool begin = std::exchange(g_begin, false);
        const std::optional<uint32_t> gone = g_removing.empty() ? std::nullopt : std::optional(g_removing.front());
        lock.unlock();
        if (!on) {
            watcher.Close();
        } else if (begin || Clock::now() >= next) {   // also between two of many that are removed
            watcher.Look(begin);
            next = Clock::now() + kLookEvery;
        }
        if (gone && !Remove(*gone)) watcher.Forget();   // it is still there
        lock.lock();
        if (gone) std::erase(g_removing, *gone);
    }
}

// Tells the app which notification was tapped, or opens the address. Can take as long as the other program likes.
HRESULT Open(const Note& note, const std::optional<CLSID>& activator) {
    try {
        if (note.opens == Note::Opens::Address)
            return winrt::Windows::System::Launcher::LaunchUriAsync(winrt::Windows::Foundation::Uri(note.launch)).get() ? S_OK : E_FAIL;
        if (note.opens != Note::Opens::Activator || !activator) return REGDB_E_CLASSNOTREG;
        winrt::com_ptr<INotificationActivationCallback> app;
        winrt::check_hresult(CoCreateInstance(*activator, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(app.put())));   // never into our process
        CoAllowSetForegroundWindow(app.get(), nullptr);
        return app->Activate(note.app.c_str(), note.launch.c_str(), nullptr, 0);
    } catch (...) {
        return winrt::to_hresult();
    }
}
}   // namespace

void WatchNotes(HWND app, bool on) {
    static bool started = false;
    {
        const std::lock_guard lock(g_lock);
        g_app = app;
        g_on = g_begin = on;
    }
    g_wake.notify_one();
    if (on && !std::exchange(started, true)) std::thread(Run).detach();
}

std::vector<Note> NotesNow() {
    const std::lock_guard lock(g_lock);
    g_told = false;
    return g_notes;
}

void RemoveNotes(std::vector<uint32_t> ids) {
    size_t gone = 0;
    {
        const std::lock_guard lock(g_lock);
        for (const uint32_t id : ids)
            if (std::ranges::find(g_removing, id) == g_removing.end()) g_removing.push_back(id);
        gone = std::erase_if(g_notes, [&](const Note& n) { return std::ranges::find(ids, n.id) != ids.end(); });
    }
    g_wake.notify_one();
    if (gone) Tell();
}

void OpenNote(Note note, std::wstring tileApp, HWND splash, WPARAM launch) {
    AllowSetForegroundWindow(ASFW_ANY);   // as in ShellOpen: now, while the user's tap still gives us the right
    const auto apps = Apps();
    const App* app = FindApp(*apps, tileApp);
    std::optional<CLSID> activator;
    {
        const std::lock_guard lock(g_lock);
        if (const auto sender = g_senders.find(note.app); sender != g_senders.end()) activator = sender->second.activator;
    }
    // Two threads: one asks the other program, which may never answer, and one waits for it, and alone decides what comes of it.
    std::thread([note = std::move(note), tileApp, apps, app, activator, splash, launch] {
        winrt::init_apartment();
        const std::wstring name = app ? app->name : tileApp;
        const Clock::time_point start = Clock::now();
        // What an address opens can be another program, and slow: only an activator's app is looked at. FindAppWindow and SwitchTo work
        // on this thread too: ui::IsOurs doesn't know our windows here, but those are tool windows, which count as no app's.
        const bool asks = note.opens == Note::Opens::Activator;
        const auto its = [&] { return asks && app ? FindAppWindow(*app, *apps) : nullptr; };
        const bool open = its() != nullptr;
        const auto answer = std::make_shared<std::promise<HRESULT>>();
        const std::shared_future<HRESULT> result = answer->get_future();
        std::thread([answer, note, activator] {
            winrt::init_apartment();
            answer->set_value(Open(note, activator));
            winrt::uninit_apartment();
        }).detach();
        const auto outcome = [&](std::chrono::milliseconds limit) {
            return result.wait_until(start + limit) == std::future_status::ready ? result.get() : HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        };
        HRESULT hr = outcome(asks ? kLookTime : kAnswerTime);
        double ms = MsSince(start);
        HWND window = nullptr;   // comes forward, as by a tap on the app's tile
        bool starts = false;     // the app, as by ShellOpen; neither: it is left alone
        if (asks && SUCCEEDED(hr)) {
            // Some apps take it and show nothing. Then the foreground is still ours: not ui::IsOurs, which goes by the thread.
            const auto ours = [] {
                DWORD front = 0;   // stays 0 if nothing has it: it is on its way to what has opened
                GetWindowThreadProcessId(GetForegroundWindow(), &front);
                return front == GetCurrentProcessId();
            };
            std::this_thread::sleep_until(start + kLookTime);
            if (ours() && !(window = its())) {
                std::this_thread::sleep_until(start + kLookAgainTime);   // its first window may be on its way
                if (ours()) {   // else something has opened by now, or the user has gone on
                    window = its();
                    starts = !window;
                }
            }
        } else {
            // An app that is open may never answer: Windows starts its program once more, which hands over to the first and ends.
            if (open) window = its();   // again: its latest by now
            if (!window) {
                hr = outcome(kAnswerTime);
                ms = MsSince(start);
                // From the tray an app can have come up by itself, without an answer. The user may have gone on since: it is left
                // alone. A splash that is still up sees that window as any that is new.
                starts = FAILED(hr) && !its();
            }
        }
        Log("notes: one of %ls, by %s: 0x%08lx after %.0f ms, %s", name.c_str(), asks ? "its activator" : "an address",
            static_cast<unsigned long>(hr), ms, window ? "its window comes forward" : starts ? "the app starts" : "left alone");
        const Switched switched = window ? SwitchTo(window, name) : starts ? Switched::No : Switched::Yes;
        if (switched == Switched::No) ShellOpen(L"shell:AppsFolder\\" + tileApp, name, splash, launch);
        else if (switched == Switched::Refused && splash) PostMessageW(splash, kLaunchFailedMessage, launch, 0);   // it waits for it
        winrt::uninit_apartment();
    }).detach();
}
