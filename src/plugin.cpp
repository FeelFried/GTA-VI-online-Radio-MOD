// plugin.cpp  --  GTA6 Custom Radio, a VISE plugin (GTA VI 1.0.2.1, PC runners)
//
// Internet radio on the game's own radio wheel: up to 32 places beside the game's stations, each
// one or more stations from radio_stations.txt ([slot1] .. [slot32]; past 8 the wheel's logo tray is
// widened, wheel_tray.cpp). Every place streams the station
// picked in it all the time and plays through the game's own sound (wheel_stations.cpp,
// wheel_feed.cpp) wherever the game tunes to it: your car, a car you left, speakers, passing cars.
// The wheel shows each one's name, logo (wheel_logo.cpp) and the song it sends.
//
// Files (next to the plugin):   plugins\gta6-custom-radio
//   radio.ini            settings + key/button bindings
//   radio_stations.txt   the stations, their logos and their places on the wheel
//   state.ini            the station picked in each place, the volume (written by the plugin)
//   logos\               the logos in the game's texture format (made by the plugin)
//   radio.log            this plugin's log (also mirrored into vise.log)

#include "radio_engine.hpp"
#include "wheel_probe.hpp"
#include "text_hook.hpp"
#include "song_hook.hpp"
#include "overlay.hpp"
#include "radio_volume_hook.hpp"
#include "ds_pad.hpp"
#include "youtube.hpp"
#include "wheel_stations.hpp"
#include "wheel_tray.hpp"
#include "wheel_feed.hpp"
#include "wheel_logo.hpp"

#include <vise_game.hpp>

#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace N = vise::natives;

// ---- logging (thread-safe; worker thread lines are forwarded to vise.log from the tick) ------
vise::Host g_host(nullptr);
std::mutex g_log_mx;
std::deque<std::string> g_log_queue;
FILE* g_log_file = nullptr;
bool g_log_on = true;   // radio.ini log=0: no radio.log and nothing to the host's log

void logf(const char* fmt, ...)
{
    if (!g_log_on) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lk(g_log_mx);
    if (g_log_file) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        std::fprintf(g_log_file, "[%02d:%02d:%02d] %s\n", t.wHour, t.wMinute, t.wSecond, buf);
        std::fflush(g_log_file);
    }
    if (g_log_queue.size() < 256) g_log_queue.emplace_back(buf);
}

void flush_log_to_host()
{
    std::deque<std::string> q;
    {
        std::lock_guard<std::mutex> lk(g_log_mx);
        q.swap(g_log_queue);
    }
    for (auto& s : q) g_host.log(VISE_LOG_INFO, s);
}

// ---- config ------------------------------------------------------------------------------
struct Config {
    int  song_max_chars = 40;            // longest title / artist on the wheel (0 = no limit)
    int  key_next = VK_NEXT, key_prev = VK_PRIOR;               // next / previous station in the place tuned
    int  key_next_track = VK_END, key_prev_track = VK_HOME;     // the same
    WORD pad_next = 0, pad_prev = 0;
    WORD pad_next_track = XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_A;
    WORD pad_prev_track = XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_B;
    WORD pad_wheel_source = XINPUT_GAMEPAD_X;          // next station in the place, while the wheel is open
    bool wheel_volume = true;                         // Y/B on the open radio wheel = volume
    WORD pad_wheel_vol_up = XINPUT_GAMEPAD_Y, pad_wheel_vol_down = XINPUT_GAMEPAD_B;
    int  volume_step = 5;
    int  game_radio_volume = 100;                     // the radio's volume, 0..100 (start value)
    float vol_bar_height = 0.085f;
    float vol_bar_seconds = 2.0f;
    float bar_x = 0.4350f, bar_y = 0.2850f, bar_w = 0.1220f, bar_h = 0.0055f, bar_text = 0.0250f;
    uint32_t bar_color = 0xFF8C00FF;                  // RRGGBBAA
    bool show_controls = true;                        // controls box in the bottom-left while the wheel is open
    bool log = true;                                  // write radio.log (and the host's log)
    bool more_places = true;                          // widen the wheel's logo tray past the game's 30 (more than 8 places)
    int  button_names = 0;                            // 0 = from the controller in use, 1 = PlayStation, 2 = Xbox
    int  media_slider = 1;                            // which game volume slider is Media (radio)
    bool radio_auto_download = true;                  // fetch ffmpeg for internet radio that isn't MP3
    int  stream_codepage = 0;                         // code page of non-UTF-8 stream titles, 0 = guess
    bool radio_level = true;                          // automatic loudness for internet radio
    float radio_boost = 0.0f;                         // dB on top of it
};

const char kDefaultIni[] =
    "; GTA6 Custom Radio - settings\n"
    ";\n"
    "; Your internet radio stations are on the game's radio wheel, beside the game's own: up to 32 places,\n"
    "; set in radio_stations.txt. While one of them is tuned, the station buttons below switch between\n"
    "; the stations of that place.\n"
    ";\n"
    "; longest song title / artist on the wheel, in characters (0 = no limit)\n"
    "song_max_chars=40\n"
    ";\n"
    "; Keyboard: F1-F12, PGUP, PGDN, HOME, END, INSERT, DELETE, PAUSE, NUMPLUS, NUMMINUS,\n"
    "; a letter/digit, [ ] - = , or a hex virtual-key code like 0x77. Leave empty to disable.\n"
    "; next / previous station in the place tuned on the wheel\n"
    "key_next_source=PGDN\n"
    "key_prev_source=PGUP\n"
    "key_next_track=END\n"
    "key_prev_track=HOME\n"
    ";\n"
    "; Controller: RB LB A B X Y UP DOWN LEFT RIGHT BACK START LS RS joined with +\n"
    "; (PlayStation names work too: CROSS CIRCLE SQUARE TRIANGLE L1 R1 ...)\n"
    "; next station in the place tuned, while the radio wheel is open\n"
    "pad_wheel_source=X\n"
    "; the same at any time (empty = not bound)\n"
    "pad_next_track=RB+A\n"
    "pad_prev_track=RB+B\n"
    "pad_next_source=\n"
    "pad_prev_source=\n"
    ";\n"
    "; volume on the radio wheel: while the wheel is open, these buttons change the radio's volume (the\n"
    "; game's stations and yours). A bar shows it for vol_bar_seconds, then fades.\n"
    "wheel_volume=1\n"
    "pad_wheel_vol_up=Y\n"
    "pad_wheel_vol_down=B\n"
    "volume_step=5\n"
    "; the radio's volume, 0-100 (start value; the one set on the wheel is remembered)\n"
    "game_radio_volume=100\n"
    "vol_bar_height=0.085\n"
    "vol_bar_seconds=2\n"
    "; where the volume bar goes (fractions of the game picture) and its colour (RRGGBB or RRGGBBAA)\n"
    "bar_x=0.4350\n"
    "bar_y=0.2850\n"
    "bar_width=0.1220\n"
    "bar_height=0.0055\n"
    "bar_text=0.0250\n"
    "bar_color=FF8C00\n"
    "; 1 = show the controller controls in the bottom-left corner while the radio wheel is open\n"
    "show_controls=1\n"
    "; 1 = more than 8 places: the wheel's logo tray is widened past the game's 30 stations (0 = the\n"
    ";     game's wheel as it is, 8 places of yours)\n"
    "more_places=1\n"
    "; 1 = write what the mod does to radio.log (0 = no log)\n"
    "log=1\n"
    "; button names on screen: auto (from the controller in use), playstation or xbox\n"
    "button_names=auto\n"
    ";\n"
    "; AAC, OGG/Opus and HLS (.m3u8) streams need ffmpeg, which the mod then downloads into the tools\n"
    "; folder once (about 100 MB). 0 = don't download it (put ffmpeg.exe there yourself; MP3 streams\n"
    "; still play)\n"
    "radio_auto_download=1\n"
    "; code page of song titles that a station doesn't send as UTF-8: 0 = guess (Cyrillic 1251 or\n"
    "; Western 1252), or a Windows code page number such as 1251, 1250, 1252\n"
    "stream_codepage=0\n"
    "; 1 = bring every internet radio station to the same, normal music level (stations differ a lot)\n"
    "radio_level=1\n"
    "; extra loudness for internet radio in dB, on top of that (e.g. 6 = louder, -3 = quieter)\n"
    "radio_boost=0\n";

std::string trim(std::string s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(" \t\r\n");
    s = s.substr(a, b - a + 1);
    const size_t c = s.find(" ;");
    if (c != std::string::npos) s = trim(s.substr(0, c));
    return s;
}

std::string upper(std::string s)
{
    for (auto& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

int parse_key(std::string v)
{
    v = upper(trim(v));
    if (v.empty()) return 0;
    if (v.rfind("0X", 0) == 0) return (int)strtol(v.c_str(), nullptr, 16);
    if (v[0] == 'F' && v.size() >= 2 && isdigit((unsigned char)v[1])) {
        const int n = atoi(v.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
    }
    struct { const char* n; int vk; } names[] = {
        {"PGUP", VK_PRIOR}, {"PAGEUP", VK_PRIOR}, {"PGDN", VK_NEXT}, {"PAGEDOWN", VK_NEXT},
        {"HOME", VK_HOME}, {"END", VK_END}, {"PAUSE", VK_PAUSE}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE},
        {"NUMPLUS", VK_ADD}, {"NUMMINUS", VK_SUBTRACT}, {"[", VK_OEM_4}, {"]", VK_OEM_6},
        {"-", VK_OEM_MINUS}, {"=", VK_OEM_PLUS}, {",", VK_OEM_COMMA}, {".", VK_OEM_PERIOD},
    };
    for (auto& n : names)
        if (v == n.n) return n.vk;
    if (v.size() == 1 && isalnum((unsigned char)v[0])) return v[0];
    return 0;
}

WORD parse_pad(std::string v)
{
    v = upper(trim(v));
    WORD bits = 0;
    size_t pos = 0;
    while (pos <= v.size()) {
        size_t e = v.find('+', pos);
        if (e == std::string::npos) e = v.size();
        const std::string t = trim(v.substr(pos, e - pos));
        pos = e + 1;
        struct { const char* n; WORD b; } names[] = {
            {"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER}, {"LB", XINPUT_GAMEPAD_LEFT_SHOULDER},
            {"A", XINPUT_GAMEPAD_A}, {"B", XINPUT_GAMEPAD_B}, {"X", XINPUT_GAMEPAD_X}, {"Y", XINPUT_GAMEPAD_Y},
            {"UP", XINPUT_GAMEPAD_DPAD_UP}, {"DOWN", XINPUT_GAMEPAD_DPAD_DOWN},
            {"LEFT", XINPUT_GAMEPAD_DPAD_LEFT}, {"RIGHT", XINPUT_GAMEPAD_DPAD_RIGHT},
            {"BACK", XINPUT_GAMEPAD_BACK}, {"START", XINPUT_GAMEPAD_START},
            {"LS", XINPUT_GAMEPAD_LEFT_THUMB}, {"RS", XINPUT_GAMEPAD_RIGHT_THUMB},
            // PlayStation names for the same buttons
            {"CROSS", XINPUT_GAMEPAD_A}, {"CIRCLE", XINPUT_GAMEPAD_B}, {"SQUARE", XINPUT_GAMEPAD_X},
            {"TRIANGLE", XINPUT_GAMEPAD_Y}, {"L1", XINPUT_GAMEPAD_LEFT_SHOULDER}, {"R1", XINPUT_GAMEPAD_RIGHT_SHOULDER},
            {"CREATE", XINPUT_GAMEPAD_BACK}, {"SHARE", XINPUT_GAMEPAD_BACK}, {"OPTIONS", XINPUT_GAMEPAD_START},
            {"L3", XINPUT_GAMEPAD_LEFT_THUMB}, {"R3", XINPUT_GAMEPAD_RIGHT_THUMB},
        };
        for (auto& n : names)
            if (t == n.n) bits |= n.b;
    }
    return bits;
}

bool read_text(const std::wstring& path, std::string& out)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[4096];
    size_t r;
    out.clear();
    while ((r = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, r);
    fclose(f);
    if (out.size() >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF)
        out.erase(0, 3);
    return true;
}

void write_text_if_missing(const std::wstring& path, const char* text)
{
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    if (FILE* f = _wfopen(path.c_str(), L"wb")) {
        fputs(text, f);
        fclose(f);
    }
}

template <typename F>
void for_each_line(const std::string& text, F&& fn)
{
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        fn(line);
    }
}

// Appends settings that a newer plugin version knows about but the user's radio.ini lacks,
// with their default values, so the file never has to be deleted after an update.
void add_missing_ini_keys(const std::wstring& path)
{
    std::string have;
    if (!read_text(path, have)) return;
    std::string have_upper = "\n" + upper(have);
    std::string add, notes;   // notes: the comment lines right above a setting, added with it
    for_each_line(kDefaultIni, [&](const std::string& raw) {
        const std::string line = trim(raw);
        if (line.empty()) return;
        if (line[0] == ';') { notes += raw + "\n"; return; }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) { notes.clear(); return; }
        const std::string key = upper(trim(line.substr(0, eq)));
        if (have_upper.find("\n" + key + "=") == std::string::npos) add += notes + raw + "\n";
        notes.clear();
    });
    if (add.empty()) return;
    if (FILE* f = _wfopen(path.c_str(), L"ab")) {
        if (!have.empty() && have.back() != '\n') fputs("\n", f);
        fputs("; --- added by a GTA6 Custom Radio update ---\n", f);
        fputs(add.c_str(), f);
        fclose(f);
    }
}

Config load_config(const std::wstring& path)
{
    Config c;
    std::string text;
    if (!read_text(path, text)) return c;
    for_each_line(text, [&](const std::string& raw) {
        const std::string line = trim(raw);
        if (line.empty() || line[0] == ';' || line[0] == '#') return;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) return;
        const std::string k = upper(trim(line.substr(0, eq)));
        const std::string v = trim(line.substr(eq + 1));
        if (k == "SONG_MAX_CHARS") c.song_max_chars = atoi(v.c_str());
        else if (k == "KEY_NEXT" || k == "KEY_NEXT_SOURCE") c.key_next = parse_key(v);
        else if (k == "KEY_PREV" || k == "KEY_PREV_SOURCE") c.key_prev = parse_key(v);
        else if (k == "KEY_NEXT_TRACK" || k == "KEY_SKIP") c.key_next_track = parse_key(v);
        else if (k == "KEY_PREV_TRACK") c.key_prev_track = parse_key(v);
        else if (k == "PAD_NEXT" || k == "PAD_NEXT_SOURCE") c.pad_next = parse_pad(v);
        else if (k == "PAD_PREV" || k == "PAD_PREV_SOURCE") c.pad_prev = parse_pad(v);
        else if (k == "PAD_NEXT_TRACK" || k == "PAD_SKIP") c.pad_next_track = parse_pad(v);
        else if (k == "PAD_PREV_TRACK") c.pad_prev_track = parse_pad(v);
        else if (k == "PAD_WHEEL_SOURCE") c.pad_wheel_source = parse_pad(v);
        else if (k == "WHEEL_VOLUME") c.wheel_volume = atoi(v.c_str()) != 0;
        else if (k == "PAD_WHEEL_VOL_UP") c.pad_wheel_vol_up = parse_pad(v);
        else if (k == "PAD_WHEEL_VOL_DOWN") c.pad_wheel_vol_down = parse_pad(v);
        else if (k == "VOLUME_STEP") c.volume_step = atoi(v.c_str());
        else if (k == "GAME_RADIO_VOLUME") c.game_radio_volume = std::clamp(atoi(v.c_str()), 0, 100);
        else if (k == "VOL_BAR_HEIGHT") c.vol_bar_height = (float)atof(v.c_str());
        else if (k == "VOL_BAR_SECONDS") c.vol_bar_seconds = (float)atof(v.c_str());
        else if (k == "BAR_X") c.bar_x = (float)atof(v.c_str());
        else if (k == "BAR_Y") c.bar_y = (float)atof(v.c_str());
        else if (k == "BAR_WIDTH") c.bar_w = (float)atof(v.c_str());
        else if (k == "BAR_HEIGHT") c.bar_h = (float)atof(v.c_str());
        else if (k == "BAR_TEXT") c.bar_text = (float)atof(v.c_str());
        else if (k == "BAR_COLOR") {
            std::string h = v;
            if (!h.empty() && h[0] == '#') h.erase(0, 1);
            uint32_t col = (uint32_t)strtoul(h.c_str(), nullptr, 16);
            if (h.size() <= 6) col = (col << 8) | 0xFF;
            c.bar_color = col;
        }
        else if (k == "SHOW_CONTROLS") c.show_controls = atoi(v.c_str()) != 0;
        else if (k == "LOG") c.log = atoi(v.c_str()) != 0;
        else if (k == "MORE_PLACES") c.more_places = atoi(v.c_str()) != 0;
        else if (k == "BUTTON_NAMES") {
            const std::string u = upper(trim(v));
            c.button_names = u == "PLAYSTATION" || u == "PS" ? 1 : u == "XBOX" ? 2 : 0;
        }
        else if (k == "MEDIA_SLIDER") c.media_slider = atoi(v.c_str());
        else if (k == "RADIO_AUTO_DOWNLOAD") c.radio_auto_download = atoi(v.c_str()) != 0;
        else if (k == "STREAM_CODEPAGE") c.stream_codepage = atoi(v.c_str());
        else if (k == "RADIO_LEVEL") c.radio_level = atoi(v.c_str()) != 0;
        else if (k == "RADIO_BOOST") c.radio_boost = (float)atof(v.c_str());
    });
    return c;
}

const char kDefaultRadios[] =
    "# GTA6 Custom Radio - internet radio stations\n"
    "#\n"
    "# One station per line: a name, '=', and the station's stream link. A link alone works too (the\n"
    "# name is then \"Radio 1\", ...). To give a station a logo, add | and a picture in this folder after\n"
    "# the link (PNG, JPG, ...; square, best 256x256):\n"
    "#   Dorognoe Radio=https://dorognoe.hostingradio.ru:8000/dorognoe | dorognoe.png\n"
    "#\n"
    "# The radio wheel has room for 32 places of yours beside the game's stations (8 with more_places=0\n"
    "# in radio.ini). Sections [slot1] .. [slot32] say which stations share a place: while the place is tuned, the station buttons (X on the\n"
    "# open wheel, Page Down / Page Up) switch between them, and the wheel shows the one playing with its\n"
    "# name, logo and song. Without any section the first stations get a place each (up to 32).\n"
    "#   [slot1]\n"
    "#   Station A=https://...\n"
    "#   Station B=https://...\n"
    "#   [slot2]\n"
    "#   Station C=https://...\n"
    "#\n"
    "# Use the direct stream link (Icecast / Shoutcast, http or https, any port), or a .m3u / .pls /\n"
    "# .m3u8 playlist link. MP3 streams play right away; AAC, OGG/Opus and HLS streams need ffmpeg,\n"
    "# which the mod downloads once by itself (see radio_auto_download in radio.ini).\n"
    "#\n"
    "# Playlists: a line with just a .m3u / .m3u8 / .pls file in this folder (or a full path) adds every\n"
    "# station in it, named as in the playlist:\n"
    "#   my stations.m3u\n"
    "#\n"
    "# Remove the # in front of a line to use it. Lines starting with # are ignored.\n"
    "# Save the file and the change applies in game within a couple of seconds (no restart needed).\n"
    "#\n"
    "#Dorognoe Radio=https://dorognoe.hostingradio.ru:8000/dorognoe\n"
    "#SomaFM Groove Salad=https://ice2.somafm.com/groovesalad-128-mp3\n"
    "\n";

std::wstring widen(const std::string& s)
{
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

std::string narrow(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

// ---- stations and places on the wheel ------------------------------------------------------
// The game's wheel holds 30 stations in its logo tray and the game's take 22: 8 places of ours. With
// the tray widened (wheel_tray.cpp, more_places=1) there is room for kWheelSlots. Each place is one
// station on the wheel; the station buttons switch between the stations of its [slotN] section.
constexpr int kWheelSlots = 32;
constexpr int kGamePlaces = 8;   // places of ours the game's own wheel can show
int g_places_max = kGamePlaces;  // kWheelSlots once the tray is widened
std::vector<int> g_radio_slot;                  // place of each radio_stations.txt station (0 = none)
std::vector<std::wstring> g_radio_logo;         // its logo picture (full path, empty = none)
std::string g_slot_pick[kWheelSlots + 1];       // the station picked in each place (name, UTF-8)

bool ends_with_ci(const std::string& s, const char* ext)
{
    const size_t n = strlen(ext);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
        if (tolower((unsigned char)s[s.size() - n + i]) != ext[i]) return false;
    return true;
}

bool is_playlist_name(const std::string& s)
{
    return ends_with_ci(s, ".m3u") || ends_with_ci(s, ".m3u8") || ends_with_ci(s, ".pls");
}

// A radio playlist file (.m3u / .m3u8 / .pls, e.g. saved from a radio site, VLC or AIMP): every stream
// link in it becomes a station, named by its #EXTINF / TitleN line. tvg-logo="x.png" pointing to a
// picture in the plugin's folder gives it a logo.
std::vector<fm::Station> load_playlist_file(const std::wstring& path, const std::wstring& folder, size_t first_number,
                                            fm::LogFn log)
{
    std::vector<fm::Station> out;
    std::string text;
    if (!read_text(path, text)) {
        log("radio: playlist %s not found", narrow(path).c_str());
        return out;
    }
    std::string pending_name, pending_logo;
    std::map<int, std::string> pls_title;
    std::vector<std::pair<int, std::string>> pls_file;
    int skipped = 0;
    auto add = [&](const std::string& url, std::string name, const std::string& logo) {
        if (url.find("youtube.com") != std::string::npos || url.find("youtu.be") != std::string::npos) { ++skipped; return; }
        // .m3u files are often in an old code page (e.g. Cyrillic 1251), .m3u8 ones in UTF-8.
        name = fm::text_to_utf8(name);
        if (name.empty()) name = "Radio " + std::to_string(first_number + out.size() + 1);
        fm::Station s;
        s.name = widen(name);
        s.url = url;
        if (!logo.empty() && logo.find("://") == std::string::npos) {
            const std::wstring w = folder + widen(logo);
            if (GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES) s.logo = w;
        }
        out.push_back(std::move(s));
    };
    for_each_line(text, [&](const std::string& raw) {
        const std::string line = trim(raw);
        if (line.empty()) return;
        if (line.rfind("#EXTINF", 0) == 0) {
            // #EXTINF:-1 tvg-logo="x.png" group-title="...",Station name
            const size_t comma = line.rfind(',');
            pending_name = comma == std::string::npos ? std::string() : trim(line.substr(comma + 1));
            pending_logo.clear();
            if (const size_t a = line.find("tvg-logo=\""); a != std::string::npos) {
                const size_t b = line.find('"', a + 10);
                if (b != std::string::npos) pending_logo = line.substr(a + 10, b - (a + 10));
            }
            return;
        }
        if (line[0] == '#' || line[0] == '[' || line[0] == ';') return;
        // .pls: FileN=url, TitleN=name
        const size_t eq = line.find('=');
        if (eq != std::string::npos && (line.rfind("File", 0) == 0 || line.rfind("Title", 0) == 0)) {
            const bool file = line[0] == 'F';
            const int n = atoi(line.c_str() + (file ? 4 : 5));
            if (file) pls_file.push_back({n, trim(line.substr(eq + 1))});
            else pls_title[n] = trim(line.substr(eq + 1));
            return;
        }
        if (line.rfind("http://", 0) == 0 || line.rfind("https://", 0) == 0) {
            add(line, pending_name, pending_logo);
        } else {
            ++skipped;   // a file on disk, not a stream
        }
        pending_name.clear();
        pending_logo.clear();
    });
    for (const auto& [n, url] : pls_file) {
        if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0) add(url, pls_title[n], "");
        else ++skipped;
    }
    log("radio: playlist %s: %zu station(s)%s", narrow(path).c_str(), out.size(),
        skipped ? (", " + std::to_string(skipped) + " entries that aren't stream links skipped").c_str() : "");
    return out;
}

// radio_stations.txt: "Name=URL" or just "URL" per line, optionally "| logo.png" after it.
// [slot1] .. [slot32] sections put the stations below them in that place on the radio wheel.
std::vector<fm::Station> load_stations(const std::wstring& path, fm::LogFn log, std::vector<std::wstring>* playlists = nullptr)
{
    std::vector<fm::Station> out;
    std::string text;
    if (!read_text(path, text)) return out;
    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring folder = slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
    int slot = 0;   // [slot1] .. [slot32]: the stations below share one station on the radio wheel
    for_each_line(text, [&](const std::string& raw) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') return;
        if (line.front() == '[' && line.back() == ']') {
            const std::string sec = upper(trim(line.substr(1, line.size() - 2)));
            slot = 0;
            if (sec.rfind("SLOT", 0) == 0) slot = atoi(sec.c_str() + 4);
            if (slot < 1 || slot > kWheelSlots) {
                log("radio: section %s is not one of [slot1] .. [slot%d]: its stations are in no slot", line.c_str(), kWheelSlots);
                slot = 0;
            }
            return;
        }
        std::string logo;
        if (const size_t bar = line.rfind('|'); bar != std::string::npos && line.find("http") < bar) {
            logo = trim(line.substr(bar + 1));
            line = trim(line.substr(0, bar));
        }
        // A playlist file in this folder (or a full path): all its stations.
        if (line.find("http") == std::string::npos && is_playlist_name(line)) {
            const std::wstring w = widen(line);
            const std::wstring p = (w.size() > 1 && (w[1] == L':' || w[0] == L'\\')) ? w : folder + w;
            if (playlists) playlists->push_back(p);
            for (auto& s : load_playlist_file(p, folder, out.size(), log)) {
                s.slot = slot;
                out.push_back(std::move(s));
            }
            return;
        }
        // The link starts after "Name=" (a name may itself contain "http"), or is the whole line.
        const size_t eqh = line.find("=http");
        const size_t h = eqh != std::string::npos ? eqh + 1 : line.find("http");
        if (h == std::string::npos) return;
        std::string url = trim(line.substr(h));
        if (const size_t sp = url.find_first_of(" \t"); sp != std::string::npos) url.resize(sp);
        std::string name = h > 0 ? trim(line.substr(0, h)) : std::string();
        if (!name.empty() && name.back() == '=') name = trim(name.substr(0, name.size() - 1));
        if (url.find("youtube.com") != std::string::npos || url.find("youtu.be") != std::string::npos) {
            log("radio: %s is a YouTube link: only internet radio streams play", url.c_str());
            return;
        }
        if (name.empty()) name = "Radio " + std::to_string(out.size() + 1);
        fm::Station s;
        s.name = widen(name);
        s.url = url;
        s.slot = slot;
        if (!logo.empty()) {
            const std::wstring w = widen(logo);
            s.logo = (w.size() > 1 && (w[1] == L':' || w[0] == L'\\')) ? w : folder + w;
            if (GetFileAttributesW(s.logo.c_str()) == INVALID_FILE_ATTRIBUTES) {
                log("radio: logo %s for %s not found", logo.c_str(), name.c_str());
                s.logo.clear();
            }
        }
        out.push_back(std::move(s));
    });
    return out;
}

// Slots of the stations just loaded. No [slotN] section anywhere: the first stations get slots 1, 2, ...
void set_radio_slots(const std::vector<fm::Station>& radios, fm::LogFn log)
{
    g_radio_slot.assign(radios.size(), 0);
    g_radio_logo.clear();
    for (const auto& r : radios) g_radio_logo.push_back(r.logo);
    bool sections = false;
    for (const auto& r : radios) sections |= r.slot > 0;
    for (size_t i = 0; i < radios.size(); ++i)
        g_radio_slot[i] = sections ? radios[i].slot : (i < (size_t)kWheelSlots ? (int)i + 1 : 0);
    for (int sl = 1; sl <= kWheelSlots; ++sl) {
        std::string names;
        for (size_t i = 0; i < radios.size(); ++i)
            if (g_radio_slot[i] == sl) names += (names.empty() ? "" : ", ") + narrow(radios[i].name);
        if (!names.empty()) log("radio: wheel slot %d: %s", sl, names.c_str());
    }
}


// ---- state (state.ini) ---------------------------------------------------------------------
std::wstring g_state_path;
int g_saved_game_volume = -1;          // the radio's volume set on the wheel (-1 = none saved yet)
unsigned long long g_state_dirty_ms = 0;   // something changed: state.ini is written a second later

void save_state()
{
    if (g_state_path.empty()) return;
    if (FILE* f = _wfopen(g_state_path.c_str(), L"wb")) {
        fprintf(f, "; GTA6 Custom Radio state (written by the plugin)\n");
        if (g_saved_game_volume >= 0) fprintf(f, "game_volume=%d\n", g_saved_game_volume);
        for (int sl = 1; sl <= kWheelSlots; ++sl)
            if (!g_slot_pick[sl].empty()) fprintf(f, "slot%d=%s\n", sl, g_slot_pick[sl].c_str());
        fclose(f);
    }
}

void load_state()
{
    std::string text;
    if (!read_text(g_state_path, text)) return;
    for_each_line(text, [](const std::string& raw) {
        const std::string line = trim(raw);
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == ';') return;
        const std::string k = upper(trim(line.substr(0, eq)));
        const int v = atoi(line.c_str() + eq + 1);
        if (k == "GAME_VOLUME") g_saved_game_volume = std::clamp(v, 0, 100);
        else if (k.size() > 4 && k.size() <= 6 && k.rfind("SLOT", 0) == 0 && isdigit((unsigned char)k[4])) {
            const int sl = atoi(k.c_str() + 4);
            if (sl >= 1 && sl <= kWheelSlots) g_slot_pick[sl] = trim(line.substr(eq + 1));
        }
    });
}

// ---- input -------------------------------------------------------------------------------
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
XInputGetStateFn g_xinput = nullptr;

bool game_focused()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

struct EdgeKeys {
    bool prev[256] = {};
    bool pressed(int vk, bool focused)
    {
        if (vk <= 0 || vk > 255) return false;
        const bool down = focused && (GetAsyncKeyState(vk) & 0x8000) != 0;
        const bool e = down && !prev[vk];
        prev[vk] = down;
        return e;
    }
};

WORD g_pad_prev = 0;
WORD g_pad_now = 0;
bool g_pad_sony = false, g_pad_xinput = false;   // controllers seen in the last poll

void poll_pad()
{
    g_pad_prev = g_pad_now;
    g_pad_now = 0;
    uint16_t b = 0;
    uint8_t lt = 0, rt = 0;
    g_pad_sony = fm::ds_pad_state(&b, &lt, &rt);
    g_pad_xinput = false;
    for (DWORD i = 0; g_xinput && i < 4; ++i) {
        XINPUT_STATE st{};
        if (g_xinput(i, &st) == ERROR_SUCCESS) {
            g_pad_xinput = true;
            g_pad_now = st.Gamepad.wButtons;
            break;
        }
    }
    // The PlayStation controller read directly counts too, even when an Xbox-style controller is there:
    // a virtual one (vise-mnk, bundled with VISE) would otherwise hide the DualSense from the mod.
    if (g_pad_sony) g_pad_now |= b;
}

bool pad_combo(WORD combo)
{
    if (!combo) return false;
    return (g_pad_now & combo) == combo && (g_pad_prev & combo) != combo;
}

// ---- state ---------------------------------------------------------------------------------
Config g_cfg;
// One radio engine per place on the wheel (1..8), each always playing the station picked in its place
// into that place's feed, whether anyone listens or not: whatever the game tunes to one of our places
// (your car, a car you left, a speaker, a passing car) has its sound at once.
fm::RadioEngine g_engines[kWheelSlots + 1];
fm::WheelFeed g_feeds[kWheelSlots + 1];
fm::RadioEngine& eng(int slot) { return g_engines[slot]; }
bool g_engine_started = false;
vise_handle_t g_tick{};
bool g_tick_registered = false;
EdgeKeys g_keys;
bool g_game_paused = false;            // pause menu (game timer stopped)
int32_t g_last_game_timer = 0;
double g_timer_still = 0.0;            // real seconds the game timer has not moved
int g_text_state = 0;                  // 0 = hook not installed, 1 = waiting for template, 2 = done
int g_text_tries = 0;
int g_game_vol = -1;                   // the radio's volume 0..100
int g_game_vol_applied = -1;
unsigned long long g_vol_ms = 0;       // last volume change (for the volume bar)
int g_vol_dir = 0;                     // volume button held: +1 / -1
double g_vol_repeat = 0.0;
int g_game_w = 0, g_game_h = 0;        // the game's output size (0 = unknown)
bool g_overlay_started = false;
// radio_stations.txt is watched while the game runs.
std::wstring g_data_dir;
size_t g_radio_base = 0;               // engine index of radio_stations.txt's first station
std::vector<std::wstring> g_radio_playlists;   // playlist files it names (watched too)
std::string g_radio_stamp;
unsigned long long g_radio_check_ms = 0;

constexpr uint32_t kTemplateLabel = 0xFD094486u;   // a real label, only read as a model for the text hook

// "RB + A", "D-pad Left", ... for the controls box: the setting, or the controller in use.
bool g_names_xbox = false;

bool xbox_names()
{
    if (g_cfg.button_names == 1) return false;
    if (g_cfg.button_names == 2) return true;
    if (g_pad_sony) g_names_xbox = false;
    else if (g_pad_xinput) g_names_xbox = true;
    return g_names_xbox;
}

std::string pad_name(WORD w)
{
    struct Name { WORD bit; const char* ps; const char* xb; };
    static const Name kNames[] = {
        {XINPUT_GAMEPAD_LEFT_SHOULDER, "L1", "LB"},       {XINPUT_GAMEPAD_RIGHT_SHOULDER, "R1", "RB"},
        {XINPUT_GAMEPAD_BACK, "Create", "View"},          {XINPUT_GAMEPAD_START, "Options", "Menu"},
        {XINPUT_GAMEPAD_LEFT_THUMB, "L3", "LS"},          {XINPUT_GAMEPAD_RIGHT_THUMB, "R3", "RS"},
        {XINPUT_GAMEPAD_DPAD_UP, "D-pad Up", "D-pad Up"}, {XINPUT_GAMEPAD_DPAD_DOWN, "D-pad Down", "D-pad Down"},
        {XINPUT_GAMEPAD_DPAD_LEFT, "D-pad Left", "D-pad Left"}, {XINPUT_GAMEPAD_DPAD_RIGHT, "D-pad Right", "D-pad Right"},
        {XINPUT_GAMEPAD_A, "Cross", "A"}, {XINPUT_GAMEPAD_B, "Circle", "B"},
        {XINPUT_GAMEPAD_X, "Square", "X"}, {XINPUT_GAMEPAD_Y, "Triangle", "Y"},
    };
    const bool xb = xbox_names();
    std::string out;
    for (auto& n : kNames)
        if (w & n.bit) out += (out.empty() ? "" : " + ") + std::string(xb ? n.xb : n.ps);
    return out;
}

// Cuts text to song_max_chars characters (UTF-8 aware), ending in "...".
std::string cut_text(std::string s)
{
    if (g_cfg.song_max_chars > 0) {
        size_t chars = 0, i = 0;
        for (; i < s.size(); ++i) {
            if (((unsigned char)s[i] & 0xC0) == 0x80) continue;   // UTF-8 continuation byte
            if (chars == (size_t)g_cfg.song_max_chars) break;
            ++chars;
        }
        if (i < s.size()) {
            s.resize(i);
            while (!s.empty() && s.back() == ' ') s.pop_back();
            s += "...";
        }
    }
    return s;
}

void reload_radios_if_changed();   // below

uint32_t slot_hash(int slot) { return ws::name_hash("customradio:slot" + std::to_string(slot)); }

// Logos on the wheel: each station's picture becomes a texture pool in the data folder's "logos"
// folder (wheel_logo.cpp), which the game loads; one a tick.
struct WheelLogo {
    int state = 0;          // 0 = to do, 1 = loaded, 2 = failed
    uint64_t texture = 0;
    int reloads = 0;        // times the game let go of it (a save loaded) and it was loaded again
};
std::map<std::wstring, WheelLogo> g_wheel_logos;   // by picture path

uint64_t wheel_logo_of(int engine_station)
{
    const int i = engine_station - (int)g_radio_base;
    if (i < 0 || i >= (int)g_radio_logo.size() || g_radio_logo[i].empty()) return 0;
    const auto it = g_wheel_logos.find(g_radio_logo[i]);
    if (it == g_wheel_logos.end() || it->second.state != 1) return 0;
    WheelLogo& l = it->second;
    // Loading a save throws away the texture pools the game loaded for us: the logo is loaded again
    // (until then the station shows a game station's logo).
    if (ws::installed() && !ws::logo_loaded(l.texture)) {
        if (l.reloads >= 50) return 0;
        ++l.reloads;
        logf("wheel: the game let go of logo %s (a save loaded?): loading it again", narrow(g_radio_logo[i]).c_str());
        l.state = 0;
        return 0;
    }
    return l.texture;
}

// Makes and loads the next logo still to do (true if it did one).
bool wheel_logo_step()
{
    for (const auto& path : g_radio_logo) {
        if (path.empty()) continue;
        WheelLogo& l = g_wheel_logos[path];
        if (l.state != 0) continue;
        std::wstring pool;
        std::string error;
        l.texture = fm::wheel_logo_prepare(path, g_data_dir + L"\\logos", pool, error);
        char ansi[MAX_PATH] = {};
        BOOL lossy = FALSE;
        const int n = l.texture ? WideCharToMultiByte(CP_ACP, 0, pool.c_str(), -1, ansi, sizeof ansi, nullptr, &lossy) : 0;
        if (!l.texture) {
            logf("wheel: logo %s: %s", narrow(path).c_str(), error.c_str());
        } else if (!n || lossy) {
            logf("wheel: logo %s: the folder's path has letters the game can't open; no logo", narrow(path).c_str());
            l.texture = 0;
        } else if (!ws::load_logo(l.texture, ansi)) {
            logf("wheel: logo %s: the game did not load it", narrow(path).c_str());
            l.texture = 0;
        } else {
            logf("wheel: logo %s loaded (texture %016llx)", narrow(path).c_str(), (unsigned long long)l.texture);
        }
        l.state = l.texture ? 1 : 2;
        return true;
    }
    return false;
}

// Engine station indexes of a place's stations, in radio_stations.txt order.
std::vector<int> slot_members(int slot)
{
    std::vector<int> out;
    for (size_t i = 0; i < g_radio_slot.size(); ++i) {
        const int at = (int)(g_radio_base + i);
        if (g_radio_slot[i] == slot && at < (int)eng(slot).station_count() && eng(slot).station_is_radio(at)) out.push_back(at);
    }
    return out;
}

// The station picked in a place (the remembered one if it is still there, else its first); -1 = empty.
int slot_pick(int slot)
{
    const auto members = slot_members(slot);
    if (members.empty()) return -1;
    for (int m : members)
        if (narrow(eng(slot).station_name(m)) == g_slot_pick[slot]) return m;
    return members.front();
}

// The place the radio is tuned to (0 = none of ours).
int tuned_slot()
{
    if (!ws::installed()) return 0;
    const auto tuned = ws::tuned();
    if (!tuned) return 0;
    for (int sl = 1; sl <= kWheelSlots; ++sl)
        if (slot_hash(sl) == *tuned) return sl;
    return 0;
}

// Next / previous station inside a place; true if it changed.
bool step_slot(int slot, int dir)
{
    const auto members = slot_members(slot);
    if (members.size() < 2) return false;
    const int cur = slot_pick(slot);
    const auto it = std::find(members.begin(), members.end(), cur);
    const int at = it == members.end() ? 0 : (int)(it - members.begin());
    const int n = (int)members.size();
    const int next = members[((at + dir) % n + n) % n];
    g_slot_pick[slot] = narrow(eng(slot).station_name(next));
    logf("wheel: slot %d now plays %s", slot, g_slot_pick[slot].c_str());
    save_state();
    return true;
}

// The controls that apply right now (a place of ours tuned: its station button too).
std::vector<std::pair<std::string, std::string>> controls_list(int slot)
{
    std::vector<std::pair<std::string, std::string>> c;
    const std::string wheel = "Hold D-pad Left + ";   // the radio wheel is open while D-pad Left is held
    if (g_cfg.wheel_volume) {
        if (g_cfg.pad_wheel_vol_up) c.push_back({"Volume up", wheel + pad_name(g_cfg.pad_wheel_vol_up)});
        if (g_cfg.pad_wheel_vol_down) c.push_back({"Volume down", wheel + pad_name(g_cfg.pad_wheel_vol_down)});
    }
    if (slot && slot_members(slot).size() > 1) {
        if (g_cfg.pad_wheel_source) c.push_back({"Next station", wheel + pad_name(g_cfg.pad_wheel_source)});
        if (g_cfg.pad_next_track) c.push_back({"Next station", pad_name(g_cfg.pad_next_track)});
        if (g_cfg.pad_prev_track) c.push_back({"Previous station", pad_name(g_cfg.pad_prev_track)});
    }
    return c;
}

// The game's audio update asks a station of ours for its sound whenever it plays it, wherever that is.
uint32_t g_slot_hashes[kWheelSlots + 1] = {};

void wheel_station_fill(uint32_t hash, uint32_t, int16_t* out, size_t samples)
{
    for (int sl = 1; sl <= kWheelSlots; ++sl)
        if (hash && hash == g_slot_hashes[sl]) { g_feeds[sl].read(out, samples); return; }
    std::memset(out, 0, samples * sizeof(int16_t));
}

// The radio's volume (0..100) in dB for our stations' decks.
float volume_db(int vol) { return vol <= 0 ? -60.0f : std::max(-60.0f, 20.0f * std::log10(vol / 100.0f)); }

// Our places on the wheel: puts them there once the names can be shown, keeps names and logos up to date.
void update_wheel_stations(double dt)
{
    static bool tried = false, failed = false;
    if (failed) return;
    if (g_text_state != 2) return;   // the names go through the text hook: wait until it is settled
    if (!ws::installed()) {
        uint8_t* base = fm::find_game_base();
        if (!base) return;
        if (tried) return;
        tried = true;
        if (!fm::text_hook_ready()) logf("wheel: no text hook: the stations will have no names");
        if (g_cfg.more_places &&
            fm::wheel_tray_widen(reinterpret_cast<uintptr_t>(base), (uint8_t)std::min(255, kWheelSlots + 22 + 10), &logf))
            g_places_max = kWheelSlots;
        if (!ws::install(reinterpret_cast<uintptr_t>(base), &logf, &wheel_station_fill, &fm::text_hook_set_label)) {
            failed = true;
            logf("wheel: this game build is not supported: no stations on the wheel");
            return;
        }
    }
    static double list_timer = 0.0;
    static std::vector<ws::Listing> listings;
    list_timer -= dt;
    if (list_timer <= 0.0) {
        list_timer = 0.5;
        listings.clear();
        static bool told_full = false;
        for (int sl = 1; sl <= kWheelSlots; ++sl) {
            const int pick = slot_pick(sl);
            if (pick < 0) continue;
            if ((int)listings.size() >= g_places_max) {
                if (!told_full) {
                    told_full = true;
                    logf("wheel: more places than the wheel can show (%d): from slot %d on they are left off", g_places_max, sl);
                }
                break;
            }
            listings.push_back({slot_hash(sl), narrow(eng(sl).station_name(pick)), wheel_logo_of(pick)});
        }
    }
    wheel_logo_step();
    ws::update(listings, volume_db(g_game_vol));
    static std::optional<uint32_t> last_tuned;
    const auto tuned = ws::tuned();
    if (tuned != last_tuned) {
        last_tuned = tuned;
        if (tuned) logf("wheel: tuned in to station %08x", *tuned);
        else logf("wheel: tuned to none of ours");
    }
}

// Every place plays the station picked in it, and shows that station's song on the wheel.
void update_slot_engines()
{
    static int s_pick[kWheelSlots + 1];
    static bool s_pick_set = false;
    if (!s_pick_set) {
        s_pick_set = true;
        for (int& p : s_pick) p = -1;
    }
    static bool s_on[kWheelSlots + 1] = {};
    static unsigned s_seq[kWheelSlots + 1] = {};
    static bool s_stale[kWheelSlots + 1] = {};   // the engine's song is still the station before's
    static unsigned s_stale_seq[kWheelSlots + 1] = {};
    static bool s_shown[kWheelSlots + 1] = {};    // a song is on the wheel for it
    for (int sl = 1; sl <= kWheelSlots; ++sl) {
        fm::RadioEngine& e = eng(sl);
        const int pick = slot_pick(sl);
        const unsigned seq = e.now_playing_seq();
        const bool changed = pick != s_pick[sl];
        if (changed) {
            const bool had_pick = pick >= 0 && e.station_index() == pick;   // its song is the engine's already
            if (pick >= 0) {
                e.select_station(pick);
                logf("wheel: slot %d plays %s", sl, narrow(e.station_name(pick)).c_str());
            }
            s_stale[sl] = !had_pick;
            s_stale_seq[sl] = seq;
            s_pick[sl] = pick;
        }
        const bool on = pick >= 0;
        if (on != s_on[sl]) {
            s_on[sl] = on;
            e.set_playing(on);
        }
        if (s_stale[sl] && seq != s_stale_seq[sl]) s_stale[sl] = false;   // the new station sent its first song
        if (!ws::installed() || (!changed && seq == s_seq[sl])) continue;
        s_seq[sl] = seq;
        std::string title, artist;
        const fm::NowPlaying np = e.now_playing();
        if (on && !s_stale[sl] && e.station_index() == pick && !np.text.empty()) {
            title = cut_text(np.title.empty() ? np.text : np.title);
            artist = np.title.empty() ? std::string() : cut_text(np.artist);
        }
        if (title.empty() && artist.empty() && !s_shown[sl]) continue;
        if (ws::show_song(slot_hash(sl), title, artist)) s_shown[sl] = !title.empty() || !artist.empty();
    }
}

void VISE_CALL on_tick(void*, double dt)
{
    flush_log_to_host();
    if (!g_engine_started) return;
    for (int sl = 1; sl <= kWheelSlots; ++sl) eng(sl).heartbeat();
    reload_radios_if_changed();
    if (g_state_dirty_ms && GetTickCount64() - g_state_dirty_ms > 1000) {
        g_state_dirty_ms = 0;
        save_state();
    }

    const vise::game::NativeInvoker inv(g_host);

    // The game's output size: VISE's overlay draws in the game's picture, which can be bigger than the
    // window when a runner scales it down. Checked every 2 s.
    {
        static double res_timer = 0.0;
        res_timer -= dt;
        if (res_timer <= 0.0) {
            res_timer = 2.0;
            alignas(16) int32_t w[4] = {}, h[4] = {};
            inv.call<void>(N::GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION, &w[0], &h[0]);
            const bool ok = w[0] >= 640 && h[0] >= 360 && w[0] <= 16384 && h[0] <= 16384;
            if ((ok ? w[0] : 0) != g_game_w || (ok ? h[0] : 0) != g_game_h) {
                g_game_w = ok ? w[0] : 0;
                g_game_h = ok ? h[0] : 0;
                logf("overlay: game picture %dx%d", w[0], h[0]);
            }
        }
    }

    // Game paused? The game timer stops (and frame time drops to 0) while the pause menu is open.
    {
        const int32_t gt = inv.call<int32_t>(N::MISC::GET_GAME_TIMER);
        const float ft = inv.call<float>(N::MISC::GET_FRAME_TIME);
        if (gt == g_last_game_timer) g_timer_still += dt; else g_timer_still = 0.0;
        g_last_game_timer = gt;
        const bool paused = ft <= 0.0f || g_timer_still > 0.15;
        if (paused != g_game_paused) {
            g_game_paused = paused;
            logf("custom-radio: game %s", paused ? "paused" : "resumed");
        }
    }
    const bool focused = game_focused();
    poll_pad();

    vise::NativeHandle veh{};
    const auto ped = inv.call<vise::NativeHandle>(N::PLAYER::PLAYER_PED_ID);
    if (ped.valid()) veh = inv.call<vise::NativeHandle>(N::PED::GET_VEHICLE_PED_IS_USING, ped, false);
    const bool in_vehicle = veh.valid();

    // Names on the wheel: hook the game's text lookup; it needs a model text object (copied from a
    // real label the first time the game looks it up) before it can answer labels of its own.
    if (g_text_state == 0) {
        g_text_state = fm::text_hook_install(&logf, kTemplateLabel) ? 1 : 2;
        fm::song_hook_install(&logf);   // tells when the radio wheel is open
    }
    if (g_text_state == 1) {
        // Asking the game whether the model label exists makes it look the label up (read only).
        (void)inv.call<bool>(N::HUD::DOES_TEXT_LABEL_EXIST, kTemplateLabel);
        if (fm::text_hook_have_template()) {
            if (fm::text_hook_build(&logf, "Custom Radio")) {
                const bool ok = inv.call<bool>(N::HUD::DOES_TEXT_LABEL_EXIST, fm::kCustomLabel);
                logf("custom-radio: text hook check: %s", ok ? "works" : "FAILED, hook turned off");
                if (!ok) fm::text_hook_disable();
            }
            g_text_state = 2;
        } else if (++g_text_tries > 600) {
            logf("custom-radio: text model never looked up; the stations will have no names");
            g_text_state = 2;
        }
    }

    update_wheel_stations(dt);

    // Radio wheel on screen: the game asks for its song lines every frame while it is open.
    const unsigned long long now = GetTickCount64();
    const unsigned long long seen = fm::song_hook_last_call_ms();
    const bool wheel_open = in_vehicle && seen && now - seen < 350;
    const int slot = in_vehicle ? tuned_slot() : 0;

    // Station buttons: the next / previous station of the place tuned.
    const bool k_next = g_keys.pressed(g_cfg.key_next, focused) || pad_combo(g_cfg.pad_next);
    const bool k_prev = g_keys.pressed(g_cfg.key_prev, focused) || pad_combo(g_cfg.pad_prev);
    const bool k_ntrack = g_keys.pressed(g_cfg.key_next_track, focused) || pad_combo(g_cfg.pad_next_track);
    const bool k_ptrack = g_keys.pressed(g_cfg.key_prev_track, focused) || pad_combo(g_cfg.pad_prev_track);
    // X on the open wheel (not with a bumper: RB+X and the like are other buttons' combinations).
    const WORD shoulders = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER;
    const bool k_wheel = wheel_open && pad_combo(g_cfg.pad_wheel_source) && (g_pad_now & shoulders) == 0;
    if (slot && (k_next || k_prev || k_ntrack || k_ptrack || k_wheel))
        step_slot(slot, (k_next || k_ntrack || k_wheel) ? 1 : -1);

    update_slot_engines();

    // Volume on the open wheel: the radio's volume (the game's stations and ours), held to repeat.
    {
        auto held = [&](WORD c) { return c && (g_pad_now & c) == c && (g_pad_now & shoulders & ~c) == 0; };
        const bool up = g_cfg.wheel_volume && wheel_open && held(g_cfg.pad_wheel_vol_up);
        const bool down = g_cfg.wheel_volume && wheel_open && held(g_cfg.pad_wheel_vol_down);
        if (!wheel_open) g_vol_ms = 0;   // the volume bar goes with the wheel
        const int dir = up == down ? 0 : (up ? 1 : -1);
        bool step_now = false;
        if (dir != g_vol_dir) { g_vol_dir = dir; step_now = dir != 0; g_vol_repeat = 0.45; }
        else if (dir != 0 && (g_vol_repeat -= dt) <= 0.0) { step_now = true; g_vol_repeat = 0.12; }
        if (step_now) {
            g_game_vol = std::clamp(g_game_vol + dir * std::max(1, g_cfg.volume_step), 0, 100);
            g_saved_game_volume = g_game_vol;
            logf("custom-radio: radio volume %d", g_game_vol);
            g_state_dirty_ms = now;
            g_vol_ms = now;
        }
    }
    // The game's stations: their own volume on top of the Media slider (see radio_volume_hook.cpp).
    // Ours get it on their decks (update_wheel_stations).
    if (g_game_vol >= 0 && g_game_vol != g_game_vol_applied) {
        fm::radio_volume_set(g_game_vol / 100.0f);
        g_game_vol_applied = g_game_vol;
    }
    {
        int sl[6];
        static int last[6] = {-1, -1, -1, -1, -1, -1};
        if (fm::radio_volume_sliders(sl) && memcmp(sl, last, sizeof sl) != 0) {
            memcpy(last, sl, sizeof sl);
            logf("radiovol: game volume sliders %d %d %d %d %d %d", sl[0], sl[1], sl[2], sl[3], sl[4], sl[5]);
        }
    }

    // Volume bar and controls box (overlay window, see overlay.cpp).
    if ((g_cfg.wheel_volume || g_cfg.show_controls) && !g_overlay_started && g_text_state == 2) {
        fm::overlay_start(&logf);
        g_overlay_started = true;
    }
    if (g_overlay_started) {
        fm::OverlayState o;
        o.show = false;   // no song bar: radio streams have no length
        o.x = g_cfg.bar_x;
        o.y = g_cfg.bar_y;
        o.w = g_cfg.bar_w;
        o.h = g_cfg.bar_h;
        o.text_size = g_cfg.bar_text;
        o.vol = g_game_vol;
        o.vol_ms = g_vol_ms;
        o.vol_hold_s = g_cfg.vol_bar_seconds;
        o.vol_h = g_cfg.vol_bar_height;
        o.xbox_names = xbox_names();
        o.game_w = g_game_w;
        o.game_h = g_game_h;
        o.wheel_open = g_cfg.show_controls && wheel_open;
        if (o.wheel_open) {
            o.controls = controls_list(slot);
            o.controls_title = "RADIO CONTROLS";
        }
        const uint32_t c = g_cfg.bar_color;
        o.fill[0] = (uint8_t)(c >> 24); o.fill[1] = (uint8_t)(c >> 16);
        o.fill[2] = (uint8_t)(c >> 8);  o.fill[3] = (uint8_t)c;
        fm::overlay_update(o);
    }
}

// Changes to radio_stations.txt and the playlists it names: their sizes and write times.
std::string radio_files_stamp()
{
    std::string st;
    auto add = [&](const std::wstring& p) {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a))
            st += std::to_string(a.ftLastWriteTime.dwLowDateTime) + ":" + std::to_string(a.ftLastWriteTime.dwHighDateTime) +
                  ":" + std::to_string(a.nFileSizeLow) + ";";
        else
            st += "-;";
    };
    add(g_data_dir + L"\\radio_stations.txt");
    for (const auto& p : g_radio_playlists) add(p);
    return st;
}

void log_stations(const std::vector<fm::Station>& radios)
{
    for (const auto& r : radios)
        logf("radio: station %s -> %s%s%s", narrow(r.name).c_str(), r.url.c_str(), r.logo.empty() ? "" : ", logo ",
             narrow(r.logo).c_str());
}

// radio_stations.txt (or a playlist it names) was saved: load the stations again and hand them to the
// player; the places on the wheel follow.
void reload_radios_if_changed()
{
    const unsigned long long now = GetTickCount64();
    if (g_data_dir.empty() || now - g_radio_check_ms < 1500) return;
    g_radio_check_ms = now;
    // Changed, and the same as at the last check (an editor may still be writing it otherwise).
    static std::string seen;
    const std::string st = radio_files_stamp();
    if (st == g_radio_stamp) { seen.clear(); return; }
    if (st != seen) { seen = st; return; }
    seen.clear();
    std::vector<std::wstring> playlists;
    auto radios = load_stations(g_data_dir + L"\\radio_stations.txt", &logf, &playlists);
    set_radio_slots(radios, &logf);
    g_radio_playlists = std::move(playlists);
    g_radio_stamp = radio_files_stamp();
    logf("radio: radio_stations.txt changed: %zu station(s)", radios.size());
    log_stations(radios);
    for (int sl = 1; sl <= kWheelSlots; ++sl) eng(sl).replace_radios(radios);
}

std::wstring module_dir()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&module_dir), &self);
    wchar_t buf[MAX_PATH * 2] = {};
    GetModuleFileNameW(self, buf, (DWORD)std::size(buf));
    std::wstring p = buf;
    const size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? L"." : p.substr(0, s);
}

} // namespace


VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto status = api.check(); status != VISE_OK) return status;
    if (const auto status = vise::fill_info(info, "gta6-custom-radio", "2.0.0", "based on GTA6-FM by mastersword64"); status != VISE_OK)
        return status;
    g_host = api;

    const std::wstring dir = module_dir() + L"\\gta6-custom-radio";
    CreateDirectoryW(dir.c_str(), nullptr);
    write_text_if_missing(dir + L"\\radio.ini", kDefaultIni);
    add_missing_ini_keys(dir + L"\\radio.ini");
    g_cfg = load_config(dir + L"\\radio.ini");
    g_log_on = g_cfg.log;
    if (g_log_on) g_log_file = _wfopen((dir + L"\\radio.log").c_str(), L"w");
    else DeleteFileW((dir + L"\\radio.log").c_str());   // no old log left looking current

    g_data_dir = dir;
    write_text_if_missing(dir + L"\\radio_stations.txt", kDefaultRadios);
    std::vector<fm::Station> stations = load_stations(dir + L"\\radio_stations.txt", &logf, &g_radio_playlists);
    set_radio_slots(stations, &logf);
    g_radio_stamp = radio_files_stamp();
    g_radio_base = 0;
    log_stations(stations);
    fm::RadioEngine::set_radio_level(g_cfg.radio_level, g_cfg.radio_boost);
    fm::RadioEngine::set_stream_codepage(g_cfg.stream_codepage);
    fm::ff_init(&logf, dir, g_cfg.radio_auto_download);   // only downloads ffmpeg if a station needs it

    if (HMODULE xi = LoadLibraryW(L"xinput1_4.dll"))
        g_xinput = reinterpret_cast<XInputGetStateFn>(GetProcAddress(xi, "XInputGetState"));
    fm::ds_pad_start(&logf);

    if (!api.has_natives()) {
        logf("custom-radio: host has no natives capability; plugin idle");
        flush_log_to_host();
        return VISE_OK;
    }
    if (!api.has_capability("script_tick")) {
        logf("custom-radio: host has no script_tick capability; plugin idle");
        flush_log_to_host();
        return VISE_OK;
    }
    if (stations.empty()) {
        logf("custom-radio: no radio stations found; put stations in %s\\radio_stations.txt and restart",
             narrow(dir).c_str());
        flush_log_to_host();
        return VISE_OK;
    }

    g_state_path = dir + L"\\state.ini";
    load_state();
    g_game_vol = g_saved_game_volume >= 0 ? g_saved_game_volume : g_cfg.game_radio_volume;
    g_saved_game_volume = g_game_vol;
    logf("custom-radio: radio volume %d", g_game_vol);
    // Each place's engine plays into its place on the wheel, never to the speakers itself; it starts
    // on the station remembered for the place.
    for (int sl = 1; sl <= kWheelSlots; ++sl) {
        g_slot_hashes[sl] = slot_hash(sl);
        int start = -1, first = -1;
        for (size_t i = 0; i < stations.size(); ++i) {
            if (g_radio_slot[i] != sl) continue;
            if (first < 0) first = (int)i;
            if (narrow(stations[i].name) == g_slot_pick[sl]) start = (int)i;
        }
        if (start < 0) start = first;
        eng(sl).set_wheel_feed(&g_feeds[sl]);
        eng(sl).start(&logf, stations, {}, false, 100, std::max(start, 0));
    }
    if (g_cfg.media_slider >= 0 && g_cfg.media_slider < 6)
        fm::radio_volume_hook_install(&logf, fm::kSliderVars[g_cfg.media_slider]);
    g_engine_started = true;

    if (api.register_tick(&on_tick, nullptr, &g_tick) == VISE_OK) {
        g_tick_registered = true;
        logf("custom-radio: ready. Your stations come onto the radio wheel once the game has loaded.");
    }
    flush_log_to_host();
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_host.get() != host) return;
    if (g_tick_registered) g_host.unregister_tick(g_tick);
    g_tick_registered = false;
    if (ws::installed()) { ws::leave(); ws::uninstall(); }
    fm::overlay_stop();
    fm::ds_pad_stop();
    if (g_state_dirty_ms) save_state();
    if (g_engine_started)
        for (int sl = 1; sl <= kWheelSlots; ++sl) eng(sl).stop();
    fm::ff_stop();   // after the engine: it may still ask for ffmpeg until it stops
    g_engine_started = false;
    flush_log_to_host();
    if (g_log_file) { fclose(g_log_file); g_log_file = nullptr; }
    g_host = vise::Host(nullptr);
}
