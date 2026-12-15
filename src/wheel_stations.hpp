#pragma once
// Internet radio stations of their own on the game's radio wheel, beside the game's stations.
//
// A C++ port of the game side of ViceRadio (https://github.com/Ember-ReD/ViceRadio, src/larp/,
// AGPL-3.0-only, by Ember-ReD): each station is one block of memory holding a station object the
// game builds itself, a deck with one endless track that plays through the game's "outside audio"
// sound (the one televisions and films use), and a ring buffer of 16-bit stereo PCM at 48 kHz that
// this plugin tops up every frame. The game does the mixing, the volume and the in-car / outside
// effects. Names and song texts reach the wheel through the plugin's text hook (text_hook.cpp).
//
// Everything here runs on the game's script thread (VISE's tick), except the audio callback
// (FillFn), which the game calls from its audio update.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ws {

using LogFn = void (*)(const char* fmt, ...);

// The PCM for a station: `samples` interleaved stereo 16-bit samples at 48 kHz (frames * 2).
// `stream` changes every time the game starts the station's sound again.
using FillFn = void (*)(uint32_t hash, uint32_t stream, int16_t* out, size_t samples);

struct Listing {
    uint32_t hash = 0;      // name_hash of something unique to the station
    std::string name;       // UTF-8, shown on the wheel
    uint64_t logo = 0;      // texture of its logo (load_logo); 0 or not loaded = a game station's logo
    bool operator==(const Listing& o) const { return hash == o.hash && name == o.name && logo == o.logo; }
};

// The game's name hash (joaat, lower case).
uint32_t name_hash(const std::string& text);

// Sets the text of a label (station names, song lines). The plugin's own text hook answers them.
using TextFn = bool (*)(uint32_t label, const std::string& text);

// Checks every game function used against this game build. false: nothing is touched, ever.
bool install(uintptr_t game_base, LogFn log, FillFn fill, TextFn text);
bool installed();
// The logo_watch test (logo_watch.hpp): on before install.
void set_logo_watch(bool on);


// The stations to show and their volume in dB (0 = the level of the game's stations).
// Call every tick: it settles the radio when something changed, retrying once a second.
void update(const std::vector<Listing>& listings, float volume_db);

// Logos (texture pools made by wheel_logo.cpp). load_logo has the game load a pool file (an ANSI path
// under 250 characters); true once the texture is there. The game holds at most 240 pools until it
// restarts.
bool load_logo(uint64_t texture, const std::string& pool_path);
bool logo_loaded(uint64_t texture);

// The station of ours the radio is tuned to (the player's car / the wheel), if any.
std::optional<uint32_t> tuned();

// Song text on the wheel for one of our stations.
bool show_song(uint32_t hash, const std::string& title, const std::string& artist);

// Off the radio (unload). Stations being heard stay until nobody hears them.
void leave();
void uninstall();

}  // namespace ws
