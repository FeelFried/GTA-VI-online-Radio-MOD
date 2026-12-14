#pragma once

#include "radio_engine.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace fm {

// Custom's own logo picture. Custom borrows the logo slot of Thrillbilly Mud Club Radio, a hidden
// station that is not on the wheel (station_icon = -1). The game reads that logo's texture (256x256
// BC7) with DirectStorage; the plugin hands that read the user's picture instead.
// Nothing on disk is changed. The read is recognised by its place in ttdb_ui.ttpf (GTA VI 1.0.2.1); if
// it does not come, the wheel shows the Thrillbilly logo.
// image_path = Custom's own logo (may be empty: the Thrillbilly logo stays). extra = more pictures
// (one per internet radio station); custom_logo_select(1 + i) picks extra[i], 0 = Custom's own.
bool custom_logo_start(LogFn log, const std::wstring& image_path, const std::vector<std::wstring>& extra = {});
void custom_logo_stop();
// Which picture the game gets the next time it loads the logo texture (any thread). The game
// decides when that is: the wheel may keep the previous logo until it reloads its logos.
void custom_logo_select(int index);
// The picture the game loaded last (-1 = it hasn't loaded the logo through the plugin yet).
int custom_logo_given();

// The picture (any format Windows decodes: PNG, JPG, BMP, GIF, TIFF, ...) scaled to 256x256 and
// encoded as the game stores the texture: BC7, tiled. 65536 bytes; empty on failure (`error` says why).
std::vector<uint8_t> custom_logo_encode(const std::wstring& image_path, std::string& error);

// The picture as 256x256 RGBA (8 bits a channel, rows top to bottom); false on failure (`error` says why).
bool custom_logo_rgba(const std::wstring& image_path, std::vector<uint8_t>& rgba, std::string& error);

} // namespace fm
