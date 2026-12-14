#pragma once

#include "radio_engine.hpp"

namespace fm {

// Watches the radio wheel's song line natives (see song_hook.cpp); every call goes on to the game.
bool song_hook_install(LogFn log);
// GetTickCount64() of the last time the game asked for any station's song text (radio wheel open).
unsigned long long song_hook_last_call_ms();

} // namespace fm
