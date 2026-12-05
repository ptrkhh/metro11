#include "files.h"
#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <sstream>

std::filesystem::path DataDir() {
    wchar_t buffer[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    const std::filesystem::path base =
        n > 0 && n < MAX_PATH ? std::filesystem::path(buffer) : std::filesystem::temp_directory_path();
    std::error_code ignored;
    std::filesystem::create_directories(base / L"metro11", ignored);
    return base / L"metro11";
}

std::wstring ExePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

std::optional<std::string> ReadWholeFile(const std::filesystem::path& file) {
    std::ifstream f(file, std::ios::binary);
    if (!f) return std::nullopt;
    std::ostringstream text;
    text << f.rdbuf();
    return text.str();
}

bool WriteFileAtomic(const std::filesystem::path& file, std::string_view bytes) {
    std::filesystem::path temp = file;
    temp += L".tmp";
    const HANDLE h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(h, bytes.data(), DWORD(bytes.size()), &written, nullptr) && written == bytes.size() &&
                    FlushFileBuffers(h);
    CloseHandle(h);
    if (ok && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}

static const std::filesystem::path& LogPath() {
    static const std::filesystem::path path = DataDir() / L"metro11.log";
    return path;
}

void Log(const char* format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[1200];
    const int n = snprintf(line, sizeof line, "%04d-%02d-%02d %02d:%02d:%02d.%03d %5lu %s\r\n", t.wYear, t.wMonth,
                           t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentProcessId(), text);
    OutputDebugStringA(line);
    const HANDLE h = CreateFileW(LogPath().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, line, DWORD(std::clamp(n, 0, int(sizeof line) - 1)), &written, nullptr);
    CloseHandle(h);
}

void RotateLog() {
    std::error_code ec;
    if (std::filesystem::file_size(LogPath(), ec) <= 1024 * 1024 || ec) return;
    std::filesystem::path old = LogPath();
    old += L".old";
    MoveFileExW(LogPath().c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
}
