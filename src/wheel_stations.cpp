// Internet radio stations of their own on the game's radio wheel. See wheel_stations.hpp.
//
// Port of ViceRadio's src/larp/ (radio.rs, block.rs, sound.rs, info.rs, text.rs, memory.rs,
// hash.rs) by Ember-ReD, AGPL-3.0-only. Addresses are offsets into the game image of GTA VI
// 1.0.2.1 as the PC runners (larp, VODKA) map it, the same build the rest of this plugin uses.

#include "wheel_stations.hpp"
#include "logo_watch.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <string>
#include <tuple>
#include <atomic>
#include <cstring>
#include <cstdint>
#include <iterator>
#include <mutex>

namespace ws {
namespace {

// ---------------------------------------------------------------------------------------------
// memory.rs

std::atomic<uintptr_t> g_base{0};
LogFn g_log = nullptr;
bool g_logo_watch = false;   // the logo_watch test (logo_watch.hpp)
FillFn g_fill = nullptr;
std::atomic<int> g_inflight{0};

#define WS_LOG(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

uint64_t image(uint64_t offset) { return g_base.load(std::memory_order_relaxed) + offset; }

template <class F> F game(uint64_t offset) { return reinterpret_cast<F>(image(offset)); }

// Memory of the game's own process, read and written directly; a bad address is caught instead of
// crashing. (ViceRadio goes through Read/WriteProcessMemory, a system call each time: the audio
// update calls this a dozen times per frame for every station of ours that is heard.)
bool copy_guarded(void* to, const void* from, size_t size)
{
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool read_into(uint64_t at, void* out, size_t size)
{
    return at && copy_guarded(out, reinterpret_cast<const void*>(at), size);
}

template <class T> std::optional<T> read(uint64_t at)
{
    T v{};
    if (!read_into(at, &v, sizeof v)) return std::nullopt;
    return v;
}

template <class T> bool read_all(uint64_t at, size_t count, std::vector<T>& out)
{
    out.assign(count, T{});
    return count == 0 || read_into(at, out.data(), count * sizeof(T));
}

template <class T> T peek(uint64_t at) { T v; std::memcpy(&v, reinterpret_cast<const void*>(at), sizeof v); return v; }

bool write_raw(uint64_t at, const void* data, size_t size)
{
    return at && copy_guarded(reinterpret_cast<void*>(at), data, size);
}

template <class T> bool write(uint64_t at, const T& v) { return write_raw(at, &v, sizeof v); }

template <class T> bool write_all(uint64_t at, const std::vector<T>& v)
{
    return v.empty() || write_raw(at, v.data(), v.size() * sizeof(T));
}

bool matches(uint64_t at, const uint8_t* code, size_t n)
{
    uint8_t found[64];
    return n <= sizeof found && read_into(at, found, n) && std::memcmp(found, code, n) == 0;
}

uint64_t reserve(size_t size, DWORD protect)
{
    return reinterpret_cast<uint64_t>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, protect));
}

uint64_t allocate(size_t size) { return reserve(size, PAGE_READWRITE); }
uint64_t allocate_code(size_t size) { return reserve(size, PAGE_EXECUTE_READWRITE); }

template <class R, class F> R called_by_game(F run)
{
    g_inflight.fetch_add(1);
    R r = run();
    g_inflight.fetch_sub(1);
    return r;
}

struct Signature { uint64_t at; uint8_t code[8]; };

// ---------------------------------------------------------------------------------------------
// hash.rs

uint32_t joaat(const std::string& text)
{
    uint32_t h = 0;
    for (unsigned char c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

// ---------------------------------------------------------------------------------------------
// block.rs: each station is one block kept for the whole game session. The list of blocks lives
// in memory named by an environment variable, so a reloaded plugin finds the blocks again.

constexpr uint64_t MARK = 0x7f0;
constexpr uint64_t STREAM = 0x7f8;
constexpr uint64_t SETTINGS = 0x800;
constexpr uint64_t TRACK = 0x900;
constexpr uint64_t TITLES = 0x940;
constexpr uint64_t VTABLE = 0xa00;
constexpr uint64_t DECK = 0xb00;
constexpr uint64_t RING = 0xf00;
constexpr uint64_t SAMPLES = 0x1000;
constexpr uint64_t SETTINGS_NAME_AT = 0x8;

constexpr uint64_t MARK_VALUE = 0x3031'4f49'4441'5243ull;   // "CRADIO10"
constexpr const char* LIST_VARIABLE = "CUSTOMRADIO_WHEEL_BLOCKS";
constexpr size_t LIST_MAX = 1000;
constexpr size_t LIST_SIZE = 0x2000;
constexpr uint64_t LIST_COUNT = 0x8;
constexpr uint64_t LIST_FIRST = 0x10;

uint64_t block_list()
{
    static uint64_t list = [] {
        char buf[32] = {};
        if (GetEnvironmentVariableA(LIST_VARIABLE, buf, sizeof buf) > 0) {
            const uint64_t known = _strtoui64(buf, nullptr, 10);
            if (read<uint64_t>(known) == MARK_VALUE) return known;
        }
        const uint64_t l = allocate(LIST_SIZE);
        if (!l) return uint64_t{0};
        write(l, MARK_VALUE);
        char text[32];
        _ui64toa_s(l, text, sizeof text, 10);
        SetEnvironmentVariableA(LIST_VARIABLE, text);
        return l;
    }();
    return list;
}

std::vector<uint64_t> all_blocks()
{
    std::vector<uint64_t> out;
    const uint64_t list = block_list();
    if (!list) return out;
    const auto count = std::min<size_t>(read<uint64_t>(list + LIST_COUNT).value_or(0), LIST_MAX);
    if (!read_all(list + LIST_FIRST, count, out)) out.clear();
    return out;
}

uint64_t create_block(size_t size)
{
    const uint64_t list = block_list();
    if (!list) return 0;
    const size_t count = all_blocks().size();
    if (count >= LIST_MAX) {
        WS_LOG("wheel: too many stations were made since the game started: restart the game");
        return 0;
    }
    const uint64_t block = allocate(size);
    if (!block) return 0;
    const bool made = write(block + MARK, MARK_VALUE) && write(list + LIST_FIRST + count * 8, block) &&
                      write(list + LIST_COUNT, static_cast<uint64_t>(count + 1));
    return made ? block : 0;
}

std::optional<uint32_t> number_of(uint64_t block)
{
    const auto blocks = all_blocks();
    const auto it = std::find(blocks.begin(), blocks.end(), block);
    if (it == blocks.end()) return std::nullopt;
    return static_cast<uint32_t>(it - blocks.begin());
}

std::optional<uint32_t> hash_of(uint64_t block) { return read<uint32_t>(block + SETTINGS + SETTINGS_NAME_AT); }

// ---------------------------------------------------------------------------------------------
// text.rs: station names and song texts. The game looks texts up by a label hash; labels made
// from our own ids are answered here with entries of our own (a text object whose vtable is a
// copy of a real one: {vtable, char* string}).

constexpr uint32_t FIRST_ID = 1'984'300'000;   // ViceRadio's are 1'986'622'000 on: none shared
TextFn g_text = nullptr;

bool show_text(uint32_t hash, const std::string& text) { return g_text && g_text(hash, text); }

uint32_t next_song_id(uint32_t station, uint32_t shown)
{
    const uint32_t id = FIRST_ID + 2 * station;
    return shown == id ? id + 1 : id;
}

uint32_t name_label(uint32_t station) { return joaat(std::to_string(FIRST_ID + 2 * station) + "N"); }

bool show_name(uint32_t station, const std::string& name) { return show_text(name_label(station), name); }

bool show_song_text(uint32_t id, const std::string& title, const std::string& artist)
{
    return show_text(joaat(std::to_string(id) + "S"), title) && show_text(joaat(std::to_string(id) + "A"), artist);
}

// A function that does nothing and returns its first argument (mov rax, rcx; ret): the decks'
// destructor, as the decks live in our blocks.
std::optional<uint64_t> do_nothing()
{
    static uint64_t keep = [] {
        const uint64_t code = allocate_code(16);
        if (code && !write_all(code, std::vector<uint8_t>{0x48, 0x89, 0xc8, 0xc3})) return uint64_t{0};
        return code;
    }();
    if (!keep) return std::nullopt;
    return keep;
}

// ---------------------------------------------------------------------------------------------
// info.rs: the radio's table of {station, name label, logo texture} entries.

constexpr uint64_t INFO_TABLE = 0x8;
constexpr uint64_t INFO_COUNT = 0x10;
using Entry = std::array<uint32_t, 6>;

bool info_set(uint64_t manager, const std::vector<uint32_t>& ours,
              const std::vector<std::tuple<uint32_t, uint32_t, uint64_t>>& entries)
{
    const auto table = read<uint64_t>(manager + INFO_TABLE);
    const auto count = read<uint16_t>(manager + INFO_COUNT);
    if (!table || !*table || !count) return false;
    std::vector<Entry> known;
    if (!read_all(*table, *count, known)) return false;
    std::vector<Entry> all;
    for (const auto& e : known)
        if (std::find(ours.begin(), ours.end(), e[0]) == ours.end()) all.push_back(e);
    // A station without a logo on the wheel (logo 0) throws the wheel's logos out of step with its
    // names, and they drift further each time the wheel opens. Until our own logos are loaded, each
    // of our stations borrows a logo the game already has (the first game station's).
    uint64_t borrowed = 0;
    for (const auto& e : all) {
        const uint64_t logo = uint64_t{e[2]} | uint64_t{e[3]} << 32;
        if (logo) { borrowed = logo; break; }
    }
    for (const auto& [station, label, own] : entries) {
        const uint64_t logo = own ? own : borrowed;
        all.push_back({station, label, static_cast<uint32_t>(logo), static_cast<uint32_t>(logo >> 32), 0, 0});
    }
    if (all == known) return true;
    const uint64_t mine = allocate((all.size() + 1) * sizeof(Entry));
    if (!mine) return false;
    const uint16_t size = static_cast<uint16_t>(all.size());
    const bool ok = write_all(mine, all) && write(manager + INFO_TABLE, mine) &&
                    write_all(manager + INFO_COUNT, std::vector<uint16_t>{size, size});
    if (g_logo_watch) WS_LOG("wheel: info table written: %u entries, %s", (unsigned)size, ok ? "ok" : "failed");
    if (ok && g_logo_watch) fm::logo_watch(g_base.load(), manager, mine, size, g_log);
    return ok;
}

// ---------------------------------------------------------------------------------------------
// sound.rs: one endless track per station, fed from a ring buffer of our own.

using DeckCall = int32_t (*)(uint64_t);
using Single = uint64_t (*)(uint64_t);
using SetupTag = void (*)(uint64_t, uint32_t);
using CategoryFind = uint64_t (*)(uint32_t);
using SoundCreate = void (*)(uint64_t, uint32_t, uint64_t, uint64_t);
using SoundAttach = uint8_t (*)(uint64_t, uint64_t, uint32_t, uint32_t);
using SourceFind = uint64_t (*)(uint16_t);
using RingBuild = void (*)(uint64_t, uint64_t, uint32_t, uint8_t, uint32_t);

constexpr uint32_t OUTSIDE_AUDIO = 0xE32D'8E20;
constexpr float OUTSIDE_AUDIO_GAIN = 10.0f;
constexpr uint32_t CHANNELS = 2;
constexpr uint32_t RATE = 48'000;

constexpr uint64_t MANAGER = 0x0AB5'CDF8;
constexpr uint64_t MANAGER_SOUNDS = 0xb88;
constexpr uint64_t STATION_ID = 0x8;
constexpr uint64_t STATION_BUS = 0x61c;
constexpr uint32_t NO_BUS = 0xffffffffu;

constexpr uint64_t DECK_VTABLE = 0x061D'A120;
constexpr size_t DECK_METHODS = 27;
constexpr size_t DECK_DESTROY = 0;
constexpr size_t DECK_PREPARE = 7;
constexpr size_t DECK_UPDATE = 11;
constexpr size_t DECK_CLEAR = 25;
constexpr uint64_t DECK_PLAY_STATE = 0x94;
constexpr uint32_t DECK_PLAYING = 2;
constexpr uint64_t DECK_BUS = 0x9c;
constexpr uint64_t DECK_VOLUME = 0x210;
constexpr uint64_t DECK_LOCK = 0x2d0;
constexpr uint64_t DECK_CATEGORY = 0x2f0;
constexpr uint64_t DECK_TRACK = 0x2f8;
constexpr uint64_t DECK_SOUND = 0x340;
constexpr uint64_t CATEGORY_NAME = 0x8;
constexpr uint64_t TRACK_SOUND = 0xc;

constexpr uint64_t SETUP_INIT = 0x052B'3070;
constexpr uint64_t SETUP_TAG = 0x052B'3020;
constexpr uint64_t SETUP_RELEASE = 0x04DE'1380;
constexpr uint64_t SETUP_VOLUME = 0x14c;
constexpr uint64_t SETUP_CATEGORY = 0x2e0;
constexpr uint64_t SETUP_KIND = 0x308;
constexpr uint64_t SETUP_TAGS = 0x37a;
constexpr uint64_t SETUP_STATION = 0x384;
constexpr uint64_t SETUP_CONTEXT = 0x391;
constexpr uint64_t SETUP_SUBMIXES = 0x394;
constexpr uint64_t SETUP_FLAGS = 0x396;
constexpr uint64_t CONTEXT = 0x06D8'2750;
constexpr float SILENT = -100.0f;
constexpr uint32_t RADIO_KIND = 2;
constexpr uint8_t RADIO_FLAG = 0x20;
constexpr uint32_t STATION_SUBMIXES = 0x5b;
constexpr uint8_t NO_SUBMIX = 0xff;
constexpr uint64_t CATEGORY_FIND = 0x0520'AEF0;
constexpr uint32_t BASE_CATEGORY = 0x44E2'1C90;

constexpr uint64_t SOUND_CREATE = 0x0149'E6E0;
constexpr uint64_t SOUND_FIND = 0x04DA'31B0;
constexpr uint64_t SOUND_ATTACH = 0x01AD'06B0;
constexpr uint64_t SOUND_RECORD = 0x18;
constexpr uint64_t SOUND_BUCKET = 0x7e;
constexpr uint64_t SOUND_CHILDREN = 0xb4;
constexpr uint64_t SOUND_SOURCE = 0x108;
constexpr uint64_t SOUND_SIZE = 0x260;
constexpr uint16_t NO_SOUND = 0xffff;
constexpr uint64_t BUCKETS = 0x0AB7'3AA0;
constexpr uint64_t BUCKET_SIZE = 0x8ad0;
constexpr uint64_t BUCKET_SOUNDS = 0x8ab8;
constexpr uint8_t VOICE_KIND = 0x11;
constexpr uint64_t VOICE_SIDE = 0x1f8;

constexpr uint64_t SOURCE_FIND = 0x04DA'95F0;
constexpr uint64_t SOURCE_RING = 0x50;
constexpr uint64_t SOURCE_BLOCK_OFFSET = 0x7d;

constexpr uint64_t LOCK = 0x0000'4B40;
constexpr uint64_t UNLOCK = 0x04D9'DAB0;

constexpr uint64_t RING_CONSTRUCT = 0x04EE'9870;
constexpr uint64_t RING_BUILD = 0x04EE'9AE0;
constexpr uint64_t RING_CLEAR = 0x04EE'9B80;
constexpr uint64_t RING_LOCK = 0x10;
constexpr uint64_t RING_WRITE = 0x44;
constexpr uint64_t RING_HELD = 0x48;
constexpr uint64_t RING_OWNERS = 0x58;
constexpr uint32_t RING_SIZE = 96'000;
constexpr uint32_t RING_STEP = 1024;
constexpr uint32_t FRAME = 4;

constexpr size_t BLOCK_SIZE = SAMPLES + RING_SIZE;

const Signature SOUND_KNOWN[] = {
    {SETUP_INIT, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0xc5, 0xfa}},
    {SETUP_TAG, {0x48, 0x63, 0x81, 0x6c, 0x03, 0x00, 0x00, 0x48}},
    {SETUP_RELEASE, {0xe9, 0x0b, 0x00, 0x00, 0x00, 0xcc, 0xcc, 0xcc}},
    {CATEGORY_FIND, {0x56, 0x31, 0xc0, 0x85, 0xc9, 0x74, 0x4b, 0x8b}},
    {SOUND_CREATE, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec}},
    {SOUND_FIND, {0x44, 0x0f, 0xb6, 0x41, 0x06, 0x44, 0x89, 0xc2}},
    {SOUND_ATTACH, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec}},
    {SOURCE_FIND, {0x66, 0x83, 0xf9, 0xff, 0x74, 0x08, 0x0f, 0xbf}},
    {LOCK, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53}},
    {UNLOCK, {0x48, 0x8b, 0x01, 0xff, 0x49, 0x10, 0x75, 0x2a}},
    {RING_CONSTRUCT, {0x48, 0x89, 0xc8, 0x48, 0xc7, 0x01, 0x00, 0x00}},
    {RING_BUILD, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x8b, 0x7c}},
    {RING_CLEAR, {0x56, 0x48, 0x83, 0xec, 0x20, 0x80, 0x79, 0x51}},
};

std::atomic<uint32_t> g_streams{0};
std::atomic<bool> g_dropped{false};

constexpr uint64_t DECK_TITLES = 0xc0;   // (radio.rs) the deck's {offset, text id} table

template <class F> auto locked(uint64_t at, F run)
{
    game<Single>(LOCK)(at);
    auto r = run();
    game<Single>(UNLOCK)(at);
    return r;
}

std::optional<uint64_t> sound_of(uint64_t deck)
{
    const uint64_t s = game<Single>(SOUND_FIND)(deck + DECK_SOUND);
    if (!s) return std::nullopt;
    return s;
}

bool take_over(uint64_t station);   // below
int32_t deck_prepare(uint64_t deck);
int32_t deck_update(uint64_t deck);
int32_t deck_clear(uint64_t deck);

bool take_over(uint64_t station)
{
    std::vector<uint64_t> methods;
    const auto keep = do_nothing();
    if (!read_all(image(DECK_VTABLE), DECK_METHODS, methods) || !keep) return false;
    const uint64_t deck = station + DECK;
    const uint64_t now = read<uint64_t>(deck).value_or(0);
    if (now != image(DECK_VTABLE) && now != station + VTABLE) return false;
    methods[DECK_DESTROY] = *keep;
    methods[DECK_PREPARE] = reinterpret_cast<uint64_t>(&deck_prepare);
    methods[DECK_UPDATE] = reinterpret_cast<uint64_t>(&deck_update);
    methods[DECK_CLEAR] = reinterpret_cast<uint64_t>(&deck_clear);
    return write_all(station + VTABLE, methods) && write(deck, station + VTABLE);
}

void give_back(uint64_t station)
{
    for (size_t method : {DECK_PREPARE, DECK_UPDATE, DECK_CLEAR})
        if (const auto original = read<uint64_t>(image(DECK_VTABLE) + method * 8))
            write(station + VTABLE + method * 8, *original);
}

void set_volume(uint64_t station, float volume) { write(station + DECK + DECK_VOLUME, volume - OUTSIDE_AUDIO_GAIN); }

bool is_heard(uint64_t station)
{
    const auto bus = read<uint32_t>(station + STATION_BUS);
    return (bus && *bus != NO_BUS) || sound_of(station + DECK).has_value();
}

void build_ring(uint64_t station)
{
    const uint64_t ring = station + RING;
    game<Single>(RING_CONSTRUCT)(ring);
    write(ring + RING_OWNERS, uint32_t{1});
    game<RingBuild>(RING_BUILD)(ring, station + SAMPLES, RING_SIZE, 1, 1);
}

std::optional<uint64_t> sounds_beside(uint64_t sound)
{
    const auto bucket = read<uint8_t>(sound + SOUND_BUCKET);
    const auto buckets = read<uint64_t>(image(BUCKETS));
    if (!bucket || !buckets) return std::nullopt;
    return read<uint64_t>(*buckets + uint64_t{*bucket} * BUCKET_SIZE + BUCKET_SOUNDS);
}

bool set_sides(uint64_t sound)
{
    const auto sounds = sounds_beside(sound);
    uint16_t children[CHANNELS];
    if (!sounds || !read_into(sound + SOUND_CHILDREN, children, sizeof children)) return false;
    for (size_t side = 0; side < CHANNELS; ++side) {
        const uint64_t voice = *sounds + uint64_t{children[side]} * SOUND_SIZE;
        const auto record = read<uint64_t>(voice + SOUND_RECORD);
        const auto kind = record ? read<uint8_t>(*record) : std::nullopt;
        if (children[side] == NO_SOUND || kind != VOICE_KIND) return false;
        // Written once; after that it already holds the side (ViceRadio PR #1: no write every frame).
        const uint8_t want = static_cast<uint8_t>(1u << side);
        if (read<uint8_t>(voice + VOICE_SIDE) != want && !write(voice + VOICE_SIDE, want)) return false;
    }
    return true;
}

void play_whole_blocks(uint64_t sound, uint64_t ring)
{
    const auto id = read<uint16_t>(sound + SOUND_SOURCE);
    const uint64_t source = id ? game<SourceFind>(SOURCE_FIND)(*id) : 0;
    if (!source || read<uint64_t>(source + SOURCE_RING) != ring) return;
    if (const auto offset = read<uint8_t>(source + SOURCE_BLOCK_OFFSET); offset && *offset != 0)
        write(source + SOURCE_BLOCK_OFFSET, uint8_t{0});
}

void feed(uint64_t station)
{
    const uint64_t ring = station + RING;
    const auto hash = hash_of(station);
    uint32_t pos[2];
    if (!g_fill || !hash || !read_into(ring + RING_WRITE, pos, sizeof pos)) return;
    const uint32_t at = pos[0], held = pos[1];
    const uint32_t room = (RING_SIZE > held ? RING_SIZE - held : 0) / FRAME * FRAME;
    if (room < RING_STEP || at >= RING_SIZE) return;
    const uint32_t stream = peek<uint32_t>(station + STREAM);
    const uint32_t to_end = std::min(room, RING_SIZE - at);
    const std::pair<uint32_t, uint32_t> parts[2] = {{at, to_end}, {0, room - to_end}};
    for (const auto& [from, size] : parts)
        if (size) g_fill(*hash, stream, reinterpret_cast<int16_t*>(station + SAMPLES + from), size / 2);
    locked(ring + RING_LOCK, [&] {
        const uint32_t now_held = read<uint32_t>(ring + RING_HELD).value_or(0) + room;
        const uint32_t next[2] = {(at + room) % RING_SIZE, now_held};
        return write_raw(ring + RING_WRITE, next, sizeof next);
    });
}

std::optional<uint64_t> create_sound(uint64_t deck, uint64_t station, uint32_t bus)
{
    const auto manager = read<uint64_t>(image(MANAGER));
    const auto track = read<uint64_t>(deck + DECK_TRACK);
    const auto category_rec = read<uint64_t>(deck + DECK_CATEGORY);
    if (!manager || !*manager || !track || !category_rec) return std::nullopt;
    const auto name = read<uint32_t>(*track + TRACK_SOUND);
    const auto tag = read<uint32_t>(*category_rec + CATEGORY_NAME);
    const auto id = read<uint16_t>(station + STATION_ID);
    const auto context = read<uint8_t>(image(CONTEXT));
    if (!name || !tag || !id || !context) return std::nullopt;
    const uint64_t sounds = *manager + MANAGER_SOUNDS;
    alignas(32) uint8_t setup_mem[0x400] = {};
    const uint64_t setup = reinterpret_cast<uint64_t>(setup_mem);
    return locked(deck + DECK_LOCK, [&]() -> std::optional<uint64_t> {
        game<Single>(SETUP_INIT)(setup);
        write(setup + SETUP_VOLUME, SILENT);
        write(setup + SETUP_CATEGORY, game<CategoryFind>(CATEGORY_FIND)(BASE_CATEGORY));
        write(setup + SETUP_KIND, RADIO_KIND);
        write(setup + SETUP_STATION, *id);
        write(setup + SETUP_CONTEXT, *context);
        write_all(setup + SETUP_SUBMIXES, std::vector<uint8_t>{static_cast<uint8_t>(bus + STATION_SUBMIXES), NO_SUBMIX});
        write(setup + SETUP_FLAGS, static_cast<uint8_t>(read<uint8_t>(setup + SETUP_FLAGS).value_or(0) | RADIO_FLAG));
        game<SetupTag>(SETUP_TAG)(setup, *tag);
        game<SoundCreate>(SOUND_CREATE)(sounds, *name, deck + DECK_SOUND, setup);
        game<Single>(SETUP_RELEASE)(setup + SETUP_TAGS);
        const auto sound = sound_of(deck);
        if (!sound) return std::nullopt;
        write(deck + DECK_BUS, bus);
        return sound;
    });
}

void start_sound(uint64_t deck, uint64_t station, uint32_t bus)
{
    if (bus == NO_BUS || peek<uint32_t>(deck + DECK_PLAY_STATE) == DECK_PLAYING || sound_of(deck)) return;
    const auto hash = hash_of(station);
    if (!hash) return;
    const auto sound = create_sound(deck, station, bus);
    if (!sound) return;
    const uint32_t stream = g_streams.fetch_add(1) + 1;
    game<Single>(RING_CLEAR)(station + RING);
    write(station + STREAM, stream);
    const bool sides = set_sides(*sound);
    const bool attached = game<SoundAttach>(SOUND_ATTACH)(*sound, station + RING, CHANNELS, RATE) != 0;
    feed(station);
    WS_LOG("wheel: sound %u for station %08x attached %d, sides set %d", stream, *hash, attached, sides);
}

int32_t deck_call(uint64_t deck, size_t method)
{
    return called_by_game<int32_t>([&] {
        const auto original = reinterpret_cast<DeckCall>(peek<uint64_t>(image(DECK_VTABLE) + method * 8));
        const uint64_t station = deck - DECK;
        const uint32_t bus = peek<uint32_t>(station + STATION_BUS);
        if (bus == NO_BUS && peek<uint32_t>(station + STREAM) == 0) return original(deck);
        start_sound(deck, station, bus);
        const int32_t result = original(deck);
        const auto sound = sound_of(deck);
        if (!sound) {
            write(station + STREAM, uint32_t{0});
            return result;
        }
        set_sides(*sound);
        play_whole_blocks(*sound, station + RING);
        feed(station);
        return result;
    });
}

int32_t deck_prepare(uint64_t deck) { return deck_call(deck, DECK_PREPARE); }
int32_t deck_update(uint64_t deck) { return deck_call(deck, DECK_UPDATE); }

int32_t deck_clear(uint64_t deck)
{
    return called_by_game<int32_t>([&] {
        WS_LOG("wheel: the game dropped the track of a station: it gets a new one");
        g_dropped.store(true);
        write(deck + DECK_TITLES, uint64_t{0});
        const auto original = reinterpret_cast<DeckCall>(peek<uint64_t>(image(DECK_VTABLE) + DECK_CLEAR * 8));
        return original(deck);
    });
}

// ---------------------------------------------------------------------------------------------
// radio.rs: putting the stations on the radio.

using Settings = std::array<uint32_t, 16>;
using Construct = uint64_t (*)(uint64_t, uint64_t);
using SingleV = void (*)(uint64_t);
struct alignas(16) DeckRequest { uint64_t w[40]; };
using RequestInit = uint64_t (*)(DeckRequest*);
using DeckSetup = uint8_t (*)(uint64_t, uint64_t, DeckRequest*);
using Records = uint64_t (*)(uint32_t);
using RecordFind = uint64_t (*)(uint64_t, uint32_t, uint32_t);
using RecordHash = uint32_t (*)(uint32_t);
using DeckStart = void (*)(uint64_t, double);

constexpr uint64_t CHANGED = 0x978;
constexpr uint64_t LIST = 0x40;
constexpr uint64_t COUNT = 0x840;
constexpr uint64_t WHEEL = 0x964;
constexpr uint64_t CURRENT = 0xF60;
constexpr size_t STATIONS_MAX = 255;

constexpr uint64_t STATION_CONSTRUCT = 0x0198'4410;
constexpr uint64_t STATION_INIT = 0x0242'ECB0;
constexpr uint64_t STATION_TIMER = 0x8;
constexpr uint64_t STATION_DECK_COUNT = 0x14;
constexpr uint64_t STATION_DECKS = 0x20;
constexpr uint64_t STATION_SETTINGS = 0x360;
constexpr uint64_t STATION_HAS_NO_MUSIC = 0x651;
constexpr uint16_t NO_TIMER = 0xffff;

constexpr size_t SETTINGS_NAME = 2;
constexpr size_t SETTINGS_ORDER = 3;
constexpr size_t SETTINGS_SPEECH = 14;
constexpr size_t SETTINGS_TRACKS = 15;
constexpr uint32_t NOT_LISTED = 0xc00;
constexpr uint32_t OFF_WHEEL = 0x400;
constexpr uint32_t NOT_FOUND = 0x3000;
constexpr uint32_t HIDDEN = 0x1000;
constexpr uint32_t ORDER_STEP = 1000;

constexpr uint64_t DECK_CONSTRUCT = 0x0117'43C0;
constexpr uint64_t DECK_SETUP = 0x011B'0A90;
constexpr uint64_t DECK_START_AT = 0x011B'0AE0;
constexpr uint64_t DECK_REQUEST_INIT = 0x009B'2EC0;
constexpr uint64_t DECK_TITLE_COUNT = 0xb8;
constexpr uint64_t TITLE_ID = 0x4;
constexpr uint64_t DECK_START = 0x80;
constexpr uint64_t DECK_LENGTH = 0x350;
constexpr double ENDLESS = 1'000'000.0;
constexpr size_t REQUEST_CATEGORY = 2;
constexpr size_t REQUEST_TRACK = 3;

constexpr uint64_t RECORDS = 0x04DD'B100;
constexpr uint64_t RECORD_FIND = 0x04E7'E0F0;
constexpr uint64_t RECORD_HASH = 0x04E6'6270;
constexpr uint32_t SOUND_RECORDS = 1;
constexpr uint32_t RADIO_RECORDS = 2;
constexpr uint32_t CATEGORY_RECORD = 0x1c;
constexpr uint32_t SONG_CATEGORY = 0x2BE4'2A81;
constexpr uint64_t CHUNKS = 0x58;
constexpr uint64_t CHUNK_COUNT = 0x1c;
constexpr uint64_t CHUNK_NAMES = 0x28;
constexpr size_t CHUNK_NAMES_MAX = 0x8'0000;
constexpr uint32_t SOUND_REFERENCE = 0x0018'0000;
constexpr uint8_t TRACK_HEADER[8] = {0x0f, 0xaa, 0xaa, 0xaa, 0xaa, 0, 0, 0};

const Signature RADIO_KNOWN[] = {
    {STATION_CONSTRUCT, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec}},
    {STATION_INIT, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57}},
    {DECK_CONSTRUCT, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89}},
    {DECK_SETUP, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48}},
    {DECK_START_AT, {0x56, 0x48, 0x83, 0xec, 0x30, 0xc5, 0xf9, 0x29}},
    {DECK_REQUEST_INIT, {0x56, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xce}},
    {RECORDS, {0x48, 0x63, 0xc1, 0x48, 0x8d, 0x15, 0x96, 0x32}},
    {RECORD_FIND, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x45}},
    {RECORD_HASH, {0x48, 0x83, 0xec, 0x38, 0x48, 0x8d, 0x54, 0x24}},
};

std::optional<uint64_t> manager()
{
    const auto m = read<uint64_t>(image(MANAGER));
    if (!m || !*m) return std::nullopt;
    return m;
}

std::optional<std::vector<uint64_t>> stations_of(uint64_t manager)
{
    const auto count = read<uint32_t>(manager + COUNT);
    const auto wheel = read<uint32_t>(manager + WHEEL);
    if (!count || !wheel) return std::nullopt;
    if (*count < 2 || *count > STATIONS_MAX + 1 || *wheel < 2 || *wheel > *count) {
        WS_LOG("wheel: unexpected radio list: %u stations, %u on the wheel", *count, *wheel);
        return std::nullopt;
    }
    std::vector<uint64_t> out;
    if (!read_all(manager + LIST, *count, out)) return std::nullopt;
    return out;
}

std::optional<uint16_t> timer_of(uint64_t station)
{
    const auto t = read<uint16_t>(station + STATION_TIMER);
    if (!t || *t == NO_TIMER) return std::nullopt;
    return t;
}

std::optional<Settings> settings_of(uint64_t station)
{
    const auto at = read<uint64_t>(station + STATION_SETTINGS);
    if (!at) return std::nullopt;
    return read<Settings>(*at);
}

bool in_use(uint64_t manager, uint64_t station)
{
    return read<uint64_t>(manager + CURRENT) == station || is_heard(station);
}

std::optional<uint64_t> station_of(uint32_t hash)
{
    for (uint64_t b : all_blocks())
        if (hash_of(b) == hash) return b;
    return std::nullopt;
}

std::optional<uint32_t> sound_index(uint64_t names, size_t count)
{
    static std::mutex mx;
    static std::optional<std::pair<uint64_t, uint32_t>> found;
    std::lock_guard<std::mutex> lk(mx);
    bool known = false;
    if (found && found->first == names)
        if (const auto n = read<uint64_t>(names + uint64_t{found->second} * 8)) known = static_cast<uint32_t>(*n) == OUTSIDE_AUDIO;
    if (!known) {
        std::vector<uint64_t> all;
        if (!read_all(names, count, all)) return std::nullopt;
        const auto it = std::find_if(all.begin(), all.end(), [](uint64_t n) { return static_cast<uint32_t>(n) == OUTSIDE_AUDIO; });
        if (it == all.end()) return std::nullopt;
        found = std::make_pair(names, static_cast<uint32_t>(it - all.begin()));
    }
    return found->second;
}

std::optional<std::vector<uint8_t>> track_record(uint32_t hash)
{
    const uint64_t sound_records = game<Records>(RECORDS)(SOUND_RECORDS);
    const auto chunk = read<uint64_t>(sound_records + CHUNKS);
    if (!chunk) return std::nullopt;
    const auto names = read<uint64_t>(*chunk + CHUNK_NAMES);
    const auto count = read<uint32_t>(*chunk + CHUNK_COUNT);
    if (!names || !count) return std::nullopt;
    const auto index = sound_index(*names, std::min<size_t>(*count, CHUNK_NAMES_MAX));
    if (!index) return std::nullopt;
    const uint32_t sound = SOUND_REFERENCE | *index;
    if (game<RecordHash>(RECORD_HASH)(sound) != OUTSIDE_AUDIO) return std::nullopt;
    std::vector<uint8_t> out(TRACK_HEADER, TRACK_HEADER + 8);
    for (uint32_t f : {hash, sound, 0xffffffffu})
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(f >> (8 * i)));
    return out;
}

std::optional<Settings> plain_settings(const std::vector<uint64_t>& stations)
{
    const auto m = manager();
    if (!m) return std::nullopt;
    const auto current = read<uint64_t>(*m + CURRENT);
    std::optional<Settings> best;
    for (size_t i = 1; i < stations.size(); ++i) {
        if (current && stations[i] == *current) continue;
        const auto s = settings_of(stations[i]);
        if (!s) continue;
        const Settings& v = *s;
        if ((v[0] & NOT_LISTED) == OFF_WHEEL || (v[0] & NOT_FOUND) == HIDDEN || v[SETTINGS_SPEECH] != 0) continue;
        if (!best || v[SETTINGS_TRACKS] < (*best)[SETTINGS_TRACKS]) best = v;
    }
    return best;
}

bool add_deck(uint64_t station)
{
    const uint64_t deck = station + DECK;
    DeckRequest request{};
    game<RequestInit>(DECK_REQUEST_INIT)(&request);
    request.w[REQUEST_CATEGORY] = game<RecordFind>(RECORD_FIND)(game<Records>(RECORDS)(RADIO_RECORDS), SONG_CATEGORY, CATEGORY_RECORD);
    request.w[REQUEST_TRACK] = station + TRACK;
    game<SingleV>(DECK_CONSTRUCT)(deck);
    if (game<DeckSetup>(DECK_SETUP)(deck, station, &request) == 0) return false;
    return write(deck + DECK_LENGTH, ENDLESS) && write(deck + DECK_TITLES, station + TITLES) &&
           write_all(deck + DECK_TITLE_COUNT, std::vector<uint32_t>{1, 1}) && write(station + STATION_DECKS, deck) &&
           write(station + STATION_DECK_COUNT, uint32_t{1});
}

bool started(uint64_t station)
{
    const uint64_t deck = station + DECK;
    const auto is_set = [&] { const auto at = read<double>(deck + DECK_START); return at && *at >= 0.0; };
    if (is_set() || !timer_of(station)) return is_set();
    game<DeckStart>(DECK_START_AT)(deck, 0.0);
    return is_set();
}

std::optional<uint64_t> refresh(uint64_t station, uint32_t hash)
{
    const auto track = track_record(hash);
    if (!track) return std::nullopt;
    const bool kept = read<uint32_t>(station + STATION_DECK_COUNT).value_or(0) > 0 &&
                      read<uint64_t>(station + DECK + DECK_TITLES) == station + TITLES;
    const bool has_deck = write_all(station + TRACK, *track) && (kept || add_deck(station));
    if (has_deck && take_over(station)) return station;
    return std::nullopt;
}

std::optional<uint64_t> build(const std::vector<uint64_t>& games, uint32_t hash, std::optional<uint16_t> timer)
{
    auto settings = plain_settings(games);
    if (!settings) {
        WS_LOG("wheel: no plain wheel station to take the settings layout from: no station added");
        return std::nullopt;
    }
    const auto track = track_record(hash);
    if (!track) {
        WS_LOG("wheel: the game has no sound for outside audio: no station added");
        return std::nullopt;
    }
    (*settings)[SETTINGS_NAME] = hash;
    (*settings)[SETTINGS_TRACKS] = 0;
    const uint64_t station = create_block(BLOCK_SIZE);
    if (!station) return std::nullopt;
    if (!write(station + SETTINGS, *settings) || !write_all(station + TRACK, *track)) return std::nullopt;
    game<Construct>(STATION_CONSTRUCT)(station, station + SETTINGS);
    game<SingleV>(STATION_INIT)(station);
    write(station + STATION_HAS_NO_MUSIC, uint8_t{0});
    if (timer) write(station + STATION_TIMER, *timer);
    build_ring(station);
    const auto number = number_of(station);
    if (!number) return std::nullopt;
    const uint32_t first_song = next_song_id(*number, 0);
    if (!write_all(station + TITLES, std::vector<uint32_t>{0, first_song}) || !add_deck(station) || !take_over(station)) {
        WS_LOG("wheel: the game refused the endless track: no station added");
        return std::nullopt;
    }
    return station;
}

bool replace(uint64_t manager, const std::vector<uint64_t>& old_list, const std::vector<uint64_t>& new_list)
{
    size_t same = 0;
    while (same < old_list.size() && same < new_list.size() && old_list[same] == new_list[same]) ++same;
    const uint32_t shorter = static_cast<uint32_t>(std::min(same, new_list.size()));
    const uint32_t wheel = read<uint32_t>(manager + WHEEL).value_or(0);
    std::vector<uint64_t> tail(new_list.begin() + same, new_list.end());
    tail.resize(std::max(tail.size(), old_list.size() - same), 0);
    return write(manager + WHEEL, std::min(wheel, shorter)) && write(manager + COUNT, shorter) &&
           write_all(manager + LIST + same * 8, tail) && write(manager + COUNT, static_cast<uint32_t>(new_list.size()));
}

// info.rs: the game's own texture pools for the logos.
using TextureFind = uint64_t (*)(uint64_t);
using PoolLoad = uint8_t (*)(const char*);
constexpr uint64_t TEXTURE_FIND = 0x04F6'6AC0;
constexpr uint8_t TEXTURE_FIND_PROLOGUE[14] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x80, 0x3d};
constexpr uint64_t POOL_LOAD = 0x03BD'D340;
constexpr uint8_t POOL_LOAD_PROLOGUE[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57,
                                            0x55, 0x53, 0x48, 0x81, 0xec, 0x88, 0x02, 0x00, 0x00};
constexpr uint64_t POOL_DEVICE = 0x09C3'E068;
constexpr uint64_t POOL_COUNT = 0x0929'CF18;
constexpr uint32_t POOLS_MAX = 240;
constexpr size_t POOL_PATH_MAX = 0xFB;

bool logo_is_loaded(uint64_t texture)
{
    if (!texture || !g_base.load() || !matches(image(TEXTURE_FIND), TEXTURE_FIND_PROLOGUE, sizeof TEXTURE_FIND_PROLOGUE)) return false;
    return game<TextureFind>(TEXTURE_FIND)(texture) != 0;
}

bool load_logo_pool(uint64_t texture, const std::string& pool_path)
{
    if (!g_base.load() || !matches(image(TEXTURE_FIND), TEXTURE_FIND_PROLOGUE, sizeof TEXTURE_FIND_PROLOGUE) ||
        !matches(image(POOL_LOAD), POOL_LOAD_PROLOGUE, sizeof POOL_LOAD_PROLOGUE)) {
        WS_LOG("wheel: the game's logo loader does not match this build: no logos");
        return false;
    }
    if (logo_is_loaded(texture)) return true;
    const auto count = read<uint32_t>(image(POOL_COUNT));
    if (!count || *count >= POOLS_MAX) {
        WS_LOG("wheel: the game holds no more logos: restart the game to see the new ones");
        return false;
    }
    const auto device = read<uint64_t>(image(POOL_DEVICE));
    if (!device || !*device || pool_path.empty() || pool_path.size() >= POOL_PATH_MAX) return false;
    const bool loaded = game<PoolLoad>(POOL_LOAD)(pool_path.c_str()) != 0;
    return loaded && logo_is_loaded(texture);
}

// One entry's logo, in place (0 = the first game station's, as info_set gives a station without one).
void logo_entry(uint32_t station, uint64_t logo)
{
    const auto m = manager();
    if (!m) return;
    const auto table = read<uint64_t>(*m + INFO_TABLE);
    const auto count = read<uint16_t>(*m + INFO_COUNT);
    std::vector<Entry> all;
    if (!table || !*table || !count || !read_all(*table, *count, all)) return;
    if (!logo)
        for (const auto& e : all)
            if (const uint64_t l = uint64_t{e[2]} | uint64_t{e[3]} << 32) { logo = l; break; }
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i][0] == station) write(*table + i * sizeof(Entry) + 8, logo);
}

// Radio (radio.rs's struct), held between ticks.
std::mutex g_mx;
std::vector<Listing> g_listings;
float g_volume = 0.0f;
bool g_settled = false;
bool g_installed = false;
ULONGLONG g_settled_at = 0;   // when settle() last ran (retried once a second)

std::optional<uint64_t> place(const Listing& listing, const std::vector<uint64_t>& games, std::optional<uint16_t> timer, uint32_t order)
{
    std::optional<uint64_t> station;
    if (const auto known = station_of(listing.hash)) station = refresh(*known, listing.hash);
    else station = build(games, listing.hash, timer);
    if (!station) return std::nullopt;
    const bool placed = write(*station + SETTINGS + SETTINGS_ORDER * 4, order);
    set_volume(*station, g_volume);
    if (const auto number = number_of(*station)) show_name(*number, listing.name);
    return placed ? station : std::nullopt;
}

void settle()
{
    const auto m = manager();
    if (!m) return;
    const auto list = stations_of(*m);
    if (!list) return;
    std::vector<uint64_t> ours, games;
    for (uint64_t s : *list) (number_of(s) ? ours : games).push_back(s);
    std::optional<uint16_t> timer;
    for (uint64_t b : all_blocks())
        if ((timer = timer_of(b))) break;
    const auto shown = [&](uint64_t s) {
        const auto h = hash_of(s);
        return h && std::any_of(g_listings.begin(), g_listings.end(), [&](const Listing& l) { return l.hash == *h; });
    };
    std::vector<uint64_t> heard;
    for (uint64_t s : ours)
        if (!shown(s) && in_use(*m, s)) heard.push_back(s);
    const size_t used = games.size() + heard.size();
    const size_t room = std::min(STATIONS_MAX > used ? STATIONS_MAX - used : 0, timer ? STATIONS_MAX : size_t{1});
    // The game sorts its radio list by a key: the station's order, plus 100'000 for a station off the
    // wheel, plus 2'000'000 for one still locked (The Vault until its poster is scanned); the first
    // "wheel count" stations of that list are the wheel. Ours go after the last station on the wheel
    // and must stay below every key off it, or one of ours drops off the end and a locked one shows.
    uint64_t last = 0, below = UINT64_MAX;
    for (uint64_t s : games)
        if (const auto st = settings_of(s)) {
            const uint64_t order = (*st)[SETTINGS_ORDER];
            if (((*st)[0] & NOT_LISTED) == OFF_WHEEL) below = std::min(below, order + 100'000);
            else if (((*st)[0] & NOT_FOUND) == HIDDEN) below = std::min(below, order + 2'000'000);
            else last = std::max(last, order);
        }
    const size_t places = std::max<size_t>(1, std::min(g_listings.size(), room));
    uint64_t step = ORDER_STEP;
    if (below != UINT64_MAX && below > last && last + places * step >= below) step = std::max<uint64_t>(1, (below - last - 1) / (places + 1));
    std::vector<uint64_t> stations;
    for (size_t at = 0; at < g_listings.size() && at < room; ++at) {
        const auto s = place(g_listings[at], games, timer, static_cast<uint32_t>(last + (at + 1) * step));
        if (!s) break;
        stations.push_back(*s);
    }
    const auto contains = [](const std::vector<uint64_t>& v, uint64_t x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    std::vector<uint64_t> kept;
    for (uint64_t s : *list)
        if (contains(games, s) || contains(heard, s) || contains(stations, s)) kept.push_back(s);
    for (uint64_t s : stations)
        if (!contains(*list, s)) kept.push_back(s);
    std::vector<std::tuple<uint32_t, uint32_t, uint64_t>> entries;
    for (size_t i = 0; i < stations.size(); ++i)
        if (const auto n = number_of(stations[i]))
            entries.emplace_back(g_listings[i].hash, name_label(*n), logo_is_loaded(g_listings[i].logo) ? g_listings[i].logo : uint64_t{0});
    std::vector<uint32_t> known;
    for (uint64_t b : all_blocks())
        if (!contains(heard, b))
            if (const auto h = hash_of(b)) known.push_back(*h);
    const bool listed = info_set(*m, known, entries);
    if (kept != *list && !replace(*m, *list, kept)) return;
    write(*m + CHANGED, uint8_t{1});
    size_t waiting = 0;
    for (uint64_t s : stations)
        if (!started(s)) ++waiting;
    const size_t wanted = std::min(g_listings.size(), STATIONS_MAX > games.size() ? STATIONS_MAX - games.size() : 0);
    g_settled = heard.empty() && waiting == 0 && stations.size() == wanted;
    if (g_settled)
        WS_LOG("wheel: %zu station(s) on the radio beside the game's %zu, listed %d", stations.size(), games.size(), listed);
}

bool check(const Signature* known, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (!matches(image(known[i].at), known[i].code, 8)) {
            WS_LOG("wheel: the game function at 0x%llx does not match this game build: no station",
                   static_cast<unsigned long long>(known[i].at));
            return false;
        }
    return true;
}

}  // namespace

uint32_t name_hash(const std::string& text) { return joaat(text); }

bool install(uintptr_t game_base, LogFn log, FillFn fill, TextFn text)
{
    std::lock_guard<std::mutex> lk(g_mx);
    g_log = log;
    if (g_installed) return true;
    if (!game_base) return false;
    g_base.store(game_base);
    if (!check(RADIO_KNOWN, std::size(RADIO_KNOWN)) || !check(SOUND_KNOWN, std::size(SOUND_KNOWN))) {
        g_base.store(0);
        return false;
    }
    g_fill = fill;
    g_text = text;
    g_installed = true;
    WS_LOG("wheel: game functions match this build: stations can be added");
    return true;
}

void set_logo_watch(bool on) { g_logo_watch = on; }

bool installed() { return g_installed; }
bool logo_loaded(uint64_t texture) { return g_installed && logo_is_loaded(texture); }
bool load_logo(uint64_t texture, const std::string& pool_path)
{
    std::lock_guard<std::mutex> lk(g_mx);
    return g_installed && load_logo_pool(texture, pool_path);
}

void update(const std::vector<Listing>& listings, float volume_db)
{
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_installed) return;
    const auto same_stations = [&] {
        if (listings.size() != g_listings.size()) return false;
        for (size_t i = 0; i < listings.size(); ++i)
            if (listings[i].hash != g_listings[i].hash) return false;
        return true;
    };
    if (same_stations() && volume_db != g_volume) {
        // Only the volume: straight onto each station's deck, the radio stays as it is.
        g_volume = volume_db;
        for (const auto& l : g_listings)
            if (const auto station = station_of(l.hash)) set_volume(*station, g_volume);
    }
    if (!same_stations()) {
        g_listings = listings;
        g_volume = volume_db;
        g_settled = false;
        g_settled_at = 0;
    } else {
        // Only names changed (a slot switched to another station): new text for the name label,
        // the radio itself stays as it is.
        for (size_t i = 0; i < listings.size(); ++i) {
            if (listings[i].logo != g_listings[i].logo) {
                g_listings[i].logo = listings[i].logo;
                logo_entry(listings[i].hash, logo_is_loaded(listings[i].logo) ? listings[i].logo : 0);
            }
            if (listings[i].name == g_listings[i].name) continue;
            g_listings[i].name = listings[i].name;
            if (const auto station = station_of(listings[i].hash))
                if (const auto number = number_of(*station)) show_name(*number, listings[i].name);
        }
    }
    if (g_dropped.exchange(false)) g_settled = false;
    if (g_settled) return;
    const ULONGLONG now = GetTickCount64();
    if (g_settled_at && now - g_settled_at < 1000) return;
    g_settled_at = now;
    settle();
}

std::optional<uint32_t> tuned()
{
    if (!g_installed) return std::nullopt;
    const auto m = manager();
    if (!m) return std::nullopt;
    const auto current = read<uint64_t>(*m + CURRENT);
    if (!current || !*current || !number_of(*current)) return std::nullopt;
    return hash_of(*current);
}

bool show_song(uint32_t hash, const std::string& title, const std::string& artist)
{
    if (!g_installed) return false;
    const auto station = station_of(hash);
    if (!station) return false;
    const auto number = number_of(*station);
    const auto shown = read<uint32_t>(*station + TITLES + TITLE_ID);
    if (!number || !shown) return false;
    const uint32_t id = next_song_id(*number, *shown);
    return show_song_text(id, title, artist) && write(*station + TITLES + TITLE_ID, id);
}

void leave()
{
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_installed) return;
    for (uint64_t b : all_blocks()) give_back(b);
    const auto m = manager();
    if (!m) return;
    const auto list = stations_of(*m);
    if (!list) return;
    std::vector<uint64_t> kept;
    std::vector<uint32_t> gone;
    for (uint64_t s : *list) {
        if (!number_of(s) || in_use(*m, s)) kept.push_back(s);
        else if (const auto h = hash_of(s)) gone.push_back(*h);
    }
    info_set(*m, gone, {});
    const bool left = replace(*m, *list, kept) && write(*m + CHANGED, uint8_t{1});
    WS_LOG("wheel: %zu station(s) taken off the radio %d", gone.size(), left);
}

void uninstall()
{
    for (int i = 0; i < 100 && g_inflight.load() != 0; ++i) Sleep(10);
    Sleep(50);
}

}  // namespace ws
