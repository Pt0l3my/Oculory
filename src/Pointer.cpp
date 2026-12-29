#include "Oculory.h"

// 2.6.1: Windows' own cursor while the box is typed into. The box's cursor was drawn by its page: the mouse's move was
// read once a game frame, went to the page's thread, was drawn there, handed back to the game's renderer and shown a
// frame or two later, and with frame generation a frame after that: at 40 frames a second a tenth of a second and more
// behind the hand. Windows' cursor is laid over the picture by the graphics card itself, at the monitor's own rate and
// past every frame the game or a frame generator makes. The game keeps the mouse for itself (DirectInput, exclusive), so
// that cursor does not move on its own: a thread of Oculory's reads the same mouse through a DirectInput device of its
// own (shared, which takes nothing from the game's) and moves it as the mouse moves.
//  - It is shown and hidden on the thread the game's window belongs to, the count of ShowCursor put back as it was.
//  - It proves itself first: shown according to Windows, and standing where it was put. If not, or without any of its
//    parts, the page draws the cursor as before, and the log says why.
//  - Out of the game's window (Alt+Tab) nothing is moved.
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

namespace
{
    std::atomic<bool> g_want{ false };        // typing: the thread runs while it is
    std::atomic<bool> g_live{ false };        // proven: the page draws none
    std::atomic<bool> g_failed{ false };      // not in this session (what stopped it does not go away)
    std::atomic<std::uint32_t> g_run{ 0 };    // which typing: a thread of an earlier one ends
    std::mutex g_mx;                          // the place
    double g_x = 0.5, g_y = 0.5;              // of the window's inside, 0 to 1
    struct Press
    {
        double x = 0, y = 0;
        std::chrono::steady_clock::time_point at{};
    };
    Press g_press[3][2];                      // where each button last went down [1] and came up [0]
    std::atomic<std::int64_t> g_movedAt{ 0 };
    std::atomic<double> g_speed{ 1.0 };
    int g_shown = 0;                          // how often ShowCursor(TRUE) was called (the window's thread)
    int g_frames = 0, g_bad = 0;
    HCURSOR g_cursor = nullptr;

    std::int64_t Ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    HWND Window()
    {
        auto* main = RE::Main::GetSingleton();
        return main ? reinterpret_cast<HWND>(main->wnd) : nullptr;
    }
    void Fail(const char* a_why)
    {
        if (!g_failed.exchange(true)) logger::info("Typing: Windows' cursor can't be used here ({}): the box draws its own", a_why);
        g_live = false;
    }

    // The box's arrow (the page's own drawing of it), as large as there.
    HCURSOR MakeCursor(int a_high)
    {
        static constexpr double kPoly[][2] = { { 1.5, 1.5 }, { 1.5, 19 }, { 5.8, 15 }, { 8.9, 22 }, { 11.9, 20.7 }, { 8.9, 13.8 }, { 14.6, 13.8 } };
        const int size = std::clamp(a_high, 24, 128);
        const double scale = size / 24.0;
        BITMAPV5HEADER bi{};
        bi.bV5Size = sizeof(bi), bi.bV5Width = size, bi.bV5Height = -size, bi.bV5Planes = 1, bi.bV5BitCount = 32, bi.bV5Compression = BI_BITFIELDS;
        bi.bV5RedMask = 0x00FF0000, bi.bV5GreenMask = 0x0000FF00, bi.bV5BlueMask = 0x000000FF, bi.bV5AlphaMask = 0xFF000000;
        void* bits = nullptr;
        HDC dc = GetDC(nullptr);
        HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
        ReleaseDC(nullptr, dc);
        HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
        if (!color || !mask || !bits) {
            if (color) DeleteObject(color);
            if (mask) DeleteObject(mask);
            return nullptr;
        }
        constexpr std::size_t n = std::size(kPoly);
        auto* out = static_cast<std::uint32_t*>(bits);
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                int fill = 0, line = 0;
                for (int s = 0; s < 16; ++s) {
                    const double px = (x + (s % 4 + 0.5) / 4) / scale, py = (y + (s / 4 + 0.5) / 4) / scale;
                    bool in = false;
                    double edge = 1e9;
                    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
                        const double ax = kPoly[i][0], ay = kPoly[i][1], bx = kPoly[j][0], by = kPoly[j][1];
                        if ((ay > py) != (by > py) && px < (bx - ax) * (py - ay) / (by - ay) + ax) in = !in;
                        const double dx = bx - ax, dy = by - ay, t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
                        edge = std::min(edge, std::hypot(px - ax - t * dx, py - ay - t * dy));
                    }
                    if (edge < 0.75) ++line;
                    else if (in) ++fill;
                }
                const int a = (fill + line) * 255 / 16, all = std::max(1, fill + line);
                const auto mix = [&](int f, int l) { return static_cast<std::uint32_t>((f * fill + l * line) / all); };
                out[y * size + x] = (static_cast<std::uint32_t>(a) << 24) | (mix(0xF4, 0x1A) << 16) | (mix(0xEC, 0x14) << 8) | mix(0xD8, 0x0C);
            }
        }
        ICONINFO info{};
        info.fIcon = FALSE, info.xHotspot = static_cast<DWORD>(1.5 * scale), info.yHotspot = static_cast<DWORD>(1.5 * scale), info.hbmMask = mask, info.hbmColor = color;
        HCURSOR cursor = CreateIconIndirect(&info);
        DeleteObject(color);
        DeleteObject(mask);
        return cursor;
    }

    void Put(HWND a_hwnd, double a_x, double a_y)
    {
        RECT rc{};
        if (!GetClientRect(a_hwnd, &rc) || rc.right <= 0 || rc.bottom <= 0) return;
        POINT p{ static_cast<LONG>(a_x * (rc.right - 1)), static_cast<LONG>(a_y * (rc.bottom - 1)) };
        if (ClientToScreen(a_hwnd, &p)) SetCursorPos(p.x, p.y);
    }

    void Follow(HWND a_hwnd, std::uint32_t a_run)
    {
        using Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
        const HMODULE lib = LoadLibraryW(L"dinput8.dll");
        const auto create = lib ? reinterpret_cast<Create>(GetProcAddress(lib, "DirectInput8Create")) : nullptr;
        IDirectInput8W* input = nullptr;
        IDirectInputDevice8W* mouse = nullptr;
        const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        bool ok = create && event && SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&input), nullptr)) && input;
        ok = ok && SUCCEEDED(input->CreateDevice(GUID_SysMouse, &mouse, nullptr)) && mouse;
        ok = ok && SUCCEEDED(mouse->SetDataFormat(&c_dfDIMouse2)) && SUCCEEDED(mouse->SetCooperativeLevel(a_hwnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE));
        ok = ok && SUCCEEDED(mouse->SetEventNotification(event)) && SUCCEEDED(mouse->Acquire());
        if (!ok) Fail("the mouse can't be read a second time");
        DIMOUSESTATE2 last{};
        if (ok) mouse->GetDeviceState(sizeof(last), &last);
        while (ok && g_want.load() && g_run.load() == a_run && !g_failed.load()) {
            WaitForSingleObject(event, 50);
            DIMOUSESTATE2 now{};
            if (FAILED(mouse->GetDeviceState(sizeof(now), &now))) {
                if (FAILED(mouse->Acquire())) std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            if (GetForegroundWindow() != a_hwnd) {
                last = now;
                continue;
            }
            RECT rc{};
            GetClientRect(a_hwnd, &rc);
            const double w = std::max<LONG>(1, rc.right), h = std::max<LONG>(1, rc.bottom), k = g_speed.load() * std::max(0.5, h / 1080.0);
            double x, y;
            {
                std::scoped_lock lock(g_mx);
                g_x = std::clamp(g_x + now.lX * k / w, 0.0, 1.0), g_y = std::clamp(g_y + now.lY * k / h, 0.0, 1.0);
                x = g_x, y = g_y;
                for (int b = 0; b < 3; ++b) {   // where a click was, however late the game hears of it
                    if ((now.rgbButtons[b] ^ last.rgbButtons[b]) & 0x80) g_press[b][now.rgbButtons[b] & 0x80 ? 1 : 0] = { x, y, std::chrono::steady_clock::now() };
                }
            }
            last = now;
            if (now.lX || now.lY) {
                g_movedAt = Ms();
                Put(a_hwnd, x, y);
            }
        }
        if (mouse) {
            mouse->Unacquire();
            mouse->SetEventNotification(nullptr);
            mouse->Release();
        }
        if (input) input->Release();
        if (event) CloseHandle(event);
    }
}

namespace Pointer
{
    bool Live() { return g_live.load() && g_want.load(); }

    void Start(double a_speed)
    {
        g_speed = a_speed;
        const auto on = Config::Get("typeWinCursor");
        g_live = false;
        g_frames = g_bad = 0;
        if (g_failed.load() || (on.is_boolean() && !on.get<bool>())) return;
        HWND hwnd = Window();
        if (!hwnd) return;
        g_want = true;
        g_movedAt = Ms();
        const auto run = ++g_run;
        Util::Spawn("Typing: the cursor", [hwnd, run]() { Follow(hwnd, run); });
    }

    void Stop() { g_want = false; }

    // Each game frame on the thread of the game's input, with what the game itself read of the mouse. 0: the page has only that
    // to go by; 1: a_x and a_y are where the cursor is, and the page still draws it; 2: Windows does.
    int Frame(int a_dx, int a_dy, double& a_x, double& a_y)
    {
        static int s_silent = 0;
        const bool want = g_want.load() && !g_failed.load();
        HWND hwnd = want || g_shown ? Window() : nullptr;
        const bool ours = hwnd && GetWindowThreadProcessId(hwnd, nullptr) == GetCurrentThreadId();
        if (!want) {
            if (g_shown && ours) {
                for (; g_shown > 0; --g_shown) ShowCursor(FALSE);
                SetCursor(nullptr);
            }
            g_live = false;
            s_silent = 0;
            return 0;
        }
        if (!ours) {
            Fail("the game's window belongs to another thread");
            return 0;
        }
        s_silent = (a_dx || a_dy) && Ms() - g_movedAt.load() > 250 ? s_silent + 1 : 0;
        if (s_silent > 10) {
            Fail("the mouse, read a second time, stays silent");
            return 0;
        }
        double x, y;
        {
            std::scoped_lock lock(g_mx);
            x = g_x, y = g_y;
        }
        if (!g_shown) {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            static int s_high = 0;
            if (const int high = static_cast<int>(rc.bottom / 45); high != s_high || !g_cursor) {   // 24 of 1080
                if (g_cursor) DestroyCursor(g_cursor);
                g_cursor = MakeCursor(high);
                s_high = high;
            }
            if (!g_cursor) {
                Fail("its picture could not be made");
                return 0;
            }
            Put(hwnd, x, y);
            while (g_shown < 16) {
                ++g_shown;
                if (ShowCursor(TRUE) >= 0) break;
            }
        }
        SetCursor(Ms() - g_movedAt.load() < 4000 ? g_cursor : nullptr);
        a_x = x, a_y = y;
        if (GetForegroundWindow() != hwnd) return g_live.load() ? 2 : 1;
        if (++g_frames <= 3) return 1;   // Windows has had a moment to show it
        // it has to be there, and where it was put
        CURSORINFO ci{ sizeof(ci) };
        POINT at{};
        RECT rc{};
        const bool known = GetCursorInfo(&ci) && GetCursorPos(&at) && ScreenToClient(hwnd, &at) && GetClientRect(hwnd, &rc);
        const bool there = known && (ci.flags & CURSOR_SHOWING) && std::abs(at.x - x * (rc.right - 1)) < rc.right * 0.05 + 40 && std::abs(at.y - y * (rc.bottom - 1)) < rc.bottom * 0.05 + 40;
        g_bad = there ? 0 : g_bad + 1;
        if (g_bad > 20) {
            Fail(!known ? "Windows says nothing of it" : !(ci.flags & CURSOR_SHOWING) ? "something keeps it hidden" : "something else moves it");
            return 0;
        }
        if (!g_live.load() && there && g_frames > 6) {
            g_live = true;
            static bool s_said = false;
            if (!std::exchange(s_said, true)) logger::info("Typing: the cursor is Windows' own (it moves at the monitor's rate, whatever the game's)");
        }
        return g_live.load() ? 2 : 1;
    }

    // Where a button went down or came up, if that was just now.
    bool PressAt(int a_button, bool a_down, double& a_x, double& a_y)
    {
        if (a_button < 0 || a_button > 2 || !Live()) return false;
        std::scoped_lock lock(g_mx);
        const auto& p = g_press[a_button][a_down ? 1 : 0];
        if (std::chrono::steady_clock::now() - p.at > std::chrono::milliseconds(150)) return false;
        a_x = p.x, a_y = p.y;
        return true;
    }
}
