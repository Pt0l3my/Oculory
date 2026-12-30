// Parties and faction chat (2.0.0), as in World of Warcraft.
//
// - The player's party: the player and their followers, always (followers join it on their own, whatever the size
//   limit); others join by invitation. An NPC who joins it becomes a SeverActions tag-along (its casual follow: a follow
//   seat with no roster entry, not a companion) and turns up near the player at the next load screen or sleep if they
//   are not about. A kick or the player leaving ends that follow. Without SeverActions they only join the party.
// - NPC parties: groups NPCs form among themselves for company and talk; nobody moves in the world for them.
// - Invites: the player invites an NPC (the name menu, /invite), who answers in character (the 'answer' turn). NPCs
//   invite the player (ptNpcInvitePlayer) and each other (ptNpcInviteNpc) in the 'groups' turn. An invite to the player
//   shows a dialog in the middle of the screen with its sound: "<name> invites you to a group", or, when the player
//   already has a party, WoW's "<name> tried to invite you to a group: invite them to yours?". It runs out in 60 s.
// - Size: ptMaxPlayer for the player's party, ptMaxNpc for NPCs' (5 each). A party already over the limit stays whole;
//   the page shows a warning on the player's card and offers to raise the limit to its size; no one more is invited.
// - Names: a party may have a name (the player: /pname; NPCs choose one); a named party can be public (/ppublic on),
//   and then its name shows beside its members' names everywhere.
// - Party chat (/p) and faction chat (/f): the player's party talks among itself, and the people of each faction the
//   player belongs to (by badge) in its own chat. Other parties' chat and invites between others show to the player
//   only with ptSeeOtherParties and ptSeeInvites. Party and faction lines are private: their members recall them in a
//   talk (Recall), no one else.
// Turns go to SkyrimNet's custom prompt oculory_party on World chat's LLM row.

#include "Oculory.h"
#include "RecallCore.h"
#include "PublicAPI.h"

namespace Party
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;

        struct Group
        {
            std::uint32_t id = 0;
            std::string name;
            bool pub = false;
            std::string leader;                 // "" the player (the player's party)
            std::vector<std::string> members;   // without the player
        };
        struct Said
        {
            std::uint32_t party = 0;   // a party line's party, else 0
            std::string faction;       // a faction line's badge id
            std::string who;           // "" the player
            std::string text;
            std::int64_t ms = 0;       // 2.1.6: when it was said (this session's lines)
        };
        struct Pending
        {
            std::uint32_t id = 0;
            std::string from;
            std::uint32_t party = 0;   // the inviter's party (0: none yet)
            bool back = false;         // the player has a party: "invite them to yours?"
            Clock::time_point until{};
        };

        std::mutex g_mx;   // everything below; never held while calling into WorldChat (whose lock may call in here)
        Group g_mine{ 1 };                        // the player's party
        std::vector<Group> g_npc;                 // NPC parties
        std::uint32_t g_nextId = 2;
        std::set<std::string> g_invited;          // lower-case: joined the player's party by invitation (not followers)
        std::set<std::string> g_arrive;           // lower-case: to bring near the player at the next load or sleep
        std::set<std::string> g_asked;            // lower-case: invited by the player, their answer on its way
        std::deque<Said> g_said;                  // party and faction lines, the last 240
        std::optional<Pending> g_pending;         // an invite to the player
        std::uint32_t g_nextInvite = 1;
        bool g_warned = false;                    // the over-limit warning was given this session
        std::string g_faction;                    // the faction /f writes to (a badge id; "" the first)
        Clock::time_point g_nextChat{}, g_nextFaction{}, g_nextGroups{};
        Clock::time_point g_nextPlayerInvite{};   // 2.1.1: no invitation to the player before this (ptPlayerInviteMinutes)
        std::atomic<bool> g_busy{ false };
        std::atomic<bool> g_loadDone{ false };    // a load screen or a sleep just ended
        // Faction ranks (refreshed every two minutes on the game thread): lower-case name -> "Arch-Mage of the College of
        // Winterhold" or "Journeyman of the College..."; the player's under "".
        std::map<std::string, std::string> g_rank;
        json g_playerRanks = json::array();
        std::map<std::string, std::string> g_leaders;   // badge -> leader's name ("" the player)
        Clock::time_point g_nextRanks{};

        std::string Key(const std::string& a_s) { return Util::Lower(Util::Trim(a_s)); }
        bool Flag(const char* a_key, bool a_default)
        {
            const auto v = Config::Get(a_key);
            return v.is_boolean() ? v.get<bool>() : a_default;
        }
        int Num(const char* a_key, int a_default, int a_lo, int a_hi)
        {
            const auto v = Config::Get(a_key);
            return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_default, a_lo, a_hi);
        }
        std::string Enc(const std::string& a_s)
        {
            std::string out;
            for (const char c : a_s) {
                if (c == '%') out += "%25";
                else if (c == '|') out += "%7C";
                else out += c;
            }
            return out;
        }
        bool Has(const std::vector<std::string>& a_list, const std::string& a_name)
        {
            const auto k = Key(a_name);
            return std::any_of(a_list.begin(), a_list.end(), [&](const std::string& n) { return Key(n) == k; });
        }
        Group* NpcParty(std::uint32_t a_id)
        {
            for (auto& g : g_npc) {
                if (g.id == a_id) return &g;
            }
            return nullptr;
        }
        Group* NpcPartyOf(const std::string& a_name)
        {
            for (auto& g : g_npc) {
                if (Has(g.members, a_name) || Key(g.leader) == Key(a_name)) return &g;
            }
            return nullptr;
        }
        void Remove(std::vector<std::string>& a_list, const std::string& a_name)
        {
            const auto k = Key(a_name);
            std::erase_if(a_list, [&](const std::string& n) { return Key(n) == k; });
        }

        // ---- the world: actors, SeverActions' tag-along, sounds ------------------------------------------------------
        RE::Actor* ActorNamed(const std::string& a_name)
        {
            const auto key = Key(a_name);
            if (key.empty()) return nullptr;
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                for (auto* arr : { &lists->highActorHandles, &lists->middleHighActorHandles, &lists->lowActorHandles }) {
                    for (auto& h : *arr) {
                        auto a = h.get();
                        if (!Util::Gone(a.get()) && a->GetName() && Key(Util::GameText(a->GetName())) == key) return a.get();
                    }
                }
            }
            for (const auto& r : WorldChat::Roster()) {   // not loaded: a unique NPC's one reference
                if (Key(r.name) != key || !r.base) continue;
                if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(r.base)) return npc->GetUniqueActor();
            }
            return nullptr;
        }
        // 2.1.4: why someone can't write in a chat or answer now (asleep, unconscious, in a fight...), or nullptr
        const char* AwayWhy(const std::string& a_name)
        {
            if (const char* why = Util::Unavailable(ActorNamed(a_name))) return why;
            return Sandbox::Away(a_name);   // 2.1.6: near you, and the device can't be in their hand
        }
        // those of a_names who can write now; the others, with why, into a_away
        std::vector<std::string> Awake(const std::vector<std::string>& a_names, json* a_away = nullptr)
        {
            std::vector<std::string> out;
            for (const auto& n : a_names) {
                if (const char* why = AwayWhy(n)) {
                    if (a_away) a_away->push_back({ { "name", n }, { "why", why } });
                } else {
                    out.push_back(n);
                }
            }
            return out;
        }
        RE::TESQuest* SeverQuest()
        {
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!dh || !dh->LookupModByName("SeverActions.esp")) return nullptr;
            return dh->LookupForm<RE::TESQuest>(0x000D62, "SeverActions.esp");   // the SeverActions quest
        }
        // SeverActions_Follow.StartFollowing / StopFollowing on its quest: the tag-along's casual follow.
        bool Sever(const char* a_fn, RE::Actor* a_actor)
        {
            auto* quest = SeverQuest();
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!quest || !vm || !a_actor) return false;
            auto* policy = vm->GetObjectHandlePolicy();
            if (!policy) return false;
            const auto handle = policy->GetHandleForObject(RE::TESQuest::FORMTYPE, quest);
            if (handle == policy->EmptyHandle()) return false;
            auto* args = RE::MakeFunctionArguments(static_cast<RE::Actor*>(a_actor));
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
            const bool ok = vm->DispatchMethodCall(handle, "SeverActions_Follow", a_fn, args, none);
            logger::info("Party: SeverActions {} for {}{}", a_fn, Util::GameText(a_actor->GetName()), ok ? "" : " (refused)");
            return ok;
        }
        bool Near(RE::Actor* a_actor, float a_range)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            return a_actor && player && a_actor->Is3DLoaded() && a_actor->GetParentCell() && player->GetParentCell() &&
                   a_actor->GetWorldspace() == player->GetWorldspace() && a_actor->GetPosition().GetDistance(player->GetPosition()) < a_range;
        }
        // Game thread: a new member of the player's party falls in behind (or turns up at the next load if far off).
        // 2.3.0: someone joined a group: 25 points, and for whoever leads one that is full now 3 renown and 100 points
        void Joined(const std::string& a_who, const Group& a_g, int a_max)
        {
            Ledger::Count(a_who, "parties");
            Ledger::Took(a_who, 0, 25, "joining a party");
            if (static_cast<int>(a_g.members.size()) + 1 < a_max) return;
            const auto lead = a_g.id == 1 ? std::string{} : a_g.leader;
            if (!Ledger::Once(lead, std::format("full:{}", a_g.id))) return;
            Ledger::Count(lead, "led");
            Ledger::Took(lead, 3, 100, "leading a full party");
        }
        void Join(const std::string& a_name)
        {
            auto* actor = ActorNamed(a_name);
            if (!actor || actor->IsDead()) return;
            if (actor->IsPlayerTeammate()) return;   // already following
            if (Near(actor, 3000.0f)) {
                Sever("StartFollowing", actor);
            } else {
                std::scoped_lock lock(g_mx);
                g_arrive.insert(Key(a_name));
                logger::info("Party: {} will join you at the next load screen or rest", a_name);
            }
        }
        void Part(const std::string& a_name)
        {
            {
                std::scoped_lock lock(g_mx);
                g_arrive.erase(Key(a_name));
            }
            if (auto* actor = ActorNamed(a_name); actor && !actor->IsDead()) Sever("StopFollowing", actor);
        }
        void Arrivals()
        {
            std::vector<std::string> list;
            {
                std::scoped_lock lock(g_mx);
                list.assign(g_arrive.begin(), g_arrive.end());
                g_arrive.clear();
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            for (const auto& key : list) {
                auto* actor = ActorNamed(key);
                if (!actor || actor->IsDead() || !player) continue;
                if (!Near(actor, 3000.0f)) {
                    const float yaw = player->GetAngleZ();
                    actor->MoveTo(player);
                    actor->SetPosition(player->GetPosition() - RE::NiPoint3{ std::sin(yaw), std::cos(yaw), 0.0f } * 150.0f, true);
                }
                Sever("StartFollowing", actor);
                logger::info("Party: {} catches up with you", Util::GameText(actor->GetName()));
            }
        }
        void Chime()
        {
            auto* audio = RE::BSAudioManager::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!audio || !player) return;
            static RE::BSSoundHandle s_handle;
            if (Util::SoundFromFile(s_handle, "Sound\\FX\\Oculory\\party_invite.wav")) {   // 2.1.1: data-relative, priority 128
                if (auto* root = player->Get3D(false)) s_handle.SetObjectToFollow(root);
                s_handle.SetVolume(0.8f);
                s_handle.Play();
            }
        }

        // ---- what the page and others see ---------------------------------------------------------------------------
        int MaxPlayer() { return Num("ptMaxPlayer", 5, 2, 40); }
        int MaxNpc() { return Num("ptMaxNpc", 5, 2, 40); }
        // 2.3.0: party and faction lines as the page got them, kept with the save and put back after a load (Restore)
        struct Shown
        {
            std::string cat, who, text, target;
            std::int64_t ms = 0;
        };
        std::mutex g_shownMx;
        std::deque<Shown> g_shown;
        void Line(const char* a_cat, const std::string& a_who, const std::string& a_text, const std::string& a_target)
        {
            Chat::Add(a_cat, a_who, a_text, a_target);
            if (a_target == "sys") return;
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            std::scoped_lock lock(g_shownMx);
            g_shown.push_back({ a_cat, a_who, a_text, a_target, ms });
            const auto keep = static_cast<std::size_t>(Config::HistoryLines()) * 2;   // party and faction together
            while (g_shown.size() > keep) g_shown.pop_front();
        }
        void Notice(const std::string& a_text) { Line("party", "", a_text, "sys"); }
        void PushNow();
        void Keep(Said a_s)   // g_mx held
        {
            if (!a_s.ms) a_s.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            Ledger::Count(a_s.who, a_s.faction.empty() ? "party_lines" : "faction_lines");   // 2.3.0; 2.6.4: yours too ("" is you: they were left out)
            g_said.push_back(std::move(a_s));
            while (g_said.size() > 240) g_said.pop_front();
        }
        // A party line on the page: "p:<id>[:you]|n=<name>[|mine]".
        void ShowParty(const Group& a_g, const std::string& a_who, const std::string& a_text, bool a_mine)
        {
            Line("party", a_who.empty() ? Util::PlayerName() : a_who, a_text,
                "p:" + std::to_string(a_g.id) + (a_who.empty() ? ":you" : "") + "|n=" + Enc(a_g.name) + (a_mine ? "|mine" : ""));
        }
        void ShowFaction(const std::string& a_faction, const std::string& a_who, const std::string& a_text)
        {
            const auto catalog = Flare::BadgeCatalog();
            const auto label = catalog.contains(a_faction) ? catalog[a_faction].value("label", a_faction) : a_faction;
            Line("faction", a_who.empty() ? Util::PlayerName() : a_who, a_text, "f:" + a_faction + (a_who.empty() ? ":you" : "") + "|n=" + Enc(label));
        }

        // ---- lines one by one (2.0.4) --------------------------------------------------------------------------------
        // A party or faction turn's lines (up to three) came all at once. With ptPace they come one by one, as World's do:
        // the first a moment after the turn (a few seconds when it answers you), each next ptPaceMin to ptPaceMax seconds
        // after the one before, and the next turn's lines after the last of these in the same chat. In your party during
        // a fight (you in combat, or sneaking with an enemy near: ptCombatQuick), they come a second or two apart, as
        // quick call-outs. A writer near you takes the slate out first, and the line comes when they have typed it.
        struct Staged
        {
            Clock::time_point at;
            int kind = 0;              // 0 the player's party, 1 an NPC party, 2 a faction
            Group g;                   // kind 1: the party (kind 0 reads the player's party when it shows)
            std::string faction;       // kind 2
            std::string who, text;
            bool waited = false;       // held once for its writer to type it
            bool quick = false;        // a fight's call-out: no slate
            bool typed = false;        // 2.1.6 (wcPhysical): being typed on the device in their hand
            Clock::time_point held{};  // 2.1.6: waiting for it to be there since then
        };
        std::deque<Staged> g_staged;                              // g_mx; in time order
        std::map<std::string, Clock::time_point> g_channelLast;   // g_mx; "p<id>" or "f<badge>": its last staged line

        float Rand(float a_lo, float a_hi)
        {
            static std::mt19937 rng{ std::random_device{}() };
            return std::uniform_real_distribution<float>(a_lo, std::max(a_lo, a_hi))(rng);
        }
        Clock::duration Secs(float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); }
        // The player in a fight: in combat, or sneaking with someone hostile and alive within about 35 m.
        bool InAFight()
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) return false;
            if (player->IsInCombat()) return true;
            if (!player->IsSneaking()) return false;
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) return false;
            for (auto& h : lists->highActorHandles) {
                auto a = h.get();
                if (!a || a->IsDead() || !a->Is3DLoaded() || Util::Gone(a.get())) continue;
                if (a->GetPosition().GetDistance(player->GetPosition()) > 2500.0f) continue;
                if (a->IsHostileToActor(player)) return true;
            }
            return false;
        }
        std::string Channel(int a_kind, const Group& a_g, const std::string& a_faction)
        {
            return a_kind == 2 ? "f" + a_faction : "p" + std::to_string(a_kind == 0 ? 1u : a_g.id);
        }
        void Show(const Staged& a_s)
        {
            Group g = a_s.g;
            {
                std::scoped_lock lock(g_mx);
                if (a_s.kind == 0) g = g_mine;
                Keep({ a_s.kind == 2 ? 0u : g.id, a_s.kind == 2 ? a_s.faction : std::string{}, a_s.who, a_s.text });
            }
            // 2.1.5: the line as a banner on the live screens of the party's others
            if (a_s.kind != 2) {
                const auto where = g.name.empty() ? std::string("party") : g.name;
                for (const auto& m : g.members) {
                    if (Key(m) != Key(a_s.who)) LiveScreens::Notify(m, a_s.who, a_s.text, where);
                }
            }
            if (a_s.kind == 0) ShowParty(g, a_s.who, a_s.text, true);
            else if (a_s.kind == 1) {
                if (Flag("ptSeeOtherParties", false)) ShowParty(g, a_s.who, a_s.text, false);
            } else {
                ShowFaction(a_s.faction, a_s.who, a_s.text);
            }
            if (a_s.kind != 1 || Flag("ptSeeOtherParties", false)) {
                Activity::Note(a_s.who, std::format("wrote in {} chat: \"{}\"", a_s.kind == 2 ? a_s.faction + " faction" : g.name.empty() ? std::string("party") : "party " + g.name, a_s.text));
                Slate::Posted(a_s.who, a_s.text);
                // 2.1.4: SkyrimNet events: a line of party or faction chat by someone in the loaded world
                OcEvents::NoteNamed(a_s.who, "post", std::format("{} wrote in the {} chat on their resonator: \"{}\"", a_s.who,
                    a_s.kind == 2 ? a_s.faction + " faction" : g.name.empty() ? std::string("party") : g.name + " party", Util::Utf8Prefix(a_s.text, 240)), {}, RecallCore::KeyOf(a_s.who, a_s.text));
            }
        }
        // Game thread (an answer's callback): a turn's lines, one by one or all now.
        void Stage(int a_kind, const Group& a_g, const std::string& a_faction, const std::vector<std::string>& a_who,
            const std::vector<std::string>& a_lines, bool a_answer)
        {
            const auto now = Clock::now();
            if (!Flag("ptPace", true)) {
                for (std::size_t i = 0; i < a_lines.size(); ++i) Show({ now, a_kind, a_g, a_faction, a_who[i], a_lines[i] });
                return;
            }
            const bool quick = a_kind == 0 && Flag("ptCombatQuick", true) && InAFight();
            const float lo = static_cast<float>(Num("ptPaceMin", 4, 1, 120)), hi = std::max(lo, static_cast<float>(Num("ptPaceMax", 15, 1, 300)));
            std::scoped_lock lock(g_mx);
            const auto key = Channel(a_kind, a_g, a_faction);
            auto t = now + Secs(quick ? Rand(0.3f, 1.2f) : a_answer ? Rand(2.0f, 5.0f) : Rand(0.0f, 2.0f));
            if (const auto it = g_channelLast.find(key); it != g_channelLast.end() && it->second > now) t = std::max(t, it->second + Secs(quick ? Rand(1.0f, 3.0f) : Rand(lo, hi)));
            for (std::size_t i = 0; i < a_lines.size(); ++i) {
                if (i > 0) t += Secs(quick ? Rand(1.0f, 3.0f) : Rand(lo, hi));
                Staged st{ t, a_kind, a_g, a_faction, a_who[i], a_lines[i] };
                st.quick = quick;
                const auto at = std::upper_bound(g_staged.begin(), g_staged.end(), t, [](const Clock::time_point& x, const Staged& y) { return x < y.at; });
                g_staged.insert(at, std::move(st));
            }
            g_channelLast[key] = t;
        }
        // Game thread, from Tick: the lines due now (a writer near you types theirs first).
        void PostStaged()
        {
            const auto now = Clock::now();
            std::vector<Staged> due;
            {
                std::scoped_lock lock(g_mx);
                while (!g_staged.empty() && g_staged.front().at <= now) {
                    due.push_back(std::move(g_staged.front()));
                    g_staged.pop_front();
                }
            }
            const bool physical = Slate::Physical();
            for (auto& d : due) {
                std::optional<Clock::time_point> until;
                if (physical && !d.who.empty() && Key(d.who) != Key(Util::PlayerName())) {   // 2.1.6: with the device in hand, or not at all
                    if (d.typed && Sandbox::HasOut(d.who)) {
                        Show(d);
                        continue;
                    }
                    d.typed = false;
                    const auto use = Sandbox::Reach(d.who);
                    if (use == Sandbox::Use::Far) {
                        Show(d);
                        continue;
                    }
                    if (use == Sandbox::Use::Ready) {
                        const auto where = d.kind == 2 ? d.faction : d.g.name.empty() ? std::string("Party") : "Party: " + d.g.name;
                        until = Slate::BeginPost(d.who, d.text, 0, {}, where);
                        d.typed = until && *until > now;
                    }
                    if (!d.typed) {
                        if (d.held == Clock::time_point{} || Util::GameHalted()) d.held = now;
                        if (now - d.held > 3min) {
                            Activity::Note(d.who, "never got to write in the chat: something kept the device away for three minutes");
                            continue;
                        }
                        until = now + 1500ms;
                    }
                }
                if (until || !d.waited && !d.quick && (d.kind != 1 || Flag("ptSeeOtherParties", false)) && !Slate::Typing(d.who)) {
                    d.waited = true;
                    const auto where = d.kind == 2 ? d.faction : d.g.name.empty() ? std::string("Party") : "Party: " + d.g.name;   // 2.1.5
                    if (const auto at = until ? until : Slate::BeginPost(d.who, d.text, 0, {}, where); at && *at > now) {
                        const auto shift = *at - d.at;
                        std::scoped_lock lock(g_mx);
                        const auto key = Channel(d.kind, d.g, d.faction);
                        for (auto& q : g_staged) {
                            if (Channel(q.kind, q.g, q.faction) == key) q.at += shift;
                        }
                        if (auto it = g_channelLast.find(key); it != g_channelLast.end()) it->second += shift;
                        d.at = *at;
                        const auto pos = std::upper_bound(g_staged.begin(), g_staged.end(), d.at, [](const Clock::time_point& x, const Staged& y) { return x < y.at; });
                        g_staged.insert(pos, std::move(d));
                        std::stable_sort(g_staged.begin(), g_staged.end(), [](const Staged& a, const Staged& b) { return a.at < b.at; });
                        continue;
                    }
                }
                Show(d);
            }
        }

        // ---- the LLM ------------------------------------------------------------------------------------------------
        std::string Row() { return SnLink::Row(); }   // 2.0.8: Oculory's own row (was oculory_world_chat); 2.1.4: SnLink
        json Who(const std::vector<WorldChat::RosterRow>& a_roster, const std::string& a_name)
        {
            for (const auto& r : a_roster) {
                if (Key(r.name) == Key(a_name)) return { { "name", r.name }, { "role", r.role }, { "faction", r.badge } };
            }
            return { { "name", a_name }, { "role", "" }, { "faction", "" } };
        }
        // 2.1.1: a party's name as the model wrote it, made a name: "->", "-", ">", quotes and "none" round it are taken off
        // (the old prompt's "<its name, or -> |" came back as "->" or "Ditch Crew ->"); what is left empty is no name.
        std::string CleanPartyName(std::string a_name)
        {
            a_name = Util::Trim(a_name);
            bool changed = true;
            while (changed && !a_name.empty()) {
                changed = false;
                for (const char* tail : { "->", "-", ">", "\"", "'", "*" }) {
                    const std::size_t n = std::strlen(tail);
                    if (a_name.size() >= n && a_name.compare(a_name.size() - n, n, tail) == 0) {
                        a_name = Util::Trim(a_name.substr(0, a_name.size() - n));
                        changed = true;
                    }
                }
                for (const char* head : { "\"", "'", "*" }) {
                    if (!a_name.empty() && a_name.rfind(head, 0) == 0) {
                        a_name = Util::Trim(a_name.substr(1));
                        changed = true;
                    }
                }
            }
            const auto low = Util::Lower(a_name);
            if (low == "none" || low == "no name" || low == "(unnamed)" || low == "unnamed" || low == "n/a") return {};
            return Util::Utf8Prefix(a_name, 40);
        }
        // 2.1.1: "From Joric" / "To Hesta": the old prompt's labels copied in front of a name (48 of 50 invitations)
        std::string CleanInviteName(std::string a_name)
        {
            a_name = Util::Trim(a_name);
            for (const char* label : { "from ", "to " }) {
                if (Util::Lower(a_name).rfind(label, 0) == 0) a_name = Util::Trim(a_name.substr(std::strlen(label)));
            }
            while (!a_name.empty() && (a_name.front() == '"' || a_name.front() == '\'' || a_name.front() == '*')) a_name = Util::Trim(a_name.substr(1));
            while (!a_name.empty() && (a_name.back() == '"' || a_name.back() == '\'' || a_name.back() == '*')) a_name = Util::Trim(a_name.substr(0, a_name.size() - 1));
            return a_name;
        }
        // 2.1.1: the member a written name means: the whole name, else the start of exactly one member's name ("Hesta" for
        // "Hesta the Tall"; 41 of 120 party lines were dropped for it), as World chat reads names. "" none.
        std::string MemberNamed(const std::vector<std::string>& a_allowed, const std::string& a_name)
        {
            const auto key = Key(a_name);
            if (key.empty()) return {};
            for (const auto& n : a_allowed) {
                if (Key(n) == key) return n;
            }
            std::string found;
            int count = 0;
            for (const auto& n : a_allowed) {
                const auto k = Key(n);
                if (k.rfind(key + " ", 0) == 0 || key.rfind(k + " ", 0) == 0) {
                    found = n;
                    ++count;
                }
            }
            return count == 1 ? found : std::string{};
        }

        std::vector<std::string> ParseLines(const std::string& a_text, const std::vector<std::string>& a_allowed, std::size_t a_max,
            std::vector<std::string>& a_who)
        {
            std::vector<std::string> out;
            std::istringstream in(a_text);
            std::string line;
            while (std::getline(in, line) && out.size() < a_max) {
                line = Util::Trim(line);
                if (line.empty()) continue;
                if (line.front() == '[') {   // "[Party] Name: text"
                    if (const auto e = line.find(']'); e != std::string::npos) line = Util::Trim(line.substr(e + 1));
                }
                const auto colon = line.find(':');
                if (colon == std::string::npos || colon == 0 || colon > 60) continue;
                const auto name = Util::Trim(line.substr(0, colon));
                auto text = Util::Trim(line.substr(colon + 1));
                if (text.size() >= 2 && text.front() == '"' && text.back() == '"') text = text.substr(1, text.size() - 2);
                text = WorldChat::CleanText(text);   // 2.1.1: runs of one sign shortened (a reply that looped), whole signs at 400 bytes
                const auto member = MemberNamed(a_allowed, name);
                if (text.empty() || member.empty()) {
                    if (!text.empty()) logger::debug("Party: dropped a line from '{}', who is not among its writers", name);
                    continue;
                }
                a_who.push_back(member);
                out.push_back(text);
            }
            return out;
        }
        void Ask(json a_ctx, std::function<void(std::string)> a_done)
        {
            if (!PublicSendCustomPromptToLLM) return;
            g_busy = true;
            const auto kind = a_ctx.value("kind", std::string{});
            a_ctx["player_name"] = Util::PlayerName();
            if (const auto said = Util::JStr(a_ctx, "said"); !said.empty()) a_ctx["earlier"] = WorldChat::Earlier(said);   // 2.6.5: what World had on it
            const auto nsfw = Config::Get("wcNsfw");
            a_ctx["nsfw"] = nsfw.is_boolean() && nsfw.get<bool>();
            const auto row = Row();
            logger::info("Party: {} turn (LLM row '{}')", kind, row);
            const bool queued = PublicSendCustomPromptToLLM("oculory_party", row.c_str(), Util::Dump(a_ctx).c_str(), [a_done, kind](const char* a_response, int a_success) {
                const std::string text = a_response ? a_response : "";
                g_busy = false;
                if (!a_success) {
                    logger::warn("Party: the {} turn failed: {}", kind, text.substr(0, 300));
                    SnLink::RowFailed(text);
                    return;
                }
                Util::RunOnGameThread([a_done, text]() { Util::Safely("A party turn's answer", [&] { a_done(text); }); });
            });
            if (!queued) {
                g_busy = false;
                logger::warn("Party: SkyrimNet did not take the {} turn", kind);
            }
        }

        // 2.1.4 (Who knows whom): how the people of a chat know each other, as Oculory keeps it: the pairs that do (at most
        // 20), [{a, b, how}]. A faction's own "fellow" tie goes without saying in its chat.
        json Ties(const std::vector<std::string>& a_names, bool a_skipFellow = false)
        {
            json out = json::array();
            if (!Flag("wcFamiliarity", true)) return out;
            for (std::size_t i = 0; i < a_names.size(); ++i) {
                for (std::size_t j = i + 1; j < a_names.size(); ++j) {
                    const auto t = Familiarity::Get(a_names[i], a_names[j]);
                    if (t.level < Familiarity::kOnline || (a_skipFellow && t.how.starts_with("fellow "))) continue;
                    std::string how;
                    if (t.level == Familiarity::kOnline) how = "know each other only from the network, never met";
                    else if (t.game) how = std::string(t.level >= Familiarity::kClose ? "close: " : "") + a_names[j] + " is " + a_names[i] + "'s " + t.how;
                    else how = std::string(t.level >= Familiarity::kClose ? "close" : "know each other in person") + (t.how.empty() ? "" : " (" + t.how + ")");
                    out.push_back({ { "a", a_names[i] }, { "b", a_names[j] }, { "how", how } });
                    if (out.size() >= 20) return out;
                }
            }
            return out;
        }
        // The player's party chats, or answers the player's line in it. Game thread.
        void PartyTurn(const std::string& a_said)
        {
            std::vector<std::string> members;
            json chat = json::array();
            std::string name;
            {
                std::scoped_lock lock(g_mx);
                members = g_mine.members;
                name = g_mine.name;
                for (const auto& s : g_said) {
                    if (s.party == g_mine.id) chat.push_back({ { "who", s.who.empty() ? Util::PlayerName() : s.who }, { "text", s.text } });
                }
            }
            if (members.empty()) return;
            json away = json::array();   // 2.1.4: asleep or out of it: in the party, but they don't write
            members = Awake(members, &away);
            if (members.empty()) {
                logger::debug("Party: nobody in your party can write now");
                return;
            }
            while (chat.size() > 12) chat.erase(chat.begin());
            const auto roster = WorldChat::Roster();
            json who = json::array();
            for (const auto& m : members) who.push_back(Who(roster, m));
            auto* player = RE::PlayerCharacter::GetSingleton();
            json ctx = { { "kind", "party" }, { "party", { { "name", name }, { "members", who }, { "mine", true } } }, { "chat", chat }, { "said", a_said },
                { "where", player ? Eyes::Place(player) : std::string{} }, { "when", Eyes::When() }, { "away", away }, { "ties", Ties(members) } };
            const bool answer = !a_said.empty();
            Ask(std::move(ctx), [members, answer](std::string a_text) {
                std::vector<std::string> who;
                auto lines = ParseLines(a_text, members, 3, who);
                Stage(0, Group{}, {}, who, lines, answer);
            });
        }
        // An NPC party talks (only while the player can see other parties' chat). Game thread.
        void NpcPartyTurn()
        {
            Group g;
            json chat = json::array();
            {
                std::scoped_lock lock(g_mx);
                std::vector<const Group*> talkers;
                for (const auto& p : g_npc) {
                    if (p.members.size() + 1 >= 2) talkers.push_back(&p);
                }
                if (talkers.empty()) return;
                g = *talkers[static_cast<std::size_t>(std::rand()) % talkers.size()];
                for (const auto& s : g_said) {
                    if (s.party == g.id) chat.push_back({ { "who", s.who }, { "text", s.text } });
                }
            }
            while (chat.size() > 10) chat.erase(chat.begin());
            std::vector<std::string> all = g.members;
            all.insert(all.begin(), g.leader);
            all = Awake(all);   // 2.1.4
            if (all.size() < 2) return;
            const auto roster = WorldChat::Roster();
            json who = json::array();
            for (const auto& m : all) who.push_back(Who(roster, m));
            json ctx = { { "kind", "party" }, { "party", { { "name", g.name }, { "members", who }, { "mine", false } } }, { "chat", chat }, { "said", "" }, { "ties", Ties(all) } };
            Ask(std::move(ctx), [g, all](std::string a_text) {
                std::vector<std::string> who;
                auto lines = ParseLines(a_text, all, 3, who);
                Stage(1, g, {}, who, lines, false);
            });
        }
        // The people of one of the player's factions talk in its chat (or answer the player there). Game thread.
        std::vector<std::string> PlayerFactions()
        {
            std::vector<std::string> out;
            for (auto& b : Flare::PlayerBadges()) out.push_back(b);
            return out;
        }
        void FactionTurn(const std::string& a_faction, const std::string& a_said)
        {
            std::vector<std::string> members;
            const auto roster = WorldChat::Roster();
            for (const auto& r : roster) {
                if (r.badgeId == a_faction && r.group != "divine") members.push_back(r.name);
            }
            members = Awake(members);   // 2.1.4: nobody asleep or out of it writes
            if (members.empty()) return;
            std::shuffle(members.begin(), members.end(), std::mt19937{ std::random_device{}() });
            if (members.size() > 8) members.resize(8);
            json chat = json::array();
            {
                std::scoped_lock lock(g_mx);
                for (const auto& s : g_said) {
                    if (s.faction == a_faction) chat.push_back({ { "who", s.who.empty() ? Util::PlayerName() : s.who }, { "text", s.text } });
                }
            }
            while (chat.size() > 12) chat.erase(chat.begin());
            const auto catalog = Flare::BadgeCatalog();
            const auto label = catalog.contains(a_faction) ? catalog[a_faction].value("label", a_faction) : a_faction;
            json who = json::array();
            std::string leader;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& m : members) {
                    auto w = Who(roster, m);
                    if (const auto r = g_rank.find(Key(m)); r != g_rank.end()) w["rank"] = r->second;
                    who.push_back(std::move(w));
                }
                if (const auto l = g_leaders.find(a_faction); l != g_leaders.end()) leader = l->second.empty() ? Util::PlayerName() : l->second;
            }
            json ctx = { { "kind", "faction" }, { "faction", { { "label", label }, { "members", who }, { "leader", leader } } }, { "chat", chat }, { "said", a_said },
                { "ties", Ties(members, true) } };
            const bool answer = !a_said.empty();
            Ask(std::move(ctx), [members, a_faction, answer](std::string a_text) {
                std::vector<std::string> who;
                auto lines = ParseLines(a_text, members, 3, who);
                Stage(2, Group{}, a_faction, who, lines, answer);
            });
        }

        // ---- invites ------------------------------------------------------------------------------------------------
        int PlayerSize()   // g_mx held
        {
            return 1 + static_cast<int>(g_mine.members.size());
        }
        void OfferToPlayer(const std::string& a_from, std::uint32_t a_party)
        {
            bool back = false;
            {
                std::scoped_lock lock(g_mx);
                if (g_pending || Has(g_mine.members, a_from)) return;
                back = !g_mine.members.empty();
                g_pending = Pending{ g_nextInvite++, a_from, a_party, back, Clock::now() + 3min };   // 2.1.6: a minute before; without the pop-up it takes a moment longer to see
            }
            Chime();
            Notice((back ? a_from + " tried to invite you to a group." : a_from + " invites you to a group.") + " Answer on the Party tab, or with /accept or /decline.");
            PushNow();
        }
        // An NPC invites another NPC (the groups turn): into the inviter's party, or a new one.
        void NpcToNpc(const std::string& a_from, const std::string& a_to, const std::string& a_name, bool a_pub, bool a_accept)
        {
            std::uint32_t id = 0;
            int size = 0;
            std::string partyName;
            {
                std::scoped_lock lock(g_mx);
                if (Has(g_mine.members, a_from) || Has(g_mine.members, a_to)) return;   // the player's party: not by NPCs
                auto* g = NpcPartyOf(a_from);
                if (a_accept) {
                    if (auto* old = NpcPartyOf(a_to); old && old != g) {   // leaves their old party
                        Remove(old->members, a_to);
                        if (Key(old->leader) == Key(a_to)) {
                            old->leader = old->members.empty() ? std::string{} : old->members.front();
                            if (!old->members.empty()) old->members.erase(old->members.begin());
                        }
                        std::erase_if(g_npc, [](const Group& x) { return x.leader.empty() || x.members.empty(); });
                        g = NpcPartyOf(a_from);
                    }
                    if (!g) {
                        g_npc.push_back(Group{ g_nextId++, a_name, a_pub && !a_name.empty(), a_from, {} });
                        g = &g_npc.back();
                    } else if (g->name.empty() && !a_name.empty()) {
                        g->name = a_name;
                        g->pub = a_pub;
                    }
                    if (static_cast<int>(g->members.size()) + 1 >= MaxNpc()) return;
                    if (!Has(g->members, a_to)) g->members.push_back(a_to), Joined(a_to, *g, MaxNpc());
                }
                if (g) {
                    id = g->id;
                    size = static_cast<int>(g->members.size()) + 1;
                    partyName = g->name;
                }
            }
            logger::info("Party: {} invites {}{} - {}", a_from, a_to, partyName.empty() ? "" : " to " + partyName, a_accept ? "joins" : "declines");
            if (Flag("ptSeeInvites", false)) {
                Notice(a_from + " invites " + a_to + (partyName.empty() ? " to a group" : " to " + partyName) + ": " +
                       (a_accept ? std::format("joined ({} in the party).", size) : std::string("declined.")));
            }
            (void)id;
        }
        // The groups turn: who invites whom now. Game thread.
        void GroupsTurn()
        {
            bool toPlayer = Flag("ptNpcInvitePlayer", true), toNpcs = Flag("ptNpcInviteNpc", true);
            if (!toPlayer && !toNpcs) return;
            // 2.1.1: the mod decides whether anyone invites, not the model (25 of 25 passes invited, 23 of them the player):
            // a roll first (ptInviteChance), then a pass is for the player or for the NPCs among themselves, the player at
            // most once in ptPlayerInviteMinutes
            static std::mt19937 rng{ std::random_device{}() };
            const auto roll = [&](int a_pct) { return std::uniform_int_distribution<int>(1, 100)(rng) <= a_pct; };
            if (!roll(Num("ptInviteChance", 35, 0, 100))) {
                logger::debug("Party: no invitations this time (the roll)");
                return;
            }
            const bool playerDue = toPlayer && Clock::now() >= g_nextPlayerInvite;
            const bool playerPass = playerDue && (!toNpcs || roll(35));
            toPlayer = playerPass;
            toNpcs = toNpcs && !playerPass;
            if (!toPlayer && !toNpcs) return;
            const auto roster = WorldChat::Roster();
            std::vector<WorldChat::RosterRow> pool;
            for (const auto& r : roster) {
                if (r.group != "divine") pool.push_back(r);
            }
            if (pool.size() < 2) return;
            std::shuffle(pool.begin(), pool.end(), std::mt19937{ std::random_device{}() });
            std::vector<WorldChat::RosterRow> awake;   // 2.1.4: nobody asleep or out of it invites or is asked
            for (const auto& r : pool) {
                if (awake.size() >= 14) break;
                if (!AwayWhy(r.name)) awake.push_back(r);
            }
            pool = std::move(awake);
            if (pool.size() < 2) return;
            json candidates = json::array(), parties = json::array();
            bool full = false;
            {
                std::scoped_lock lock(g_mx);
                full = PlayerSize() >= MaxPlayer() || g_pending.has_value();
                for (const auto& r : pool) {
                    if (Has(g_mine.members, r.name)) continue;
                    const auto* g = NpcPartyOf(r.name);
                    candidates.push_back({ { "name", r.name }, { "role", r.role }, { "faction", r.badge }, { "party", g ? (g->name.empty() ? std::string("(unnamed)") : g->name) : std::string{} } });
                }
                for (const auto& g : g_npc) {
                    json m = json::array({ g.leader });
                    for (const auto& n : g.members) m.push_back(n);
                    parties.push_back({ { "name", g.name }, { "public", g.pub }, { "members", m } });
                }
            }
            std::vector<std::string> names;
            for (const auto& c : candidates) names.push_back(c.value("name", std::string{}));
            json ctx = { { "kind", "groups" }, { "candidates", candidates }, { "parties", parties }, { "allow_player", toPlayer && !full },
                { "allow_npcs", toNpcs }, { "npc_max", MaxNpc() }, { "ties", Ties(names) } };
            Ask(std::move(ctx), [roster](std::string a_text) {
                std::istringstream in(a_text);
                std::string line;
                int done = 0;
                while (std::getline(in, line) && done < 1) {   // 2.1.1: one invitation a pass (up to two before)
                    line = Util::Trim(line);
                    while (!line.empty() && (line.front() == '-' || line.front() == '*')) line = Util::Trim(line.substr(1));
                    if (Util::Lower(line).rfind("invite", 0) != 0) continue;
                    // 2.1.1: INVITE | from: Joric | to: Hesta | party: Ditch Crew | public: no | answer: accept | why: ...
                    // and the old form, INVITE Joric > Hesta | party: ... (with "From" and "To" copied in, as it came)
                    std::vector<std::string> parts;
                    std::size_t at = 0;
                    while (true) {
                        const auto bar = line.find('|', at);
                        parts.push_back(Util::Trim(line.substr(at, bar == std::string::npos ? std::string::npos : bar - at)));
                        if (bar == std::string::npos) break;
                        at = bar + 1;
                    }
                    std::string from, to;
                    const auto head = Util::Trim(parts[0].substr(6));
                    if (const auto gt = head.find('>'); gt != std::string::npos) {
                        from = CleanInviteName(head.substr(0, gt));
                        to = CleanInviteName(head.substr(gt + 1));
                    }
                    std::string name, answer;
                    bool pub = false;
                    for (std::size_t i = 1; i < parts.size(); ++i) {
                        const auto c = parts[i].find(':');
                        if (c == std::string::npos) continue;
                        const auto k = Util::Lower(Util::Trim(parts[i].substr(0, c)));
                        const auto v = Util::Trim(parts[i].substr(c + 1));
                        if (k == "from") from = CleanInviteName(v);
                        else if (k == "to") to = CleanInviteName(v);
                        else if (k == "party") name = CleanPartyName(v);
                        else if (k == "public") pub = Util::Lower(v).rfind("yes", 0) == 0;
                        else if (k == "answer") answer = Util::Lower(v);
                    }
                    if (pub && name.empty()) pub = false;   // a public party must have a name
                    if (from.empty() || to.empty()) {
                        logger::info("Party: an invitation skipped: who invites whom could not be read ({})", Util::Utf8Prefix(line, 120));
                        continue;
                    }
                    const auto known = [&](const std::string& n) {
                        return std::any_of(roster.begin(), roster.end(), [&](const WorldChat::RosterRow& r) { return Key(r.name) == Key(n); });
                    };
                    if (!known(from)) {
                        logger::info("Party: an invitation skipped: '{}' is not in the channel", from);
                        continue;
                    }
                    if (Key(from) == Key(to)) continue;
                    if (Key(to) == Key(Util::PlayerName())) {
                        if (!Flag("ptNpcInvitePlayer", true)) continue;
                        std::uint32_t party = 0;
                        {
                            std::scoped_lock lock(g_mx);
                            auto* g = NpcPartyOf(from);
                            if (!g && !name.empty()) {
                                g_npc.push_back(Group{ g_nextId++, name, pub, from, {} });
                                g = &g_npc.back();
                            }
                            party = g ? g->id : 0;
                        }
                        OfferToPlayer(from, party);
                        g_nextPlayerInvite = Clock::now() + std::chrono::minutes(Num("ptPlayerInviteMinutes", 45, 5, 600));
                        ++done;
                    } else if (known(to) && Flag("ptNpcInviteNpc", true)) {
                        NpcToNpc(from, to, name, pub, answer.rfind("accept", 0) == 0);
                        ++done;
                    } else if (!known(to)) {
                        logger::info("Party: an invitation skipped: '{}' (invited by {}) is not in the channel", to, from);
                    }
                }
                PushNow();
            });
        }

        void PushNow()
        {
            Notices::Touch();   // 2.1.6: an invitation waiting is counted
            auto* host = Hosts::Get();
            if (!host) return;
            host->Call("cbParty", Util::Dump(State()));
        }

        // Game thread: every badged person's rank in their faction, and each faction's leader: the one the game's ranks
        // single out (the faction's top rank, or a rank above everyone else's), else the first alive of the lore's line.
        void RefreshRanks()
        {
            const auto roster = WorldChat::Roster();
            const auto catalog = Flare::BadgeCatalog();
            auto* player = RE::PlayerCharacter::GetSingleton();
            struct Holder
            {
                std::string name;   // "" the player
                Flare::FactionRank rank;
            };
            std::map<std::string, std::vector<Holder>> byBadge;
            for (const auto& r : roster) {
                if (r.badgeId.empty() || r.group == "divine") continue;
                auto* npc = r.base ? RE::TESForm::LookupByID<RE::TESNPC>(r.base) : nullptr;
                auto* actor = npc ? npc->GetUniqueActor() : nullptr;
                if (!actor || actor->IsDead()) continue;
                byBadge[r.badgeId].push_back({ r.name, Flare::RankIn(actor, r.badgeId) });
            }
            for (const auto& b : Flare::PlayerBadges()) {
                if (player) byBadge[b].push_back({ "", Flare::RankIn(player, b) });
            }
            std::map<std::string, std::string> ranks, leaders;
            json mine = json::array();
            for (auto& [badge, people] : byBadge) {
                const auto label = catalog.contains(badge) ? catalog[badge].value("label", badge) : badge;
                const Holder* lead = nullptr;
                for (const auto& h : people) {
                    if (h.name.empty() && h.rank.top && h.rank.rank > 0) lead = &h;   // the player at the top rank
                }
                if (!lead) {
                    const Holder* best = nullptr;
                    bool tie = false;
                    for (const auto& h : people) {
                        if (!best || h.rank.rank > best->rank.rank) {
                            best = &h;
                            tie = false;
                        } else if (h.rank.rank == best->rank.rank) {
                            tie = true;
                        }
                    }
                    if (best && !tie && best->rank.rank > 0 && (best->rank.top || people.size() > 1)) lead = best;
                }
                if (!lead) {
                    for (const auto& n : Flare::Successors(badge)) {
                        for (const auto& h : people) {
                            if (!h.name.empty() && Key(h.name) == Key(n)) lead = &h;
                        }
                        if (lead) break;
                    }
                }
                const std::string headTitle = Flare::LeaderTitle(badge);
                for (const auto& h : people) {
                    std::string title;
                    if (lead == &h) title = (headTitle.empty() ? std::string("Leader") : headTitle) + " of the " + label;
                    else if (!h.rank.title.empty()) title = h.rank.title + " of the " + label;
                    if (!title.empty()) ranks[Key(h.name)] = title;
                    if (h.name.empty()) mine.push_back({ { "badge", badge }, { "title", title }, { "leader", lead == &h } });
                }
                if (lead) leaders[badge] = lead->name;
            }
            std::scoped_lock lock(g_mx);
            g_rank = std::move(ranks);
            g_leaders = std::move(leaders);
            g_playerRanks = std::move(mine);
        }

        struct MenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (a_e && !a_e->opening && (a_e->menuName == RE::LoadingMenu::MENU_NAME || a_e->menuName == RE::SleepWaitMenu::MENU_NAME)) g_loadDone = true;
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    // ---- public ------------------------------------------------------------------------------------------------------
    void Init()
    {
        static MenuSink sink;
        if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&sink);
        logger::info("Party: {}", SeverQuest() ? "SeverActions found (party members tag along)" : "SeverActions not found (party members do not follow)");
    }

    bool On() { return Flag("ptParty", true) && WorldChat::Enabled(); }

    json State()
    {
        std::scoped_lock lock(g_mx);
        json members = json::array();
        for (const auto& m : g_mine.members) members.push_back({ { "name", m }, { "invited", g_invited.contains(Key(m)) } });
        const int size = PlayerSize(), max = MaxPlayer();
        json out = { { "on", Flag("ptParty", true) }, { "name", g_mine.name }, { "public", g_mine.pub }, { "leader", g_mine.leader }, { "members", members },
            { "size", size }, { "max", max }, { "over", size > max }, { "faction", g_faction } };
        if (g_pending) {
            out["invite"] = { { "pop", Flag("popParty", false) }, { "id", g_pending->id }, { "from", g_pending->from }, { "back", g_pending->back },
                { "party", [&] { auto* g = NpcParty(g_pending->party); return g ? g->name : std::string{}; }() } };
        }
        if (Flag("ptSeeInvites", false) || Flag("ptSeeOtherParties", false)) {
            json others = json::array();
            for (const auto& g : g_npc) {
                json m = json::array({ g.leader });
                for (const auto& n : g.members) m.push_back(n);
                others.push_back({ { "id", g.id }, { "name", g.name }, { "public", g.pub }, { "members", m } });
            }
            out["others"] = others;
        }
        return out;
    }
    void PushPage() { PushNow(); }

    std::string PublicTagOf(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        if (Key(a_name) == Key(Util::PlayerName())) return g_mine.pub ? g_mine.name : std::string{};
        if (Has(g_mine.members, a_name)) return g_mine.pub ? g_mine.name : std::string{};
        const auto* g = NpcPartyOf(a_name);
        return g && g->pub ? g->name : std::string{};
    }

    std::string RankOf(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_rank.find(Key(a_name) == Key(Util::PlayerName()) ? std::string{} : Key(a_name));
        return it != g_rank.end() ? it->second : std::string{};
    }
    json PlayerRanks()
    {
        std::scoped_lock lock(g_mx);
        return g_playerRanks;
    }

    std::string Recall(const std::string& a_name, std::size_t a_lines)
    {
        std::scoped_lock lock(g_mx);
        std::string out;
        if (const auto r = g_rank.find(Key(a_name)); r != g_rank.end()) out += a_name + " is " + r->second + ".\n";
        const Group* g = Has(g_mine.members, a_name) ? &g_mine : NpcPartyOf(a_name);
        if (g) {
            std::string with;
            if (g == &g_mine) with = Util::PlayerName();
            for (const auto& n : g->members) {
                if (Key(n) != Key(a_name)) with += (with.empty() ? "" : ", ") + n;
            }
            if (g != &g_mine && Key(g->leader) != Key(a_name)) with += (with.empty() ? "" : ", ") + g->leader;
            out += a_name + " is in a party" + (g->name.empty() ? std::string{} : " called " + g->name) + (with.empty() ? std::string{} : " with " + with) + ".\n";
            std::vector<const Said*> lines;
            const auto until = Sandbox::SeenUntil(a_name);   // 2.1.6: what came after they put the device away they don't know
            for (auto it = g_said.rbegin(); it != g_said.rend() && lines.size() < a_lines; ++it) {
                if (it->party == g->id && !(until && it->ms > *until)) lines.push_back(&*it);
            }
            if (!lines.empty()) {
                out += "Their party chat lately (private to the party):\n";
                for (auto it = lines.rbegin(); it != lines.rend(); ++it) out += "- " + ((*it)->who.empty() ? Util::PlayerName() : (*it)->who) + ": " + (*it)->text + "\n";
            }
        }
        return out;
    }

    // 2.0.4: a menu was open this long (World chat's tick): the lines waiting move on with it.
    void Hold(std::chrono::steady_clock::duration a_step)
    {
        if (a_step <= Clock::duration::zero()) return;
        std::scoped_lock lock(g_mx);
        for (auto& st : g_staged) st.at += a_step;
        for (auto& [k, t] : g_channelLast) t += a_step;
        for (auto* t : { &g_nextGroups, &g_nextChat, &g_nextFaction }) {
            if (*t != Clock::time_point::max()) *t += a_step;
        }
    }

    void Tick()
    {
        if (g_loadDone.exchange(false)) Arrivals();
        PostStaged();
        const auto now = Clock::now();
        if (now >= g_nextRanks) {
            g_nextRanks = now + 2min;
            RefreshRanks();
        }
        if (!On()) return;
        // 2.1.4 (Who knows whom): the members of a party know each other from its chat (once a minute, outside g_mx)
        if (static Clock::time_point s_nextTies{}; now >= s_nextTies && Flag("wcFamiliarity", true)) {
            s_nextTies = now + 1min;
            std::vector<std::pair<std::vector<std::string>, std::string>> groups;
            {
                std::scoped_lock lock(g_mx);
                if (g_mine.members.size() >= 2) groups.push_back({ g_mine.members, g_mine.name });
                for (const auto& g : g_npc) {
                    auto all = g.members;
                    if (!g.leader.empty()) all.push_back(g.leader);
                    if (all.size() >= 2) groups.push_back({ std::move(all), g.name });
                }
            }
            for (const auto& [names, name] : groups) Familiarity::NoteParty(names, name);
        }
        // Followers are in the player's party; dismissed followers who joined on their own leave it.
        {
            const auto followers = WorldChat::FollowerNames();
            std::vector<std::string> gone, check;
            bool changed = false;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& m : g_mine.members) {
                    if (!Has(followers, m) && !g_invited.contains(Key(m))) check.push_back(m);
                }
            }
            for (const auto& m : check) {   // outside g_mx: ActorNamed reads World chat's roster
                if (auto* a = ActorNamed(m); a && (a->IsDead() || (a->Is3DLoaded() && !a->IsPlayerTeammate()))) gone.push_back(m);
            }
            {
                std::scoped_lock lock(g_mx);
                for (const auto& f : followers) {
                    if (!Has(g_mine.members, f)) {
                        g_mine.members.push_back(f);
                        changed = true;
                    }
                }
                for (const auto& m : gone) Remove(g_mine.members, m);
                if (!gone.empty()) changed = true;
                if (PlayerSize() > MaxPlayer() && !g_warned) {
                    g_warned = true;
                    const int size = PlayerSize(), max = MaxPlayer();
                    Util::RunOnGameThread([size, max]() {
                        Notice(std::format("Your party has {} members; the party limit is {}. No one more can be invited (the warning on your card offers to raise the limit to {}).", size, max, size));
                    });
                }
            }
            if (changed) PushNow();
        }
        // An invite to the player runs out.
        {
            std::string from;
            {
                std::scoped_lock lock(g_mx);
                if (g_pending && now > g_pending->until) {
                    from = g_pending->from;
                    g_pending.reset();
                }
            }
            if (!from.empty()) {
                Notice("The invitation from " + from + " ran out.");
                PushNow();
            }
        }
        if (g_busy.load() || !PublicSendCustomPromptToLLM) return;
        const auto minutes = [](const char* k, int d) { return std::chrono::seconds(Num(k, d, 0, 120) * 60); };
        bool hasParty = false;
        {
            std::scoped_lock lock(g_mx);
            hasParty = !g_mine.members.empty();
            if (g_nextChat == Clock::time_point{}) {
                g_nextChat = now + 2min;
                g_nextFaction = now + 3min;
                g_nextGroups = now + 4min;
            }
        }
        // 2.0.3: the periodic party, faction and invite turns wait while the game is paused or at the main menu (they
        // sent model requests from the pause menu); what is due goes a little later, not all at once after.
        if (Util::GameHalted()) {
            std::scoped_lock lock(g_mx);
            for (auto* t : { &g_nextGroups, &g_nextChat, &g_nextFaction }) {
                if (*t != Clock::time_point::max() && *t <= now + 5s) *t = now + 5s;
            }
            return;
        }
        // 2.6.4: who leads a full party, once a day each, for the week's quest (the achievement counts a party's first time only)
        if (const auto* cal = RE::Calendar::GetSingleton()) {
            static std::map<std::uint32_t, int> s_told;
            const int day = static_cast<int>(cal->GetDaysPassed());
            std::vector<std::string> leads;
            {
                std::scoped_lock lock(g_mx);
                const auto full = [&](std::uint32_t a_id, const std::string& a_lead, std::size_t a_n, int a_max) {
                    if (static_cast<int>(a_n) + 1 < a_max) return;
                    if (auto [it, fresh] = s_told.try_emplace(a_id, day); fresh || std::exchange(it->second, day) != day) leads.push_back(a_lead);
                };
                full(g_mine.id, {}, g_mine.members.size(), MaxPlayer());
                for (const auto& g : g_npc) full(g.id, g.leader, g.members.size(), MaxNpc());
            }
            for (const auto& l : leads) Ledger::Count(l, "led_days");
        }
        if (now >= g_nextGroups) {
            const auto m = minutes("ptGroupsMinutes", 10);
            g_nextGroups = m.count() ? now + m : Clock::time_point::max();
            if (m.count()) {
                GroupsTurn();
                return;
            }
        }
        if (now >= g_nextChat) {
            const auto m = minutes("ptChatMinutes", 6);
            g_nextChat = m.count() ? now + m : Clock::time_point::max();
            if (m.count()) {
                if (hasParty && (std::rand() % 3 != 0 || !Flag("ptSeeOtherParties", false))) PartyTurn({});
                else if (Flag("ptSeeOtherParties", false)) NpcPartyTurn();
                return;
            }
        }
        if (now >= g_nextFaction && Flag("ptFactionChat", true)) {
            const auto m = minutes("ptFactionMinutes", 8);
            g_nextFaction = m.count() ? now + m : Clock::time_point::max();
            const auto factions = PlayerFactions();
            if (m.count() && !factions.empty()) FactionTurn(factions[static_cast<std::size_t>(std::rand()) % factions.size()], {});
        }
    }

    // ---- the player ------------------------------------------------------------------------------------------------------
    std::string Say(const std::string& a_channel, const std::string& a_text, const std::string& a_faction)
    {
        auto text = Util::Trim(a_text);
        if (text.empty()) return {};
        text = Util::Utf8Prefix(text, 500);
        if (!On()) {
            Chat::System("Parties are off (Oculory > World chat > Party).");
            return "Parties are off (Oculory > World chat > Party).";
        }
        if (a_channel == "faction") {
            const auto factions = PlayerFactions();
            if (factions.empty()) {
                Chat::System("You are not in a faction.");
                return "You are not in a faction.";
            }
            auto f = a_faction.empty() ? g_faction : a_faction;
            if (std::find(factions.begin(), factions.end(), f) == factions.end()) f = factions.front();
            {
                std::scoped_lock lock(g_mx);
                g_faction = f;
                Keep({ 0, f, {}, text });
            }
            ShowFaction(f, {}, text);
            if (!g_busy.load()) FactionTurn(f, text);
            return {};
        }
        Group g;
        {
            std::scoped_lock lock(g_mx);
            if (g_mine.members.empty()) {
                g.id = 0;
            } else {
                Keep({ g_mine.id, {}, {}, text });
                g = g_mine;
            }
        }
        if (!g.id) {
            Chat::System("You are not in a party.");
            return "You are not in a party.";
        }
        ShowParty(g, {}, text, true);
        if (!g_busy.load()) PartyTurn(text);
        return {};
    }

    void Invite(const std::string& a_name)
    {
        const auto name = Util::Trim(a_name);
        if (name.empty() || !On()) return;
        const auto roster = WorldChat::Roster();
        std::string exact;
        for (const auto& r : roster) {
            if (Key(r.name) == Key(name)) exact = r.name;
        }
        auto* actor = exact.empty() ? ActorNamed(name) : nullptr;
        if (exact.empty() && actor) exact = Util::GameText(actor->GetName());
        if (exact.empty()) {
            Chat::System("Nobody called " + name + " can be invited.");
            return;
        }
        if (const char* why = AwayWhy(exact)) {   // 2.1.4
            Notice(exact + " is " + why + " and can't answer an invitation now.");
            return;
        }
        {
            std::scoped_lock lock(g_mx);
            if (Has(g_mine.members, exact)) {
                Notice(exact + " is already in your party.");
                return;
            }
            if (PlayerSize() >= MaxPlayer()) {
                Notice(std::format("Your party is full ({} of {}).", PlayerSize(), MaxPlayer()));
                return;
            }
            if (g_asked.contains(Key(exact))) return;
            g_asked.insert(Key(exact));
        }
        Notice("You have invited " + exact + " to join your group.");
        Group mine;
        const Group* theirs = nullptr;
        Group theirsCopy;
        {
            std::scoped_lock lock(g_mx);
            mine = g_mine;
            if (const auto* g = NpcPartyOf(exact)) {
                theirsCopy = *g;
                theirs = &theirsCopy;
            }
        }
        json who = json::array();
        for (const auto& m : mine.members) who.push_back(Who(roster, m));
        json ctx = { { "kind", "answer" }, { "invitee", Who(roster, exact) }, { "party", { { "name", mine.name }, { "members", who }, { "mine", true } } },
            { "their_party", theirs ? json(theirs->name.empty() ? std::string("(unnamed)") : theirs->name) : json(nullptr) } };
        Ask(std::move(ctx), [exact](std::string a_text) {
            {
                std::scoped_lock lock(g_mx);
                g_asked.erase(Key(exact));
            }
            auto t = Util::Trim(a_text);
            const auto low = Util::Lower(t);
            const bool yes = low.rfind("accept", 0) == 0;
            const bool no = low.rfind("decline", 0) == 0;
            if (!yes && !no) {
                logger::info("Party: {}'s answer was neither ACCEPT nor DECLINE: {}", exact, t.substr(0, 200));
                Notice(exact + " does not answer your invitation.");
                return;
            }
            std::string said;
            if (const auto c = t.find(':'); c != std::string::npos) said = Util::Trim(t.substr(c + 1, t.find('\n') == std::string::npos ? std::string::npos : t.find('\n') - c - 1));
            if (said.size() >= 2 && said.front() == '"' && said.back() == '"') said = said.substr(1, said.size() - 2);
            if (no) {
                Notice(exact + " declines your group invitation.");
                if (!said.empty()) Chat::Add(Chat::kWhisper, exact, said, "from");
                return;
            }
            Group g;
            {
                std::scoped_lock lock(g_mx);
                if (PlayerSize() >= MaxPlayer()) return;
                if (auto* old = NpcPartyOf(exact)) Remove(old->members, exact);
                std::erase_if(g_npc, [](const Group& x) { return x.members.empty(); });
                if (!Has(g_mine.members, exact)) g_mine.members.push_back(exact);
                g_invited.insert(Key(exact));
                if (!said.empty()) Keep({ g_mine.id, {}, exact, said });
                g = g_mine;
            }
            Notice(exact + " joins the party.");
            if (!said.empty()) ShowParty(g, exact, said, true);
            Joined(exact, g, MaxPlayer());
            Join(exact);
            PushNow();
        });
    }

    void Kick(const std::string& a_name)
    {
        std::string exact;
        bool invited = false;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& m : g_mine.members) {
                if (Key(m) == Key(a_name)) exact = m;
            }
            if (exact.empty()) {
                Chat::System(Util::Trim(a_name) + " is not in your party.");
                return;
            }
            invited = g_invited.contains(Key(exact));
            Remove(g_mine.members, exact);
            g_invited.erase(Key(exact));
        }
        Notice("You have removed " + exact + " from the group.");
        if (invited) Part(exact);   // a follower stays one: dismissing them is up to their own mod
        PushNow();
    }

    void Leave()
    {
        std::vector<std::string> invited;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& m : g_mine.members) {
                if (g_invited.contains(Key(m))) invited.push_back(m);
            }
            std::erase_if(g_mine.members, [](const std::string& m) { return g_invited.contains(Key(m)); });
            g_invited.clear();
            g_mine.name.clear();
            g_mine.pub = false;
            g_mine.leader.clear();
        }
        for (const auto& m : invited) Part(m);
        Notice(invited.empty() ? "You leave the group." : "You leave the group; those who joined by invitation go their own way.");
        PushNow();
    }

    void Rename(const std::string& a_name)
    {
        auto name = Util::Trim(a_name);
        if (name.size() > 40) name.resize(40);
        {
            std::scoped_lock lock(g_mx);
            g_mine.name = name;
            if (name.empty()) g_mine.pub = false;
        }
        Notice(name.empty() ? "Your party has no name now (and is not public)." : "Your party is called " + name + ".");
        WorldChat::PushPage();
        PushNow();
    }

    void SetPublic(bool a_public)
    {
        {
            std::scoped_lock lock(g_mx);
            if (a_public && g_mine.name.empty()) {
                Chat::System("Name the party first: /pname Name");
                return;
            }
            g_mine.pub = a_public;
        }
        Notice(a_public ? "Your party's name now shows beside its members' names." : "Your party's name is hidden.");
        WorldChat::PushPage();
        PushNow();
    }

    void Answer(std::uint32_t a_id, bool a_accept)
    {
        std::optional<Pending> p;
        {
            std::scoped_lock lock(g_mx);
            if (!g_pending || (a_id && g_pending->id != a_id)) return;
            p = g_pending;
            g_pending.reset();
        }
        if (!a_accept) {
            Notice("You decline " + p->from + "'s invitation.");
            PushNow();
            return;
        }
        std::vector<std::string> joining;
        bool full = false;
        Group g;
        {
            std::scoped_lock lock(g_mx);
            if (p->back || !g_mine.members.empty()) {   // into the player's party
                if (PlayerSize() < MaxPlayer()) joining.push_back(p->from);
                else full = true;
            } else {   // the player joins the inviter's party: its name and people come along
                auto* theirs = NpcParty(p->party);
                std::vector<std::string> people{ p->from };
                if (theirs) {
                    for (const auto& n : theirs->members) people.push_back(n);
                    g_mine.name = theirs->name;
                    g_mine.pub = theirs->pub;
                    g_mine.leader = theirs->leader.empty() ? p->from : theirs->leader;
                    std::erase_if(g_npc, [&](const Group& x) { return x.id == p->party; });
                } else {
                    g_mine.leader = p->from;
                }
                for (const auto& n : people) {
                    if (PlayerSize() + static_cast<int>(joining.size()) >= MaxPlayer()) {
                        full = true;
                        break;
                    }
                    joining.push_back(n);
                }
            }
            for (const auto& n : joining) {
                if (auto* old = NpcPartyOf(n)) Remove(old->members, n);
                if (!Has(g_mine.members, n)) g_mine.members.push_back(n);
                g_invited.insert(Key(n));
            }
            std::erase_if(g_npc, [](const Group& x) { return x.members.empty() && x.leader.empty(); });
            g = g_mine;
        }
        for (const auto& n : joining) {
            Notice(n + " joins the party.");
            Join(n);
        }
        if (full) Notice(std::format("Your party is full ({} at most).", MaxPlayer()));
        PushNow();
    }

    void RaiseLimit()
    {
        int size = 0;
        {
            std::scoped_lock lock(g_mx);
            size = PlayerSize();
        }
        if (size > MaxPlayer()) {
            Config::Set("ptMaxPlayer", size);
            Notice(std::format("The party limit is now {}.", size));
        }
        PushNow();
    }

    void SetFaction(const std::string& a_faction)
    {
        std::scoped_lock lock(g_mx);
        g_faction = a_faction;
    }

    // "/p text", "/f text", "/invite Name", "/kick Name", "/leave", "/pname Name", "/ppublic on", "/accept", "/decline".
    bool Command(const std::string& a_line)
    {
        const auto line = Util::Trim(a_line);
        if (line.empty() || line.front() != '/') return false;
        const auto sp = line.find(' ');
        const auto cmd = Util::Lower(line.substr(1, sp == std::string::npos ? std::string::npos : sp - 1));
        const auto rest = sp == std::string::npos ? std::string{} : Util::Trim(line.substr(sp + 1));
        if (cmd == "p" || cmd == "party" || cmd == "partychat") Say("party", rest, {});
        else if (cmd == "f" || cmd == "faction" || cmd == "factionchat") Say("faction", rest, {});
        else if (cmd == "inv" || cmd == "invite") Invite(rest);
        else if (cmd == "kick" || cmd == "uninvite") Kick(rest);
        else if (cmd == "leave" || cmd == "leaveparty") Leave();
        else if (cmd == "pname" || cmd == "partyname") Rename(rest);
        else if (cmd == "ppublic" || cmd == "partypublic") SetPublic(Util::Lower(rest) != "off" && Util::Lower(rest) != "no");
        else if (cmd == "accept") Answer(0, true);
        else if (cmd == "decline") Answer(0, false);
        else return false;
        return true;
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        const auto group = [](const Group& g) { return json{ { "id", g.id }, { "name", g.name }, { "pub", g.pub }, { "leader", g.leader }, { "members", g.members } }; };
        json npc = json::array(), said = json::array();
        for (const auto& g : g_npc) npc.push_back(group(g));
        for (const auto& s : g_said) said.push_back({ s.party, s.faction, s.who, s.text });
        return { { "mine", group(g_mine) }, { "npc", npc }, { "next", g_nextId }, { "invited", json(g_invited) }, { "arrive", json(g_arrive) },
            { "said", said }, { "faction", g_faction }, { "shown", [] {
                 json out = json::array();
                 std::scoped_lock l(g_shownMx);
                 for (const auto& s : g_shown) out.push_back({ s.cat, s.who, s.text, s.target, s.ms });
                 return out;
             }() } };
    }

    void Restore()
    {
        std::deque<Shown> back;
        {
            std::scoped_lock l(g_shownMx);
            back = g_shown;
        }
        for (const auto& s : back) Chat::Add(s.cat, s.who, s.text, s.target, true, s.ms);
    }

    void Load(const json& a_j)
    {
        std::scoped_lock lock(g_mx);
        g_mine = Group{ 1 };
        g_npc.clear();
        g_invited.clear();
        g_arrive.clear();
        g_said.clear();
        {
            std::scoped_lock l(g_shownMx);
            g_shown.clear();
            for (const auto& s : a_j.is_object() ? a_j.value("shown", json::array()) : json::array()) {
                if (s.is_array() && s.size() == 5 && s[4].is_number()) g_shown.push_back({ s[0].get<std::string>(), s[1].get<std::string>(), s[2].get<std::string>(), s[3].get<std::string>(), s[4].get<std::int64_t>() });
            }
        }
        g_staged.clear();       // 2.0.4: lines still to come belong to the old game
        g_channelLast.clear();
        g_pending.reset();
        g_asked.clear();
        g_warned = false;
        g_nextChat = {};
        g_nextPlayerInvite = {};
        if (!a_j.is_object()) return;
        const auto group = [](const json& j) {
            Group g;
            g.id = j.value("id", 0u);
            g.name = CleanPartyName(j.value("name", std::string{}));   // 2.1.1: parties saved as "->" (the old prompt) lose it
            g.pub = j.value("pub", false) && !g.name.empty();
            g.leader = j.value("leader", std::string{});
            for (const auto& m : j.value("members", json::array())) {
                if (m.is_string()) g.members.push_back(m.get<std::string>());
            }
            return g;
        };
        if (a_j.contains("mine")) g_mine = group(a_j["mine"]);
        g_mine.id = 1;
        for (const auto& g : a_j.value("npc", json::array())) {
            auto x = group(g);
            if (x.id > 1 && !x.leader.empty()) g_npc.push_back(std::move(x));
        }
        g_nextId = std::max<std::uint32_t>(2, a_j.value("next", 2u));
        for (const auto& n : a_j.value("invited", json::array())) {
            if (n.is_string()) g_invited.insert(n.get<std::string>());
        }
        for (const auto& n : a_j.value("arrive", json::array())) {
            if (n.is_string()) g_arrive.insert(n.get<std::string>());
        }
        for (const auto& s : a_j.value("said", json::array())) {
            if (s.is_array() && s.size() == 4) g_said.push_back({ s[0].get<std::uint32_t>(), s[1].get<std::string>(), s[2].get<std::string>(), s[3].get<std::string>() });
        }
        g_faction = a_j.value("faction", std::string{});
    }

    void Clear() { Load(json::object()); }
}
