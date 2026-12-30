#include "Oculory.h"

// Typing in the game (2.1.4). The chatbox used to take the keyboard through Magelight's UI mode: that needs a view of
// its own that takes input (the click-through HUD view the box is drawn on can't), so every Enter and every send
// swapped two views (the box blinked), and UI mode opens the Cursor Menu, which puts the game in menu mode, so the HUD
// and HUD mods hid while you typed. Now Oculory takes the keys itself and the HUD view takes the box:
//  - A hook on the game's input dispatch (the call to BSTEventSource<InputEvent*>::SendEvent in
//    BSInputDeviceManager::PollInputDevices) takes the keyboard and the mouse out of each frame's events while typing,
//    before the game, its menus' controls and other mods' input sinks see them, and sends them to the chatbox page's
//    HUD view (window.cbKeys). No menu opens; the game goes on; nothing else of the screen changes.
//  - Characters come from the game's own character events (text entry is switched on while typing, as a game text
//    field does), or, where none come, from the keys through Windows' keyboard layout (ToUnicodeEx).
//  - Keys already down when typing began still let go in the game (a run key held, an attack); keys pressed while
//    typing don't let go in it afterwards (the Enter that sent, the Escape that closed).
//  - The mouse moves a cursor the page draws; its buttons and wheel reach what is under it (drag the box or the type
//    box, the buttons, the emoji panel, the names).
//  - A menu that wants the cursor (a dialogue, a message box) ends it; Escape held for two seconds always ends it.
// Without the hook in place (an unknown game version: the call is checked before it is patched) the box takes the
// keyboard through Magelight's UI mode as before.

namespace
{
    using Dev = RE::INPUT_DEVICE;
    using Type = RE::INPUT_EVENT_TYPE;
    constexpr std::uint32_t kMouse = 0x100;   // mouse button ids are kept as 0x100 + id beside the keyboard's scancodes

    std::atomic<bool> g_active{ false };
    std::atomic<bool> g_cursorLeft{ false };  // 2.6.1: Windows' cursor may still have to be put away
    std::atomic<bool> g_ask{ false };         // 2.1.6: a pop-up has the mouse and its few keys
    std::set<std::uint32_t> g_padEat;         // gamepad buttons pressed on it: their release is kept from the game
    bool g_installed = false;
    std::mutex g_mx;                          // the sets below (the hook runs on the game's main thread, so does Start)
    std::set<std::uint32_t> g_down;           // keys and buttons down as the game last saw them
    std::set<std::uint32_t> g_passUp;         // down when typing began: their release still reaches the game
    std::set<std::uint32_t> g_typed;          // pressed while typing
    std::set<std::uint32_t> g_eatUp;          // pressed while typing, still down when it ended: their release is kept back
    std::map<std::uint32_t, int> g_repeats;   // a held key: repeats sent
    bool g_ctrl = false, g_shift = false, g_alt = false;
    int g_charMode = 0;                       // 0 not known yet, 1 the game's character events, 2 Oculory's translation
    struct Pending
    {
        std::string text;
        int frames = 0;
    };
    std::vector<Pending> g_pending;           // translations held while it's not known whether the game sends characters
    char16_t g_high = 0;                      // a UTF-16 high surrogate waiting for its pair
    float g_escHeld = 0.0f;
    bool g_textInput = false;                 // ControlMap::AllowTextInput(true) is ours to undo

    std::atomic<bool> g_only{ false };        // 2.6.3 (typeOnly): other mods' hotkeys are off while typing
    std::int64_t g_letGoAt = 0;               // when they are on again at the latest, once the keys typed with are up (game thread)
    std::int64_t NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    bool Only()
    {
        const auto v = Config::Get("typeOnly");
        return !v.is_boolean() || v.get<bool>();
    }

    std::string ToUtf8(const wchar_t* a_text, int a_len)
    {
        if (!a_text || a_len <= 0) return {};
        const int n = WideCharToMultiByte(CP_UTF8, 0, a_text, a_len, nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<std::size_t>(std::max(0, n)), '\0');
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, a_text, a_len, out.data(), n, nullptr, nullptr);
        return out;
    }

    bool Printable(std::uint32_t a_code)   // keys that type a character on a keyboard (numpad included)
    {
        return (a_code >= 0x02 && a_code <= 0x0D) || (a_code >= 0x10 && a_code <= 0x1B) || (a_code >= 0x1E && a_code <= 0x29) ||
               (a_code >= 0x2B && a_code <= 0x35) || a_code == 0x37 || a_code == 0x39 || (a_code >= 0x47 && a_code <= 0x53) || a_code == 0xB5;
    }

    // A key's character through the keyboard layout in use (the fallback when the game sends no character events).
    std::string Translate(std::uint32_t a_scan)
    {
        if (a_scan >= 0x47 && a_scan <= 0x53) {   // the numpad: digits with Num Lock on, else nothing
            if (!(GetKeyState(VK_NUMLOCK) & 1)) return a_scan == 0x4A ? "-" : a_scan == 0x4E ? "+" : std::string{};
            static const char* kPad = "789-456+1230.";
            return std::string(1, kPad[a_scan - 0x47]);
        }
        if (a_scan == 0x37) return "*";
        if (a_scan == 0xB5) return "/";
        HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
        const UINT vk = MapVirtualKeyExW(a_scan, MAPVK_VSC_TO_VK_EX, layout);
        if (!vk) return {};
        BYTE state[256]{};
        for (const int k : { VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_MENU, VK_LMENU, VK_RMENU }) {
            if (GetAsyncKeyState(k) & 0x8000) state[k] = 0x80;
        }
        if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
        wchar_t buf[8]{};
        const int n = ToUnicodeEx(vk, a_scan, state, buf, 8, 0x4, layout);   // 0x4: the keyboard's state is left as it was
        if (n <= 0) return {};
        for (int i = 0; i < n; ++i) {
            if (buf[i] < 0x20 || buf[i] == 0x7F) return {};
        }
        return ToUtf8(buf, n);
    }

    std::string ClipboardText()
    {
        std::string out;
        if (!OpenClipboard(nullptr)) return out;
        if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
            if (const auto* p = static_cast<const wchar_t*>(GlobalLock(h))) {
                out = ToUtf8(p, static_cast<int>(std::wcslen(p)));
                GlobalUnlock(h);
            }
        }
        CloseClipboard();
        for (auto& c : out) {
            if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        }
        return Util::Utf8Prefix(out, 2000);
    }

    json Key(const char* a_type, const std::string& a_key)
    {
        return { { "t", a_type }, { "k", a_key }, { "c", g_ctrl }, { "s", g_shift }, { "a", g_alt } };
    }

    // The page's names for the keys it edits with (KeyboardEvent.key).
    const char* NameOf(std::uint32_t a_code)
    {
        switch (a_code) {
        case 0x1C:
        case 0x9C: return "Enter";
        case 0x01: return "Escape";
        case 0x0E: return "Backspace";
        case 0x0F: return "Tab";
        case 0xD3: return "Delete";
        case 0xCB: return "ArrowLeft";
        case 0xCD: return "ArrowRight";
        case 0xC8: return "ArrowUp";
        case 0xD0: return "ArrowDown";
        case 0xC7: return "Home";
        case 0xCF: return "End";
        case 0xC9: return "PageUp";
        case 0xD1: return "PageDown";
        default: return nullptr;
        }
    }
    bool Repeats(std::uint32_t a_code)
    {
        return a_code == 0x0E || a_code == 0xD3 || a_code == 0xCB || a_code == 0xCD || a_code == 0xC8 || a_code == 0xD0;
    }

    void Close(const char* a_why)
    {
        logger::info("Typing: ends ({})", a_why);
        Util::Task("Typing: close", []() { UIState::Close(); });
    }

    // One key or button while typing (g_mx held).
    void Handle(const RE::ButtonEvent* a_b, Dev a_dev, std::uint32_t a_id, std::vector<json>& a_out)
    {
        const bool down = a_b->IsDown(), up = a_b->IsUp(), held = a_b->IsHeld();
        if (a_dev == Dev::kMouse) {
            const auto id = a_id - kMouse;
            if (id == 8 || id == 9) {   // the wheel
                if (down || held) a_out.push_back({ { "t", "wh" }, { "d", id == 8 ? -1 : 1 } });
            } else if (id <= 2) {
                if (!down && !up) return;
                // 2.6.1: with Shift, Ctrl and Alt as they are (Shift+click on a name), and where it was if that is known
                json click{ { "t", down ? "md" : "mu" }, { "b", id }, { "c", g_ctrl }, { "s", g_shift }, { "a", g_alt } };
                if (double x = 0, y = 0; g_active.load() && Pointer::PressAt(static_cast<int>(id), down, x, y)) click["x"] = x, click["y"] = y;
                a_out.push_back(std::move(click));
            }
            return;
        }
        const auto code = a_id;
        const bool pressed = a_b->IsPressed();
        if (code == 0x2A || code == 0x36) { g_shift = pressed; return; }
        if (code == 0x38 || code == 0xB8) { g_alt = pressed; return; }
        if (code == 0x1D || code == 0x9D) {
            g_ctrl = pressed;
            if (down) a_out.push_back(Key("key", "Control"));
            else if (up) a_out.push_back(Key("up", "Control"));
            return;
        }
        if (code == 0x01) {   // Escape: the page closes; held two seconds, Oculory closes whatever the page does
            g_escHeld = pressed ? a_b->HeldDuration() : 0.0f;
            if (g_escHeld > 2.0f) {
                g_escHeld = 0.0f;
                Close("Escape held");
                return;
            }
        }
        // Oculory's own key (the browser), when it types no character: the box gives way to the browser
        if (down) {
            const auto ob = Config::Get("obKey");
            const auto obKey = ob.is_number_integer() ? static_cast<std::uint32_t>(std::max(0, ob.get<int>())) : 0u;
            if (obKey && code == obKey && !Printable(code) && obKey != static_cast<std::uint32_t>(Config::OpenKey())) {
                Util::Task("Typing: to the browser", []() {
                    UIState::Close();
                    Browser::Toggle();
                });
                return;
            }
        }
        int times = down ? 1 : 0;
        if (held && (Repeats(code) || (Printable(code) && g_charMode == 2))) {   // a held key repeats, as Windows does
            const float t = a_b->HeldDuration();
            const int want = t < 0.45f ? 0 : 1 + static_cast<int>((t - 0.45f) / 0.033f);
            auto& sent = g_repeats[code];
            times = std::clamp(want - sent, 0, 4);
            sent += times;
        }
        if (up) g_repeats.erase(code);
        if (!times) return;
        if (const char* name = NameOf(code)) {
            for (int i = 0; i < times; ++i) a_out.push_back(Key("key", name));
            return;
        }
        if (g_ctrl && !g_alt) {   // Ctrl with a letter: the page's shortcuts; Ctrl+V pastes Windows' clipboard
            if (code == 0x2F) {
                if (const auto text = ClipboardText(); !text.empty()) a_out.push_back({ { "t", "paste" }, { "c", text } });
                else if (down && !g_repeats.contains(code)) Share::Paste(false);   // 2.6.6: a picture
                return;
            }
            static const std::map<std::uint32_t, const char*> kLetters = { { 0x1E, "a" }, { 0x2E, "c" }, { 0x2D, "x" }, { 0x2C, "z" }, { 0x15, "y" },
                { 0x30, "b" }, { 0x17, "i" }, { 0x16, "u" } };   // 2.6.6: marks
            if (const auto it = kLetters.find(code); it != kLetters.end() && down) a_out.push_back(Key("key", it->second));
            return;
        }
        if (!Printable(code) || g_charMode == 1) return;   // the game's character event brings it
        const auto text = Translate(code);
        if (text.empty()) return;
        for (int i = 0; i < times; ++i) {
            if (g_charMode == 2) a_out.push_back({ { "t", "ch" }, { "c", text } });
            else g_pending.push_back({ text, 3 });   // not known yet: if no character event comes within 3 frames, this goes
        }
    }

    void Char(std::uint32_t a_code, std::vector<json>& a_out)
    {
        if (g_charMode != 1) {
            if (g_charMode == 0) logger::info("Typing: the game sends characters; they are typed as it sends them");
            g_charMode = 1;
            g_pending.clear();
        }
        const auto c = static_cast<char16_t>(a_code & 0xFFFF);
        if (c >= 0xD800 && c <= 0xDBFF) {
            g_high = c;
            return;
        }
        wchar_t buf[2];
        int n = 0;
        if (c >= 0xDC00 && c <= 0xDFFF) {
            if (!g_high) return;
            buf[0] = static_cast<wchar_t>(g_high), buf[1] = static_cast<wchar_t>(c), n = 2;
        } else {
            buf[0] = static_cast<wchar_t>(c), n = 1;
        }
        g_high = 0;
        if (n == 1 && (c < 0x20 || c == 0x7F)) return;   // Enter, Backspace, Ctrl+letters: keys, not characters
        if (g_ctrl && !g_alt) return;                    // Ctrl+letter (AltGr is Ctrl+Alt and types)
        a_out.push_back({ { "t", "ch" }, { "c", ToUtf8(buf, n) } });
    }

    // 2.1.6: a pop-up's keys by where they are on the keyboard: Left and A, Right and D, Enter and E, Escape. nullptr: the game's.
    const char* AskKey(std::uint32_t a_code)
    {
        switch (a_code) {
        case 0xCB:
        case 0x1E: return "ArrowLeft";
        case 0xCD:
        case 0x20: return "ArrowRight";
        case 0x1C:
        case 0x9C:
        case 0x12: return "Enter";
        case 0x01: return "Escape";
        default: return nullptr;
        }
    }
    const char* AskPad(std::uint32_t a_code)
    {
        using K = RE::BSWin32GamepadDevice::Key;
        switch (static_cast<K>(a_code)) {
        case K::kLeft: return "ArrowLeft";
        case K::kRight: return "ArrowRight";
        case K::kA: return "Enter";
        case K::kB: return "Escape";
        default: return nullptr;
        }
    }

    // Each frame's events: while typing the keyboard and the mouse come out and go to the page. Always: which keys
    // are down, so their release is right when typing begins or ends.
    RE::InputEvent* Filter(RE::InputEvent* a_head)
    {
        const bool active = g_active.load();
        const bool ask = !active && g_ask.load();
        std::vector<json> out;
        int dx = 0, dy = 0;
        RE::InputEvent *keepHead = nullptr, *keepTail = nullptr;
        {
            std::scoped_lock lock(g_mx);
            for (auto* e = a_head; e;) {
                auto* next = e->next;
                bool pass = true;
                const auto type = e->GetEventType();
                const auto dev = e->GetDevice();
                if (type == Type::kButton && (dev == Dev::kKeyboard || dev == Dev::kMouse)) {
                    const auto* b = e->AsButtonEvent();
                    const auto id = b->GetIDCode() + (dev == Dev::kMouse ? kMouse : 0u);
                    if (active) {
                        if (b->IsUp() && g_passUp.erase(id)) {
                            pass = true;
                        } else {
                            pass = false;
                            if (b->IsDown()) g_typed.insert(id);
                            Handle(b, dev, id, out);
                        }
                    } else if (const char* key = ask && dev == Dev::kKeyboard ? AskKey(id) : nullptr; key || (ask && dev == Dev::kMouse)) {
                        if (!(b->IsUp() && g_passUp.erase(id)) && !g_passUp.contains(id)) {   // held from before: still the game's
                            pass = false;
                            if (b->IsDown()) g_typed.insert(id);
                            if (!key) Handle(b, dev, id, out);
                            else if (b->IsDown()) out.push_back(Key("key", key));
                        }
                    } else if (b->IsUp() && g_eatUp.erase(id)) {
                        pass = false;
                    }
                    if (b->IsPressed()) g_down.insert(id);
                    else g_down.erase(id);
                } else if (type == Type::kButton && dev == Dev::kGamepad) {
                    const auto* b = e->AsButtonEvent();
                    if (b->IsUp() && g_padEat.erase(b->GetIDCode())) {
                        pass = false;
                    } else if (g_padEat.contains(b->GetIDCode())) {
                        pass = false;
                    } else if (const char* key = ask && b->IsDown() ? AskPad(b->GetIDCode()) : nullptr) {
                        pass = false;
                        g_padEat.insert(b->GetIDCode());
                        out.push_back(Key("key", key));
                    }
                } else if (type == Type::kChar) {
                    if (active) {
                        pass = false;
                        Char(static_cast<const RE::CharEvent*>(e)->keyCode, out);
                    }
                } else if (type == Type::kMouseMove) {
                    if (active || ask) {
                        pass = false;
                        const auto* m = static_cast<const RE::MouseMoveEvent*>(e);
                        dx += m->mouseInputX, dy += m->mouseInputY;
                    }
                }
                if (pass) {
                    if (!keepHead) keepHead = e;
                    else keepTail->next = e;
                    keepTail = e;
                }
                e = next;
            }
            if (keepTail) keepTail->next = nullptr;
            if (active && !g_pending.empty()) {   // no character event came: Oculory's own translation from now on
                for (auto& p : g_pending) {
                    if (--p.frames > 0) continue;
                    if (g_charMode == 0) {
                        g_charMode = 2;
                        logger::info("Typing: the game sends no characters; keys are read through the keyboard layout");
                    }
                }
                if (g_charMode == 2) {
                    for (const auto& p : g_pending) out.push_back({ { "t", "ch" }, { "c", p.text } });
                    g_pending.clear();
                }
            }
        }
        // 2.6.1: the move goes before the frame's clicks: they were taken where the cursor had been a frame earlier, and a click
        // on a name at the end of a quick move missed it. With Windows' cursor its place is sent, not the way there.
        double px = 0.0, py = 0.0;
        static double s_px = -1.0, s_py = -1.0;
        static int s_how = 0;
        const int frame = Pointer::Frame(dx, dy, px, py), how = ask ? 0 : frame;   // (called always: it puts Windows' cursor away too)
        if (active && how) {
            if (px != s_px || py != s_py || how != s_how) out.insert(out.begin(), json{ { "t", "pos" }, { "x", px }, { "y", py }, { "hw", how == 2 } });
            s_px = px, s_py = py;
        } else if ((active || ask) && (dx || dy)) {
            out.insert(out.begin(), json{ { "t", "move" }, { "dx", dx }, { "dy", dy } });
            s_px = -1.0;
        }
        s_how = active ? how : 0;
        if ((active || ask) && !out.empty()) {
            if (auto* host = Hosts::Get()) host->CallRole("feed", "cbKeys", Util::Dump(json(out)));
        }
        return keepHead;
    }

    // 2.6.3: typing is over: the others' hotkeys work again as soon as the keys typed with are up (the Enter that sent would
    // be one of theirs otherwise).
    void LetGo()
    {
        if (!g_letGoAt || g_active.load()) return;
        if (NowMs() < g_letGoAt) {
            std::scoped_lock lock(g_mx);
            if (!g_eatUp.empty()) return;
        }
        g_letGoAt = 0;
        Hotkeys::On();
    }

    bool g_filtered = false;   // this frame's events have been through Filter already (Front)
    struct Dispatch
    {
        static void thunk(RE::BSTEventSource<RE::InputEvent*>* a_source, RE::InputEvent* const* a_events)
        {
            if (g_filtered) return func(a_source, a_events);
            LetGo();
            if (!a_events || (!*a_events && !g_active.load())) {
                if (double x = 0, y = 0; g_cursorLeft.load() && !Pointer::Frame(0, 0, x, y)) g_cursorLeft = false;   // Windows' cursor goes when the typing ended
                func(a_source, a_events);
                return;
            }
            RE::InputEvent* head = *a_events;
            if (g_ask.load() && !UIState::AskOk()) UIState::AskPump();   // a menu, a fight, a talk: the input goes back at once
            Util::Safely("Typing: the input hook", [&] { head = Filter(*a_events); });
            func(a_source, &head);   // an empty list is a pointer to nothing, as the game sends when nothing happened
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // 2.6.3: whoever wrapped the same call after Oculory is called before it and saw every key first. The first time you type,
    // when all have loaded, Oculory wraps it once more on the outside: while others' hotkeys are off the events go through
    // Filter there, and the inner one lets them by.
    struct Front
    {
        static void thunk(RE::BSTEventSource<RE::InputEvent*>* a_source, RE::InputEvent* const* a_events)
        {
            if (!g_active.load() || !g_only.load() || !a_events) return func(a_source, a_events);
            RE::InputEvent* head = *a_events;
            Util::Safely("Typing: the input hook", [&] { head = Filter(*a_events); });
            g_filtered = true;
            func(a_source, &head);
            g_filtered = false;
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
    std::uintptr_t g_site = 0, g_target = 0;   // the call, and where it went when Oculory last set it
    std::uintptr_t TargetOf(std::uintptr_t a_site) { return a_site + 5 + *reinterpret_cast<const std::int32_t*>(a_site + 1); }
    void GoFirst()   // game thread
    {
        static bool s_done = false;
        if (s_done || !g_site || *reinterpret_cast<const std::uint8_t*>(g_site) != 0xE8 || TargetOf(g_site) == g_target) return;
        s_done = true;
        Front::func = SKSE::GetTrampoline().write_call<5>(g_site, Front::thunk);
        g_target = TargetOf(g_site);
        logger::info("Typing: another plugin reads the game's keys before Oculory; from now on Oculory is first while you type");
    }
}

namespace Typing
{
    void Install()
    {
        if (g_installed) return;
        REL::Relocation<std::uintptr_t> poll{ RELOCATION_ID(67315, 68617) };   // BSInputDeviceManager::PollInputDevices
        const auto site = poll.address() + REL::VariantOffset(0x7B, 0x7B, 0x81).offset();
        if (*reinterpret_cast<const std::uint8_t*>(site) != 0xE8) {   // not the call it should be: this game version is not known
            logger::warn("Typing: the game's input dispatch is not where it was expected; the box takes the keyboard through the UI framework");
            return;
        }
        Dispatch::func = SKSE::GetTrampoline().write_call<5>(site, Dispatch::thunk);
        g_site = site;
        g_target = TargetOf(site);
        g_installed = true;
        logger::info("Typing: the input hook is in (the box can be typed into without a menu)");
    }

    bool Available() { return g_installed; }
    bool Active() { return g_active.load(); }

    void Start()
    {
        if (!g_installed || g_active.load()) return;
        AskStop();
        {
            std::scoped_lock lock(g_mx);
            g_passUp = g_down;
            g_typed.clear();
            g_eatUp.clear();
            g_repeats.clear();
            g_pending.clear();
            g_high = 0;
            g_escHeld = 0.0f;
            g_ctrl = g_shift = g_alt = false;   // a modifier held from before counts from its next press
        }
        if (auto* cm = RE::ControlMap::GetSingleton(); cm && !g_textInput) {   // as a game text field does: characters come
            cm->AllowTextInput(true);
            g_textInput = true;
        }
        const auto speed = Config::Get("typeMouse");
        g_only = Only();
        g_letGoAt = 0;
        if (g_only.load()) Util::Safely("Typing: the others' hotkeys", [] { GoFirst(), Hotkeys::Off(); });
        else Hotkeys::On();
        Pointer::Start(speed.is_number() ? std::clamp(speed.get<double>(), 20.0, 400.0) / 100.0 : 1.0);
        g_cursorLeft = true;
        g_active = true;
        logger::debug("Typing: the keyboard and the mouse go to the box");
    }

    void Stop()
    {
        if (!g_active.exchange(false)) return;
        Pointer::Stop();
        {
            std::scoped_lock lock(g_mx);
            for (const auto id : g_typed) {
                if (g_down.contains(id)) g_eatUp.insert(id);
            }
            g_typed.clear();
            g_passUp.clear();
            g_pending.clear();
        }
        if (auto* cm = RE::ControlMap::GetSingleton(); cm && g_textInput) cm->AllowTextInput(false);
        g_textInput = false;
        g_letGoAt = NowMs() + 3000;
        logger::debug("Typing: the keyboard and the mouse go back to the game");
    }

    void OnSetting()   // typeOnly was switched, perhaps while typing
    {
        g_only = Only();
        if (!g_active.load()) return;
        if (g_only.load()) Util::Safely("Typing: the others' hotkeys", [] { GoFirst(), Hotkeys::Off(); });
        else Hotkeys::On();
    }

    bool Asking() { return g_ask.load(); }

    void AskStart()
    {
        if (!g_installed || g_active.load() || g_ask.load()) return;
        {
            std::scoped_lock lock(g_mx);
            g_passUp = g_down;
            g_typed.clear();
            g_eatUp.clear();
            g_ctrl = g_shift = g_alt = false;
        }
        g_ask = true;
        logger::debug("Typing: a pop-up has the mouse and its keys");
    }

    void AskStop()
    {
        if (!g_ask.exchange(false)) return;
        std::scoped_lock lock(g_mx);
        for (const auto id : g_typed) {
            if (g_down.contains(id)) g_eatUp.insert(id);
        }
        g_typed.clear();
        g_passUp.clear();
        logger::debug("Typing: the pop-up's input goes back to the game");
    }

    // The page copied or cut: Windows' clipboard gets it. Game thread.
    void Copy(const std::string& a_text)
    {
        if (a_text.empty() || a_text.size() > 20000) return;
        const int n = MultiByteToWideChar(CP_UTF8, 0, a_text.data(), static_cast<int>(a_text.size()), nullptr, 0);
        if (n <= 0 || !OpenClipboard(nullptr)) return;
        EmptyClipboard();
        if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (static_cast<std::size_t>(n) + 1) * sizeof(wchar_t))) {
            if (auto* p = static_cast<wchar_t*>(GlobalLock(h))) {
                MultiByteToWideChar(CP_UTF8, 0, a_text.data(), static_cast<int>(a_text.size()), p, n);
                p[n] = L'\0';
                GlobalUnlock(h);
                if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
            } else {
                GlobalFree(h);
            }
        }
        CloseClipboard();
    }
}
