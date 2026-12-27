#pragma once
#include <windows.h>
#include <initializer_list>

// Every charm and quick-button action goes through Do (spec 9.4), so our own panes can replace Windows' panels later.
enum class Action { Search, Start, Settings, About, WiFi, Volume, Screen, Notifications, Power, Language, PcSettings, ExitMode, Desktop, Personalize, Options, TouchKeyboard, Project, ClickToDo };
void Do(Action action, HMONITOR monitor);   // monitor: where our own UI opens

INPUT KeyInput(WORD vk, bool up);   // a press or release of a key, for SendInput
// Presses the keys in order, then lets go in reverse, in one call: nothing of the user's comes in between. False: Windows didn't
// take them all; none stays down all the same.
bool SendKeys(std::initializer_list<WORD> keys);
