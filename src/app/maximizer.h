#pragma once
#include <string>
#include <vector>

// Forced maximize (spec 9.8) while Windows 8 mode is on. Starting also maximizes the windows already open.
void StartMaximizer(const std::vector<std::wstring>& exclusions);
void StopMaximizer();
