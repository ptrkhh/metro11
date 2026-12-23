#pragma once
#include <windows.h>

// Typing on Start opens Windows Search, and the text goes there (spec 9.5). Windows has no way to open it with a text, so:
// the text is kept, the real keys that follow are held back (keys.h), and both are sent once Windows Search has the
// foreground. Else, after 2 s, or once another program has been in front for a moment, they are dropped, and what follows
// is ignored until the typing has paused for a second, or up to its Enter: we never search for half a word. The text is
// only ever in memory, and the log never says anything of it. UI thread only.
void TypeToSearch(HWND window, wchar_t first);   // `first` was typed on `window`, which must have the foreground
// `window` gives its messages here first, also once it has closed. True: it does nothing else. While the text waits, that
// is every key from before the holding, and every injected one: they go along. After a drop, it is the rest of the word.
bool TypingMessage(UINT msg, WPARAM wp);
void SkipWord();            // a letter came when typing does nothing: nor does the rest of its word, as after a drop
void ForgetSkippedWord();   // Start opens: the next letter begins a word
