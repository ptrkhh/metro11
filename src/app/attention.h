#pragma once
#include <windows.h>

// Apps that want attention: Windows blinks their button on the taskbar (spec 9.2, 9.6). The switcher's strip marks them, and
// while the taskbar is hidden a small sign at the left edge shows the app's icon for a while: a tap opens the app. There is none
// for an app that is in sight already. UI thread only.
void StartAttention(HWND app);   // while the mode is on. Windows tells the app's window of every blink
void StopAttention();
bool OnShellHook(UINT msg, WPARAM wp, LPARAM lp);   // from the app's window. True: it was one
bool WantsAttention(HWND w);     // since its button blinked it hasn't been in front
void AttentionForeground(HWND w);   // the foreground hook's: that app has been seen
void PollAttention();            // every ~50 ms, but not on the secure desktop: the sign comes with it, and its time runs
void CloseAttention();           // the sign goes at once, also one still to come. The app still wants attention
HWND AttentionWindow();          // the sign's. Null: there is none, or it is on its way out
