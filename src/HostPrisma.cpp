#include "Oculory.h"

// SNC:PRISMAUI-API: vendored PrismaUI API header.
#include "PrismaUI_API.h"

// 2.0.5: the PrismaUI host, for the download that installs the page in Data/PrismaUI/views/Oculory. It mirrors the
// Magelight host's three views on the same two pages:
//   feed    - always shown, never focused: PrismaUI gives a view input only while it is focused, so it is click-through.
//             While the box is typed into its page hides everything ("covered", 2.0.8) instead of the view being hidden
//   input   - hidden; shown and focused while typing (Enter until send or Escape)
//   browser - Oculory's browser page, shown and focused only while it is open
// PrismaUI has no UI-mode events, so whether a view still has the input is looked at four times a second (another mod
// may take the focus, or a menu end it). Its listeners carry no context, so each view has a listener of its own; they
// run inside PrismaUI's frame and only copy the message and hand it to the game thread. Every call into PrismaUI is
// made on the game thread.
// The swap waits for the page (2.0.8): the feed is covered once the input view says it has drawn the open box, and the
// input view is hidden once the uncovered feed says it has drawn again ("painted"), half a second at most.

namespace
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    class PrismaHost;
    PrismaHost* g_self = nullptr;

    class PrismaHost final : public Host
    {
    public:
        PrismaHost(PRISMA_UI_API::IVPrismaUI1* a_api, PRISMA_UI_API::IVPrismaUI2* a_api2) : _api(a_api), _api2(a_api2) {}

        const char* Name() const override { return "PrismaUI"; }

        bool Create() override
        {
            g_self = this;
            _feed = MakeView(Hosts::kPrismaPage, "feed", &PrismaHost::OnFeed);
            _input = MakeView(Hosts::kPrismaPage, "input", &PrismaHost::OnInput);
            if (!_feed || !_input) return false;
            _api->Hide(_input);
            std::error_code ec;
            if (std::filesystem::exists(Hosts::Root() / L"browser.html", ec)) {
                _browser = MakeView(Hosts::kPrismaBrowser, "browser", &PrismaHost::OnBrowser);
                if (_browser) _api->Hide(_browser);
            } else {
                logger::warn("PrismaUI: no browser.html beside the page; Oculory's browser is off");
            }
            // Higher orders draw over lower ones: the box being typed into and the browser over the feed.
            _feedOrder = _api->GetOrder(_feed);
            _topOrder = std::max({ _feedOrder, _api->GetOrder(_input), _browser ? _api->GetOrder(_browser) : _feedOrder }) + 1;
            _api->SetOrder(_input, _topOrder);
            if (_browser) _api->SetOrder(_browser, _topOrder + 1);
            Watch();
            logger::info("PrismaUI: feed view {}, input view {} (shown while typing), browser view {} on Data/PrismaUI/views/{}",
                _feed, _input, _browser, Hosts::kPrismaPage);
            return true;
        }

        void Call(const char* fn, const std::string& arg) override
        {
            Util::RunOnGameThread([name = std::string(fn), arg]() {
                if (!g_self) return;
                for (const auto& [v, role] : { std::pair{ g_self->_feed, "feed" }, { g_self->_input, "input" }, { g_self->_browser, "browser" } }) {
                    if (v && Hosts::Ready(role)) g_self->_api->InteropCall(v, name.c_str(), arg.c_str());
                }
            });
        }

        void CallRole(const std::string& role, const char* fn, const std::string& arg) override
        {
            Util::RunOnGameThread([role, name = std::string(fn), arg]() {
                if (!g_self) return;
                const auto v = role == "feed" ? g_self->_feed : role == "input" ? g_self->_input : role == "browser" ? g_self->_browser : 0;
                if (v && Hosts::Ready(role)) g_self->_api->InteropCall(v, name.c_str(), arg.c_str());
            });
        }

        bool HasBrowser() const override { return _browser != 0; }

        void CallBrowser(const char* fn, const std::string& arg) override { CallRole("browser", fn, arg); }

        void Focus(bool pauseGame) override
        {
            if (_browserOn) BrowserGone();   // the box takes the input from the browser
            _api->Show(_input);
            _api->SetOrder(_input, _topOrder);
            if (!_api->Focus(_input, pauseGame, false)) {
                logger::info("PrismaUI: focus refused (another view has it)");
                _api->Hide(_input);
                UIState::OnUnfocused();
                return;
            }
            _typing = true;
            _focusedAt = Clock::now();
            // 2.0.8: the feed stays until the input view has drawn the open box (OnPainted after cbFocus)
            const auto swap = ++_swap;
            Later(500ms, [swap] {
                if (g_self && g_self->_swap == swap && g_self->_typing && !g_self->_covered) g_self->Cover(true);
            });
            UIState::OnFocused();
        }

        void Unfocus() override
        {
            if (_api->HasFocus(_input)) _api->Unfocus(_input);
            ShowIdle();
            UIState::OnUnfocused();
        }

        void SetVisible(bool visible) override
        {
            _hidden = !visible;
            if (!visible) {
                _api->Hide(_feed);
                if (!_typing) _api->Hide(_input);
            } else {
                _api->Show(_feed);   // covered while typing (2.0.8), so it can come back then too
            }
        }

        // 2.0.8: the swap goes on once the view that comes up has drawn. Game thread.
        void OnPainted(const std::string& role, const std::string& what) override
        {
            if (role == "input" && what == "open") {
                if (_typing && !_covered) Cover(true);
            } else if (role == "feed" && what == "idle") {
                if (!_typing) _api->Hide(_input);
            }
        }

        bool OtherUIActive() override
        {
            const bool ours = _api->HasFocus(_input) || (_browser && _api->HasFocus(_browser));
            if (_api->HasAnyActiveFocus() && !ours) return true;
            // A Magelight page of another mod (SkyrimNet's chat, a dashboard) holds the input through its focus menu.
            if (auto* ui = RE::UI::GetSingleton(); ui && (ui->IsMenuOpen("MagelightFocus") || ui->IsMenuOpen("MagelightOverlay"))) return true;
            return false;
        }

        // Below other mods' views: the feed takes an order under theirs; its own again otherwise. The box being typed
        // into and the browser keep the top.
        void SetBelowOthers(bool below) override
        {
            if (!_feed || below == _below) return;
            _below = below;
            _api->SetOrder(_feed, below ? _feedOrder - 1000 : _feedOrder);
            logger::info("PrismaUI: feed {}", below ? "under other mods' views" : "at its own place");
        }

        void BrowserFocus(bool pauseGame) override
        {
            if (!_browser) {
                Browser::OnUnfocused();
                return;
            }
            if (_typing) {   // the browser takes the input from the box
                if (_api->HasFocus(_input)) _api->Unfocus(_input);
                ShowIdle();
                UIState::OnUnfocused();
            }
            _api->Show(_browser);
            _api->SetOrder(_browser, _topOrder + 1);
            if (!_api->Focus(_browser, pauseGame, false)) {
                logger::info("PrismaUI: focus refused to the browser (another view has it)");
                _api->Hide(_browser);
                Browser::OnUnfocused();
                return;
            }
            _browserOn = true;
            _pause = pauseGame;
            _focusedAt = Clock::now();
            Browser::OnFocused();
        }

        // 2.7.2: the box beside the browser. PrismaUI gives the pointer to the view that has the focus alone, so a click
        // outside a page's own window hands both to the other one (the pages say so).
        bool CanBeside() const override { return _browser != 0; }
        void Beside(bool on) override
        {
            if (on == _beside) return;
            _beside = on;
            if (!on) {
                if (_api->HasFocus(_input)) _api->Unfocus(_input);
                ShowIdle();
                return;
            }
            _typing = true;   // the feed is covered once this view has drawn the box
            _api->Show(_input);
            _api->SetOrder(_input, _topOrder);
            const auto swap = ++_swap;
            Later(500ms, [swap] {
                if (g_self && g_self->_swap == swap && g_self->_typing && !g_self->_covered) g_self->Cover(true);
            });
        }
        void KeysTo(bool box) override
        {
            if (!_beside) return;
            const auto to = box ? _input : _browser, other = box ? _browser : _input;
            _api->SetOrder(other, _topOrder + 1);
            _api->SetOrder(to, _topOrder + 2);
            if (_api->HasFocus(to)) return;
            _focusedAt = Clock::now();
            if (_api->HasFocus(other)) _api->Unfocus(other);
            if (!_api->Focus(to, _pause, false)) {
                logger::info("PrismaUI: focus refused to the {}", box ? "box" : "browser");
                _api->Focus(other, _pause, false);
                return;
            }
            UIState::BesideKeys(box);
        }

        void BrowserUnfocus() override
        {
            if (_beside && _api->HasFocus(_input)) _api->Unfocus(_input);
            if (_browser && _api->HasFocus(_browser)) _api->Unfocus(_browser);
            BrowserGone();
        }

    private:
        PrismaView MakeView(const char* a_page, const char* a_role, PRISMA_UI_API::JSListenerCallback a_listener)
        {
            const auto v = _api->CreateView(a_page, &PrismaHost::OnDomReady);
            if (!v || !_api->IsValid(v)) {
                logger::error("PrismaUI: CreateView({}) failed for the {} view", a_page, a_role);
                return 0;
            }
            _api->RegisterJSListener(v, UIState::kChannel, a_listener);
            if (_api2) _api2->RegisterConsoleCallback(v, &PrismaHost::OnConsole);
            return v;
        }

        // Back to the feed alone. 2.0.8: the input view goes once the uncovered feed has drawn (OnPainted), half a
        // second at most; at once when the feed was never covered or is hidden anyway.
        void ShowIdle()
        {
            _typing = false;
            const auto swap = ++_swap;
            const bool wasCovered = _covered;
            if (wasCovered) Cover(false);   // hidden or not, so it is there when it comes back
            if (_hidden || !wasCovered) {
                if (!_hidden) _api->Show(_feed);
                _api->Hide(_input);
                return;
            }
            _api->Show(_feed);
            Later(500ms, [swap] {
                if (g_self && g_self->_swap == swap && !g_self->_typing) g_self->_api->Hide(g_self->_input);
            });
        }

        // The feed's page hides (true) or shows again (false) everything on it. Game thread.
        void Cover(bool a_on)
        {
            _covered = a_on;
            _api->InteropCall(_feed, "cbCover", a_on ? "1" : "0");
        }

        void BrowserGone()
        {
            _browserOn = false;
            if (_browser) _api->Hide(_browser);
            Browser::OnUnfocused();
        }

        // Game thread, a moment from now.
        template <class F>
        static void Later(std::chrono::milliseconds a_after, F a_fn)
        {
            Util::Spawn("PrismaUI later", [a_after, a_fn]() {
                std::this_thread::sleep_for(a_after);
                Util::Task("PrismaUI later task", a_fn);
            });
        }

        // Four times a second: a view that has lost the input (another mod took it, or a menu ended it) is put back
        // to idle, as Magelight's UI-mode exit would. A half-second grace after focusing, while PrismaUI applies it.
        void Watch()
        {
            Util::Spawn("PrismaUI focus watch", []() {
                while (true) {
                    std::this_thread::sleep_for(250ms);
                    Util::Task("PrismaUI focus watch task", [] {
                        auto* self = g_self;
                        if (!self || Clock::now() - self->_focusedAt < 500ms) return;
                        if (self->_beside) {   // 2.7.2: either of them will do
                            if (!self->_api->HasFocus(self->_input) && !self->_api->HasFocus(self->_browser)) {
                                logger::info("PrismaUI: the box and the browser lost the input");
                                self->BrowserGone();
                            }
                            return;
                        }
                        if (self->_typing && !self->_api->HasFocus(self->_input)) {
                            logger::info("PrismaUI: the box lost the input");
                            self->ShowIdle();
                            UIState::OnUnfocused();
                        }
                        if (self->_browserOn && !self->_api->HasFocus(self->_browser)) {
                            logger::info("PrismaUI: the browser lost the input");
                            self->BrowserGone();
                        }
                    });
                }
            });
        }

        // PrismaUI's callbacks run inside its frame: copy and defer, never call back into PrismaUI from here.
        static void OnDomReady(PrismaView a_view)
        {
            Util::Task("PrismaUI dom ready", [a_view]() {
                if (!g_self) return;
                g_self->_api->InteropCall(a_view, "cbPing", "");   // the page answers with "ready" if it has not yet
                if (a_view == g_self->_feed && g_self->_covered) g_self->_api->InteropCall(a_view, "cbCover", "1");   // a fresh page, still covered
            });
        }
        static void Relay(const char* a_argument, const char* a_role)
        {
            Util::Task("PrismaUI page message", [text = std::string(a_argument ? a_argument : ""), a_role]() { UIState::OnPageRaw(text, a_role); });
        }
        static void OnFeed(const char* a_argument) { Relay(a_argument, "feed"); }
        static void OnInput(const char* a_argument) { Relay(a_argument, "input"); }
        static void OnBrowser(const char* a_argument) { Relay(a_argument, "browser"); }
        static void OnConsole(PrismaView a_view, PRISMA_UI_API::ConsoleMessageLevel a_level, const char* a_message)
        {
            const char* role = !g_self ? "?" : a_view == g_self->_feed ? "feed" : a_view == g_self->_input ? "input" : a_view == g_self->_browser ? "browser" : "?";
            const std::string text = a_message ? a_message : "";
            switch (a_level) {
            case PRISMA_UI_API::ConsoleMessageLevel::Error: logger::error("page console ({}): {}", role, text); break;
            case PRISMA_UI_API::ConsoleMessageLevel::Warning: logger::warn("page console ({}): {}", role, text); break;
            default: logger::debug("page console ({}): {}", role, text); break;
            }
        }

        PRISMA_UI_API::IVPrismaUI1* _api;
        PRISMA_UI_API::IVPrismaUI2* _api2;   // nullptr on an older PrismaUI (no console messages)
        PrismaView _feed = 0, _input = 0, _browser = 0;
        int _feedOrder = 0, _topOrder = 1;
        bool _below = false;
        bool _typing = false;      // game thread
        bool _browserOn = false;   // game thread
        bool _beside = false, _pause = false;   // 2.7.2
        bool _hidden = false;      // game thread
        bool _covered = false;     // game thread (2.0.8): the feed's page hides itself while the box is typed into
        std::uint32_t _swap = 0;   // game thread (2.0.8): each open and close; a fallback from an earlier one does nothing
        Clock::time_point _focusedAt{};
    };
}

namespace Hosts
{
    Host* CreatePrisma()
    {
        auto* api = static_cast<PRISMA_UI_API::IVPrismaUI1*>(PRISMA_UI_API::RequestPluginAPI(PRISMA_UI_API::InterfaceVersion::V1));
        if (!api) {
            logger::info("PrismaUI not found");
            return nullptr;
        }
        auto* api2 = static_cast<PRISMA_UI_API::IVPrismaUI2*>(PRISMA_UI_API::RequestPluginAPI(PRISMA_UI_API::InterfaceVersion::V2));
        return new PrismaHost(api, api2);
    }
}
