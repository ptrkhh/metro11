#pragma once
#include <windows.h>

// Typing on Start opens Windows Search, and the text goes there (spec 9.5). Windows has no way to open it with a text, so:
// the text is kept, the real keys that follow are held back (keys.h), and both are sent once Windows Search has the
// foreground. Else, after 2 s, they are dropped. The text is only ever in memory, and the log never says anything of it.
// UI thread only.
void TypeToSearch(HWND window, wchar_t first);   // `first` was typed on `window`, which must have the foreground
// `window` gives its messages here first, also once it has closed. True: a key from before the holding, or an injected
// one, while the text waits: it goes along, and does nothing else.
bool TypingMessage(UINT msg, WPARAM wp);
