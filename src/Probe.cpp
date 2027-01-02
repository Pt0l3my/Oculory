// Oculory's probe (2.0.7): Oculory_probe.log beside Oculory.log, a record of what happens to the camera, the player,
// the menus and the input (2.1.4: and the HUD: open menus not drawn, the UI's menu counts, the vanilla HUD's mode, each
// menu's flags as it opens, Oculory's own views as the box swaps them, the screen's hold after a picture) at three moments: the box takes the keyboard (Enter), the browser opens, and an NPC takes
// a picture (the camera moves to their lens). Asked for to find out why the camera zooms in and drifts whenever a
// page takes the keyboard (Magelight and PrismaUI alike, the box and the browser alike), and the flash at pictures.
//
// Every frame (from the camera's update, on the game thread) a sample is kept in a ring of the last 90 frames; when one
// of the moments comes, those frames before it are written and then every frame for 6 seconds, but a frame only when
// something changed: the camera's state, where it is (root and the drawing camera), which way it looks, its field of
// view, the third-person zoom and free rotation, the player's place and heading, whether the first-person body is
// drawn, the idle timer, the enabled controls, the input context on top, the menus open, the menus shown or paused.
// Beside them: every menu opened or closed and every animation event of the player (a mod playing an idle on the
// player moves a first-person camera that follows the head), with the time. A frame where the camera root moved
// between the end of the game's camera update and the start of the next one says another plugin moves the camera
// after the game (a camera mod). The record ends with a summary and the SKSE plugins loaded (names only).

#include "Oculory.h"

#include <windows.h>
#include <tlhelp32.h>

#include <cmath>
#include <ctime>
#include <format>
#include <map>
#include <set>

namespace
{
    using Clock = std::chrono::steady_clock;

    struct Sample
    {
        Clock::time_point at{};
        int state = -1;
        RE::NiPoint3 root, rootFwd, cam, camFwd, player;
        float heading = 0.0f, fov = 0.0f, fpFov = 0.0f, zoom = 0.0f, zoomTarget = 0.0f, idle = 0.0f;
        bool third = false, freeRot = false, fpShown = false, vanityAllowed = false, menusShown = true, paused = false;
        RE::NiPoint2 freeRotation;
        std::uint32_t controls = 0;
        int context = -1;
        std::string menus;
        // 2.1.4: why the HUD (health, the compass, other mods' widgets) goes away while the box is typed into: the open
        // menus that are not drawn, the UI's counts (menus pausing the game, with custom rendering, keeping the cursor...)
        // and the vanilla HUD's mode
        std::string hidden, counters, hud;
        float afterGame = 0.0f;   // how far the root moved between the game's camera update and the next one
    };

    std::mutex g_mx;
    std::deque<Sample> g_ring;              // game thread
    std::deque<std::pair<Clock::time_point, std::string>> g_events;   // menus and animation events (any thread, g_mx)
    bool g_active = false;                  // game thread
    Clock::time_point g_start{}, g_until{};
    std::string g_why;
    std::vector<std::string> g_lines;
    Sample g_last;                          // the last frame written
    bool g_haveLast = false;
    Sample g_first;                         // the frame at the moment
    float g_maxMove = 0.0f, g_maxTurn = 0.0f;
    int g_afterGameFrames = 0;
    std::set<int> g_states;
    std::vector<std::string> g_seenEvents;
    RE::NiPoint3 g_rootAtEnd;               // the root as the game's camera update left it (previous frame)
    bool g_rootAtEndValid = false;
    bool g_fileStarted = false;

    const char* StateName(int s)
    {
        switch (s) {
        case 0: return "first person";
        case 1: return "auto-vanity";
        case 2: return "VATS";
        case 3: return "free";
        case 4: return "iron sights";
        case 5: return "furniture";
        case 6: return "transition";
        case 7: return "tween";
        case 8: return "animated";
        case 9: return "third person";
        case 10: return "mount";
        case 11: return "bleedout";
        case 12: return "dragon";
        default: return "?";
        }
    }

    RE::NiPoint3 Col0(const RE::NiMatrix3& m) { return { m.entry[0][0], m.entry[1][0], m.entry[2][0] }; }
    RE::NiPoint3 Col1(const RE::NiMatrix3& m) { return { m.entry[0][1], m.entry[1][1], m.entry[2][1] }; }
    float Dist(const RE::NiPoint3& a, const RE::NiPoint3& b) { return (a - b).Length(); }
    float AngleDeg(const RE::NiPoint3& a, const RE::NiPoint3& b)
    {
        const float la = a.Length(), lb = b.Length();
        if (la < 1e-4f || lb < 1e-4f) return 0.0f;
        const float c = std::clamp((a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb), -1.0f, 1.0f);
        return std::acos(c) * 57.29578f;
    }
    std::string P(const RE::NiPoint3& p) { return std::format("({:.0f}, {:.0f}, {:.0f})", p.x, p.y, p.z); }
    std::string Dir(const RE::NiPoint3& f)
    {
        const float yaw = std::atan2(f.x, f.y) * 57.29578f, pitch = std::asin(std::clamp(f.z / std::max(1e-4f, f.Length()), -1.0f, 1.0f)) * 57.29578f;
        return std::format("yaw {:.1f} pitch {:.1f}", yaw, pitch);
    }

    std::string MenusOpen(RE::UI* a_ui)
    {
        std::string out;
        if (!a_ui) return out;
        for (const auto& menu : a_ui->menuStack) {
            if (!menu) continue;
            for (const auto& [name, entry] : a_ui->menuMap) {
                if (entry.menu.get() == menu.get()) {
                    out += (out.empty() ? "" : ", ") + std::string(name.c_str());
                    break;
                }
            }
        }
        return out;
    }

    std::string FlagNames(std::uint32_t a_f)
    {
        static constexpr std::pair<std::uint32_t, const char*> kNames[] = { { 0x1, "pauses" }, { 0x2, "alwaysOpen" }, { 0x4, "usesCursor" },
            { 0x8, "usesMenuContext" }, { 0x10, "modal" }, { 0x20, "freezeFrameBackground" }, { 0x40, "onStack" }, { 0x80, "disablesPauseMenu" },
            { 0x100, "requiresUpdate" }, { 0x200, "topmostRendered" }, { 0x400, "updateUsesCursor" }, { 0x800, "allowsSaving" },
            { 0x1000, "rendersOffscreen" }, { 0x2000, "itemMenu" }, { 0x4000, "keepsCursor" }, { 0x8000, "customRendering" },
            { 0x10000, "cursorToRenderer" }, { 0x20000, "application" }, { 0x40000, "buttonBar" }, { 0x80000, "topButtonBar" },
            { 0x100000, "advancesUnderPause" }, { 0x200000, "rendersUnderPause" }, { 0x400000, "blurredBackground" },
            { 0x800000, "companionApp" }, { 0x1000000, "freezeFramePause" }, { 0x2000000, "skipsFreezeCapture" },
            { 0x4000000, "largeCache" }, { 0x8000000, "movementToDirection" } };
        std::string out;
        for (const auto& [bit, name] : kNames) {
            if (a_f & bit) out += (out.empty() ? "" : ",") + std::string(name);
        }
        return out.empty() ? std::string("none") : out;
    }

    std::string HudMode(RE::UI* a_ui)
    {
        static int s_tick = 0;
        static std::string s_last;
        if (++s_tick % 3 != 0) return s_last;   // the HUD's Flash is asked every third frame
        s_last.clear();
        auto hud = a_ui ? a_ui->GetMenu("HUD Menu") : RE::GPtr<RE::IMenu>{};
        auto* movie = hud ? hud->uiMovie.get() : nullptr;
        if (!movie) return s_last;
        RE::GFxValue modes;
        if (movie->GetVariable(&modes, "_root.HUDMovieBaseInstance.HUDModes") && modes.IsArray() && modes.GetArraySize() > 0) {
            RE::GFxValue last;
            if (modes.GetElement(modes.GetArraySize() - 1, &last) && last.IsString() && last.GetString()) s_last = last.GetString();
        }
        RE::GFxValue alpha;
        if (movie->GetVariable(&alpha, "_root.HUDMovieBaseInstance._alpha") && alpha.IsNumber() && alpha.GetNumber() < 99.5)
            s_last += std::format(" (alpha {:.0f})", alpha.GetNumber());
        if (!movie->GetVisible()) s_last += " (movie not drawn)";
        return s_last;
    }

    Sample Take()
    {
        Sample s;
        s.at = Clock::now();
        auto* pc = RE::PlayerCamera::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* ui = RE::UI::GetSingleton();
        if (pc) {
            s.state = pc->currentState ? static_cast<int>(pc->currentState->id) : -1;
            if (auto* root = pc->cameraRoot.get()) {
                s.root = root->world.translate;
                s.rootFwd = Col1(root->world.rotate);   // the camera root looks along its +Y
            }
            auto& d = pc->GetRuntimeData2();
            s.fov = d.worldFOV;
            s.fpFov = d.firstPersonFOV;
            s.idle = d.idleTimer;
            s.vanityAllowed = d.allowAutoVanityMode;
            if (s.state == 9 || s.state == 10 || s.state == 12) {
                if (auto* tps = static_cast<RE::ThirdPersonState*>(pc->currentState.get())) {
                    s.third = true;
                    s.zoom = tps->currentZoomOffset;
                    s.zoomTarget = tps->targetZoomOffset;
                    s.freeRot = tps->freeRotationEnabled;
                    s.freeRotation = tps->freeRotation;
                }
            }
        }
        if (auto* cam = RE::Main::WorldRootCamera()) {
            s.cam = cam->world.translate;
            s.camFwd = Col0(cam->world.rotate);   // a camera looks along its +X
        }
        if (player) {
            s.player = player->GetPosition();
            s.heading = player->GetAngleZ() * 57.29578f;
            if (auto* fp = player->Get3D(true)) s.fpShown = !fp->GetAppCulled();
        }
        if (auto* cm = RE::ControlMap::GetSingleton()) {
            s.controls = static_cast<std::uint32_t>(cm->GetRuntimeData().enabledControls.underlying());
            auto& stack = cm->GetRuntimeData().contextPriorityStack;
            if (!stack.empty()) s.context = static_cast<int>(stack.back());
        }
        if (ui) {
            s.menusShown = ui->IsShowingMenus();
            s.paused = ui->GameIsPaused();
            s.menus = MenusOpen(ui);
            for (const auto& menu : ui->menuStack) {
                if (!menu || !menu->uiMovie || menu->uiMovie->GetVisible()) continue;
                for (const auto& [name, entry] : ui->menuMap) {
                    if (entry.menu.get() == menu.get()) {
                        s.hidden += (s.hidden.empty() ? "" : ", ") + std::string(name.c_str());
                        break;
                    }
                }
            }
            s.counters = std::format("pausing {}, item {}, custom rendering {}, keeping the cursor {}, application {}, modal {}, menu system {}",
                ui->numPausesGame, ui->numItemMenus, ui->numCustomRendering, ui->numDontHideCursorWhenTopmost, ui->numApplicationMenus,
                ui->modal ? "yes" : "no", ui->menuSystemVisible ? "shown" : "HIDDEN");
            s.hud = HudMode(ui);
        }
        return s;
    }

    int Ms(Clock::time_point a_t) { return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(a_t - g_start).count()); }

    std::string Full(const Sample& s)
    {
        return std::format("camera {} ({}) | root {} looking {} | drawn from {} looking {} | fov {:.1f}, first-person fov {:.1f}{} | player {} heading {:.1f}, "
                           "first-person body {} | idle timer {:.1f}, auto-vanity {} | controls {:#x}, input context {} | menus shown {}, paused {} | open: {}"
                           " | not drawn: {} | UI: {} | HUD mode: {}",
            s.state, StateName(s.state), P(s.root), Dir(s.rootFwd), P(s.cam), Dir(s.camFwd), s.fov, s.fpFov,
            s.third ? std::format(" | zoom {:.2f} (target {:.2f}), free rotation {} ({:.2f}, {:.2f})", s.zoom, s.zoomTarget, s.freeRot ? "on" : "off", s.freeRotation.x, s.freeRotation.y) : std::string{},
            P(s.player), s.heading, s.fpShown ? "drawn" : "hidden", s.idle, s.vanityAllowed ? "allowed" : "off", s.controls, s.context,
            s.menusShown ? "yes" : "NO", s.paused ? "yes" : "no", s.menus.empty() ? std::string("-") : s.menus, s.hidden.empty() ? std::string("-") : s.hidden,
            s.counters, s.hud.empty() ? std::string("-") : s.hud);
    }

    // What changed since the last frame written ("" when nothing worth a line).
    std::string Changes(const Sample& a, const Sample& b)
    {
        std::string out;
        const auto add = [&](const std::string& s) { out += (out.empty() ? "" : " | ") + s; };
        if (a.state != b.state) add(std::format("camera state {} ({}) -> {} ({})", a.state, StateName(a.state), b.state, StateName(b.state)));
        if (const float d = Dist(a.root, b.root); d > 0.5f) add(std::format("root moved {:.1f} to {}", d, P(b.root)));
        if (const float t = AngleDeg(a.rootFwd, b.rootFwd); t > 0.3f) add(std::format("root turned {:.1f} deg to {}", t, Dir(b.rootFwd)));
        if (const float d = Dist(a.cam, b.cam); d > 0.5f) add(std::format("drawing camera moved {:.1f} to {}", d, P(b.cam)));
        if (const float t = AngleDeg(a.camFwd, b.camFwd); t > 0.3f) add(std::format("drawing camera turned {:.1f} deg to {}", t, Dir(b.camFwd)));
        if (std::abs(a.fov - b.fov) > 0.05f || std::abs(a.fpFov - b.fpFov) > 0.05f) add(std::format("fov {:.1f} -> {:.1f}, first-person {:.1f} -> {:.1f}", a.fov, b.fov, a.fpFov, b.fpFov));
        if (b.third && (std::abs(a.zoom - b.zoom) > 0.005f || std::abs(a.zoomTarget - b.zoomTarget) > 0.005f)) add(std::format("zoom {:.2f} -> {:.2f} (target {:.2f})", a.zoom, b.zoom, b.zoomTarget));
        if (b.third && (a.freeRot != b.freeRot || std::abs(a.freeRotation.x - b.freeRotation.x) > 0.01f || std::abs(a.freeRotation.y - b.freeRotation.y) > 0.01f))
            add(std::format("free rotation {} ({:.2f}, {:.2f})", b.freeRot ? "on" : "off", b.freeRotation.x, b.freeRotation.y));
        if (const float d = Dist(a.player, b.player); d > 0.5f) add(std::format("player moved {:.1f}", d));
        if (std::abs(a.heading - b.heading) > 0.3f) add(std::format("player heading {:.1f} -> {:.1f}", a.heading, b.heading));
        if (a.fpShown != b.fpShown) add(std::format("first-person body {}", b.fpShown ? "drawn" : "HIDDEN"));
        if (a.vanityAllowed != b.vanityAllowed) add(std::format("auto-vanity {}", b.vanityAllowed ? "allowed" : "off"));
        if (std::abs(a.idle - b.idle) > 0.5f && (b.idle < a.idle - 0.5f)) add(std::format("idle timer reset {:.1f} -> {:.1f}", a.idle, b.idle));
        if (a.controls != b.controls) add(std::format("controls {:#x} -> {:#x}", a.controls, b.controls));
        if (a.context != b.context) add(std::format("input context {} -> {}", a.context, b.context));
        if (a.menusShown != b.menusShown) add(std::format("menus shown {}", b.menusShown ? "yes" : "NO"));
        if (a.paused != b.paused) add(std::format("game paused {}", b.paused ? "yes" : "no"));
        if (a.menus != b.menus) add("open: " + (b.menus.empty() ? std::string("-") : b.menus));
        if (a.hidden != b.hidden) add("open but NOT DRAWN: " + (b.hidden.empty() ? std::string("-") : b.hidden));
        if (a.counters != b.counters) add("UI: " + b.counters);
        if (a.hud != b.hud) add("HUD mode " + (a.hud.empty() ? std::string("-") : a.hud) + " -> " + (b.hud.empty() ? std::string("-") : b.hud));
        if (b.afterGame > 0.5f) add(std::format("ANOTHER PLUGIN MOVED THE CAMERA {:.1f} after the game's camera update", b.afterGame));
        return out;
    }

    std::string Plugins()
    {
        std::vector<std::string> names;
        if (const auto snap = ::CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0); snap != INVALID_HANDLE_VALUE) {
            MODULEENTRY32W me{};
            me.dwSize = sizeof(me);
            for (BOOL ok = ::Module32FirstW(snap, &me); ok; ok = ::Module32NextW(snap, &me)) {
                const std::wstring path = me.szExePath;
                std::wstring low = path;
                for (auto& c : low) c = static_cast<wchar_t>(::towlower(c));
                if (low.find(L"\\skse\\plugins\\") == std::wstring::npos) continue;   // only SKSE plugins, names only
                const auto u8 = std::filesystem::path(me.szModule).u8string();
                names.emplace_back(reinterpret_cast<const char*>(u8.data()), u8.size());
            }
            ::CloseHandle(snap);
        }
        std::sort(names.begin(), names.end());
        std::string out;
        for (const auto& n : names) out += (out.empty() ? "" : ", ") + n;
        return std::format("{} SKSE plugins loaded: {}", names.size(), out);
    }

    void Write(std::vector<std::string> a_lines)
    {
        const bool first = !g_fileStarted;
        g_fileStarted = true;
        Util::Spawn("Probe write", [lines = std::move(a_lines), first]() {
            auto dir = SKSE::log::log_directory();
            if (!dir) return;
            const auto path = *dir / "Oculory_probe.log";
            std::error_code ec;
            if (!first && std::filesystem::exists(path, ec) && std::filesystem::file_size(path, ec) > 16u * 1024 * 1024) return;
            std::ofstream out(path, first ? std::ios::trunc : std::ios::app);
            if (first) out << "Oculory " << PLUGIN_VERSION << " probe: the camera, the player, the menus and the input at the moments a page takes the keyboard or an NPC takes a picture\n" << Plugins() << "\n";
            for (const auto& l : lines) out << l << '\n';
        });
    }

    void Finish()
    {
        g_active = false;
        std::vector<std::string> lines;
        {
            std::scoped_lock lock(g_mx);
            lines.swap(g_lines);
        }
        lines.push_back(std::format("  end (+{} ms): {}", Ms(Clock::now()), Full(g_last)));
        std::string states;
        for (const int s : g_states) states += (states.empty() ? "" : ", ") + std::format("{} ({})", s, StateName(s));
        std::string evs;
        for (std::size_t i = 0; i < g_seenEvents.size() && i < 25; ++i) evs += (evs.empty() ? "" : ", ") + g_seenEvents[i];
        lines.push_back(std::format("  summary: the camera moved up to {:.0f} units from where it was and turned up to {:.0f} deg; camera states: {}; "
                                    "{} frame(s) where another plugin moved the camera after the game's update; {} menu and animation event(s){}{}",
            g_maxMove, g_maxTurn, states.empty() ? std::string("-") : states, g_afterGameFrames, g_seenEvents.size(), evs.empty() ? "" : ": ", evs));
        lines.emplace_back();
        Write(std::move(lines));
    }

    class Sinks final :
        public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
        public RE::BSTEventSink<RE::BSAnimationGraphEvent>
    {
    public:
        static Sinks* Get()
        {
            static Sinks s;
            return &s;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_ev, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (!a_ev) return RE::BSEventNotifyControl::kContinue;
            std::string detail;
            if (a_ev->opening) {   // 2.1.4: what kind of menu it is (a menu with the menu context or the cursor puts the game in menu mode)
                if (auto* ui = RE::UI::GetSingleton()) {
                    if (auto menu = ui->GetMenu(a_ev->menuName.c_str())) {
                        detail = std::format(" (depth {}, flags {:#x} [{}], input context {})", menu->depthPriority, menu->menuFlags.underlying(),
                            FlagNames(menu->menuFlags.underlying()), static_cast<std::uint32_t>(menu->inputContext.underlying()));
                    }
                }
            }
            Note(std::format("menu '{}' {}{}", a_ev->menuName.c_str(), a_ev->opening ? "opened" : "closed", detail));
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::BSAnimationGraphEvent* a_ev, RE::BSTEventSource<RE::BSAnimationGraphEvent>*) override
        {
            if (a_ev) {
                const char* payload = a_ev->payload.c_str();
                Note(std::format("player animation event '{}'{}", a_ev->tag.c_str(), payload && *payload ? std::format(" ({})", payload) : std::string{}));
            }
            return RE::BSEventNotifyControl::kContinue;
        }

        static void Note(std::string a_text)
        {
            std::scoped_lock lock(g_mx);
            g_events.emplace_back(Clock::now(), std::move(a_text));
            while (g_events.size() > 400) g_events.pop_front();
        }
    };
    bool g_animHooked = false;
}

namespace Probe
{
    bool On()
    {
        const auto v = Config::Get("probe");
        return !v.is_boolean() || v.get<bool>();
    }

    void Init()
    {
        if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(Sinks::Get());
    }

    // A load: the player's animation graph is made anew, so its events are listened to again.
    void OnLoad()
    {
        g_animHooked = false;
        g_rootAtEndValid = false;
        g_ring.clear();
    }

    // Game thread, from the camera's update, before the game's own: where the root is now, against where the game's
    // update left it last frame.
    void BeforeUpdate()
    {
        if (!g_rootAtEndValid) return;
        auto* pc = RE::PlayerCamera::GetSingleton();
        auto* root = pc ? pc->cameraRoot.get() : nullptr;
        if (!root) return;
        const float moved = Dist(root->world.translate, g_rootAtEnd);
        if (!g_ring.empty()) g_ring.back().afterGame = moved;   // belongs to the frame just drawn
    }

    // Game thread, every frame, after the game's camera update.
    void Frame()
    {
        if (!On()) return;
        if (!g_animHooked) {   // the player's animation events (once the player is there)
            if (auto* player = RE::PlayerCharacter::GetSingleton(); player && player->Is3DLoaded()) g_animHooked = player->AddAnimationGraphEventSink(Sinks::Get());
        }
        auto s = Take();
        g_rootAtEnd = s.root;
        g_rootAtEndValid = true;
        g_ring.push_back(s);
        while (g_ring.size() > 90) g_ring.pop_front();
        if (!g_active) return;
        // the previous frame's line (its "moved after the game" is known now)
        const auto& prev = g_ring.size() >= 2 ? g_ring[g_ring.size() - 2] : s;
        std::vector<std::pair<Clock::time_point, std::string>> evs;
        {
            std::scoped_lock lock(g_mx);
            while (!g_events.empty() && g_events.front().first <= s.at) {
                if (g_events.front().first >= g_start - 1500ms) evs.push_back(g_events.front());
                g_events.pop_front();
            }
        }
        for (const auto& [t, text] : evs) {
            g_lines.push_back(std::format("  {:+6} ms  {}", Ms(t), text));
            g_seenEvents.push_back(text);
        }
        if (prev.afterGame > 0.5f) ++g_afterGameFrames;
        if (g_haveLast) {
            if (const auto c = Changes(g_last, prev); !c.empty()) {
                g_lines.push_back(std::format("  {:+6} ms  {}", Ms(prev.at), c));
                g_last = prev;
            }
        }
        g_states.insert(prev.state);
        g_maxMove = std::max(g_maxMove, Dist(g_first.cam, prev.cam));
        g_maxTurn = std::max(g_maxTurn, AngleDeg(g_first.camFwd, prev.camFwd));
        if (s.at >= g_until) Finish();
    }

    void Note(const std::string& a_what)
    {
        if (!On()) return;
        Sinks::Note(a_what);
    }

    // Game thread: one of the moments. A record already running goes on (and says so).
    void Start(const std::string& a_why)
    {
        if (!On()) return;
        if (g_active) {
            g_lines.push_back(std::format("  {:+6} ms  ** {}", Ms(Clock::now()), a_why));
            g_until = std::max(g_until, Clock::now() + 6s);
            return;
        }
        g_active = true;
        g_why = a_why;
        g_start = Clock::now();
        g_until = g_start + 6s;
        g_maxMove = g_maxTurn = 0.0f;
        g_afterGameFrames = 0;
        g_states.clear();
        g_seenEvents.clear();
        std::vector<std::string> lines;
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &now);
        lines.push_back(std::format("[{:02}:{:02}:{:02}] {}", tm.tm_hour, tm.tm_min, tm.tm_sec, a_why));
        // the second before it: its first frame in full, then what changed
        const auto from = std::find_if(g_ring.begin(), g_ring.end(), [&](const Sample& x) { return x.at >= g_start - 1500ms; });
        g_haveLast = false;
        for (auto it = from; it != g_ring.end(); ++it) {
            if (!g_haveLast) {
                lines.push_back(std::format("  {:+6} ms  {}", Ms(it->at), Full(*it)));
                g_last = *it;
                g_haveLast = true;
                continue;
            }
            if (const auto c = Changes(g_last, *it); !c.empty()) {
                lines.push_back(std::format("  {:+6} ms  {}", Ms(it->at), c));
                g_last = *it;
            }
        }
        g_first = g_ring.empty() ? Take() : g_ring.back();
        if (!g_haveLast) {
            g_last = g_first;
            g_haveLast = true;
        }
        lines.push_back(std::format("  {:+6} ms  ** {} | now: {}", 0, a_why, Full(g_first)));
        g_lines = std::move(lines);
    }

    void WritePose(const std::string& a_block)
    {
        if (a_block.empty()) return;
        static std::mutex s_poseMx;
        static bool s_started = false;
        std::scoped_lock lock(s_poseMx);
        const auto dir = SKSE::log::log_directory();
        if (!dir) return;
        const auto path = *dir / L"Oculory_pose_probe.log";
        std::ofstream out(path, s_started ? (std::ios::app | std::ios::binary) : (std::ios::trunc | std::ios::binary));
        if (!out) return;
        if (!s_started) {
            s_started = true;
            out << "Oculory " << PLUGIN_VERSION << " pose & body probe (per-NPC skeleton, armor/gloves, hand scales, phone-local bone coordinates & physics audit)\n";
        }
        out << a_block << "\n";
    }
}
