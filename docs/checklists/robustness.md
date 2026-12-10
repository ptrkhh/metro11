# Robustness checklist

Spec section 11 lists the required behaviour; section 14 asks for this checklist. Run it on the 2-in-1 after each plan that touches a row. Keep the latest result per row, with its date.

Reading the state:
- `build\<preset>\src\core\system_check.exe` prints `autohide=<0|1> left=<0|1> right=<0|1>`: taskbar auto-hide and Windows' own edge swipes.
- `%LOCALAPPDATA%\metro11\` holds:
  - `settings.json`.
  - `stock-backup.txt`, which exists only while the mode has changed Windows.
  - `metro11.log`.
- Processes: `Get-CimInstance Win32_Process -Filter "Name='metro11.exe'" | Select-Object ProcessId, CommandLine`

## App core (plan 2)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| A1 | First start: no `settings.json`; run `metro11.exe` | Tray icon. `autohide=1 left=0 right=0`. The backup holds the values from before. `settings.json` has `"mode":true`. The HKCU Run value `metro11` points at this exe. | pass 2026-12-09 (de089c8) |
| A2 | Tray > Exit Windows 8 mode | The values from before are back; no backup; `"mode":false`. A right-edge swipe opens Notification Center. | pass 2026-12-05 (5622031) |
| A3 | Tray > Enter Windows 8 mode | `autohide=1 left=0 right=0` again. | pass 2026-12-06 (5622031) |
| A4 | Tray > Quit | The values from before are back. No `metro11.exe` running. `"mode":true` is kept. | pass 2026-12-06 (5622031) |
| A5 | Run `metro11.exe` twice | One tray icon; two processes (watchdog and app). | pass 2026-12-09 (de089c8) |
| A6 | Kill the app process | A new one within 2 s; the mode stays on; the backup still holds the values from before. | pass 2026-12-06 (9813414) |
| A7 | Suspend the app process | Within 20 s the log says it isn't responding, and a new app process runs. | pass 2026-12-06 (9813414; about 22 s, including test-tool overhead) |
| A8 | Kill the app 3 times within 5 minutes | The notice. The values from before are back; `"mode":false`; no `metro11.exe` running. Started again: tray icon, mode off. | pass 2026-12-06 (9813414 and 9c42543); also when the restart itself fails |
| A9 | Restart Explorer: `taskkill /f /im explorer.exe`, then `explorer.exe` | The tray icon comes back; the taskbar still auto-hides. | pass 2026-12-09 (de089c8) |
| A10 | Sleep, then wake | Tray icon; `autohide=1 left=0 right=0`. | pass 2026-12-09 (de089c8) |
| A11 | Sign out, then sign in | metro11 starts by itself; the taskbar is auto-hidden from the start. In metro11.log there is no "the app crashed" line at the sign-out time. | pending: the user removed the dev-build autostart; run it with the Plan 6 package |
| A12 | After a Windows feature update, with metro11 quit | `system_check.exe` prints real values (no `?`), and `system_check.exe --flip` prints four ok lines. | pending: no update yet |
| M1 | Open Notepad | It opens maximized. | pass 2026-12-06 (32e6f89) |
| M2 | Notepad: wait 2 s, then restore down (the title-bar button) | Maximized again. | pass 2026-12-06 (32e6f89) |
| M3 | Win+Left on Notepad. Then drag Notepad by its title bar and drop it in the middle of the screen. | It stays snapped. After the drop, it is maximized. | pass 2026-12-06 (32e6f89) |
| M4 | Minimize Notepad (not snapped), then restore it from the taskbar | It stays minimized until restored, then comes back maximized. A snapped window comes back snapped. | pass 2026-12-06 (32e6f89) |
| M5 | Notepad: type text, close it ("Save changes?" prompt). Separately, open `winver`. | Neither the prompt nor About Windows is maximized. | pass 2026-12-09 (1efb3e5) |
| M6 | Edge: press F11 | Edge stays full screen. | pass 2026-12-06 (32e6f89) |
| M7 | Open Terminal as administrator | It is left as it is (Windows blocks us without the admin helper). | pass 2026-12-06 (32e6f89) |
| M8 | Click Notepad's restore-down button 4 times, about 1.5 s apart (not faster than 1 s; all four within 5 s) | The fourth restore sticks: metro11 gave up on that window. | pass 2026-12-06 (32e6f89) |
| M9 | Tray > Exit Windows 8 mode, then open a new Notepad window | Open windows stay maximized. The new one opens at its normal size. | pass 2026-12-06 (32e6f89) |
| M10 | Notepad: File > Open, then File > Save As; Edge: Settings > Downloads > Change (folder picker); open the Settings app | All three pickers open maximized, and so does Settings. | pass 2026-12-09 (1efb3e5) |
| M11 | Add `"notepad.exe"` to `maximizeExclusions` in `settings.json`, restart metro11, open Notepad and its File > Open | Neither is maximized by metro11. Note: a picker metro11 maximized before reopens maximized from Windows' own per-app dialog memory; restore it once and it remembers. | pass 2026-12-09 (1efb3e5) |
