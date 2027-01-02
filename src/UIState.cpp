#include "Oculory.h"

#include <algorithm>
#include <random>

// Open/close bookkeeping. Everything here runs on the game thread (input sink, SKSE tasks, Magelight GameThread
// events), so plain flags would do; atomics keep a stray read from another thread harmless.
//
// The old ChatBox "Enter flips back" problem came from the key that opens the box also reaching the text field
// and closing it again. Here the open is a single key-down edge, the page ignores Enter for its first 200 ms and
// any auto-repeat, and a fresh close blocks reopening for 350 ms.

namespace
{
    using clock = std::chrono::steady_clock;

    std::atomic<bool> g_open{ false };
    std::atomic<bool> g_pending{ false };
    std::atomic<bool> g_pageReady{ false };
    std::atomic<bool> g_menuHidden{ false };
    std::atomic<bool> g_immersionHidden{ false };   // Ultimate Immersion Toggle has the UI hidden
    std::atomic<bool> g_snsextrasHidden{ false };   // the SNSextras page is open
    std::atomic<bool> g_othersHidden{ false };      // another mod's menu or window is up (othersOnTop)
    std::atomic<bool> g_snapHidden{ false };        // out of the player's screenshot for a moment (Snap)
    std::atomic<bool> g_own{ false };               // 2.1.4: open and typed into in the game (Typing), not through UI mode
    std::atomic<bool> g_feedReady{ false };         // 2.1.4: the HUD view's page has loaded (typing in the game needs only it)
    std::atomic<bool> g_beside{ false };            // 2.7.2: open beside the browser; the keyboard is in one of them
    std::atomic<bool> g_besideKeys{ false };        // ...in the box
    clock::time_point g_lastClose{};
    clock::time_point g_pendingSince{};

    constexpr auto kReopenCooldown = 350ms;

    // A menu hides the box outright; Ultimate Immersion Toggle hides it only while it is not open for typing, so
    // Enter still opens it there and it goes away again when closed.
    void ApplyVisibility()
    {
        auto* host = Hosts::Get();
        if (!host) return;
        const bool typing = g_open.load() || g_pending.load();
        const bool visible = !g_snapHidden.load() && !g_menuHidden.load() && !g_snsextrasHidden.load() &&
                             !(g_immersionHidden.load() && !typing) && !(g_othersHidden.load() && !typing);
        if (!visible && g_own.load()) UIState::Close();   // 2.1.4: never typing into a box nobody can see
        host->SetVisible(visible);
    }
    constexpr auto kPendingTimeout = 2s;

    // Why the game state does not allow opening right now, or nullptr when it does.
    const char* EngineBlocksOpen()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->Is3DLoaded()) return "no player loaded";
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return "UI not ready";
        if (ui->GameIsPaused()) return "game paused (a menu is open)";
        if (ui->IsMenuOpen(RE::Console::MENU_NAME)) return "console open";
        if (ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) return "main or loading menu";
        if (!Config::OpenInDialogue() && ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) return "dialogue menu (openInDialogue is off)";
        if (auto* cm = RE::ControlMap::GetSingleton(); cm && cm->GetRuntimeData().textEntryCount > 0) return "another text field has input";
        return nullptr;
    }

    // 2.1.4: a menu with the cursor up (the dialogue menu, a message box): the box takes the keyboard through the UI
    // framework there, as the cursor belongs to that menu.
    bool CursorMenuUp()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return false;
        for (const auto& menu : ui->menuStack) {
            if (!menu || menu->AlwaysOpen() || !menu->UsesCursor()) continue;
            std::string name;
            for (const auto& [menuName, entry] : ui->menuMap) {
                if (entry.menu.get() == menu.get()) {
                    name = menuName.c_str();
                    break;
                }
            }
            if (name == "Cursor Menu" || name.starts_with("Magelight") || name.starts_with("Phantasm") || name.starts_with("PrismaUI")) continue;
            return true;
        }
        return false;
    }

    // 2.1.4: typing in the game is wanted and can be had now
    bool OwnWanted(Host* a_host)
    {
        const auto v = Config::Get("typeInGame");
        if (v.is_boolean() && !v.get<bool>()) return false;
        return a_host->CanTypeInGame() && Typing::Available() && g_feedReady.load() && !Browser::IsOpen() && !CursorMenuUp();
    }

    std::atomic<bool> g_dealUp{ false };     // 2.8.0: the trade window is on the screen
    std::atomic<bool> g_toDeal{ false };     // ...and the box opens for its line

    json FocusPayload()
    {
        json names = json::array();
        for (auto& n : SkyNet::NearbyNames()) names.push_back(std::move(n));
        const auto ob = Config::Get("obKey");
        const auto speed = Config::Get("typeMouse");
        return { { "names", names }, { "deal", g_toDeal.exchange(false) }, { "typed", Config::Get("typed") }, { "obKey", ob.is_number_integer() ? ob.get<int>() : 0 },
            { "mouse", speed.is_number() ? std::clamp(speed.get<double>(), 20.0, 400.0) / 100.0 : 1.0 },
            { "only", Typing::Available() && Config::Get("typeInGame") != json(false) ? Config::Get("typeOnly") : json() } };   // 2.6.3: null: no switch for it on the settings page
    }

    std::atomic<bool> g_askWanted{ false };   // 2.1.6: the HUD page has a pop-up to show
    std::atomic<bool> g_asking{ false };      // ...and shows it

    json InitPayload(Host* host, const std::string& role)
    {
        return { { "settings", Config::PageSettings() }, { "messages", Chat::Backlog() }, { "player", Util::PlayerName() },
            { "host", host->Name() }, { "sn", SkyNet::Available() }, { "role", role }, { "fmr", FMR::Detected() }, { "uit", Immersion::Detected() },
            { "emojis", Emojis::Catalog() }, { "world", WorldChat::Enabled() }, { "trade", WorldChat::TradeState() }, { "deals", WorldChat::DealWindow() }, { "history", Config::HistoryLines() },
            { "mediaPrefs", Config::MediaPrefs() }, { "open", role != "feed" && g_open.load() } };
    }
}

namespace UIState
{
    // While the box (or Oculory) has input the game gets none, so when it is not paused its idle camera (auto-vanity:
    // it zooms in and circles the player) takes over while you type. 2.0.0 holds it off three ways from opening to
    // closing, so no single one has to work on every game version: the game's own switch (the [Camera] INI setting
    // bDisableAutoVanityMode), an idle delay no one reaches (fAutoVanityModeDelay), and a watch that puts the camera
    // back behind the player if it starts circling anyway. On closing the idle countdown starts over: the game's idle
    // timer is reset in whichever direction it was seen to run while the box was open (1.17.0 and before set it to the
    // delay, which, where the timer counts up, started the circling at once).
    namespace
    {
    struct IdleHold
    {
        bool held = false;
        std::optional<bool> allow, disable;   // the game's own values while held
        std::optional<float> delay;
        float timerAtOpen = 0.0f;
        bool lookingOff = false, zoomOff = false;   // 2.0.5: the camera's controls turned off while held (only if they were on)
    };
    IdleHold g_idle;                      // game thread
    std::atomic<std::uint32_t> g_idleWatch{ 0 };

    RE::Setting* IniSetting(const char* a_name)
    {
        auto* ini = RE::INISettingCollection::GetSingleton();
        return ini ? ini->GetSetting(a_name) : nullptr;
    }
    RE::Setting* GameSetting(const char* a_name)
    {
        auto* gmst = RE::GameSettingCollection::GetSingleton();
        return gmst ? gmst->GetSetting(a_name) : nullptr;
    }

    void BackBehind(RE::PlayerCamera* a_cam)
    {
        if (a_cam && a_cam->currentState && a_cam->currentState->id == RE::CameraState::kAutoVanity) {
            a_cam->ForceThirdPerson();
            logger::info("The game's idle camera started circling the player; back behind them while the box is open");
        }
    }

    void HoldIdleCamera(bool a_hold)
    {
        Util::RunOnGameThread([a_hold]() {
            auto* cam = RE::PlayerCamera::GetSingleton();
            if (!cam) return;
            auto& d = cam->GetRuntimeData2();
            auto* disable = IniSetting("bDisableAutoVanityMode:Camera");
            auto* delay = GameSetting("fAutoVanityModeDelay");
            if (a_hold) {
                if (!g_idle.held) {
                    g_idle.held = true;
                    g_idle.allow = d.allowAutoVanityMode;
                    g_idle.timerAtOpen = d.idleTimer;
                    if (disable && disable->GetType() == RE::Setting::Type::kBool) g_idle.disable = disable->data.b;
                    if (delay && delay->GetType() == RE::Setting::Type::kFloat) g_idle.delay = delay->data.f;
                }
                d.allowAutoVanityMode = false;
                // 2.0.5: the camera's own controls off too (looking around, the wheel's zoom): while the box has the
                // input, the mouse and the wheel could still reach the camera, which drifted and zoomed while you typed
                if (auto* cm = RE::ControlMap::GetSingleton(); cm && !g_idle.lookingOff && !g_idle.zoomOff) {
                    using F = RE::UserEvents::USER_EVENT_FLAG;
                    auto& ec = cm->GetRuntimeData().enabledControls;
                    g_idle.lookingOff = ec.all(F::kLooking);
                    g_idle.zoomOff = ec.all(F::kWheelZoom);
                    if (g_idle.lookingOff) ec.reset(F::kLooking);
                    if (g_idle.zoomOff) ec.reset(F::kWheelZoom);
                }
                if (disable && disable->GetType() == RE::Setting::Type::kBool) disable->data.b = true;
                if (delay && delay->GetType() == RE::Setting::Type::kFloat) delay->data.f = 1.0e9f;
                BackBehind(cam);
                // The watch: a few times a second while held, in case this game version circles anyway.
                const auto id = ++g_idleWatch;
                Util::Spawn("idle camera watch", [id]() {
                    while (g_idleWatch.load() == id) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(250));
                        if (g_idleWatch.load() != id) break;
                        Util::RunOnGameThread([]() {
                            if (!g_idle.held) return;
                            auto* c = RE::PlayerCamera::GetSingleton();
                            // Any camera change while the box is open goes in the log: if something else moves it, the
                            // log says what it became (the state's id: 0 first person, 3 free, 9 third person, 10 auto-vanity...).
                            static int last = -1;
                            const int id = c && c->currentState ? static_cast<int>(c->currentState->id) : -1;
                            if (id != last) {
                                if (last != -1) logger::info("Camera: state {} -> {} while the box is open", last, id);
                                last = id;
                            }
                            BackBehind(c);
                        });
                    }
                });
                return;
            }
            if (!g_idle.held) return;
            ++g_idleWatch;   // ends the watch
            const float now = d.idleTimer, before = g_idle.timerAtOpen;
            if (g_idle.disable && disable && disable->GetType() == RE::Setting::Type::kBool) disable->data.b = *g_idle.disable;
            const float wait = g_idle.delay ? *g_idle.delay : 120.0f;
            if (g_idle.delay && delay && delay->GetType() == RE::Setting::Type::kFloat) delay->data.f = *g_idle.delay;
            if (g_idle.allow) d.allowAutoVanityMode = *g_idle.allow;
            if (auto* cm = RE::ControlMap::GetSingleton()) {   // 2.0.5: back as they were
                using F = RE::UserEvents::USER_EVENT_FLAG;
                auto& ec = cm->GetRuntimeData().enabledControls;
                if (g_idle.lookingOff) ec.set(F::kLooking);
                if (g_idle.zoomOff) ec.set(F::kWheelZoom);
            }
            // The countdown starts over: a timer that rose while open counts idle time up (back to 0), one that fell
            // counts the time left down (back to the full delay). Unmoved, it is left as it is.
            if (now > before + 0.01f) d.idleTimer = 0.0f;
            else if (now < before - 0.01f) d.idleTimer = std::max(now, wait);
            BackBehind(cam);
            g_idle = {};
        });
    }
    }

    // The box and the browser both hold the idle camera off while they have input; it comes back once neither does.
    void HoldIdle(bool a_hold, const char* a_who)
    {
        static std::set<std::string> holders;   // game thread
        const bool before = !holders.empty();
        if (a_hold) holders.insert(a_who);
        else holders.erase(a_who);
        const bool now = !holders.empty();
        if (now != before) HoldIdleCamera(now);
    }

    void StopOwn();

    // 2.1.6: a pop-up only while the player is about and nothing else has the input: no menu, talk or fight, the HUD shown.
    bool AskOk()
    {
        if (g_open.load() || g_pending.load() || g_menuHidden.load() || g_snapHidden.load() || g_snsextrasHidden.load() || g_immersionHidden.load() || g_othersHidden.load()) return false;
        auto* ui = RE::UI::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!ui || !player || player->IsInCombat() || Browser::IsOpen() || EngineBlocksOpen() || CursorMenuUp()) return false;
        if (ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) return false;
        auto* host = Hosts::Get();
        return host && !host->OtherUIActive();
    }

    void AskPump()
    {
        auto* host = Hosts::Get();
        if (!host) return;
        const bool want = g_askWanted.load() && AskOk();
        if (want == g_asking.load()) return;
        g_asking = want;
        const bool keys = host->CanTypeInGame() && Typing::Available();
        if (want) {
            const auto speed = Config::Get("typeMouse");
            if (keys) Typing::AskStart();
            host->Raise(true);
            host->CallRole("feed", "cbAsk", Util::Dump({ { "on", true }, { "keys", keys }, { "mouse", speed.is_number() ? std::clamp(speed.get<double>(), 20.0, 400.0) / 100.0 : 1.0 } }));
        } else {
            Typing::AskStop();
            host->Raise(false);
            host->CallRole("feed", "cbAsk", Util::Dump({ { "on", false } }));
        }
    }

    // 2.8.0: Shift and the open key while the trade window shows: the box opens with the cursor in that window's line. false:
    // no such window, and the keys mean what they always did (Oculory's browser).
    bool TradeLine()
    {
        if (!g_dealUp.load()) return false;
        if (g_open.load()) return !g_beside.load();   // the page sees the keys itself then
        g_toDeal = true;
        if (!TryOpen()) g_toDeal = false;
        return true;
    }
    bool TryOpen()
    {
        Probe::Start("the open key: the box asks for the keyboard");   // 2.0.7: the probe (Oculory_probe.log)
        auto* host = Hosts::Get();
        const auto refuse = [](const char* why) { logger::debug("Open key: not opening ({})", why); return false; };
        if (!host) return refuse("no UI host");
        const bool own = OwnWanted(host);   // 2.1.4: typing in the game, on the HUD view
        if (!own && !g_pageReady.load()) return refuse("page not loaded yet");
        const auto now = clock::now();
        if (g_pending.load()) {
            if (now - g_pendingSince < kPendingTimeout) return refuse("already opening");
            logger::warn("{} never answered the last open request; trying again", host->Name());
            g_pending = false;
        }
        if (g_open.load()) return refuse("already open");
        if (now - g_lastClose < kReopenCooldown) return refuse("just closed");
        if (g_menuHidden.load()) return refuse("hidden by a menu");
        if (g_snsextrasHidden.load()) return refuse("the SNSextras page is open");
        if (g_othersHidden.load()) return refuse("another mod's menu or window is open");
        if (const char* why = EngineBlocksOpen()) return refuse(why);
        if (host->OtherUIActive()) return refuse("another page has input (SN chat, a dashboard, another mod)");

        logger::debug("Open key: opening{}", own ? " (typing in the game)" : "");
        if (own) {
            // 2.1.4: no UI mode, no menu: Oculory takes the keys and the HUD view shows the open box
            Typing::Start();   // (a pop-up's input ends with it: the open box shows the pop-up itself)
            if (g_asking.exchange(false)) host->CallRole("feed", "cbAsk", Util::Dump({ { "on", false } }));
            g_own = true;
            g_open = true;
            if (g_immersionHidden.load()) ApplyVisibility();
            Probe::Start("the box has the keyboard (typing in the game)");
            HoldIdle(true, "box");
            host->TypeStart(Util::Dump(FocusPayload()));
            Studio::OnBoxOpened();
            return true;
        }
        g_pending = true;
        g_pendingSince = now;
        if (g_immersionHidden.load()) ApplyVisibility();   // show it to type into
        host->Focus(Config::PauseGame());
        return true;
    }

    // 2.7.2: the box beside the browser: shown open, for the pointer and the keyboard, as long as the browser is up. Whoever
    // was clicked last has the keyboard; the open key in the browser gives it to the box, Escape in the box gives it back.
    void BesideStart()   // game thread, the browser has just opened
    {
        const auto v = Config::Get("obChat");
        auto* host = Hosts::Get();
        if (g_beside.load() || g_open.load() || !host || !host->CanBeside() || (v.is_boolean() && !v.get<bool>()) || !Browser::IsOpen() || !g_pageReady.load()) return;
        if (g_menuHidden.load() || g_immersionHidden.load() || g_snapHidden.load() || g_snsextrasHidden.load() || g_othersHidden.load()) return;
        g_beside = true, g_besideKeys = false, g_open = true;
        auto d = FocusPayload();
        d["on"] = true, d["keys"] = false, d["clicks"] = host->BesideClicks();
        host->Beside(true);
        host->CallRole("input", "cbBeside", Util::Dump(d));
        logger::debug("The box is beside the browser");
    }
    void BesideEnd()   // game thread, the browser is gone
    {
        if (!g_beside.exchange(false)) return;
        g_besideKeys = false;
        auto* host = Hosts::Get();
        if (host) host->CallRole("input", "cbBeside", R"({"on":false})");
        if (host) host->Beside(false);
        OnUnfocused();
    }
    void BesideKeys(bool a_box)   // game thread, from the host
    {
        if (!g_beside.load()) return;
        g_besideKeys = a_box;
        Probe::Start(a_box ? "the box has the keyboard, beside the browser" : "the browser has the keyboard again");
        if (auto* host = Hosts::Get()) host->CallRole("input", "cbBeside", Util::Dump(json{ { "on", true }, { "keys", a_box } }));
    }
    bool ToBox()   // the keyboard from the browser to the box; false: it can't stand beside it
    {
        if (!g_beside.load()) BesideStart();
        if (!g_beside.load()) return false;
        if (auto* host = Hosts::Get()) host->KeysTo(true);
        return true;
    }

    void Close()
    {
        if (g_beside.load()) return Browser::Close();   // whoever needs the screen free: both
        auto* host = Hosts::Get();
        if (g_own.load()) {
            StopOwn();
            return;
        }
        if (!host || (!g_open.load() && !g_pending.load())) return;
        host->Unfocus();
    }

    bool IsOpen() { return g_open.load(); }
    bool TypingInGame() { return g_own.load(); }

    void OnFocused()
    {
        logger::debug("Box has input");
        Probe::Start("the box has the keyboard");
        g_pending = false;
        g_open = true;
        HoldIdle(true, "box");
        if (auto* host = Hosts::Get()) host->Call("cbFocus", Util::Dump(FocusPayload()));
        Studio::OnBoxOpened();   // 2.0.0: the avatar scanner's window, if one was waiting for the box
    }

    void OnUnfocused()
    {
        if (g_open.load() || g_pending.load()) {
            logger::debug("Box closed");
            Probe::Start("the box let go of the keyboard");
        }
        g_pending = false;
        g_open = false;
        HoldIdle(false, "box");
        g_lastClose = clock::now();
        if (auto* host = Hosts::Get()) host->Call("cbBlur", "");
        if (g_immersionHidden.load()) ApplyVisibility();   // hidden again after typing
        Studio::OnBoxClosed();   // 2.0.0: the avatar scanner's window goes with the input
    }

    // 2.1.4: typing in the game ends: the keys go back to the game, the HUD view back to showing the log.
    void StopOwn()
    {
        if (!g_own.exchange(false)) return;
        Typing::Stop();
        if (auto* host = Hosts::Get()) host->TypeStop();
        OnUnfocused();
    }

    void OnPage(const std::string& command, const std::string& arg, const std::string& role)
    {
        auto* host = Hosts::Get();
        if (!host) return;
        if (command == "ready") Hosts::SetReady(role);   // 2.6.1: from here on it can be told things (before what it is told is put together)
        if (role == "browser") {
            Browser::OnPage(command, arg);
            return;
        }
        if (command == "painted") {   // 2.0.8: the view swap waits for this
            host->OnPainted(role, arg);
            return;
        }
        // Parties and faction chat (2.0.0): the Party and Faction tabs, the invite dialog, the name menu, the limit warning.
        if (command == "party" || command == "faction") {   // {text, faction}
            if (!g_open.load()) return;
            try {
                const auto j = json::parse(arg);
                Party::Say(command, j.value("text", std::string{}), j.value("faction", std::string{}));
            } catch (...) {}
            return;
        }
        if (command == "modcase") {   // 2.8.9: player speaks in active temporary private moderator case chat
            if (!g_open.load()) return;
            try {
                const auto j = json::parse(arg);
                Moderators::CaseSay(j.value("text", std::string{}));
            } catch (...) {}
            return;
        }
        if (command == "modcaseDismiss") {   // 2.8.9: player dismisses closed case chat tab
            Moderators::DismissCase();
            return;
        }
        if (command == "openCase") {   // 2.9.0: jump from chatbox Case tab into Resolution Center in Oculory Browser
            const auto target = arg.empty() ? std::string("url:http://skyrim.net/cases") : ("url:http://skyrim.net/cases/" + arg);
            if (!Browser::Open(target)) Chat::System("Oculory can't open right now.");
            return;
        }
        if (command == "partycmd") {   // "/invite Name", "/kick Name", "/leave", "/pname ...", "/ppublic on|off"; 2.1.4: "/friend ..."
            if (!Friends::Command(arg) && !Minds::Command(arg) && !Party::Command(arg)) Chat::System("Unknown party command.");
            return;
        }
        if (command == "ask") {   // 2.1.6: the HUD page has a pop-up to show, or none any more
            if (role != "feed" && role != "single") return;
            g_askWanted = arg == "1";
            AskPump();
            return;
        }
        if (command == "friendAnswer") {   // 2.1.4: the friend request popup: {name, accept}
            try {
                const auto j = json::parse(arg);
                Friends::Answer(j.value("name", std::string{}), j.value("accept", false));
            } catch (...) {}
            return;
        }
        if (command == "noticesSeen") {   // 2.2.0: the red number's list, marked as read
            Notices::Seen(arg);
            return;
        }
        if (command == "partyAnswer") {   // {id, accept}
            try {
                const auto j = json::parse(arg);
                Party::Answer(j.value("id", 0u), j.value("accept", false));
            } catch (...) {}
            return;
        }
        if (command == "partyRaise") {
            Party::RaiseLimit();
            return;
        }
        if (command == "partyFaction") {
            Party::SetFaction(arg);
            return;
        }
        if (command == "deal" || command == "dealNew" || command == "dealSay") {   // 2.3.0: a button on an offer card; an offer of yours; 2.8.0: written in the trade window
            try {
                Util::RunOnGameThread([j = json::parse(arg), command]() { command == "dealNew" ? Offers::Offer(j) : command == "dealSay" ? Offers::Answer(j) : Offers::Act(j); });
            } catch (...) {}
            if (command == "dealSay" && Config::CloseAfterSend() && !g_beside.load()) Close();   // as after a post
            return;
        }
        if (command == "dealItems") {   // what you could offer
            if (!arg.empty() && arg.front() == '{') {   // 2.8.0: favourites, or what you stole, too
                try {
                    const auto j = json::parse(arg);
                    if (j.contains("favourites")) Config::Set("dcFavourites", Util::JBool(j, "favourites"));
                    if (j.contains("stolen")) Config::Set("dcStolen", Util::JBool(j, "stolen"));
                } catch (...) {}
            }
            Util::RunOnGameThread([]() {
                if (auto* h = Hosts::Get()) h->Call("cbDealItems", Util::Dump(Offers::Yours()));
            });
            return;
        }
        if (command == "dealPos") {   // the offer window was dragged
            try {
                const auto j = json::parse(arg);
                const double x = j.value("x", -1.0), y = j.value("y", -1.0);
                if (x >= 0.0 && x <= 1.0 && y >= 0.0 && y <= 1.0) Config::Set("dcPos", json{ { "x", x }, { "y", y } });
            } catch (...) {}
            WorldChat::PushPage();
            return;
        }
        if (command == "panelPos") {   // 2.0.0: your floating avatar was dragged: {x, y} as fractions of the screen
            try {
                const auto j = json::parse(arg);
                const double x = j.value("x", -1.0), y = j.value("y", -1.0);
                if (x >= 0.0 && x <= 1.0 && y >= 0.0 && y <= 1.0) Config::Set("wcPanelPos", json{ { "x", x }, { "y", y } });
            } catch (...) {}
            WorldChat::PushPage();   // the other view (the HUD's) moves it too
            return;
        }
        if (command == "scanAnswer" || command == "scanStop" || command == "scanClose") {   // 2.0.0: the avatar scanner's window
            Studio::OnPage(command, arg);
            return;
        }
        if (command == "face") {   // 2.7.2: a portrait again, the one before it, or a picture of your own: {act, name}
            try {
                const auto j = json::parse(arg);
                Pictures::Face(Util::JStr(j, "act"), Util::JStr(j, "name"));
            } catch (...) {}
            return;
        }
        if (command == "report") {   // 2.4.0: somebody reported to the gods on duty: {name, why}
            try {
                const auto j = json::parse(arg);
                Chat::System(Moderators::Report(Util::JStr(j, "name"), Util::JStr(j, "why")));
            } catch (...) {}
            return;
        }
        if (command == "games") {   // 2.8.0: the link under a host's post: the page of quests and challenges, at that one
            if (!Browser::Open(arg.empty() ? "tab:games" : "games:" + arg)) Chat::System("Oculory can't open right now.");
            return;
        }
        if (command == "entering") {   // "Enter this" was pressed: the page does the rest; here so that a log shows it arrived
            logger::info("Contests: you begin an entry for {}", arg);
            return;
        }
        if (command == "enter") {   // 2.5.0: "/enter words": your entry for the contest that ends first
            std::string text = arg, which;
            const auto at = Contests::EnterWhere(text, which);
            if (!which.empty()) return Chat::System("Which one? " + which + ". Press Enter on the host's post, or begin with its name: /enter One Star: ...");
            if (!at) return Chat::System("No contest of words is open right now. For one of pictures, answer the host's post with yours (/quests shows what is on).");
            WorldChat::PlayerSays(text, "chat", {}, at);
            return;
        }
        if (command == "quests") {   // "/quests"
            const auto s = Contests::Status();
            return Chat::System(s.empty() ? "Nothing is asked of anyone right now." : s);
        }
        if (command == "whois") {   // 2.8.0: "Who Is" on a name: their page on SkyBook (it only wrote a line to General before)
            if (!arg.empty() && !Browser::Open("who:" + arg)) Chat::System("Oculory can't open right now.");
            return;
        }
        if (command == "dealUp") {   // 2.8.0: the trade window shows, or not any more: Shift and the open key are for it then
            g_dealUp = arg == "1";
            return;
        }
        if (command == "hall") {   // a code in chat: its page
            if (!Browser::Open("hall:" + arg)) Chat::System("Oculory can't open right now.");
            return;
        }
        if (command == "openUrl") {   // 2.8.2: Oculory browser hyperlink clicked in chat
            if (!arg.empty() && !Browser::Open("url:" + arg)) Chat::System("Oculory can't open right now.");
            return;
        }
        if (command == "linkPreview") {   // 2.8.2: Discord-style site preview for an Oculory link
            const auto p = Links::Preview(arg);
            if (p.is_object() && !p.empty()) host->Call("cbLinkPreview", Util::Dump(p));
            return;
        }
        if (command == "shorts") {   // 2.8.2: SkyTube shorts list for the chatbox media picker
            host->Call("cbShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
            return;
        }
        if (command == "place") {   // 2.3.0: who may see where you are
            Whereabouts::SetYours(arg);
            WorldChat::PushPage();
            return;
        }
        if (command == "lexEntry") {   // 2.3.0: the window of an entry quoted in chat
            host->Call("cbLexEntry", Util::Dump(Lexicon::Entry(arg)));
            return;
        }
        if (command == "lexOpen") {   // and its page in Oculory
            if (Lexicon::Entry(arg).contains("title") && !Browser::Open("lex:" + arg)) Chat::System("Oculory can't open right now.");
            return;
        }
        if (command == "browser") {   // the box's Oculory button
            if (g_beside.load()) return host->KeysTo(false);
            if (!Browser::Open()) Chat::System(host->HasBrowser() ? "Oculory can't open right now." : "Oculory's page (browser.html) is missing: reinstall Oculory.");
            return;
        }
        if (command == "ready") {
            logger::info("Page loaded ({}, {} view), {} line(s) in the log", host->Name(), role, Chat::Backlog().size());
            if (role != "feed") g_pageReady = true;   // the view that takes input decides whether Enter can open
            else g_feedReady = true;                  // 2.1.4: typing in the game needs only the HUD view
            static bool warned = false;
            if (!warned && Migrate::OldModLoaded()) {   // both would open on Enter and both would run World chat
                warned = true;
                logger::error("SNChatbox.dll is loaded beside Oculory: disable the old SNChatbox mod");
                Chat::System("The old SNChatbox mod is still enabled. Oculory replaces it: disable SNChatbox in your mod manager.");
            }
            // 2.1.2: once, after the update: the row was renamed in 2.0.8 and a row SkyrimNet has not seen starts unset
            // (the mod's calls then fail or fall back without a word)
            static bool rowNoted = false;
            if (!rowNoted && role == "feed") {
                rowNoted = true;
                if (const auto shown = Config::Get("wcRowNoticeShown"); !(shown.is_boolean() && shown.get<bool>())) {
                    Config::Set("wcRowNoticeShown", true);
                    Chat::System("Oculory's LLM row is now called oculory_network. Choose its model on SkyrimNet's AI > LLMs page.");
                }
            }
            host->CallRole(role, "cbInit", Util::Dump(InitPayload(host, role)));
            if (FMR::Detected()) host->CallRole(role, "cbFmr", FMR::Snapshot());
            WorldChat::PushPageAll();   // the channel's list, for the name menu, /who and Tab completion
            Party::PushPage();       // 2.0.0: the party, its limit, an invite waiting
            Moderators::PushCase();  // 2.8.9: active temporary private moderator case chat (if player involved)
            Friends::PushPage();     // 2.1.4: SkyBook friend requests waiting
            Notices::Push(true);     // 2.1.6
            Offers::PushAll();       // 2.3.0
            Pictures::PushRewritten();   // 2.2.1
            ApplyVisibility();
            return;
        }
        if (command == "worldFull") {   // 2.6.1: a page missed a part of the channel's list
            WorldChat::PushPageAll();
            return;
        }
        if (role == "feed" && !g_own.load()) {   // 2.1.4: typing in the game, the HUD view is the one typed into
            if (command == "log") logger::warn("page (feed): {}", arg);
            return;   // the feed takes no input; nothing else from it is expected
        }
        if (command == "clip") {   // 2.1.4: copied or cut in the box: Windows' clipboard
            Typing::Copy(arg);
            return;
        }
        if (command == "send" || command == "world") {
            if (!g_open.load()) {
                logger::debug("Ignored a send that arrived after the box closed");
                return;
            }
            // The World channel: the page's channel, or WoW's /1 and /world in front of the line; /w, /whisper,
            // /t and /tell whisper (the page sends those as "whisper" when World chat is on), /r replies.
            std::string text = arg;
            std::string type = "chat";
            std::string pic;   // a picture the player took (Snap), posted with the words
            std::vector<std::string> morePics;   // 2.8.3: stacked additional pictures in the same post
            std::uint32_t re = 0;   // the post a comment answers (the picture view, 1.13.0)
            bool world = command == "world";
            if (world && !text.empty() && text.front() == '{') {   // the page: {type, text, pic, pics}
                try {
                    const auto j = json::parse(text);
                    type = j.value("type", std::string("chat"));
                    text = j.value("text", std::string{});
                    const auto validPic = [](const std::string& f) {
                        return !f.empty() && (Snap::Owns(f) || Pictures::HasMeme(f) || Eyes::Has(f));
                    };
                    std::vector<std::string> pics;
                    if (const auto arr = j.find("pics"); arr != j.end() && arr->is_array()) {
                        for (const auto& it : *arr) {
                            if (pics.size() >= 8) break;
                            if (it.is_string()) {
                                const auto f = it.get<std::string>();
                                if (validPic(f) && std::find(pics.begin(), pics.end(), f) == pics.end()) pics.push_back(f);
                            }
                        }
                    }
                    if (const auto single = j.value("pic", std::string{}); validPic(single) && std::find(pics.begin(), pics.end(), single) == pics.end()) {
                        pics.insert(pics.begin(), single);
                    }
                    if (!pics.empty()) {
                        pic = pics.front();
                        if (pics.size() > 1) morePics.assign(pics.begin() + 1, pics.end());
                    }
                    if (const auto r = j.find("re"); r != j.end() && r->is_number_unsigned()) re = r->get<std::uint32_t>();
                } catch (...) {
                    logger::warn("page sent a World line that is not JSON");
                }
            }
            const auto lower = Util::Lower(text);
            if (Util::Trim(lower) == "/deal") {   // 2.3.0: takes the offer last whispered to you
                Util::RunOnGameThread([]() { Offers::On() ? Offers::TakeLast() : Deals::Take(); });
                return;
            }
            if (Util::Trim(lower) == "/meetings") {   // 2.8.5: list scheduled meetings
                Meetings::ListCommand();
                return;
            }
            if (lower.starts_with("/meet ") || Util::Trim(lower) == "/meet") {
                Meetings::Command(text.size() > 5 ? text.substr(5) : std::string{});
                return;
            }
            if (lower.starts_with("/cancelmeet ")) {
                const auto target = Util::Trim(text.substr(12));
                Util::RunOnGameThread([target]() { Chat::System(Meetings::Cancel(target)); });
                return;
            }
            static constexpr std::pair<const char*, const char*> kPrefixes[] = { { "/worldchat ", "chat" }, { "/world ", "chat" }, { "/1 ", "chat" },
                { "/chat ", "chat" }, { "/2 ", "trade" }, { "/trade ", "trade" }, { "/3 ", "lfm" }, { "/lfm ", "lfm" },
                { "/4 ", "lfg" }, { "/lfg ", "lfg" }, { "/5 ", "defense" }, { "/defense ", "defense" }, { "/6 ", "guild" },
                { "/guild ", "guild" }, { "/7 ", "guild" }, { "/recruit ", "guild" }, { "/recruitment ", "guild" } };
            for (const auto& [prefix, t] : kPrefixes) {
                if (lower.starts_with(prefix)) {
                    world = true;
                    type = t;
                    text = text.substr(std::strlen(prefix));
                    break;
                }
            }
            bool done = false;
            if (!world) {
                for (const char* prefix : { "/w ", "/whisper ", "/t ", "/tell " }) {
                    if (lower.starts_with(prefix)) {
                        WorldChat::WhisperCommand(text.substr(std::strlen(prefix)));
                        done = true;
                        break;
                    }
                }
                if (!done && lower.starts_with("/r ")) {
                    WorldChat::Reply(text.substr(3));
                    done = true;
                }
            }
            if (done) {
            } else if (world) {
                WorldChat::PlayerSays(text, type, pic, re, morePics);
                Snap::Posted(pic);   // 2.6.6
                for (const auto& mp : morePics) Snap::Posted(mp);
                if (pic.starts_with("player_snap_")) Shorts::Titled(pic, text);   // 2.6.3: your short's still, if that is what it is
            } else {
                SkyNet::HandleInput(text);
            }
            if (Config::CloseAfterSend() && !g_beside.load()) Close();   // (beside the browser it stays, for the next line)
        } else if (command == "whisper") {
            if (!g_open.load()) return;
            try {
                const auto j = json::parse(arg);
                WorldChat::PlayerWhispers(j.value("to", std::string{}), j.value("text", std::string{}));
            } catch (...) {
                logger::warn("page sent a whisper that is not JSON");
            }
            if (Config::CloseAfterSend() && !g_beside.load()) Close();   // (beside the browser it stays, for the next line)
        } else if (command == "snap") {
            Snap::Begin();
        } else if (command == "snapquick") {   // 2.2.0: the buttons under your avatar
            Snap::Quick();
        } else if (command == "selfie") {
            PlayerSelfie::Take();
        } else if (command == "filmshort") {   // 2.6.3: your own short
            Shorts::FilmYours();
        } else if (Emojis::Page(command, arg)) {   // 2.7.1: emojis of your own
        } else if (command == "shareimg") {   // 2.6.6: a picture from your PC
            Share::Pick();
        } else if (command == "pasteimg") {
            Share::Paste(arg == "asked");
        } else if (command == "snapcut") {
            Snap::Cut(arg);
        } else if (command == "snapedit") {   // 2.8.4: post-capture studio edits & routing (chat vs SkyBook/SkyTube)
            Snap::ApplyEdit(arg);
        } else if (command == "shortdiscard") {   // 2.8.4: discard unposted player short
            Shorts::DiscardYours(arg);
        } else if (command == "snapcancel") {
            Snap::Cancel("the page");
        } else if (command == "snapdrop") {
            Snap::Drop(arg);
        } else if (command == "memes") {   // 2.2.1: the emoji panel's Memes tab
            Pictures::SendMemes();
        } else if (command == "photos") {   // 2.6.4: the emoji panel's Photos tab
            Snap::SendMine();
        } else if (command == "profiles") {   // 2.6.6: the gear page asks for them; a name uses it
            Profiles::Push();
        } else if (command == "profile") {
            if (arg.empty()) Profiles::Undo();
            else Profiles::Apply(arg);
        } else if (command == "wcedit") {   // 2.6.6: {id, text}
            if (WorldChat::Enabled()) WorldChat::PlayerEdits(arg);
        } else if (command == "wcdel") {
            WorldChat::PlayerDeletes(arg);
        } else if (command == "wcreact") {
            WorldChat::PlayerReacts(arg);
        } else if (command == "wcignore") {
            WorldChat::Ignore(arg);
        } else if (command == "wcunignore") {
            WorldChat::Unignore(arg);
        } else if (command == "typed") {   // 2.6.1: the lines sent, for the arrow keys the next time
            try {
                const auto j = json::parse(arg);
                json keep = json::array();
                if (j.is_array()) {
                    for (std::size_t i = j.size() > 25 ? j.size() - 25 : 0; i < j.size(); ++i) {
                        if (j[i].is_string() && !j[i].get_ref<const std::string&>().empty() && j[i].get_ref<const std::string&>().size() < 4096) keep.push_back(j[i]);
                    }
                }
                Config::Set("typed", keep);
            } catch (...) {}
        } else if (command == "close") {
            if (g_beside.load()) host->KeysTo(false);   // 2.7.2: back to the browser
            else Close();
        } else if (command == "settings") {
            try {
                Config::SavePage(json::parse(arg));
                host->Call("cbSettings", Util::Dump(Config::PageSettings()));   // the feed follows the input view
                FMR::ApplySettings();
                Immersion::ApplySettings();
                logger::debug("Layout/filters/style saved");
            } catch (const std::exception& e) {
                logger::warn("Page settings were not JSON: {}", e.what());
            }
        } else if (command == "history") {   // 2.3.0: the gear page's "Lines kept in each channel", the same as the menu's
            try {
                Config::Set("historyLines", std::clamp(std::stoi(arg), 100, 1000));
                Chat::Trim();
                WorldChat::PushPage();
            } catch (...) {}
        } else if (command == "only") {   // 2.6.3: other hotkeys off while typing
            Config::Set("typeOnly", arg == "1");
            Util::RunOnGameThread([] { Typing::OnSetting(); });
        } else if (command == "show") {   // 2.6.0: one of the Network's notices, on the gear page: "friends:0"
            const auto at = arg.find(':');
            if (at != std::string::npos) WorldChat::SetShow(arg.substr(0, at), arg.substr(at + 1) == "1");
        } else if (command == "clear") {
            logger::debug("Log cleared from the page");
            Chat::Clear();
        } else if (command == "log") {
            logger::warn("page: {}", arg);
        } else {
            logger::warn("page sent an unknown command '{}'", command);
        }
    }

    void PushMediaPrefs()
    {
        if (auto* host = Hosts::Get()) host->Call("cbMediaPrefs", Util::Dump(Config::MediaPrefs()));
    }

    void OnPageRaw(const std::string& raw, const std::string& role)
    {
        const auto sep = raw.find('\x1f');
        if (sep == std::string::npos) return;
        const auto command = raw.substr(0, sep);
        Util::Safely("A page message", [&] { OnPage(command, raw.substr(sep + 1), role); });
    }

    void SetMenuHidden(bool hidden)
    {
        if (g_menuHidden.exchange(hidden) == hidden) return;
        if (hidden) {
            Close();
            Browser::Close();
        }
        ApplyVisibility();
    }

    // The SNSextras page hides the box outright while it is open (its hair mode needs the screen), like a menu.
    void SetSNSextrasHidden(bool hidden)
    {
        if (g_snsextrasHidden.exchange(hidden) == hidden) return;
        logger::info("SNSextras page {}; box {}", hidden ? "open" : "closed", hidden ? "hidden" : "shown");
        if (hidden) Close();
        ApplyVisibility();
    }

    void SetOthersHidden(const std::string& why)
    {
        const bool hidden = !why.empty();
        if (g_othersHidden.exchange(hidden) == hidden) return;
        logger::debug("Box {} ({})", hidden ? "steps aside" : "back", hidden ? why : "nothing else is up");
        ApplyVisibility();
    }

    void HideForSnap(bool hidden)
    {
        if (g_snapHidden.exchange(hidden) == hidden) return;
        ApplyVisibility();
    }

    void SetImmersionHidden(bool hidden)
    {
        if (g_immersionHidden.exchange(hidden) == hidden) return;
        ApplyVisibility();
    }

    void OnPreLoad()
    {
        Close();
        g_askWanted = false;
        AskPump();
        Notices::Clear();
        g_pending = false;
        SetSNSextrasHidden(false);   // a load closes that page too
    }
}
