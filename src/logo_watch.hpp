#pragma once
// A test (logo_watch=1 in the ini): which code of the game reads the radio wheel's info table
// ({station, name label, logo} entries). Hardware breakpoints (the CPU's debug registers, set on
// every thread of the game) on a few of its fields; each place in the game's code that touches
// them is written to the log once, with the calls that led there. Changes nothing in the game.
#include <cstdint>

namespace fm {
using WatchLog = void (*)(const char* fmt, ...);
// manager: the radio object; table: its info table; count: entries in it.
void logo_watch(uintptr_t game_base, uint64_t manager, uint64_t table, uint32_t count, WatchLog log);
// logo_watch=2: execute breakpoints on four functions of the wheel's logo tray (a SeamlessScrollViewer):
// each call is written to the log with the tray's numbers.
void tray_trace(uintptr_t game_base, WatchLog log, uint32_t limit = 0);   // limit: test, raise the tray's limit (0 = no)
}
