#include "Oculory.h"

// SNC:MAGELIGHT-API: vendored Magelight UI API header.
#include "MagelightUI_API.h"

// Two views on the same page (2.1.4: with typing in the game, the feed alone: it shows the open box and Oculory sends it
// the keys, see Typing.cpp; the input view is then only for typing where a menu has the cursor, or with it switched off):
//   feed  - Layer::Hud, click-through, always shown. Displays the log and never takes input. While the box is typed into
//           its page hides everything ("covered", 2.0.8) instead of the view being hidden: Magelight draws a view shown
//           again only once it has been painted afresh, so hiding and showing the feed blinked the box out.
//   input - Layer::Panel, interactive, shown only while typing (Enter until send/Escape).
// The swap waits for the page (2.0.8): the feed is covered once the input view says it has drawn the open box, and the
// input view is hidden once the uncovered feed says it has drawn again ("painted"), half a second at most.
// Magelight keeps an invisible carrier menu ("MagelightOverlay") open whenever an interactive view is visible. Left
// open over gameplay it reads to the engine and to other mods as an open menu: QuickLoot refuses to show, Escape stops
// opening the Journal. So only the click-through feed stays up; the interactive view exists on screen just while the
// player types, which is when a menu-like state is correct anyway.
// A third view, browser (2.0.0): Oculory's own page (browser.html beside the chatbox's, so the pictures and avatars
// folders serve both), Layer::Panel, shown only while the browser is open. UI mode moves between the input view and
// the browser in place (Magelight switches a mod's own views without an exit), so the box and the browser hand input to
// each other: which view holds it is kept here (_modeView) and every exit goes to whichever that was.

namespace
{
    using namespace MAGELIGHT_API;

    constexpr std::uint32_t kMinHost = PackVersion(0, 30, 1);   // PostGameTask

    class MagelightHost;

    struct ListenerCtx
    {
        MagelightHost* host;
        const char* role;
    };

    class MagelightHost final : public Host
    {
    public:
        explicit MagelightHost(const MagelightApi4* api) : _api(api) {}

        const char* Name() const override { return "Magelight UI"; }

        bool Create() override
        {
            ModDesc desc{};
            desc.size = sizeof(desc);
            desc.modId = "Oculory";
            desc.displayName = "Oculory";
            desc.modVersion = PackVersion(PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH);
            desc.minHostVersion = kMinHost;
            desc.callbackThread = CallbackThread::GameThread;
            desc.onEvent = &MagelightHost::OnEvent;
            desc.user = this;
            if (const auto r = _api->RegisterMod(&desc, &_mod); r != Result::Ok) {
                logger::error("Magelight: RegisterMod failed ({})", static_cast<int>(r));
                return false;
            }

            const auto page = Hosts::PagePathAbsolute();
            _feed = MakeView(page, "feed", Layer::Hud, true, true);
            _input = MakeView(page, "input", Layer::Panel, false, false);
            if (!_feed || !_input) return false;

            if (_api->hostVersionNumber >= PackVersion(1, 9, 2) && _api->QueryCapability("hitTest") == 1) {
                _api->SetViewHitTest(_input, kHitTestContent);   // clicks outside the box reach nothing else
            }
            // Painted while hidden, so the first frame after Enter is never blank.
            if (_api->hostVersionNumber >= PackVersion(0, 31, 11) && _api->QueryCapability("prepaint") == 1) {
                _api->SetViewPrepaint(_input, true);
            }
            if (!Listen(_feed, &_feedCtx) || !Listen(_input, &_inputCtx)) return false;
            // The browser is optional: without its page (or a view for it) the chatbox goes on alone.
            const auto browserPage = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(page.data()), page.size())).parent_path() / L"browser.html";
            std::error_code ec;
            if (std::filesystem::exists(browserPage, ec)) {
                const auto u8 = browserPage.u8string();
                _browser = MakeView(std::string(reinterpret_cast<const char*>(u8.data()), u8.size()), "browser", Layer::Panel, false, false);
                if (_browser) {
                    if (_api->hostVersionNumber >= PackVersion(1, 9, 2) && _api->QueryCapability("hitTest") == 1) _api->SetViewHitTest(_browser, kHitTestContent);
                    if (!Listen(_browser, &_browserCtx)) _browser = 0;
                }
            } else {
                logger::warn("Magelight: no browser.html beside the page; Oculory's browser is off");
            }
            // 2.7.2: Escape goes to the browser's page, which closes an open picture or window first and itself last
            const bool escape = _api->hostVersionNumber >= PackVersion(0, 28, 0);
            if (_browser && escape) _api->SetEscapeCapture(_browser, true);
            _share = _browser && escape && _api->hostVersionNumber >= PackVersion(1, 9, 2) && _api->QueryCapability("focusShare") == 1 && _api->QueryCapability("hitTest") == 1;
            _canOrder = _api->QueryCapability("viewOrder") == 1 && _api->GetViewOrder(_feed, &_feedOrder) == Result::Ok;

            logger::info("Magelight {}: feed view {} (HUD, click-through), input view {} (panel, shown while typing), browser view {} on {}",
                _api->hostVersion ? _api->hostVersion : "?", _feed, _input, _browser, page);
            return true;
        }

        void Call(const char* fn, const std::string& arg) override
        {
            if (_feed && Hosts::Ready("feed")) _api->InteropCall(_feed, fn, arg.c_str());
            if (_input && Hosts::Ready("input")) _api->InteropCall(_input, fn, arg.c_str());
            if (_browser && Hosts::Ready("browser")) _api->InteropCall(_browser, fn, arg.c_str());
        }

        void CallRole(const std::string& role, const char* fn, const std::string& arg) override
        {
            const ViewId v = role == "feed" ? _feed : role == "input" ? _input : role == "browser" ? _browser : 0;
            if (v && Hosts::Ready(role)) _api->InteropCall(v, fn, arg.c_str());
        }

        bool HasBrowser() const override { return _browser != 0; }

        void CallBrowser(const char* fn, const std::string& arg) override
        {
            if (_browser && Hosts::Ready("browser")) _api->InteropCall(_browser, fn, arg.c_str());
        }

        void BrowserFocus(bool pauseGame) override
        {
            if (!_browser) {
                Browser::OnUnfocused();
                return;
            }
            _api->ShowView(_browser, true);
            _api->RaiseView(_browser);
            _browserAsked = true;
            _pause = pauseGame;
            const auto r = _api->RequestUIMode(_browser, pauseGame ? kUIModeFlagPause : kUIModeFlagNone);
            if (r != Result::Ok) {
                logger::info("Magelight: UI mode not granted to the browser ({})", static_cast<int>(r));
                _browserAsked = false;
                _api->ShowView(_browser, false);
                Browser::OnUnfocused();
            } else if (_modeView == _browser) {   // it already held it: no event comes
                _browserAsked = false;
                Browser::OnFocused();
            }
        }

        // 2.7.2: the box beside the browser. Both views are up and take the pointer where they have something; the keyboard
        // goes to the one clicked (SetViewFocusSharing), UI mode stays with whichever has it.
        bool CanBeside() const override { return _share; }
        bool BesideClicks() const override { return true; }
        void Beside(bool on) override
        {
            if (!_share || on == _beside) return;
            _beside = on;
            _api->SetEscapeCapture(_input, on);   // Escape in the box: back to the browser
            _api->SetViewFocusSharing(_input, on ? kFocusShareGive | kFocusShareTake : 0);
            _api->SetViewFocusSharing(_browser, on ? kFocusShareGive | kFocusShareTake : 0);
            if (!on) {
                ShowIdle();
                return;
            }
            Note("the box is shown beside the browser");
            _keys = _browser;
            _typing = true;   // the feed is covered once this view has drawn the box, as when it is typed into
            _api->ShowView(_input, true);
            _api->RaiseView(_browser);
            const auto swap = ++_swap;
            Later([this, swap] {
                if (_swap == swap && _typing && !_covered) Cover(true);
            });
        }
        void KeysTo(bool box) override
        {
            if (!_beside) return;
            const ViewId to = box ? _input : _browser, other = box ? _browser : _input;
            _api->RaiseView(to);
            if (_keys == to) return;
            if (_modeView == to) {   // it holds UI mode, a click gave the keyboard away: the other one lets go of it
                _api->SetViewFocusSharing(other, kFocusShareGive);
                _api->SetViewFocusSharing(other, kFocusShareGive | kFocusShareTake);
            } else if (const auto r = _api->RequestUIMode(to, _pause ? kUIModeFlagPause : kUIModeFlagNone); r != Result::Ok) {
                logger::info("Magelight: the keyboard did not move to the {} ({})", RoleOf(to), static_cast<int>(r));
            }
        }

        void BrowserUnfocus() override
        {
            if (_beside && _modeView) {   // whichever of the two holds it
                if (_api->ReleaseUIMode(_mod) != Result::Ok) {
                    _modeView = 0;
                    BrowserGone();
                }
                return;
            }
            if (_modeView != _browser) {
                if (_browserAsked && _api->hostVersionNumber >= PackVersion(1, 1, 0) && _api->QueryCapability("uiModeCancel") == 1)
                    _api->CancelUIModeRequest(_mod);
                _browserAsked = false;
                if (_browser) _api->ShowView(_browser, false);
                Browser::OnUnfocused();
                return;
            }
            if (_api->ReleaseUIMode(_mod) != Result::Ok) {
                _modeView = 0;
                _api->ShowView(_browser, false);
                Browser::OnUnfocused();
            }
        }

        void Focus(bool pauseGame) override
        {
            // The input view must be visible before UI mode is asked for it. The feed stays up until the input view
            // has drawn the open box (OnPainted), so the box never blinks out.
            _api->ShowView(_input, true);
            Note("typing view shown, UI mode asked for");
            const auto r = _api->RequestUIMode(_input, pauseGame ? kUIModeFlagPause : kUIModeFlagNone);
            if (r != Result::Ok) {
                logger::info("Magelight: UI mode not granted ({})", static_cast<int>(r));
                _api->ShowView(_input, false);
                UIState::OnUnfocused();
            }
        }

        void Unfocus() override
        {
            // An entry still queued is withdrawn; otherwise release it. UIModeExited then swaps the views back.
            if (_api->hostVersionNumber >= PackVersion(1, 1, 0) && _api->QueryCapability("uiModeCancel") == 1 &&
                _api->CancelUIModeRequest(_mod) == Result::Ok) {
                ShowIdle();
                UIState::OnUnfocused();
                return;
            }
            if (_api->ReleaseUIMode(_mod) != Result::Ok) {
                ShowIdle();
                UIState::OnUnfocused();
            }
        }

        void SetVisible(bool visible) override
        {
            const bool wasHidden = _hidden;
            _hidden = !visible;
            if (!visible) {
                _api->ShowView(_feed, false);
                if (_modeView != _input) _api->ShowView(_input, false);
                if (!wasHidden) Note("feed hidden");
            } else {
                _api->ShowView(_feed, true);   // covered while typing (2.0.8), so it can come back then too
                if (_beside) _api->ShowView(_input, true);
                if (wasHidden) {
                    // 2.1.4: Magelight draws a view shown again only once its page has drawn afresh; after a picture the
                    // screen stays held until the feed says it has (Screen::ExpectPaint), so the box doesn't blink
                    Note("feed shown again");
                    Screen::ExpectPaint();
                    _api->InteropCall(_feed, "cbRepaint", "");
                }
            }
        }

        // 2.0.8: the swap goes on once the view that comes up has drawn. Game thread (page messages come through
        // PostGameTask).
        void OnPainted(const std::string& role, const std::string& what) override
        {
            const auto swap = _swap;
            if (role == "input" && what == "open") {
                Note("the typing view says it has drawn the open box");
                if (_typing && !_covered) Later([this, swap] {
                    if (_swap == swap && _typing && !_covered) Cover(true);
                }, kComposited);
            } else if (role == "feed" && what == "idle") {
                Note("the feed says it has drawn again");
                if (!_typing) Later([this, swap] {
                    if (_swap == swap && !_typing) {
                        _api->ShowView(_input, false);
                        Note("typing view hidden");
                    }
                }, kComposited);
            } else if (role == "feed" && what == "shown") {   // 2.1.4: back after a picture, drawn: the screen may move on
                Note("the feed has drawn again after being hidden");
                Screen::Painted();
            }
        }

        // 2.1.4: typing in the game: the HUD view shows the open box and takes the keys Oculory sends (Typing). No UI
        // mode, so no menu opens and nothing is swapped. Over other mods' HUD views while it is typed into.
        bool CanTypeInGame() const override { return true; }
        void Raise(bool up) override
        {
            if (_canOrder && _below) _api->SetViewOrder(_feed, up ? _feedOrder : 0);
        }
        void TypeStart(const std::string& payload) override
        {
            Note("typing in the game: the HUD view takes the box");
            if (_canOrder && _below) _api->SetViewOrder(_feed, _feedOrder);
            _api->InteropCall(_feed, "cbType", payload.c_str());
        }
        void TypeStop() override
        {
            Note("typing in the game ends");
            _api->InteropCall(_feed, "cbType", "0");
            if (_canOrder && _below) _api->SetViewOrder(_feed, 0);
        }

        bool OtherUIActive() override
        {
            return _api->IsUIModeActive() && _api->GetUIModeOwner() != _mod;
        }

        // SNC:MAGELIGHT-API: the feed is already on the lowest tier (Hud); order 0 puts it under other mods' Hud views
        // too, and their panels and popups are on higher tiers. The input view (Panel) keeps its place.
        void SetBelowOthers(bool below) override
        {
            if (!_canOrder || below == _below) return;
            _below = below;
            const auto r = _api->SetViewOrder(_feed, below ? 0 : _feedOrder);
            logger::info("Magelight: feed {} ({})", below ? "under other mods' views" : "at its own place", static_cast<int>(r));
        }

    private:
        bool _canOrder = false;
        bool _below = false;
        bool _share = false, _beside = false, _pause = false;   // 2.7.2
        ViewId _keys = 0;                                       // while beside: the view that has the keyboard
        std::uint64_t _feedOrder = 0;

        ViewId MakeView(const std::string& page, const char* name, Layer layer, bool clickThrough, bool visible)
        {
            ViewDesc vd{};
            vd.size = sizeof(vd);
            vd.name = name;
            vd.htmlPath = page.c_str();
            vd.anchor = Anchor::TopLeft;
            vd.fullscreen = true;
            vd.clickThrough = clickThrough;
            vd.startVisible = visible;
            vd.layer = layer;
            vd.uiScale = 0.0f;
            ViewId id = 0;
            if (const auto r = _api->CreateViewEx(_mod, &vd, &id); r != Result::Ok || !id) {
                logger::error("Magelight: CreateViewEx({}, {}) failed: {}", name, page, _api->GetLastErrorMessage(_mod));
                return 0;
            }
            return id;
        }

        bool Listen(ViewId view, ListenerCtx* ctx)
        {
            if (_api->RegisterJSListenerEx(view, UIState::kChannel, &MagelightHost::OnListener, ctx) != Result::Ok) {
                logger::error("Magelight: listener refused on view {}: {}", view, _api->GetLastErrorMessage(_mod));
                return false;
            }
            return true;
        }

        // Back to the feed alone. 2.0.8: the input view goes once the uncovered feed has drawn (OnPainted), half a
        // second at most; at once when the feed was never covered (UI mode not entered) or is hidden anyway.
        void ShowIdle()
        {
            _typing = false;
            const auto swap = ++_swap;
            const bool wasCovered = _covered;
            if (wasCovered) Cover(false);   // hidden or not, so it is there when it comes back
            if (_hidden || !wasCovered) {
                if (!_hidden) _api->ShowView(_feed, true);
                _api->ShowView(_input, false);
                return;
            }
            _api->ShowView(_feed, true);
            Later([this, swap] {
                if (_swap == swap && !_typing) _api->ShowView(_input, false);
            });
        }

        // The feed's page hides (true) or shows again (false) everything on it.
        void Cover(bool a_on)
        {
            _covered = a_on;
            _api->InteropCall(_feed, "cbCover", a_on ? "1" : "0");
            Note(a_on ? "feed covered (the typing view shows the box)" : "feed uncovered");
        }

        // Game thread, half a second from now: the swap's fallback when a page never says it has drawn.
        template <class F>
        static void Later(F a_fn, int a_ms = 650)
        {
            Util::Spawn("Magelight swap timer", [a_fn, a_ms]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(a_ms));
                Util::Task("Magelight swap timer task", a_fn);
            });
        }
        // 2.1.4: Magelight puts a page's frame on screen a few frames after the page has drawn it (it records the frame
        // and replays it on the render thread: up to 8 frames later in Oculory.log's peaks). A swap made the moment the
        // page said it had drawn showed the other view before its new look was on screen: the box blinked out and in
        // at every Enter and every send. Now both views stay up together this long first.
        static constexpr int kComposited = 160;
        static void Note(const std::string& a_what) { Probe::Note("Oculory chatbox: " + a_what); }

        const char* RoleOf(ViewId v) const { return v == _feed ? "feed" : v == _input ? "input" : v == _browser ? "browser" : "?"; }

        // The browser lost input (an exit, or the box took it): hidden.
        // 2.7.2: the keyboard is in one of the two now.
        void Keys(ViewId a_view)
        {
            if (a_view == _keys || (a_view != _input && a_view != _browser)) return;
            _keys = a_view;
            _api->RaiseView(a_view);
            UIState::BesideKeys(a_view == _input);
        }
        void BrowserGone()
        {
            _browserAsked = false;
            if (_browser) _api->ShowView(_browser, false);
            Browser::OnUnfocused();
        }

        // Game thread (CallbackThread::GameThread).
        static void OnEvent(const EventData* ev, void* user)
        {
            auto* self = static_cast<MagelightHost*>(user);
            if (!ev || !self) return;
            if (ev->view && ev->view != self->_feed && ev->view != self->_input && (!self->_browser || ev->view != self->_browser)) return;
            switch (ev->type) {
            case Event::UIModeEntered: {
                const auto before = self->_modeView;
                self->_modeView = ev->view;
                if (self->_beside) {   // 2.7.2: it moved between the two
                    self->Keys(ev->view);
                    break;
                }
                if (ev->view == self->_input) {
                    if (before == self->_browser && self->_browser) self->BrowserGone();   // the box took it from the browser
                    self->_typing = true;
                    // 2.0.8: the feed stays until the input view has drawn the open box (OnPainted after cbFocus)
                    const auto swap = ++self->_swap;
                    Later([self, swap] {
                        if (self->_swap == swap && self->_typing && !self->_covered) self->Cover(true);
                    });
                    UIState::OnFocused();
                } else if (self->_browser && ev->view == self->_browser) {
                    self->_browserAsked = false;
                    if (before == self->_input || self->_typing) {   // the browser took it from the box
                        self->ShowIdle();
                        UIState::OnUnfocused();
                    }
                    Browser::OnFocused();
                }
                break;
            }
            case Event::UIModeExited: {
                const auto was = self->_modeView;
                self->_modeView = 0;
                if (self->_beside) {   // 2.7.2: both go
                    self->BrowserGone();
                    break;
                }
                if (self->_browser && (was == self->_browser || (was == 0 && self->_browserAsked))) {
                    self->BrowserGone();
                    if (self->_typing) {
                        self->ShowIdle();
                        UIState::OnUnfocused();
                    }
                } else {
                    self->ShowIdle();
                    UIState::OnUnfocused();
                    if (self->_browserAsked) self->BrowserGone();
                }
                break;
            }
            case Event::UIModeRefused:
                logger::info("Magelight refused UI mode: {}", ev->detail ? ev->detail : "another page holds it");
                if (self->_beside) break;   // 2.7.2: the keyboard stays where it is
                if (self->_browser && (ev->view == self->_browser || self->_browserAsked)) {
                    self->BrowserGone();
                } else {
                    self->ShowIdle();
                    UIState::OnUnfocused();
                }
                break;
            case Event::KeyFocusGained:   // 2.7.2: a click on the other one
                if (self->_beside) self->Keys(ev->view);
                break;
            case Event::ViewDomReady:
            case Event::ViewReloaded:
                self->_api->InteropCall(ev->view, "cbPing", "");   // the page answers with "ready" if it has not yet
                if (ev->view == self->_feed && self->_covered) self->_api->InteropCall(ev->view, "cbCover", "1");   // a fresh page, still covered
                break;
            case Event::ViewLoadFailed:
                logger::error("Magelight: {} page failed to load: {}", self->RoleOf(ev->view), ev->detail ? ev->detail : "");
                break;
            case Event::ConsoleMessage:
                if (ev->x >= 2) {
                    logger::error("page console ({}): {}", self->RoleOf(ev->view), ev->detail ? ev->detail : "");
                } else if (ev->x == 1) {
                    logger::warn("page console ({}): {}", self->RoleOf(ev->view), ev->detail ? ev->detail : "");
                } else {
                    logger::debug("page console ({}): {}", self->RoleOf(ev->view), ev->detail ? ev->detail : "");
                }
                break;
            case Event::RenderDead:
                logger::error("Magelight: renderer disabled for this session");
                break;
            default:
                break;
            }
        }

        // Render/page thread: copy the argument (valid only for this call) and hand it to the game thread through
        // Magelight's poster, never SKSE's AddTask (that can hang from inside a frame).
        static void OnListener(ViewId, const char* argument, void* user)
        {
            auto* ctx = static_cast<ListenerCtx*>(user);
            if (!ctx || !ctx->host) return;
            struct Job
            {
                std::string text;
                const char* role;
            };
            auto* job = new Job{ argument ? argument : "", ctx->role };
            auto run = [](void* p) {
                std::unique_ptr<Job> j(static_cast<Job*>(p));
                UIState::OnPageRaw(j->text, j->role);
            };
            if (ctx->host->_api->PostGameTask(run, job) != Result::Ok) delete job;
        }

        const MagelightApi4* _api;
        ModId _mod = 0;
        ViewId _feed = 0;
        bool _covered = false;       // game thread (2.0.8): the feed's page hides itself while the box is typed into
        std::uint32_t _swap = 0;     // game thread (2.0.8): each open and close; a fallback from an earlier one does nothing
        ViewId _input = 0;
        ViewId _browser = 0;    // 0: no browser page
        ViewId _modeView = 0;   // the view holding UI mode (game thread)
        bool _browserAsked = false;   // the browser asked for UI mode, no answer yet
        bool _typing = false;   // game thread
        bool _hidden = false;   // game thread
        ListenerCtx _feedCtx{ this, "feed" };
        ListenerCtx _inputCtx{ this, "input" };
        ListenerCtx _browserCtx{ this, "browser" };
    };
}

namespace Hosts
{
    Host* CreateMagelight()
    {
        const auto* api = RequestApi4();
        if (!api) {
            logger::info("Magelight UI not found");
            return nullptr;
        }
        if (api->hostVersionNumber < kMinHost) {
            logger::warn("Magelight UI {} is older than 0.30.1; not using it", api->hostVersion ? api->hostVersion : "?");
            return nullptr;
        }
        return new MagelightHost(api);
    }
}
