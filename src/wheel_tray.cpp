#include "wheel_tray.hpp"

#include <windows.h>
#include <intrin.h>

#include <cstring>
#include <initializer_list>

namespace fm {

namespace {
constexpr uintptr_t kLimitFn = 0x2301D90;       // the list source's limit(): mov eax,[rcx+210h]; ret; then int3 padding
constexpr uintptr_t kSourceVtable = 0x66256E0;  // the radio wheel's list source (the only object whose limit we raise)
// the function as the game has it: mov eax,[rcx+0x210] / ret / 9 x int3 (the gap before the next one)
const uint8_t kOriginal[16] = {0x8B, 0x81, 0x10, 0x02, 0x00, 0x00, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC};

void* g_tramp = nullptr;

// The limit is raised in the list source itself (its +0x210), not only in what limit() returns:
// the source also reads +0x210 directly, and a source that thinks 30 while the tray thinks 64 scrolls
// the logos to the wrong station on every opening.
//
//   mov eax,[rcx+0x210]
//   mov rdx,<game+kSourceVtable>
//   cmp [rcx],rdx
//   jne done
//   cmp eax,30
//   jne done
//   mov eax,<limit>
//   mov [rcx+0x210],eax
// done:
//   ret
void* make_tramp(uintptr_t game_base, uint8_t limit)
{
    uint8_t code[64];
    size_t n = 0;
    auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) code[n++] = x; };
    put({0x8B, 0x81, 0x10, 0x02, 0x00, 0x00});
    put({0x48, 0xBA});
    uint64_t vt = game_base + kSourceVtable;
    std::memcpy(code + n, &vt, 8); n += 8;
    put({0x48, 0x39, 0x11});
    put({0x75, 0x10});                       // -> ret
    put({0x83, 0xF8, 0x1E});                 // cmp eax,30
    put({0x75, 0x0B});                       // -> ret
    put({0xB8, limit, 0x00, 0x00, 0x00});    // mov eax,limit
    put({0x89, 0x81, 0x10, 0x02, 0x00, 0x00});
    put({0xC3});
    void* mem = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem) return nullptr;
    std::memcpy(mem, code, n);
    DWORD old = 0;
    VirtualProtect(mem, 4096, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), mem, n);
    return mem;
}
}

bool wheel_tray_widen(uintptr_t game_base, uint8_t limit, TrayLog log)
{
    if (!game_base || limit <= 30) return false;
    uint8_t* fn = reinterpret_cast<uint8_t*>(game_base + kLimitFn);
    uint8_t now[16];
    __try { std::memcpy(now, fn, sizeof now); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (now[0] == 0x48 && now[1] == 0xB8 && now[10] == 0xFF && now[11] == 0xE0) return true;   // already in
    if (std::memcmp(now, kOriginal, sizeof now) != 0) {
        if (log) log("wheel: the logo tray's code is not as expected: the wheel keeps its 30-station limit (8 places of ours)");
        return false;
    }
    if (!g_tramp) g_tramp = make_tramp(game_base, limit);
    if (!g_tramp) return false;
    // mov rax,<tramp> / jmp rax / 4 x int3 -- all 16 bytes swapped in one go (the function is 16-aligned)
    alignas(16) uint8_t patched[16] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0, 0xCC, 0xCC, 0xCC, 0xCC};
    uint64_t t = reinterpret_cast<uint64_t>(g_tramp);
    std::memcpy(patched + 2, &t, 8);
    DWORD old = 0;
    if (!VirtualProtect(fn, 16, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    if ((reinterpret_cast<uintptr_t>(fn) & 15) == 0) {
        alignas(16) __int64 cmp[2], val[2];
        std::memcpy(cmp, kOriginal, 16);
        std::memcpy(val, patched, 16);
        ok = _InterlockedCompareExchange128(reinterpret_cast<volatile __int64*>(fn), val[1], val[0], cmp) != 0;
    } else {
        std::memcpy(fn, patched, 16);
        ok = true;
    }
    FlushInstructionCache(GetCurrentProcess(), fn, 16);
    VirtualProtect(fn, 16, old, &old);
    if (!ok) return false;
    if (log) log("wheel: the logo tray now holds up to %u stations (the game's limit is 30)", (unsigned)limit);
    return true;
}

} // namespace fm
