#include "actions.h"
#include <initializer_list>
#include <iterator>
#include <vector>
#include "files.h"

namespace {
INPUT Key(WORD vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (vk == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    return in;
}

// Presses the keys in order, then lets go in reverse. Our keyboard hook ignores injected keys.
void SendKeys(std::initializer_list<WORD> keys) {
    std::vector<INPUT> in;
    for (const WORD vk : keys) in.push_back(Key(vk, false));
    for (auto it = std::rbegin(keys); it != std::rend(keys); ++it) in.push_back(Key(*it, true));
    if (SendInput(UINT(in.size()), in.data(), sizeof(INPUT)) != in.size())
        Log("actions: Windows didn't take the keys (error %lu)", GetLastError());
}
}   // namespace

void Do(Action action, [[maybe_unused]] HMONITOR monitor) {
    switch (action) {
    case Action::Search:
        SendKeys({VK_LWIN, 'S'});   // Windows Search [U]
        break;
    case Action::Start:
        SendKeys({VK_LWIN});   // Windows' own Start, until ours (Plan 4)
        break;
    case Action::Settings:
        Log("actions: the Settings pane arrives in Task 9");
        break;
    }
}
