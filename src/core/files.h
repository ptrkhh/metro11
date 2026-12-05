#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// %LOCALAPPDATA%\metro11, created if missing.
std::filesystem::path DataDir();
// Full path of the running exe.
std::wstring ExePath();
// The whole file; nullopt if it can't be read.
std::optional<std::string> ReadWholeFile(const std::filesystem::path& file);
// Writes and flushes <file>.tmp, then renames it over `file`, so readers never see half a file.
// False if anything fails; the parent folder must exist.
bool WriteFileAtomic(const std::filesystem::path& file, std::string_view bytes);
// Appends a timestamped line to DataDir()\metro11.log. Safe from any thread and from both metro11 processes.
void Log(const char* format, ...);
// At startup: a log over 1 MB is renamed to metro11.log.old.
void RotateLog();
