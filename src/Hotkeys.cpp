#include "Oculory.h"

#include <bitset>

#include <psapi.h>   // K32EnumProcessModules (kernel32)

// 2.6.3 (typeOnly): other mods' hotkeys while you type in the box. Typing.cpp takes the keyboard out of the game's own input
// events, and whoever listens to those hears nothing; but a hotkey can be looked for in two more places, where an "x" in a
// word was still a press of X:
//  - Windows is asked whether a key is down (GetAsyncKeyState, GetKeyState, GetKeyboardState), many times a second. While you
//    type, the plugins that import these get an answer of Oculory's: no key of the keyboard is down. What is changed is each
//    one's own import (an address in its table), from the first letter to the last, and put back after.
//  - The window's messages (WM_KEYDOWN and WM_HOTKEY), which overlays read. They are taken out as the game's thread fetches
//    them, before any window procedure or overlay sees one; the characters they stand for still come (WM_CHAR).
// Not reached: a program of its own (a voice chat, a recorder), and a plugin that fetches these functions by name while it runs.
// With the UI framework's own typing mode Magelight does the like by itself.

namespace
{
    std::atomic<bool> g_on{ false };

    bool Keyboard(int a_vk) { return a_vk == VK_CANCEL || a_vk > VK_XBUTTON2; }   // (not a mouse button)
    SHORT WINAPI AsyncKey(int a_vk) { return g_on.load() && Keyboard(a_vk) ? SHORT(0) : ::GetAsyncKeyState(a_vk); }
    SHORT WINAPI KeyState(int a_vk)
    {
        const SHORT s = ::GetKeyState(a_vk);
        return g_on.load() && Keyboard(a_vk) ? SHORT(s & 1) : s;   // (Caps Lock and Num Lock stay as they are)
    }
    BOOL WINAPI AllKeys(PBYTE a_state)
    {
        const BOOL ok = ::GetKeyboardState(a_state);
        if (ok && a_state && g_on.load()) {
            for (int i = 0; i < 256; ++i) if (Keyboard(i)) a_state[i] &= 1;
        }
        return ok;
    }

    struct Slot
    {
        HMODULE module = nullptr;
        void** at = nullptr;      // the address in its import table
        void* ours = nullptr;
        void* before = nullptr;   // while ours is in: what was there
    };
    std::vector<Slot> g_slots;    // game thread
    DWORD g_modules = 0;          // loaded when they were looked for

    std::string FileOf(HMODULE a_m, std::wstring* a_path = nullptr)
    {
        wchar_t buf[1024]{};
        const DWORD n = ::GetModuleFileNameW(a_m, buf, 1023);
        std::wstring path(buf, n);
        if (a_path) *a_path = path;
        std::string out;
        for (std::size_t i = path.find_last_of(L"\\/") + 1; i < path.size(); ++i) out += path[i] < 128 ? static_cast<char>(std::tolower(static_cast<int>(path[i]))) : '?';
        return out;
    }

    // Where a module's import table has the three functions.
    void Imports(HMODULE a_m, std::vector<Slot>& a_out)
    {
        const auto* base = reinterpret_cast<const std::uint8_t*>(a_m);
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return;
        const auto size = nt->OptionalHeader.SizeOfImage;
        const auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dir.VirtualAddress || dir.VirtualAddress >= size) return;
        for (const auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name && d->FirstThunk; ++d) {
            if (d->Name >= size || d->FirstThunk >= size || !d->OriginalFirstThunk || d->OriginalFirstThunk >= size) continue;
            const auto dll = Util::Lower(reinterpret_cast<const char*>(base + d->Name));
            if (dll != "user32.dll" && !dll.starts_with("api-ms-win-") && !dll.starts_with("ext-ms-win-")) continue;
            const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
            auto** table = reinterpret_cast<void**>(const_cast<std::uint8_t*>(base) + d->FirstThunk);
            for (std::size_t i = 0; names[i].u1.AddressOfData; ++i) {
                if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal) || names[i].u1.AddressOfData >= size) continue;
                const std::string_view name(reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData)->Name);
                void* ours = name == "GetAsyncKeyState" ? reinterpret_cast<void*>(&AsyncKey) : name == "GetKeyState" ? reinterpret_cast<void*>(&KeyState) :
                             name == "GetKeyboardState" ? reinterpret_cast<void*>(&AllKeys) : nullptr;
                if (ours) a_out.push_back({ a_m, table + i, ours, nullptr });
            }
        }
    }

    // The plugins and overlays that ask Windows about keys. Not Windows' own, the game, Oculory or the UI frameworks.
    void Look()
    {
        std::vector<HMODULE> mods(1024);
        DWORD bytes = 0;
        if (!::K32EnumProcessModules(::GetCurrentProcess(), mods.data(), static_cast<DWORD>(mods.size() * sizeof(HMODULE)), &bytes)) return;
        const DWORD count = std::min<DWORD>(bytes / sizeof(HMODULE), static_cast<DWORD>(mods.size()));
        if (count == g_modules) return;
        const auto began = std::chrono::steady_clock::now();
        g_modules = count;
        g_slots.clear();
        HMODULE self = nullptr;
        ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&AsyncKey), &self);
        wchar_t win[MAX_PATH]{};
        const std::wstring windows(win, ::GetWindowsDirectoryW(win, MAX_PATH));
        std::string who;
        for (DWORD i = 0; i < count; ++i) {
            HMODULE m = nullptr;   // held while it is read
            if (mods[i] == self || mods[i] == ::GetModuleHandleW(nullptr) || !::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(mods[i]), &m)) continue;
            std::wstring path;
            const auto file = FileOf(m, &path);
            const bool system = !windows.empty() && path.size() > windows.size() && _wcsnicmp(path.c_str(), windows.c_str(), windows.size()) == 0;
            if (m == mods[i] && !system && !file.starts_with("magelight") && !file.starts_with("prismaui")) {
                const auto had = g_slots.size();
                Imports(m, g_slots);
                if (g_slots.size() > had) who += (who.empty() ? "" : ", ") + file;
            }
            ::FreeLibrary(m);
        }
        logger::info("Typing: {} plugin(s) and overlay(s) ask Windows for keys by themselves; they read none while you type ({:.1f} ms to look): {}", std::count(who.begin(), who.end(), ',') + (who.empty() ? 0 : 1),
            std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count(), who.empty() ? "none" : who);
    }

    bool Write(void** a_at, void* a_value)
    {
        DWORD old = 0;
        if (!::VirtualProtect(a_at, sizeof(void*), PAGE_READWRITE, &old)) return false;
        ::InterlockedExchangePointer(a_at, a_value);
        ::VirtualProtect(a_at, sizeof(void*), old, &old);
        return true;
    }
    bool Loaded(const Slot& a_s)   // it can have been unloaded since
    {
        HMODULE m = nullptr;
        return ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(a_s.at), &m) && m == a_s.module;
    }

    HHOOK g_hook = nullptr;
    std::bitset<256> g_eaten;     // the window's thread: pressed while typing: its release is kept back too
    bool Theirs(const MSG& a_m)   // Windows', whatever is typed into: Alt+F4, Alt+Tab, Shift and the like, the Windows key, an input method, the media keys
    {
        const auto vk = static_cast<int>(a_m.wParam);
        if (a_m.message == WM_SYSKEYDOWN && (a_m.lParam & (1 << 29)) && (vk == VK_F4 || vk == VK_TAB || vk == VK_SPACE || vk == VK_RETURN || vk == VK_ESCAPE)) return true;
        return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN || vk == VK_PROCESSKEY || vk == VK_CAPITAL || vk == VK_NUMLOCK || (vk >= 0xA0 && vk <= 0xB7);
    }
    LRESULT CALLBACK Fetched(int a_code, WPARAM a_w, LPARAM a_l)
    {
        if (a_code == HC_ACTION && a_w == PM_REMOVE && a_l) {
            auto& m = *reinterpret_cast<MSG*>(a_l);
            const auto vk = static_cast<std::size_t>(m.wParam & 0xFF);
            bool drop = false;
            if (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) {
                if (g_on.load() && !Theirs(m)) {
                    const MSG key = m;
                    ::TranslateMessage(&key);   // its character still comes: the game types by those
                    g_eaten.set(vk);
                    drop = true;
                } else {
                    g_eaten.reset(vk);
                }
            } else if (m.message == WM_KEYUP || m.message == WM_SYSKEYUP) {
                drop = g_eaten.test(vk);
                g_eaten.reset(vk);
            } else if (m.message == WM_HOTKEY) {
                drop = g_on.load();
            }
            if (drop) m.message = WM_NULL, m.wParam = 0, m.lParam = 0;
        }
        return ::CallNextHookEx(nullptr, a_code, a_w, a_l);
    }
}

namespace Hotkeys
{
    void Off()   // game thread
    {
        if (g_on.load()) return;
        Look();
        for (auto& s : g_slots) {
            s.before = nullptr;
            if (!Loaded(s) || *s.at == s.ours) continue;
            void* was = *s.at;
            if (was && Write(s.at, s.ours)) s.before = was;
        }
        if (!g_hook) {
            auto* main = RE::Main::GetSingleton();
            const auto window = main ? reinterpret_cast<HWND>(main->wnd) : nullptr;
            const DWORD thread = window ? ::GetWindowThreadProcessId(window, nullptr) : 0;
            g_hook = thread ? ::SetWindowsHookExW(WH_GETMESSAGE, &Fetched, nullptr, thread) : nullptr;
            static bool s_told = false;
            if (!std::exchange(s_told, true)) logger::info("Typing: the window's key messages are {}", g_hook ? "kept back while you type" : std::format("not kept back (error {})", ::GetLastError()));
        }
        g_on = true;
    }

    void On()   // game thread
    {
        if (!g_on.exchange(false)) return;
        for (auto& s : g_slots) {
            if (s.before && Loaded(s) && *s.at == s.ours) Write(s.at, s.before);
            s.before = nullptr;
        }
    }
}
