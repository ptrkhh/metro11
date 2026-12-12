#pragma once
#include <windows.h>

// Every charm and quick-button action goes through Do (spec 9.4), so our own panes can replace Windows' panels later.
enum class Action { Search, Start, Settings };
void Do(Action action, HMONITOR monitor);   // monitor: where our own UI opens
