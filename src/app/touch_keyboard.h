#pragma once

// Shows Windows' touch keyboard, or hides it, as the taskbar's button does (spec 9.4), 250 ms from now: by then the window the
// user types in has the foreground back. Never waits. A notification says if Windows couldn't. UI thread only.
void ToggleTouchKeyboard();
