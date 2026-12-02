#pragma once
#include <windows.h>

namespace xi12::native::driver_keys {
// Graphics drivers poll the keyboard (GetAsyncKeyState, GetKeyState) from threads of their own. Windower answers both for
// the whole process from the game's DirectInput keyboard, which it frees before it stores the new one while the game
// rebuilds that device: a driver thread arriving in between reads the freed one and the game crashes (KraturLabs/XIris#9,
// AMD's amdxc32.dll under Windower; the drivers are in the game only because XIris draws with D3D12). Here the drivers'
// own imports of the two go straight to Windows' system calls (win32u.dll), never through an add-on's hook. Drivers: the
// files the process loaded from Windows' driver store.
// shortcut: a driver that looks the two up with GetProcAddress is not reached; upgrade if its file never gets a log line.
void direct();   // after each swapchain is made, when the drivers are loaded; logs each file it changed
// One file's import table: its user32 GetAsyncKeyState and GetKeyState entries pointed at `async` and `key`. Returns how
// many entries changed (0 when there are none, or they already point there).
unsigned redirect(HMODULE module, const void *async, const void *key);
}
