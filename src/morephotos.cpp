// More Photos 0.3 (test build): each character can keep 64 photos instead of 32.
//
// GTA VI 1.0.2.1 keeps every saved photo in one list of 128 entries (both characters), and refuses a new photo when
// the current character already has 32. That limit is two instructions in the game's code:
//   site 1, at 0x1428C0AE6 in game_scarlett_master.exe: count this character's photos, then
//           cmp eax,1Fh / ja <no slot>: "more than 31: no new photo";
//   site 2, at 0x1428BD983, in the function that looks for a free photo slot: after "is the list full (80h)",
//           count this character's photos, then cmp r9d,20h / jne <go on>: "exactly 32: no new photo".
//   site 3, at 0x143C0BA05: the game function _0x199A58B6202B1C44, the maximum the scripts compare the count with
//           (gamemodes and others: "count >= maximum: storage full, the next photo overwrites the last"), returns a
//           fixed 32: mov qword ptr [rax],20h. The gallery's storage bar shows it too.
//   site 4, at 0x1428C0D66, in the function that builds the current character's photo list for the gallery and the
//           camera (0x1428C0D30, reached from native _0xFBD63755D7BFF6D3; the shared script loads that list): the
//           list is made with room for exactly 32 (mov edx,20h before the array allocation at 0x140AEB590).
// 0.1 changed sites 1 and 2 only: the game then saved past 32, but the scripts still said "full". 0.2 added site 3:
// the gallery's bar said 64, but the gallery still listed only 32 and the camera showed 32/32 (site 4).
// This plugin finds all three by their bytes in the loaded game, and changes 1Fh to 3Fh and 20h to 40h in memory (the
// files on disk stay as they are). 64 each keeps both characters inside the list's 128 entries, and the list-full
// check still guards the total. A plugin reload (Insert) puts the original bytes back; so does removing the .asi
// and restarting.
//
// MorePhotos.log, next to this .asi, says what was found and changed.
#include "natives.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {

char g_logPath[MAX_PATH] = {};
HMODULE g_module = nullptr;

void logf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (g_logPath[0]) {
        FILE* f = nullptr;
        if (fopen_s(&f, g_logPath, "a") == 0 && f) {
            SYSTEMTIME t;
            GetLocalTime(&t);
            fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                    line);
            fclose(f);
        }
    }
    char tagged[540];
    snprintf(tagged, sizeof tagged, "[MorePhotos] %s", line);
    logLine(tagged);
}

constexpr int kLimit = 64;  // photos per character; 2 x 64 = the list's 128 entries

// A byte pattern: -1 is any byte. `at` is the offset of the byte to change, `was` its byte in the game.
struct Site {
    const char* name;
    int pattern[64];
    int length;
    int at;
    uint8_t was, now;
    uint8_t* where;  // set when patched
};

Site g_sites[] = {
    {"site 1 (cmp eax,1Fh after counting this character's photos)",
     {0x31, 0xC9, 0x31, 0xF6, 0xE8, -1, -1, -1, -1, 0x89, 0xC1, 0xE8, -1, -1, -1, -1, 0x83, 0xF8, 0x1F, 0x77, -1},
     21, 18, 0x1F, (uint8_t)(kLimit - 1), nullptr},
    {"site 2 (cmp r9d,20h in the free-slot search)",
     {0x3D, 0x80, 0x00, 0x00, 0x00, 0x74, -1,   0x31, 0xD2, 0x4C, 0x8D, 0x05, -1,   -1,   -1,   -1,
      0x45, 0x31, 0xC9, 0x45, 0x31, 0xD2, 0x41, 0x39, 0x4C, 0xD0, 0x04, 0x41, 0x0F, 0x94, 0xC2, 0x48,
      0xFF, 0xC2, 0x45, 0x01, 0xD1, 0x48, 0x39, 0xD0, 0x75, -1,   0x41, 0x83, 0xF9, 0x20, 0x75, -1},
     48, 45, 0x20, (uint8_t)kLimit, nullptr},
    {"site 3 (the maximum the scripts and the gallery compare with: mov qword ptr [rax],20h)",
     {0x48, 0x8B, 0x46, 0x08, 0x48, 0x89, 0xF9, 0x48, 0xC7, 0x00, 0x20, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x28, 0x5F,
      0x5E, 0xE9},
     21, 10, 0x20, (uint8_t)kLimit, nullptr},
    {"site 4 (the gallery's photo list, made with room for 32: mov edx,20h)",
     {0xB1, 0x01, 0xE8, -1, -1, -1, -1, 0x4C, 0x8D, 0x05, -1, -1, -1, -1, 0x31, 0xC9, 0xBA, 0x20, 0x00, 0x00, 0x00, 0x89,
      0xC6, 0xE8, -1, -1, -1, -1, 0x48, 0x8D, 0x54, 0x24, 0x28, 0x89, 0xF1, 0x48, 0x89, 0x02, 0xE8},
     39, 17, 0x20, (uint8_t)kLimit, nullptr},
};
constexpr int kSites = sizeof g_sites / sizeof g_sites[0];

bool textSection(uint8_t* base, uint8_t** start, size_t* size) {
    __try {
        auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            if (memcmp(s->Name, ".text", 6) == 0) {
                *start = base + s->VirtualAddress;
                *size = s->Misc.VirtualSize;
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

// Every match of the site's pattern in [start, start+size): how many, and the first.
int findSite(const Site& site, uint8_t* start, size_t size, uint8_t** first) {
    int count = 0;
    const int first0 = site.pattern[0];
    for (size_t i = 0; i + site.length <= size; ++i) {
        if (start[i] != first0) continue;
        bool ok = true;
        for (int k = 1; k < site.length && ok; ++k)
            ok = site.pattern[k] < 0 || start[i + k] == (uint8_t)site.pattern[k];
        if (ok) {
            if (!count) *first = start + i;
            ++count;
        }
    }
    return count;
}

bool writeByte(uint8_t* at, uint8_t value) {
    DWORD old = 0;
    if (!VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) return false;
    *at = value;
    DWORD dummy = 0;
    VirtualProtect(at, 1, old, &dummy);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
    return true;
}

void restore() {
    for (Site& s : g_sites) {
        if (s.where && *s.where == s.now && writeByte(s.where, s.was)) {
            logf("%s: put back to %02Xh", s.name, s.was);
            s.where = nullptr;
        }
    }
}

void scriptMain() {
    logf("0.3 loaded (ViceHook %06X, game %u)", getHookVersion(), getGameVersion());
    auto base = static_cast<uint8_t*>(getGameBase());
    uint8_t* text = nullptr;
    size_t size = 0;
    if (!base || !textSection(base, &text, &size)) {
        logf("couldn't read the game image's sections (base %p): nothing changed", base);
        showNotification("More Photos: couldn't find the game's code, nothing changed");
        for (;;) WAIT(1000);
    }
    logf("game image at %p, code %p + %zX", base, text, size);

    // Find them all first; change nothing unless each is there exactly once, as in 1.0.2.1.
    uint8_t* at[kSites] = {};
    bool ok = true;
    for (int i = 0; i < kSites; ++i) {
        uint8_t* first = nullptr;
        int n = findSite(g_sites[i], text, size, &first);
        uint8_t now = first ? first[g_sites[i].at] : 0;
        logf("%s: %d match(es)%s", g_sites[i].name, n, n == 1 ? "" : " (expected 1)");
        if (n != 1 || now != g_sites[i].was) {
            if (n == 1) logf("  its byte is %02Xh, expected %02Xh", now, g_sites[i].was);
            ok = false;
        } else {
            at[i] = first + g_sites[i].at;
            logf("  at game+%llX", (unsigned long long)(at[i] - base));
        }
    }
    if (!ok) {
        logf("not the code this plugin knows (another game build?): nothing changed");
        showNotification("More Photos: this game build isn't the one it knows, nothing changed");
        for (;;) WAIT(1000);
    }
    for (int i = 0; i < kSites; ++i) {
        if (writeByte(at[i], g_sites[i].now)) {
            g_sites[i].where = at[i];
            logf("%s: %02Xh -> %02Xh", g_sites[i].name, g_sites[i].was, g_sites[i].now);
        } else {
            logf("%s: couldn't write (error %lu)", g_sites[i].name, GetLastError());
        }
    }
    bool all = true;
    for (const Site& s : g_sites) all = all && s.where;
    if (all) {
        logf("photo limit is now %d per character", kLimit);
        showNotification("More Photos: up to 64 photos per character");
    } else {
        restore();
        showNotification("More Photos: couldn't change the limit, nothing changed");
    }
    for (;;) WAIT(1000);
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        char path[MAX_PATH];
        DWORD n = GetModuleFileNameA(module, path, MAX_PATH);
        if (n && n < MAX_PATH) {
            if (char* slash = strrchr(path, '\\')) {
                *(slash + 1) = 0;
                snprintf(g_logPath, sizeof g_logPath, "%sMorePhotos.log", path);
            }
        }
        unloadHandlerRegister(module, restore);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
