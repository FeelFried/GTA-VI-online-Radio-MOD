#pragma once
// The radio wheel's logo tray (a rage::fwuiSeamlessScrollViewer) keeps its place and turns round
// only while it holds no more stations than its list source's limit, 30 in the game (22 of the
// game's + 8). Past that it starts over at the first logo each time the wheel opens, while the
// names go on as they should. The limit is a field of the list source, read by one small virtual
// function (exe+2301D90: mov eax,[rcx+210h]; ret). This makes that function answer `limit` where
// the field holds 30, so more stations fit.
#include <cstdint>

namespace fm {
using TrayLog = void (*)(const char* fmt, ...);
// True when the patch is in (or was already). limit: 31..255.
bool wheel_tray_widen(uintptr_t game_base, uint8_t limit, TrayLog log);
}
