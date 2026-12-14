// song_hook.cpp  --  is the radio wheel open?
//
// Found in game_scarlett_master.exe (1.0.2.1):
//   0x4C0BBD0  AUDIO::_FIND_ENTITY_RADIO_SONG_TEXT impl
//   0x4C0BD00  AUDIO::_FIND_ENTITY_RADIO_ARTIST_TEXT impl
// The radio wheel calls these every frame while it is on screen (for its two song lines). The hooks
// only note the time and pass every call on to the game unchanged.

#include "song_hook.hpp"
#include "wheel_probe.hpp"

#include <windows.h>

#include <atomic>
#include <cstring>

namespace fm {
namespace {

constexpr uintptr_t kSongTextRva = 0x4C0BBD0;
constexpr uintptr_t kArtistTextRva = 0x4C0BD00;
// push rsi; sub rsp,50h; mov rax,[rcx]; mov rcx,[rcx+8]; mov [rsp+28h],rax  (17 bytes, no RIP-relative)
constexpr uint8_t kPrologue[17] = {0x56, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0x01, 0x48,
                                   0x8B, 0x49, 0x08, 0x48, 0x89, 0x44, 0x24, 0x28};

using TextImpl = uint32_t(__fastcall*)(const uint64_t* entity);
TextImpl g_orig[2] = {nullptr, nullptr};   // 0 = song, 1 = artist
uint8_t* g_mem = nullptr;                  // trampolines at +0x00 and +0x40
bool g_installed = false;
std::atomic<unsigned long long> g_last_call_ms{0};

uint32_t __fastcall song_detour(const uint64_t* entity)
{
    g_last_call_ms.store(GetTickCount64(), std::memory_order_relaxed);
    return g_orig[0](entity);
}

uint32_t __fastcall artist_detour(const uint64_t* entity)
{
    g_last_call_ms.store(GetTickCount64(), std::memory_order_relaxed);
    return g_orig[1](entity);
}

bool rd(uintptr_t a, void* out, size_t n)
{
    __try { memcpy(out, reinterpret_cast<const void*>(a), n); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Writes the trampoline (the 17 original bytes, then jmp [rip] back) and patches target with
// jmp [rip] -> detour over its first 14 bytes (whole instructions; the rest is never reached).
bool hook(uint8_t* target, uint8_t* tramp, void* detour)
{
    const uint8_t jmp_abs[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(tramp, kPrologue, sizeof kPrologue);
    memcpy(tramp + 17, jmp_abs, 6);
    const uint64_t back = (uint64_t)(uintptr_t)(target + 17);
    memcpy(tramp + 23, &back, 8);

    uint8_t patch[17];
    memcpy(patch, jmp_abs, 6);
    const uint64_t to = (uint64_t)(uintptr_t)detour;
    memcpy(patch + 6, &to, 8);
    memset(patch + 14, 0xCC, 3);   // int3 padding up to the next whole instruction
    DWORD old = 0;
    if (!VirtualProtect(target, 17, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(target, patch, 17);
    FlushInstructionCache(GetCurrentProcess(), target, 17);
    DWORD tmp;
    VirtualProtect(target, 17, old, &tmp);
    return true;
}

} // namespace

bool song_hook_install(LogFn L)
{
    if (g_installed) return true;
    uint8_t* base = find_game_base();
    if (!base) return false;
    uint8_t* song = base + kSongTextRva;
    uint8_t* artist = base + kArtistTextRva;
    uint8_t a[17] = {}, b[17] = {};
    if (!rd((uintptr_t)song, a, 17) || !rd((uintptr_t)artist, b, 17) || memcmp(a, kPrologue, 17) != 0 ||
        memcmp(b, kPrologue, 17) != 0) {
        L("song: radio song text functions not where expected; the wheel buttons only work with the keyboard keys");
        return false;
    }
    g_mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_mem) { L("song: alloc failed"); return false; }
    g_orig[0] = reinterpret_cast<TextImpl>(g_mem);
    g_orig[1] = reinterpret_cast<TextImpl>(g_mem + 0x40);
    if (!hook(song, g_mem, reinterpret_cast<void*>(&song_detour))) { L("song: VirtualProtect failed"); return false; }
    if (!hook(artist, g_mem + 0x40, reinterpret_cast<void*>(&artist_detour))) {
        DWORD old = 0, tmp;
        if (VirtualProtect(song, 17, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(song, kPrologue, 17);
            FlushInstructionCache(GetCurrentProcess(), song, 17);
            VirtualProtect(song, 17, old, &tmp);
        }
        L("song: VirtualProtect failed");
        return false;
    }
    g_installed = true;
    L("song: watching the radio wheel's song lines at game+%X / game+%X (to know when the wheel is open)",
      (unsigned)kSongTextRva, (unsigned)kArtistTextRva);
    return true;
}

unsigned long long song_hook_last_call_ms() { return g_last_call_ms.load(); }

} // namespace fm
