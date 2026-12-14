#pragma once

#include "radio_engine.hpp"

#include <cstdint>
#include <string>

namespace fm {

// Text label used only by the Custom station's wheel entry (joaat("VIP_RADIO_CUSTOM")).
inline constexpr uint32_t kCustomLabel = 0xF60CF1EAu;

// Hooks the game's text dictionary lookup. template_label = a real label whose text object is
// copied as the model for Custom's (it is only read, never changed).
bool text_hook_install(LogFn log, uint32_t template_label);
bool text_hook_have_template();
// Builds Custom's text object once a template has been seen. Returns true when Custom has a name.
bool text_hook_build(LogFn log, const std::string& name);
bool text_hook_ready();
// Changes Custom's label text after text_hook_build succeeded (game thread). The game may keep
// showing the old text until the radio wheel is opened again.
bool text_hook_set(const std::string& text);
// The radio wheel's song lines for Custom: sets the text of Custom's song title / artist labels
// (game thread). An empty string means no label (the game then shows no line).
bool text_hook_set_song(const std::string& title, const std::string& artist);
// The text of any other label (the wheel's own stations: names, song lines), answered by the same
// hook. Needs Custom's object to be built first (text_hook_build). Game thread.
bool text_hook_set_label(uint32_t label, const std::string& text);
// Custom's current song title (artist = false) or artist (artist = true) label, or 0 for none.
// Safe from any thread.
uint32_t text_hook_song_label(bool artist);
// GetTickCount64() of the last frame the radio wheel was on screen (0 = never).
unsigned long long text_hook_wheel_open_ms();
// Stop answering Custom's label (falls back to the game's normal lookup).
void text_hook_disable();

} // namespace fm
