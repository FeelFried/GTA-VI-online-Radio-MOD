#pragma once

#include "radio_engine.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace fm {

struct OverlayState {
    bool   show = false;           // draw now (radio wheel open on the Custom song)
    double pos_s = 0, len_s = 0;   // song position / length, seconds
    float  x = 0, y = 0, w = 0, h = 0;   // bar rectangle, fractions of the game window
    float  text_size = 0.019f;     // time text height, fraction of the window height
    uint8_t fill[4] = {255, 140, 0, 255};     // RGBA, played part
    uint8_t back[4] = {255, 255, 255, 64};    // RGBA, rest of the bar
    // Volume: a vertical bar under the song bar, shown for a few seconds after a change.
    int    vol = 0;                // 0..100
    unsigned long long vol_ms = 0; // GetTickCount64() of the last change (0 = never)
    float  vol_hold_s = 2.0f;      // fully visible this long, then fades out
    float  vol_h = 0.085f;         // bar height, fraction of the window height
    // Music source name, shown for a few seconds after switching (Local Music / a YouTube link).
    std::string source;
    unsigned long long source_ms = 0;
    // Controls box (bottom left) while the radio wheel is open: title and (action, buttons) rows.
    bool wheel_open = false;
    bool xbox_names = false;      // button labels: Xbox (LT/RT) instead of PlayStation (L2/R2)
    int game_w = 0, game_h = 0;   // the game's output size (VISE's overlay draws in it); 0 = use the window
    std::string controls_title;
    std::vector<std::pair<std::string, std::string>> controls;
    // A logo drawn over Custom's tile on the wheel (the game only loads Custom's own logo once):
    // a picture under VISE's scripts folder, its centre and its size (fractions of the game picture's
    // width / height; size = fraction of the height). Empty = none.
    std::string logo;
    std::wstring logo_file;   // the same picture as a full path (drawn by the plugin's own window when VISE doesn't draw)
    float logo_x = 0.5f, logo_y = 0.0837f, logo_size = 0.100f;
};

// The game's main window (null if not found).
void* overlay_game_window();
void overlay_start(LogFn log);
void overlay_stop();
void overlay_update(const OverlayState& s);

} // namespace fm
