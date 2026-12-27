// The avatar studio (2.0.0): portraits of the network's people who have never been near the player, so World chat
// and Oculory show a face for everyone.
//
// Phantasm can only draw an actor whose 3D is loaded, so the studio places a temporary copy of the NPC's base far
// below the player (out of sight, and out of SkyrimNet's hearing), with its AI off and a blank name (so no name-based
// search of Oculory's or anyone's finds it), waits for its 3D, takes the Portrait and deletes the copy. The copy loads
// the NPC's own FaceGen, so the face is theirs; it wears their default outfit, so a studio portrait is retaken from
// the real NPC the next time they are near (Pictures). Leveled NPCs are skipped (a copy would roll another face), the
// gods have drawn sigils, and a creature that cannot be drawn shows its drawn emblem.
//
// - The scanner: after a save loads, a sleep or a fast travel (a loading or sleep screen closing), if more than
//   stAskOver (10) people can be taken and the player is not fighting, a window in the chatbox asks; Yes takes them
//   all at once (three copies at a time) in a window that has the input (controls off, the camera still) and shows
//   each name and portrait as it comes, then the results. The game is not paused: a copy's 3D finishes loading in the
//   world's update. A fight stops it. The SKSE menu starts it too (Pictures > Avatars).
// - In the background, otherwise, one every 90 seconds at a quiet moment (stBackground).
// - Oculory_avatars.txt (beside the SKSE logs): one row per person, where their portrait came from and the last
//   attempt's result with Phantasm's reason, written after each scan and from the menu.

#include "Oculory.h"

namespace Studio
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;

        struct Target
        {
            std::string name, role, group;
            RE::FormID base = 0;
        };
        struct Slot
        {
            Target t;
            RE::ObjectRefHandle copy;
            RE::FormID copyId = 0;
            Clock::time_point placed{}, loaded{}, asked{};
            int phase = 0;        // 0 to place, 1 waiting for its 3D, 2 shot asked, 3 answered
            int tries = 0;        // shots asked (a classic-pose answer is asked again)
            bool ok = false;
            std::string why;
        };
        struct Row
        {
            std::string name, state, why, avatar;   // state: ok, skip, fail
            int ms = 0;
        };
        enum class Mode { Off, Background, Scanner };

        std::mutex g_mx;   // the slots' answers (from Phantasm's worker threads) and the rows
        Mode g_mode = Mode::Off;
        std::deque<Target> g_queue;
        std::vector<std::shared_ptr<Slot>> g_slots;
        std::vector<Row> g_rows;                       // this scan's, newest last
        std::map<std::string, Row> g_last;             // lower-case name -> the last result this session (the report)
        std::unordered_set<RE::FormID> g_copies;
        int g_total = 0, g_okN = 0, g_skipN = 0, g_failN = 0;
        std::string g_stopWhy;
        Clock::time_point g_nextBackground{}, g_lastAsk{}, g_askAt{}, g_progressAt{}, g_scanStart{};
        bool g_asked = false;                          // the ask window is up
        bool g_shown = false;                          // the scanner window is up
        bool g_finished = false;                       // the results are up
        std::atomic<bool> g_loop{ false };

        int Setting(const char* a_key, int a_def)
        {
            const auto v = Config::Get(a_key);
            return v.is_number() ? v.get<int>() : a_def;
        }
        bool Flag(const char* a_key, bool a_def)
        {
            const auto v = Config::Get(a_key);
            return v.is_boolean() ? v.get<bool>() : a_def;
        }
        std::string Hex(RE::FormID a_id) { return std::format("{:08X}", a_id); }

        // Whether a copy of this NPC would look like them, and why not.
        std::string Refusal(const WorldChat::Person& a_p, RE::TESNPC*& a_npc)
        {
            a_npc = nullptr;
            if (a_p.group == "divine") return Pictures::HasSigil(a_p.name) ? "a god: drawn sigil" : "a god: no body to draw";
            if (!a_p.base) return "not in this game";
            auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(a_p.base);
            if (!npc) return "not in this game";
            if (npc->IsDynamicForm()) return "leveled (a copy would have another face)";
            for (RE::TESForm* t = npc->baseTemplateForm; t;) {
                if (t->Is(RE::FormType::LeveledNPC)) return "leveled (a copy would have another face)";
                auto* tn = t->As<RE::TESNPC>();
                t = tn && tn != npc ? tn->baseTemplateForm : nullptr;
            }
            a_npc = npc;
            return {};
        }

        std::vector<Target> Missing(int* a_skipped = nullptr)
        {
            std::vector<Target> out;
            int skipped = 0;
            for (const auto& p : WorldChat::Network()) {
                if (Pictures::HasOwnAvatar(p.name)) continue;
                RE::TESNPC* npc = nullptr;
                if (!Refusal(p, npc).empty()) {
                    if (p.group != "divine") ++skipped;
                    continue;
                }
                out.push_back({ p.name, p.role, p.group, p.base });
            }
            if (a_skipped) *a_skipped = skipped;
            return out;
        }

        bool Quiet()
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            if (!player || !ui || !player->Is3DLoaded() || player->IsInCombat()) return false;
            if (ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) return false;
            return true;
        }

        void Note(const Target& a_t, const std::string& a_state, const std::string& a_why, int a_ms)
        {
            Row row{ a_t.name, a_state, a_why, a_state == "ok" ? Pictures::AvatarOf(a_t.name, a_t.role) : std::string{}, a_ms };
            std::scoped_lock lock(g_mx);
            g_last[Util::Lower(a_t.name)] = row;
            if (g_mode == Mode::Scanner) {
                g_rows.push_back(row);
                (a_state == "ok" ? g_okN : a_state == "skip" ? g_skipN : g_failN)++;
                g_progressAt = Clock::now();
            }
        }

        void Remove(Slot& a_s)
        {
            if (auto ref = a_s.copy.get()) {
                ref->Disable();
                ref->SetDelete(true);
            }
            g_copies.erase(a_s.copyId);
            a_s.copy = {};
            a_s.copyId = 0;
        }

        json StateJson(const char* a_state)
        {
            std::scoped_lock lock(g_mx);
            json rows = json::array();
            const std::size_t from = g_rows.size() > 60 ? g_rows.size() - 60 : 0;
            for (std::size_t i = from; i < g_rows.size(); ++i) {
                const auto& r = g_rows[i];
                rows.push_back({ { "name", r.name }, { "state", r.state }, { "why", r.why }, { "avatar", r.avatar } });
            }
            const int done = g_okN + g_skipN + g_failN;
            json working = json::array();
            for (const auto& s : g_slots) working.push_back(s->t.name);
            return { { "state", a_state }, { "total", g_total }, { "done", done }, { "ok", g_okN }, { "skip", g_skipN }, { "fail", g_failN },
                { "rows", rows }, { "working", working }, { "stop", g_stopWhy } };
        }

        void Push(const char* a_state)
        {
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(StateJson(a_state)));
        }

        void ShowWindow(const char* a_state)
        {
            if (!UIState::IsOpen()) UIState::TryOpen();
            Push(a_state);
        }

        void Loop();

        void EnsureLoop()
        {
            if (g_loop.exchange(true)) return;
            Util::Spawn("Studio loop", []() {
                while (g_loop.load()) {
                    std::this_thread::sleep_for(150ms);
                    Util::Task("Studio tick", []() { Loop(); });
                }
            });
        }

        void Finish(const std::string& a_why)
        {
            for (auto& s : g_slots) {
                Pictures::StudioCancel(s->t.name);
                Remove(*s);
            }
            g_slots.clear();
            g_queue.clear();
            const bool scanner = g_mode == Mode::Scanner;
            g_mode = Mode::Off;
            if (scanner) {
                g_stopWhy = a_why;
                g_finished = true;
                logger::info("Studio: scan done in {} s: {} taken, {} skipped, {} failed{}", std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - g_scanStart).count(),
                    g_okN, g_skipN, g_failN, a_why.empty() ? "" : " (" + a_why + ")");
                WriteReport();
                if (g_shown) Push("done");
                WorldChat::PushPage();
            }
        }

        // Game thread, every 150 ms while the studio works.
        void Loop()
        {
            if (g_mode == Mode::Off) {
                g_loop = false;
                return;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || !player->Is3DLoaded()) return;
            if (player->IsInCombat()) {
                Finish(g_mode == Mode::Scanner ? "a fight started" : "");
                return;
            }
            const auto now = Clock::now();
            const std::size_t width = g_mode == Mode::Scanner ? static_cast<std::size_t>(std::clamp(Setting("stCopies", 3), 1, 4)) : 1;
            while (g_slots.size() < width && !g_queue.empty()) {
                auto s = std::make_shared<Slot>();
                s->t = g_queue.front();
                g_queue.pop_front();
                g_slots.push_back(s);
            }
            bool changed = false;
            for (auto it = g_slots.begin(); it != g_slots.end();) {
                auto& s = **it;
                bool done = false;
                if (s.phase == 0) {   // place the copy
                    auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(s.t.base);
                    auto ref = npc ? player->PlaceObjectAtMe(npc, false) : nullptr;
                    if (!ref) {
                        Note(s.t, "fail", "could not place a copy", 0);
                        done = true;
                    } else {
                        auto pos = player->GetPosition();
                        pos.z -= 6000.0f;
                        ref->SetPosition(pos);
                        ref->SetDisplayName(" ", true);   // a blank name: no search by name finds the copy
                        if (auto* a = ref->As<RE::Actor>()) a->EnableAI(false);
                        s.copy = ref->GetHandle();
                        s.copyId = ref->GetFormID();
                        g_copies.insert(s.copyId);
                        s.placed = now;
                        s.phase = 1;
                        auto* file = npc->GetFile(0);
                        logger::info("Studio: {} placed (base {} from {})", s.t.name, Hex(s.t.base), file ? file->GetFilename() : "?");
                    }
                } else if (s.phase == 1) {   // its 3D, then a moment for the skins to bind
                    auto ref = s.copy.get();
                    if (!ref) {
                        Note(s.t, "fail", "the copy vanished", 0);
                        done = true;
                    } else if (ref->Is3DLoaded()) {
                        if (s.loaded == Clock::time_point{}) s.loaded = now;
                        if (now - s.loaded > 700ms) {
                            auto slot = *it;
                            const bool asked = Pictures::StudioShot(s.copyId, s.t.name, [slot](bool a_ok, std::string a_why) {
                                std::scoped_lock lock(g_mx);
                                slot->ok = a_ok;
                                slot->why = std::move(a_why);
                                slot->phase = 3;
                            });
                            if (!asked) {
                                Note(s.t, "fail", "Phantasm refused the shot", 0);
                                done = true;
                            } else {
                                s.asked = now;
                                ++s.tries;
                                std::scoped_lock lock(g_mx);
                                s.phase = 2;
                            }
                        }
                    } else if (now - s.placed > 10s) {
                        Note(s.t, "fail", "its 3D never loaded", 0);
                        done = true;
                    }
                } else {
                    int phase;
                    bool ok;
                    std::string why;
                    {
                        std::scoped_lock lock(g_mx);
                        phase = s.phase;
                        ok = s.ok;
                        why = s.why;
                    }
                    const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - s.placed).count());
                    if (phase == 3 && !ok && why == "classic-pose" && s.tries < 3) {   // skins not bound yet: again in a moment
                        std::scoped_lock lock(g_mx);
                        s.phase = 1;
                        s.loaded = now + 800ms;
                    } else if (phase == 3) {
                        if (ok) logger::info("Studio: {}'s portrait taken in {} ms", s.t.name, ms);
                        else logger::info("Studio: no portrait of {} ({}, {} ms)", s.t.name, why, ms);
                        Note(s.t, ok ? "ok" : "fail", ok ? std::string{} : (why == "classic-pose" ? "drawn in the classic pose" : why), ms);
                        done = true;
                    } else if (now - s.asked > 15s) {
                        Pictures::StudioCancel(s.t.name);
                        Note(s.t, "fail", "timed-out", ms);
                        done = true;
                    }
                }
                if (done) {
                    Remove(s);
                    it = g_slots.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
            if (changed && g_mode == Mode::Scanner && g_shown) Push("run");
            if (changed) WorldChat::PushPage();
            if (g_slots.empty() && g_queue.empty()) Finish({});
        }

        class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (a_e && !a_e->opening && (a_e->menuName == RE::LoadingMenu::MENU_NAME || a_e->menuName == RE::SleepWaitMenu::MENU_NAME))
                    g_askAt = Clock::now() + 4s;   // after a load, a fast travel or a rest: ask in a moment (Tick)
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Init()
    {
        static MenuSink sink;
        if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&sink);
    }

    bool IsCopy(RE::FormID a_id) { return a_id && g_copies.contains(a_id); }
    bool Busy() { return g_mode != Mode::Off; }

    json Status()
    {
        int skipped = 0;
        const auto missing = Missing(&skipped);
        json s = StateJson(g_mode == Mode::Scanner ? "run" : g_finished ? "done" : "idle");
        s["missing"] = missing.size();
        s["skipped"] = skipped;
        s["ready"] = Pictures::StudioReady();
        s["paused"] = g_mode == Mode::Scanner && RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused() && Clock::now() - g_progressAt > 3s;
        return s;
    }

    // The scanner, from the ask window's Yes or the menu's button. Game thread.
    bool Start(bool a_fromMenu)
    {
        if (!Pictures::StudioReady()) return false;
        if (g_mode == Mode::Scanner) return true;
        for (auto& s : g_slots) {   // a background shot in progress gives way
            Pictures::StudioCancel(s->t.name);
            Remove(*s);
        }
        g_slots.clear();
        const auto missing = Missing();
        g_queue.assign(missing.begin(), missing.end());
        {
            std::scoped_lock lock(g_mx);
            g_rows.clear();
            g_total = static_cast<int>(g_queue.size());
            g_okN = g_skipN = g_failN = 0;
        }
        g_stopWhy.clear();
        g_finished = false;
        g_asked = false;
        g_scanStart = g_progressAt = Clock::now();
        if (g_queue.empty()) {
            g_shown = !a_fromMenu;
            g_finished = true;
            if (g_shown) ShowWindow("done");
            return true;
        }
        g_mode = Mode::Scanner;
        logger::info("Studio: scanning {} portrait(s){}", g_total, a_fromMenu ? " (from the menu)" : "");
        g_shown = !a_fromMenu || !(RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused());
        if (g_shown) ShowWindow("run");
        EnsureLoop();
        return true;
    }

    void Stop()
    {
        if (g_mode == Mode::Scanner) Finish("stopped");
    }

    // The page: the ask window's answer, Stop, and OK on the results.
    void OnPage(const std::string& a_cmd, const std::string& a_arg)
    {
        if (a_cmd == "scanAnswer") {
            g_asked = false;
            if (a_arg == "yes") {
                Start(false);
            } else {
                logger::info("Studio: the scan was declined");
                if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
                UIState::Close();
            }
        } else if (a_cmd == "scanStop") {
            Stop();
        } else if (a_cmd == "scanClose") {
            g_shown = false;
            g_finished = false;
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
            UIState::Close();
        }
    }

    // The box lost the input (Escape, a menu): the ask counts as No, a scan in its window stops.
    void OnBoxClosed()
    {
        if (g_asked) {
            g_asked = false;
            logger::info("Studio: the ask window was closed; no scan");
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
        }
        if (g_mode == Mode::Scanner && g_shown) Stop();
        if (g_shown) {
            g_shown = false;
            g_finished = false;
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
        }
    }

    // Game thread, once a second (World chat's tick): the ask after a load or rest, the background trickle, and the
    // scanner window when the menu that started a scan closes.
    void Tick()
    {
        if (!Pictures::StudioReady() || !Flag("wcAvatars", true)) return;
        const auto now = Clock::now();
        if (g_mode == Mode::Scanner && !g_shown && Quiet()) {   // started from the SKSE menu: the window once the game runs
            g_shown = true;
            ShowWindow("run");
        }
        if (g_mode != Mode::Off || g_asked || g_shown) return;
        if (g_askAt != Clock::time_point{} && now >= g_askAt) {
            g_askAt = {};
            const int over = std::clamp(Setting("stAskOver", 10), 1, 500);
            if (Flag("stAsk", true) && Quiet() && (g_lastAsk == Clock::time_point{} || now - g_lastAsk > 30min)) {
                int skipped = 0;
                const auto missing = Missing(&skipped);
                if (static_cast<int>(missing.size()) > over) {
                    g_lastAsk = now;
                    g_asked = true;
                    {
                        std::scoped_lock lock(g_mx);
                        g_rows.clear();
                        g_total = static_cast<int>(missing.size());
                        g_okN = g_skipN = g_failN = 0;
                    }
                    logger::info("Studio: {} portrait(s) can be taken ({} cannot); asking", missing.size(), skipped);
                    ShowWindow("ask");
                    return;
                }
            }
        }
        if (Flag("stBackground", true) && now >= g_nextBackground && Quiet() && !UIState::IsOpen()) {
            g_nextBackground = now + 90s;
            auto missing = Missing();
            if (!missing.empty()) {
                g_queue.assign(missing.begin(), missing.begin() + 1);
                g_mode = Mode::Background;
                EnsureLoop();
            }
        }
    }

    // Oculory_avatars.txt beside the SKSE logs: everyone of the network, where their portrait came from, and the last
    // attempt this session.
    std::string WriteReport()
    {
        auto dir = SKSE::log::log_directory();
        if (!dir) return {};
        const auto path = *dir / "Oculory_avatars.txt";
        std::ostringstream o;
        o << "Oculory " << PLUGIN_VERSION_MAJOR << '.' << PLUGIN_VERSION_MINOR << '.' << PLUGIN_VERSION_PATCH << " avatar report\n";
        const auto pv = Pictures::PhantasmVersion();
        o << "Phantasm: " << (pv ? std::format("{}.{}.{}", pv / 10000, pv / 100 % 100, pv % 100) : std::string("not found")) << "\n";
        o << "Columns: name | group | base form | plugin | race | portrait (real: taken near them; studio: from a copy; sigil: drawn god; emblem: drawn creature; none) | last attempt this session\n\n";
        int counts[5] = {};
        for (const auto& p : WorldChat::Network()) {
            RE::TESNPC* npc = nullptr;
            const auto refusal = Refusal(p, npc);
            auto* base = p.base ? RE::TESForm::LookupByID<RE::TESNPC>(p.base) : nullptr;
            const auto* file = base ? base->GetFile(0) : nullptr;
            std::string race = "?";
            if (base && base->race) race = base->race->GetFormEditorID() && *base->race->GetFormEditorID() ? base->race->GetFormEditorID() : base->race->GetName();
            const auto source = Pictures::AvatarSource(p.name, p.role);
            counts[source == "real" ? 0 : source == "studio" ? 1 : source == "sigil" ? 2 : source == "emblem" ? 3 : 4]++;
            std::string last = "-";
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_last.find(Util::Lower(p.name)); it != g_last.end())
                    last = it->second.state + (it->second.why.empty() ? "" : " (" + it->second.why + ")") + (it->second.ms ? std::format(" {} ms", it->second.ms) : "");
            }
            if (last == "-" && !refusal.empty() && source == "none") last = "cannot: " + refusal;
            o << p.name << " | " << p.group << " | " << (p.base ? Hex(p.base) : std::string("-")) << " | " << (file ? file->GetFilename() : "-") << " | " << race << " | " << source
              << " | " << last << "\n";
        }
        o << "\nTotals: " << counts[0] << " real, " << counts[1] << " studio, " << counts[2] << " sigil, " << counts[3] << " emblem, " << counts[4] << " none\n";
        try {
            std::ofstream(path, std::ios::trunc) << o.str();
        } catch (...) {
            return {};
        }
        logger::info("Studio: avatar report written ({})", path.filename().string());
        return path.string();
    }
}
