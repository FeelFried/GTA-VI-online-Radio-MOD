#include "logo_watch.hpp"

#include <windows.h>
#include <tlhelp32.h>

#include <atomic>
#include <cstdio>
#include <algorithm>
#include <cstring>

namespace fm {
namespace {

constexpr int kSpots = 96;
constexpr int kFrames = 6;
struct Spot {
    std::atomic<uint64_t> rip{0};   // 0 = free
    uint64_t frames[kFrames] = {};
    uint32_t which = 0;             // debug register that fired
    std::atomic<uint32_t> hits{0};
    std::atomic<bool> ready{false};
    bool told = false;
};
Spot g_spots[kSpots];
std::atomic<uint64_t> g_addr[4];
bool g_exec = false;   // tray trace: execute breakpoints on functions of the logo tray (logo_watch=2)
uint32_t g_kind[4] = {};    // tray trace: 0 = execute, 1 = write (4 bytes)
std::atomic<uint64_t> g_kid{0};   // the tray's panel, once seen
uint8_t g_kid_dump[0x60];
std::atomic<bool> g_kid_dumped{false};
struct WriteRec { uint32_t which; uint64_t rip; uint64_t frames[5]; uint32_t value; };
constexpr int kWrites = 256;
WriteRec g_writes[kWrites];
std::atomic<uint32_t> g_write_head{0};
uint32_t g_write_told = 0;
struct Src { uint64_t obj, vt, f8, fa0; uint8_t bytes[0x60]; uint32_t was, now; };
uint32_t g_tray_limit = 0;   // tray trace: the list source's limit (+0x210) is raised to this (0 = left alone)
Src g_src[32];
std::atomic<uint32_t> g_src_head{0};
uint32_t g_src_told = 0;

// tray trace: one record per call of a watched function
struct Rec {
    uint32_t which;
    uint64_t ret;      // where it was called from
    uint64_t self;     // rcx: the scroll viewer
    uint32_t edx;
    uint32_t v[8];     // viewer: +16c, +4d0, +4d4, +4e0, +4e4, bytes +4e8..+4eb, +4ec, +4f0
    uint64_t kid;      // first child (if the children pointer could be read)
    uint32_t k[6];     // the child: +16c, +1e0, +1e4, +1e8, +1ec, +1f0
};
constexpr int kRecs = 4096;
Rec g_recs[kRecs];
std::atomic<uint32_t> g_rec_head{0};
uint32_t g_rec_told = 0;

bool readable(uint64_t p, size_t n) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull && !IsBadReadPtr((void*)p, n); }
uint32_t rd32(uint64_t p) { return readable(p, 4) ? *(uint32_t*)p : 0xDEADDEAD; }
std::atomic<uint32_t> g_dropped{0};
uintptr_t g_base = 0;
WatchLog g_log = nullptr;
PVOID g_veh = nullptr;
std::atomic<bool> g_running{false};
DWORD g_watcher = 0;

uint64_t rel(uint64_t a) { return a >= g_base && a < g_base + 0x10000000ull ? a - g_base : a; }

LONG CALLBACK on_exception(EXCEPTION_POINTERS* e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    const uint64_t dr6 = c->Dr6;
    if (!(dr6 & 0xF)) return EXCEPTION_CONTINUE_SEARCH;   // not ours (a real single step)
    const uint32_t which = (uint32_t)(dr6 & 0xF);
    c->Dr6 = 0;
    if (g_exec && (which & 6) && g_kid.load()) {   // a write to the panel's numbers (DR1, DR2)
        const uint32_t n = g_write_head.fetch_add(1);
        if (n < (uint32_t)kWrites) {
            WriteRec& w = g_writes[n];
            w.which = which;
            w.rip = c->Rip;
            const uint64_t at = (which & 2) ? g_addr[1].load() : g_addr[2].load();
            w.value = rd32(at);
            CONTEXT u = *c;
            for (int f = 0; f < 5; ++f) {
                w.frames[f] = 0;
                DWORD64 image = 0;
                PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(u.Rip, &image, nullptr);
                if (!fn) {
                    if (!readable(u.Rsp, 8)) break;
                    u.Rip = *(DWORD64*)u.Rsp;
                    u.Rsp += 8;
                } else {
                    PVOID hd = nullptr;
                    DWORD64 est = 0;
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, u.Rip, fn, &u, &hd, &est, nullptr);
                }
                if (!u.Rip) break;
                w.frames[f] = u.Rip;
            }
        }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (g_exec && (which & 8) && g_kid.load()) {   // DR3: where the panel's limit comes from (exe+22E4353: call [rdi]+0xA0)
        c->EFlags |= 0x10000;
        const uint32_t n = g_src_head.fetch_add(1);
        if (n < 32) {
            Src& r = g_src[n];
            r.obj = c->Rdi;
            r.vt = readable(c->Rdi, 8) ? *(uint64_t*)c->Rdi : 0;
            r.f8 = readable(r.vt + 8, 8) ? *(uint64_t*)(r.vt + 8) : 0;
            r.fa0 = readable(r.vt + 0xa0, 8) ? *(uint64_t*)(r.vt + 0xa0) : 0;
            if (readable(c->Rdi, sizeof r.bytes)) memcpy(r.bytes, (void*)c->Rdi, sizeof r.bytes);
        }
        // the test: raise the source's limit (read right after this, by the call this breakpoint sits on)
        uint32_t was = rd32(c->Rdi + 0x210), now = was;
        if (g_tray_limit && was != 0xDEADDEAD && was < g_tray_limit) {
            *(volatile uint32_t*)(c->Rdi + 0x210) = g_tray_limit;
            now = g_tray_limit;
        }
        if (n < 32) { g_src[n].was = was; g_src[n].now = now; }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (g_exec) {
        c->EFlags |= 0x10000;   // RF: run the instruction this time without stopping again
        const uint32_t n = g_rec_head.fetch_add(1);
        if (n < (uint32_t)kRecs) {
            Rec& r = g_recs[n];
            r.which = which;
            r.ret = readable(c->Rsp, 8) ? *(uint64_t*)c->Rsp : 0;
            r.self = c->Rcx;
            r.edx = (uint32_t)c->Rdx;
            const uint64_t v = c->Rcx;
            static const uint32_t offs[8] = {0x16c, 0x4d0, 0x4d4, 0x4e0, 0x4e4, 0x4e8, 0x4ec, 0x4f0};
            for (int i = 0; i < 8; ++i) r.v[i] = rd32(v + offs[i]);
            r.kid = 0;
            const uint64_t arr = readable(v + 0x170, 8) ? *(uint64_t*)(v + 0x170) : 0;
            if (readable(arr, 8)) r.kid = *(uint64_t*)arr;
            static const uint32_t koffs[6] = {0x16c, 0x1e0, 0x1e4, 0x1e8, 0x1ec, 0x1f0};
            for (int i = 0; i < 6; ++i) r.k[i] = r.kid ? rd32(r.kid + koffs[i]) : 0;
            if (r.kid && r.k[2] != 0xDEADDEAD && !g_kid.load()) {
                if (readable(r.kid + 0x1c0, sizeof g_kid_dump)) memcpy(g_kid_dump, (void*)(r.kid + 0x1c0), sizeof g_kid_dump);
                g_kid.store(r.kid);   // the watcher moves DR1/DR2 onto its numbers
            }
        }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const uint64_t rip = c->Rip;
    for (Spot& s : g_spots) {
        uint64_t cur = s.rip.load(std::memory_order_acquire);
        if (cur == rip) { s.hits.fetch_add(1, std::memory_order_relaxed); return EXCEPTION_CONTINUE_EXECUTION; }
        if (cur == 0) {
            uint64_t expected = 0;
            if (s.rip.compare_exchange_strong(expected, rip)) {
                // the calls that led here
                CONTEXT u = *c;
                for (int f = 0; f < kFrames; ++f) {
                    DWORD64 image = 0;
                    PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(u.Rip, &image, nullptr);
                    if (!fn) {   // a leaf function: its return address is on top of the stack
                        if (!u.Rsp || IsBadReadPtr((void*)u.Rsp, 8)) break;
                        u.Rip = *(DWORD64*)u.Rsp;
                        u.Rsp += 8;
                    } else {
                        PVOID handler_data = nullptr;
                        DWORD64 establisher = 0;
                        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, u.Rip, fn, &u, &handler_data, &establisher, nullptr);
                    }
                    if (!u.Rip) break;
                    s.frames[f] = u.Rip;
                }
                s.which = which;
                s.hits.store(1, std::memory_order_relaxed);
                s.ready.store(true, std::memory_order_release);
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            if (expected == rip) { s.hits.fetch_add(1, std::memory_order_relaxed); return EXCEPTION_CONTINUE_EXECUTION; }
        }
    }
    g_dropped.fetch_add(1, std::memory_order_relaxed);
    return EXCEPTION_CONTINUE_EXECUTION;
}

// Puts the breakpoints on every thread of the game but this one (threads that come later get them
// on the next round).
void arm_all()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te{sizeof te};
    const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    uint64_t dr7 = 0;
    // lengths: 0 = 1 byte, 1 = 2, 3 = 4, 2 = 8; type 3 = read or write
    static const uint32_t len_bits[4] = {2, 2, 2, 1};
    for (int i = 0; i < 4; ++i)
        if (g_addr[i].load()) {
            if (!g_exec) dr7 |= (1ull << (i * 2)) | (3ull << (16 + i * 4)) | (uint64_t(len_bits[i]) << (18 + i * 4));
            else if (g_kind[i] == 0) dr7 |= 1ull << (i * 2);
            else dr7 |= (1ull << (i * 2)) | (1ull << (16 + i * 4)) | (3ull << (18 + i * 4));   // write, 4 bytes
        }
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
        HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) != (DWORD)-1) {
            CONTEXT c{};
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(t, &c)) {
                c.Dr0 = g_addr[0]; c.Dr1 = g_addr[1]; c.Dr2 = g_addr[2]; c.Dr3 = g_addr[3];
                c.Dr7 = dr7;
                SetThreadContext(t, &c);
            }
            ResumeThread(t);
        }
        CloseHandle(t);
    }
    CloseHandle(snap);
}

void report_trace()
{
    static const char* names[4] = {"reset (2A40F60)", "focus to middle (2A419A0)", "shift (2A41AA0)", "clear (2A40A80)"};
    const uint32_t head = std::min<uint32_t>(g_rec_head.load(), kRecs);
    for (; g_rec_told < head; ++g_rec_told) {
        const Rec& r = g_recs[g_rec_told];
        int bit = 0;
        while (bit < 4 && !(r.which & (1u << bit))) ++bit;
        g_log("tray: %s from exe+%llX viewer %llX edx %d | children %u map %u/%u state %d max %d flags %08X %d %d | first child %llX: "
              "children %u total %d %d %d visible %d focus %d",
              bit < 4 ? names[bit] : "?", (unsigned long long)rel(r.ret), (unsigned long long)r.self, (int)r.edx, r.v[0], r.v[1], r.v[2],
              (int)r.v[3], (int)r.v[4], r.v[5], (int)r.v[6], (int)r.v[7], (unsigned long long)r.kid, r.k[0], (int)r.k[1], (int)r.k[2],
              (int)r.k[3], (int)r.k[4], (int)r.k[5]);
    }
    if (g_rec_head.load() > (uint32_t)kRecs && g_rec_told == (uint32_t)kRecs) {
        g_log("tray: record list full, no more lines");
        ++g_rec_told;
    }
}

void report_writes()
{
    const uint32_t head = std::min<uint32_t>(g_write_head.load(), kWrites);
    for (; g_write_told < head; ++g_write_told) {
        const WriteRec& w = g_writes[g_write_told];
        char calls[200];
        int k = 0;
        calls[0] = 0;
        for (int f = 0; f < 5 && w.frames[f]; ++f) k += snprintf(calls + k, sizeof calls - k, " <- %llX", (unsigned long long)rel(w.frames[f]));
        g_log("tray: panel %s written = %d by code before exe+%llX%s", (w.which & 2) ? "+1E4" : "+1E0", (int)w.value,
              (unsigned long long)rel(w.rip), calls);
    }
}

void report_src()
{
    const uint32_t head = std::min<uint32_t>(g_src_head.load(), 32);
    for (; g_src_told < head; ++g_src_told) {
        const Src& r = g_src[g_src_told];
        char hex[0x60 * 3 + 1];
        for (int i = 0; i < 0x60; ++i) snprintf(hex + i * 3, 4, "%02x ", r.bytes[i]);
        g_log("tray: list source %llX limit +210: %u -> %u | vtable exe+%llX count() exe+%llX limit() exe+%llX | %s", (unsigned long long)r.obj,
              r.was, r.now, (unsigned long long)rel(r.vt), (unsigned long long)rel(r.f8), (unsigned long long)rel(r.fa0), hex);
    }
}

void report()
{
    if (g_exec) { report_trace(); report_writes(); report_src(); return; }
    static const char* names[4] = {"entry 0's logo", "our first entry's logo", "the 33rd entry's logo", "the entry count"};
    for (Spot& s : g_spots) {
        if (!s.ready.load(std::memory_order_acquire) || s.told) continue;
        s.told = true;
        const uint64_t rip = s.rip.load();
        int bit = 0;
        while (bit < 4 && !(s.which & (1u << bit))) ++bit;
        char calls[256];
        int k = 0;
        calls[0] = 0;
        for (int f = 0; f < kFrames && s.frames[f]; ++f)
            k += snprintf(calls + k, sizeof calls - k, " <- %llX", (unsigned long long)rel(s.frames[f]));
        g_log("logo watch: %s touched by code at exe+%llX%s", bit < 4 ? names[bit] : "?", (unsigned long long)rel(rip), calls);
    }
}

DWORD WINAPI watcher(LPVOID)
{
    g_watcher = GetCurrentThreadId();
    DWORD last_count_report = GetTickCount();
    bool moved = false;
    while (g_running.load()) {
        if (g_exec && !moved && g_kid.load()) {
            moved = true;
            const uint64_t kid = g_kid.load();
            char hex[0x60 * 3 + 1];
            for (int i = 0; i < 0x60; ++i) snprintf(hex + i * 3, 4, "%02x ", g_kid_dump[i]);
            g_log("tray: panel %llX, bytes +1C0..+21F: %s", (unsigned long long)kid, hex);
            g_kind[1] = 1;
            g_kind[2] = 1;
            g_addr[1] = kid + 0x1e4;   // the panel's 30
            g_addr[2] = kid + 0x1e0;   // its item count
            g_addr[3] = g_base + 0x22E4353;   // the call that gives the panel its limit
            g_log("tray: now watching writes to the panel's +1E4 and +1E0 (DR1, DR2) and the call that gives the limit (DR3)");
        }
        arm_all();
        for (int i = 0; i < 20 && g_running.load(); ++i) {
            report();
            Sleep(100);
        }
        if (GetTickCount() - last_count_report > 30000) {
            last_count_report = GetTickCount();
            char line[1024];
            int k = 0;
            for (Spot& s : g_spots)
                if (s.ready.load() && k < 900)
                    k += snprintf(line + k, sizeof line - k, " %llX:%u", (unsigned long long)rel(s.rip.load()), s.hits.load());
            if (k) g_log("logo watch: hits so far:%s%s", line, g_dropped.load() ? " (some places not kept: the list is full)" : "");
        }
    }
    return 0;
}

} // namespace

void tray_trace(uintptr_t game_base, WatchLog log, uint32_t limit)
{
    if (!log || g_running.load()) return;
    g_tray_limit = limit;
    g_base = game_base;
    g_log = log;
    g_exec = true;
    g_addr[0] = game_base + 0x2A40F60;
    g_addr[1] = game_base + 0x2A419A0;
    g_addr[2] = game_base + 0x2A41AA0;
    g_addr[3] = game_base + 0x2A40A80;
    log("tray trace: watching 4 functions of the radio wheel's logo tray%s", limit ? " (and raising the tray's limit)" : "");
    if (limit) log("tray trace: the logo tray's limit will be raised to %u", limit);
    if (!g_veh) g_veh = AddVectoredExceptionHandler(1, on_exception);
    g_running = true;
    CloseHandle(CreateThread(nullptr, 0, watcher, nullptr, 0, nullptr));
}

void logo_watch(uintptr_t game_base, uint64_t manager, uint64_t table, uint32_t count, WatchLog log)
{
    if (g_exec) return;
    if (!log || !table || count < 25) return;
    g_base = game_base;
    g_log = log;
    // entry 0's logo (a game station), our first entry's logo (entry 24), the 33rd entry's logo if
    // there is one, and the count (a 16-bit number at manager + 0x10)
    g_addr[0] = table + 8;
    g_addr[1] = table + 24 * 24 + 8;
    g_addr[2] = count > 32 ? table + 32 * 24 + 8 : 0;
    g_addr[3] = manager + 0x10;
    log("logo watch: watching the info table at %llX (%u entries): entry 0, entry 24%s and the count", (unsigned long long)table, count,
        count > 32 ? ", entry 32" : "");
    if (!g_veh) g_veh = AddVectoredExceptionHandler(1, on_exception);
    if (!g_running.exchange(true)) CloseHandle(CreateThread(nullptr, 0, watcher, nullptr, 0, nullptr));
}

} // namespace fm
