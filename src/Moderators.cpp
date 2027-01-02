#include "Oculory.h"
#include "ContestCore.h"
#include "ModCore.h"
#include "PublicAPI.h"

// The moderators (2.4.0): the gods who keep the network look after World chat: each game day a Divine and a Daedric Prince
// are on duty. ModCore.h says what is taken up (the same post over and over, one person hounded); Whereabouts finds
// somebody given away; anybody can be reported, by you (the menu on a name, /report) or by whoever is hounded.
// A case goes to the one on duty at their next turn to speak: the model writes what they say, true to who they are, and
// ends with a verdict: nothing, a warning, a curse of theirs or a silence. ModCore::Ladder keeps that in bounds (light:
// a warning first, silence only the third time in a week). Nobody is ever banned. Without a model, or with the gods'
// remarks switched off, the ladder alone decides and a few ready words are posted.
// 2.7.2: a doubt is told as one (it may be nothing), and a verdict is not the last word: when whoever got it, or whom it was
// about, or you, tell that god in World that it was wrong, the same god reads the post again (Judged, a case of the kind
// "appeal") and either stands by it or takes it back: the curse is lifted, and what it cost comes back.
// Any thread unless said; a mutex of its own, held for nothing but its own lists.

namespace
{
    using Clock = std::chrono::steady_clock;
    struct Case
    {
        std::string kind, who, about, by;       // who: as spelt ("" never; you by name); by: who reported it, "" the watch
        std::vector<std::string> lines;
        std::string text;                       // what it is, in a sentence, for the god
        Clock::time_point at = Clock::now();
        std::string god;                        // given to
        Clock::time_point given{};
        // 2.7.2
        bool doubt = false;                     // it can be read either way
        std::string must;                       // the god who has to hear it: a second look at their own verdict
        std::string said, was;                  // a second look: the objection, the verdict
        bool waived = false;                    // whom it was about does not mind
        // 2.8.9: evidence image metadata for nude consent reports & inquiries
        std::string file;
        std::uint32_t postId = 0;
        std::string caption;
    };
    struct CaseMsg
    {
        std::string who, role, text;            // role: "mod", "accused", "affected", "player", "system"
        std::int64_t ms = 0;
    };
    struct CaseRoom
    {
        std::uint32_t id = 0;
        Case c;
        std::string god;
        std::vector<std::string> members;
        bool involvesPlayer = false;
        bool playerSpoke = false;
        std::vector<CaseMsg> msgs;
        std::string status = "open";            // "open" or "closed"
        std::string verdict, summary;
        int round = 0;                          // 0: open, 1: reply, 2: verdict
        bool busy = false;
        Clock::time_point lastStep{};
        Clock::time_point nextStep{};
        Clock::time_point closedAt{};
    };
    struct Judged   // 2.7.2: a verdict that can still be looked at again
    {
        std::string god, who, about, kind, what, text;
        std::vector<std::string> lines;
        double day = 0;
        bool doubt = false;
        int again = 0;                          // second looks so far
    };
    struct Entry { int day = 0; std::string god, who, what, why; };   // what: warning, curse: <name>, silence, nothing, apology
    std::mutex g_mx;
    ModCore::Watch g_watch;
    std::deque<Case> g_cases;
    std::deque<Case> g_roomQueue;                        // 2.8.9: cases queued for a temporary private case group chat
    std::optional<CaseRoom> g_room;                      // 2.8.9: active temporary private case group chat (one at a time)
    std::uint32_t g_nextRoomId = 1;
    std::deque<Entry> g_log;
    std::deque<Judged> g_judged;                         // the last eight (2.7.2)
    std::map<std::string, std::vector<int>> g_before;    // small letters ("" you): the days they were told off
    std::map<std::string, double> g_silent;              // until
    std::map<std::string, Clock::time_point> g_last;     // when a case about them was last opened
    std::mt19937 g_rng{ std::random_device{}() };
    // 2.6.0: the message of the day: one from each of the two on duty (oculory_motd.prompt on World chat's row, once a game
    // day; without a model, or when it does not answer, a line of theirs that is always ready). Kept with the save.
    struct Motd
    {
        int day = -1;
        std::string divine, prince;
    };
    Motd g_motd;                         // under g_mx, with the last days' messages
    std::deque<std::string> g_motdBefore;
    std::atomic<bool> g_motdBusy{ false };
    Clock::time_point g_motdSince{};
    std::string ReadyWords(const std::string& a_god)
    {
        static const std::map<std::string, const char*> kWords{ { "Akatosh", "You have been given this day once. Spend it as if you knew that." }, { "Arkay", "Everyone who reads this will meet me. Be kind to each other on the way." },
            { "Dibella", "Look up from the lattice once today. Something beautiful is standing near you." }, { "Julianos", "Before you write that you are certain, look it up. Before you look it up, think." },
            { "Kynareth", "The wind carries whatever you send it. Send something it can be proud of." }, { "Mara", "Somebody is waiting for a word from you. You know who. Write it." },
            { "Stendarr", "Mercy costs nothing here, and still so few of you spend it." }, { "Talos", "Stand up for somebody today. It is easier than you think, and harder than you say." }, { "Zenithar", "An honest price needs no exclamation marks." },
            { "Azura", "I have seen how tonight ends. Some of you should go to bed early." }, { "Boethiah", "If nobody disagrees with you, you have said nothing. Try again." }, { "Clavicus Vile", "Ask me for anything today. Read what you asked for afterwards." },
            { "Hermaeus Mora", "I keep everything you have ever written here. Everything. Good morning." }, { "Hircine", "Run. It does not matter from what. You will feel better, and so shall I." }, { "Jyggalag", "Your posts are in no order. I have counted them. All of them." },
            { "Malacath", "They laughed at you. Good. Now work, and let them watch." }, { "Mehrunes Dagon", "Change something today, before I do." }, { "Mephala", "One of you has told a secret this week. The other knows it by now." },
            { "Meridia", "Clean your resonators. I can see the smudges from here." }, { "Molag Bal", "Go on and argue. Each of you believes to be the one who is winning." }, { "Namira", "Someone unwashed was kinder than you today. Remember who." },
            { "Nocturnal", "I know who has been out at night. So do your boots." }, { "Peryite", "Everything in its place, everyone at their task. And wash your hands." }, { "Sanguine", "Whatever you were going to do today, the tavern was a better idea." },
            { "Sheogorath", "Today is Fredas. Unless it is not. In that case, cheese." }, { "Vaermina", "You dreamt of me. You will remember it around noon." } };
        const auto it = kWords.find(a_god);
        return it == kWords.end() ? "Behave. We are reading along." : it->second;
    }

    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    std::string Key(const std::string& a_name)
    {
        const auto k = Util::Lower(Util::Trim(a_name));
        return k == Util::Lower(Util::PlayerName()) ? std::string{} : k;
    }
    std::string Spelt(const std::string& a_name) { return a_name.empty() ? Util::PlayerName() : a_name; }
    bool God(const std::string& a_name)
    {
        const auto k = Util::Lower(a_name);
        return std::any_of(ModCore::kPrinces.begin(), ModCore::kPrinces.end(), [&](const char* g) { return Util::Lower(g) == k; }) || std::any_of(ModCore::kDivines.begin(), ModCore::kDivines.end(), [&](const char* g) { return Util::Lower(g) == k; });
    }
    int Before(const std::string& a_key)   // g_mx held: how often within a week
    {
        const int today = static_cast<int>(Days());
        auto& d = g_before[a_key];
        std::erase_if(d, [&](int x) { return today - x > 7 || x > today; });
        return static_cast<int>(d.size());
    }
    void Write(const Entry& a_e)
    {
        std::scoped_lock lock(g_mx);
        g_log.push_back(a_e);
        while (g_log.size() > 80) g_log.pop_front();
    }
    // The verdict done. Game thread (a curse looks at who they are).
    void Do(const std::string& a_god, const Case& a_c, std::string a_what, const std::string& a_curse)
    {
        const auto key = Key(a_c.who);
        if (a_what == "silence" && key.empty() && !Flag("mdYou", false)) a_what = "warning";
        std::string done = a_what;
        if (a_what == "curse") {
            auto can = Curses::ForGod(a_god, a_c.who);
            auto id = std::find(can.begin(), can.end(), a_curse) != can.end() ? a_curse : can.empty() ? std::string{} : can[g_rng() % can.size()];
            if (id.empty() || !Curses::Lay(a_c.who, id, a_c.text).empty()) done = "warning";
            else done = "curse: " + Curses::What(id).substr(0, Curses::What(id).find(':'));
        } else if (a_what == "silence") {
            std::scoped_lock lock(g_mx);
            g_silent[key] = Days() + 3.0 / 24;
        }
        if (a_what != "nothing") {
            std::scoped_lock lock(g_mx);
            g_before[key].push_back(static_cast<int>(Days()));
        }
        logger::info("Moderators: {} on {} ({}): {}", a_god, a_c.who, a_c.kind, done);
        if (done != "nothing") {   // 2.7.2
            std::scoped_lock lock(g_mx);
            g_judged.push_back({ a_god, a_c.who, a_c.about, a_c.kind, done, a_c.text, a_c.lines, Days(), a_c.doubt });
            while (g_judged.size() > 8) g_judged.pop_front();
            g_last[key] = Clock::now();
        }
        Write({ static_cast<int>(Days()), a_god, a_c.who, done, a_c.text });
        if (done == "warning" || done == "silence") {
            const auto text = a_god + (done == "silence" ? " has silenced " : " has warned ") + Spelt(a_c.who) + " on the resonance network" + (done == "silence" ? " for three hours: " : ": ") + a_c.text;
            OcEvents::NoteNamed(key.empty() ? std::string{} : a_c.who, "curse", text);
        }
        if (key.empty() && done == "silence") Chat::System(a_god + " has silenced you in World for three hours.");
        WorldChat::PushPage();
    }
    // 2.7.2: the second look is over. Game thread.
    void Again(const std::string& a_god, const Case& a_c, bool a_lifted)
    {
        const auto key = Key(a_c.who);
        std::optional<Judged> was;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_judged.rbegin(), g_judged.rend(), [&](const Judged& j) { return j.god == a_god && Key(j.who) == key; });
            if (it == g_judged.rend()) return;
            was = *it;
            if (a_lifted) {
                g_judged.erase(std::next(it).base());
                g_silent.erase(key);
                if (auto& days = g_before[key]; !days.empty()) days.pop_back();   // it never happened
            }
        }
        logger::info("Moderators: {} looked again at {} ({}): {}", a_god, a_c.who, was->what, a_lifted ? "taken back" : "it stands");
        Write({ static_cast<int>(Days()), a_god, a_c.who, a_lifted ? "taken back" : "stands", a_c.text });
        if (a_lifted) {
            if (was->what.starts_with("curse")) Curses::Lift(a_c.who, a_god + " looked at it again and took it back");
            if (was->kind == "doxxing") WorldChat::Righted(key.empty() ? std::string{} : a_c.who, was->about, !was->doubt);
            OcEvents::NoteNamed(key.empty() ? std::string{} : a_c.who, "curse", a_god + " has looked again at what " + Spelt(a_c.who) + " wrote on the resonance network, and has taken the " + (was->what.starts_with("curse") ? "curse" : was->what) + " back.");
        }
        WorldChat::PushPage();
    }
    std::string Because(const Case& a_c)
    {
        if (a_c.kind == "spam") return a_c.who + " keeps posting the same thing over and over";
        if (a_c.kind == "cruelty") return a_c.who + " keeps coming back to " + Spelt(a_c.about) + " only to hurt them";
        if (a_c.kind == "nude_nc") return !a_c.text.empty() ? a_c.text : (Spelt(a_c.about) + " reported " + a_c.who + " for posting a naked picture of them without consent");
        if (a_c.kind == "nude_ask") return !a_c.text.empty() ? a_c.text : (a_c.who + " posted a naked picture of " + Spelt(a_c.about) + "; moderator asks whether " + Spelt(a_c.about) + " consented");
        if (a_c.kind == "offtopic") {
            if (a_c.about == "trade") return a_c.who + " posted off-topic chatter in the Trade channel (Trade is only for wares, services, and prices)";
            if (a_c.about == "lfm") return a_c.who + " posted off-topic chatter in the LFM channel (LFM is only for real quests, bounties, and doable tasks)";
            if (a_c.about == "guild") return a_c.who + " posted off-topic chatter in the Recruitment channel (Recruitment is only for factions and guilds seeking members)";
            return a_c.who + " posted off-topic chatter in a dedicated channel";
        }
        return a_c.text;
    }
    std::int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }
    bool IsChannelTag(const std::string& a_s)
    {
        const auto l = Util::Lower(a_s);
        return l.empty() || l == "trade" || l == "lfm" || l == "guild" || l == "chat" || l == "world";
    }
    bool UsesCaseRoom(const Case& a_c)
    {
        if (!Flag("mdCaseRooms", true)) return false;
        return a_c.kind == "nude_ask" || a_c.kind == "nude_nc" || a_c.kind == "cruelty" || a_c.kind == "scam" ||
               a_c.kind == "report" || a_c.kind == "appeal" || (a_c.kind == "doxxing" && (a_c.doubt || !IsChannelTag(a_c.about)));
    }
    std::string CaseTitle(const Case& a_c)
    {
        if (a_c.kind == "nude_ask") return "Consent Inquiry: " + Spelt(a_c.about);
        if (a_c.kind == "nude_nc") return "Non-Consensual Image Report";
        if (a_c.kind == "cruelty") return "Harassment Case";
        if (a_c.kind == "doxxing") return "Whereabouts Review";
        if (a_c.kind == "scam") return "Trade Scam Case";
        if (a_c.kind == "appeal") return "Verdict Appeal";
        if (a_c.kind == "report") return "Moderation Report";
        return "Moderation Case";
    }
    json CaseStateUnlocked()   // g_mx held
    {
        if (!g_room || !g_room->involvesPlayer) return { { "active", false } };
        json msgs = json::array();
        for (const auto& m : g_room->msgs) {
            msgs.push_back({ { "who", m.who }, { "role", m.role }, { "text", m.text }, { "ms", m.ms } });
        }
        return {
            { "active", true },
            { "id", g_room->id },
            { "title", CaseTitle(g_room->c) },
            { "kind", g_room->c.kind },
            { "god", g_room->god },
            { "accused", g_room->c.who },
            { "affected", IsChannelTag(g_room->c.about) ? std::string{} : g_room->c.about },
            { "members", g_room->members },
            { "status", g_room->status },
            { "verdict", g_room->verdict },
            { "summary", g_room->summary },
            { "file", g_room->c.file },
            { "msgs", msgs }
        };
    }
    void PushCaseState(const json& a_state)
    {
        if (auto* host = Hosts::Get()) host->Call("cbModCase", Util::Dump(a_state));
    }
    void Pin(int a_day, std::string a_divine, std::string a_prince)   // game thread
    {
        g_motdBusy = false;
        const auto [divine, prince] = ModCore::Duty(a_day);
        if (a_divine.empty()) a_divine = ReadyWords(divine);
        if (a_prince.empty()) a_prince = ReadyWords(prince);
        {
            std::scoped_lock lock(g_mx);
            if (g_motd.day == a_day) return;
            for (const auto* old : { &g_motd.divine, &g_motd.prince }) if (!old->empty()) g_motdBefore.push_back(*old);
            while (g_motdBefore.size() > 6) g_motdBefore.pop_front();
            g_motd = { a_day, a_divine, a_prince };
        }
        logger::info("Moderators: the message of the day: {}: {} / {}: {}", divine, a_divine, prince, a_prince);
        if (Flag("mdMotdSay", true)) {
            WorldChat::Notice("Message of the day, from " + divine + ": " + a_divine);
            WorldChat::Notice("Message of the day, from " + prince + ": " + a_prince);
        }
        Browser::ModsAgain();
    }
    void Morning()   // game thread, about once a second
    {
        const int day = static_cast<int>(Days());
        {
            std::scoped_lock lock(g_mx);
            if (g_motd.day == day) return;
        }
        if (g_motdBusy.load()) {
            if (Clock::now() - g_motdSince > std::chrono::minutes(3)) Pin(day, {}, {});   // no answer came
            return;
        }
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) return Pin(day, {}, {});
        const auto [divine, prince] = ModCore::Duty(day);
        json cursed = json::array(), before = json::array();
        for (const auto& c : Curses::List()) {
            if (cursed.size() < 4) cursed.push_back({ { "who", Util::JStr(c, "who", "") }, { "curse", Util::JStr(c, "name", "") }, { "god", Util::JStr(c, "god", "") } });
        }
        {
            std::scoped_lock lock(g_mx);
            for (const auto& b : g_motdBefore) before.push_back(b);
            for (const auto* old : { &g_motd.divine, &g_motd.prince }) if (!old->empty()) before.push_back(*old);
        }
        const json ctx = { { "divine", divine }, { "prince", prince }, { "cursed", cursed }, { "happened", WorldChat::Happenings(4) }, { "before", before }, { "player_name", Util::PlayerName() }, { "nsfw", Flag("wcNsfw", false) } };
        g_motdBusy = true, g_motdSince = Clock::now();
        const bool queued = PublicSendCustomPromptToLLM("oculory_motd", SnLink::Row().c_str(), Util::Dump(ctx).c_str(), [day](const char* a_response, int a_success) {
            const std::string text = a_response ? a_response : "";
            if (!a_success) logger::warn("Moderators: the message of the day failed: {}", text.substr(0, 200));
            const auto said = a_success ? ContestCore::Labelled(text, { "DIVINE", "PRINCE" }) : std::map<std::string, std::string>{};
            const auto words = [&](const char* a_key) {
                const auto it = said.find(a_key);
                auto t = it == said.end() ? std::string{} : WorldChat::CleanText(it->second);
                return t.size() < 4 || t.size() > 400 ? std::string{} : t;
            };
            Util::RunOnGameThread([day, d = words("DIVINE"), p = words("PRINCE")]() { Pin(day, d, p); });
        });
        if (!queued) Pin(day, {}, {});
    }
    void Open(Case a_c)
    {
        if (!Moderators::On() || God(a_c.who)) return;
        const auto key = Key(a_c.who);
        const bool toRoom = UsesCaseRoom(a_c);
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        const int cdMin = (a_c.kind == "report" || a_c.kind == "scam" || a_c.kind == "nude_nc" || a_c.kind == "nude_ask") ? 1 : 6;
        if (const auto it = g_last.find(key); it != g_last.end() && now - it->second < std::chrono::minutes(cdMin)) return;
        if (toRoom) {
            if (g_roomQueue.size() >= 4) return;
            if (g_room && Key(g_room->c.who) == key && g_room->status == "open") return;
            if (std::any_of(g_roomQueue.begin(), g_roomQueue.end(), [&](const Case& c) { return Key(c.who) == key; })) return;
            g_last[key] = now;
            a_c.text = Because(a_c);
            logger::info("Moderators: queued private case room ({}): {}", a_c.kind, a_c.text);
            g_roomQueue.push_back(std::move(a_c));
            return;
        }
        if (g_cases.size() >= 5 || std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return Key(c.who) == key; })) return;
        g_last[key] = now;
        a_c.text = Because(a_c);
        logger::info("Moderators: taken up: {}", a_c.text);
        g_cases.push_back(std::move(a_c));
    }

    // 2.8.9 (Item 47): temporary private moderator case group chat state machine (game thread).
    void StartRoom(Case a_c)
    {
        const auto [divine, prince] = ModCore::Duty(static_cast<int>(Days()));
        const std::string god = !a_c.must.empty() ? a_c.must : ((g_rng() % 2) ? divine : prince);
        CaseRoom room;
        room.id = g_nextRoomId++;
        room.c = std::move(a_c);
        room.god = god;
        const auto addMember = [&](const std::string& m) {
            if (m.empty() || IsChannelTag(m)) return;
            for (const auto& ex : room.members) if (Util::Lower(ex) == Util::Lower(m)) return;
            room.members.push_back(m);
        };
        addMember(god);
        addMember(room.c.who);
        addMember(room.c.about);
        addMember(room.c.by);
        const auto pl = Util::Lower(Util::PlayerName());
        room.involvesPlayer = std::any_of(room.members.begin(), room.members.end(), [&](const std::string& m) { return Util::Lower(m) == pl; });
        room.nextStep = Clock::now();
        room.lastStep = Clock::now();
        std::string membersText;
        for (std::size_t i = 0; i < room.members.size(); ++i) {
            if (i) membersText += ", ";
            membersText += room.members[i];
        }
        room.msgs.push_back({ "System", "system", "Private moderation case opened (" + membersText + "). Only participants and moderators can see this chat.", NowMs() });
        json push;
        const bool notifyPlayer = room.involvesPlayer;
        const std::string title = CaseTitle(room.c);
        {
            std::scoped_lock lock(g_mx);
            g_room = std::move(room);
            push = CaseStateUnlocked();
        }
        logger::info("Moderators: opened temporary private case room #{} ({}) led by {} [player={}]", g_nextRoomId - 1, title, god, notifyPlayer ? "yes" : "no");
        if (notifyPlayer) {
            PushCaseState(push);
            Chat::System(god + " opened a private moderator case chat (" + title + "). Open the Case tab to participate.");
            Notices::Add("post", god, "Opened a private moderator case chat: " + title);
        }
    }

    void FinishRoomVerdict(std::uint32_t a_roomId, std::string a_godLine, std::string a_verdictRaw, bool a_removeImage, std::string a_summaryRaw)
    {
        Case c;
        std::string god, affected;
        int before = 0;
        bool involvesPlayer = false;
        {
            std::scoped_lock lock(g_mx);
            if (!g_room || g_room->id != a_roomId || g_room->status != "open") return;
            g_room->busy = false;
            c = g_room->c;
            god = g_room->god;
            affected = IsChannelTag(c.about) ? std::string{} : c.about;
            before = Before(Key(c.who));
            involvesPlayer = g_room->involvesPlayer;
        }
        const bool isAppeal = c.kind == "appeal";
        std::string doneLabel = "nothing";
        bool didRemoveImage = false;
        if (isAppeal) {
            std::string tmp = "VERDICT: " + a_verdictRaw;
            const auto second = ModCore::ReadAgain(tmp);
            const bool lifted = c.waived || second == "lifted" || (second.empty() && c.doubt);
            Again(god, c, lifted);
            doneLabel = lifted ? "verdict lifted" : "verdict stands";
        } else {
            auto can = Curses::ForGod(god, c.who);
            std::string tmp = "VERDICT: " + a_verdictRaw;
            const auto v = ModCore::Read(tmp, can);
            const bool grave = (c.kind == "doxxing" && !c.doubt) || c.kind == "nude_nc" || (c.kind == "nude_ask" && a_removeImage);
            const auto what = ModCore::Ladder(v.what, before, grave, !can.empty());
            const bool shouldRemove = !c.file.empty() && (a_removeImage || (what != "nothing" && (c.kind == "nude_nc" || c.kind == "nude_ask")));
            if (what == "nothing" && c.kind == "nude_ask" && !shouldRemove) {
                Write({ static_cast<int>(Days()), god, c.who, "nothing", c.text });
                doneLabel = "dismissed (consensual)";
            } else {
                Do(god, c, what, v.curse);
                if (what == "curse") {
                    const auto cid = std::find(can.begin(), can.end(), v.curse) != can.end() ? v.curse : (can.empty() ? std::string{} : can.front());
                    doneLabel = cid.empty() ? "warning" : ("curse (" + Curses::What(cid).substr(0, Curses::What(cid).find(':')) + ")");
                } else {
                    doneLabel = what == "nothing" ? "dismissed (no action)" : what;
                }
            }
            if (shouldRemove) {
                WorldChat::RemovePostImage(c.postId, c.file, god, "non-consensual image");
                didRemoveImage = true;
            }
        }
        std::string summary = WorldChat::CleanText(a_summaryRaw);
        if (summary.size() < 12) {
            summary = "Case closed by " + god + " — " + Spelt(c.who);
            if (!affected.empty()) summary += " & " + affected;
            summary += " (" + CaseTitle(c) + "): " + doneLabel;
            if (didRemoveImage) summary += "; offending image removed";
            summary += ".";
        }
        if (a_godLine.empty()) {
            a_godLine = "This case is closed. Verdict: " + doneLabel + (didRemoveImage ? ". The picture has been removed." : ".");
        }
        json push;
        {
            std::scoped_lock lock(g_mx);
            if (g_room && g_room->id == a_roomId) {
                g_room->msgs.push_back({ god, "mod", a_godLine, NowMs() });
                g_room->msgs.push_back({ "System", "system", "Case closed — " + summary, NowMs() });
                g_room->status = "closed";
                g_room->verdict = doneLabel;
                g_room->summary = summary;
                g_room->closedAt = Clock::now();
                push = CaseStateUnlocked();
            }
        }
        if (involvesPlayer && push.is_object()) PushCaseState(push);
        WorldChat::Notice(summary);
        Browser::ModsAgain();
        logger::info("Moderators: closed private case room #{}: {}", a_roomId, summary);
    }

    void StepRoom()   // game thread
    {
        if (!Moderators::On()) return;
        std::uint32_t roomId = 0;
        std::string phase, god, accused, affected, reporter, kind, deed, caption, wasVerdict, file;
        std::vector<std::string> lines, npcSpeakers;
        json transcript = json::array();
        int before = 0;
        bool involvesPlayer = false;
        // Start next queued room if none active
        {
            std::optional<Case> nextCase;
            {
                std::scoped_lock lock(g_mx);
                if (!g_room && !g_roomQueue.empty()) {
                    nextCase = std::move(g_roomQueue.front());
                    g_roomQueue.pop_front();
                }
            }
            if (nextCase) {
                StartRoom(std::move(*nextCase));
                return;
            }
        }
        // Expire closed room after grace window
        {
            bool clearClosed = false;
            bool wasPlayer = false;
            {
                std::scoped_lock lock(g_mx);
                if (!g_room) return;
                if (g_room->status == "closed") {
                    const auto wait = g_room->involvesPlayer ? std::chrono::seconds(60) : std::chrono::seconds(4);
                    if (Clock::now() - g_room->closedAt >= wait) {
                        wasPlayer = g_room->involvesPlayer;
                        g_room.reset();
                        clearClosed = true;
                    }
                }
            }
            if (clearClosed) {
                if (wasPlayer) PushCaseState({ { "active", false } });
                return;
            }
        }
        // Check whether active open room is ready for next step
        {
            std::scoped_lock lock(g_mx);
            if (!g_room || g_room->status != "open") return;
            const auto now = Clock::now();
            if (g_room->busy) {
                if (now - g_room->lastStep > std::chrono::seconds(45)) g_room->busy = false;
                else return;
            }
            if (now < g_room->nextStep) return;
            const auto pl = Util::Lower(Util::PlayerName());
            for (const auto& m : g_room->members) {
                if (Util::Lower(m) != Util::Lower(g_room->god) && Util::Lower(m) != pl) npcSpeakers.push_back(m);
            }
            if (g_room->round == 0) phase = "open";
            else if (g_room->round == 1 && !npcSpeakers.empty()) phase = "reply";
            else phase = "verdict";
            g_room->busy = true;
            g_room->lastStep = now;
            roomId = g_room->id;
            god = g_room->god;
            accused = g_room->c.who;
            affected = IsChannelTag(g_room->c.about) ? std::string{} : g_room->c.about;
            reporter = g_room->c.by;
            kind = g_room->c.kind;
            deed = g_room->c.text;
            caption = g_room->c.caption;
            wasVerdict = g_room->c.was;
            file = g_room->c.file;
            lines = g_room->c.lines;
            involvesPlayer = g_room->involvesPlayer;
            before = Before(Key(accused));
            for (const auto& m : g_room->msgs) {
                if (m.role != "system") transcript.push_back({ { "who", m.who }, { "text", m.text } });
            }
        }
        json can = json::array();
        if (phase == "verdict" && kind != "appeal") {
            const bool grave = kind == "doxxing" || kind == "nude_nc" || kind == "nude_ask";
            if (grave || before > 0) {
                for (const auto& id : Curses::ForGod(god, accused)) can.push_back({ { "id", id }, { "what", Curses::What(id) } });
            }
        }
        std::string picDesc;
        if (!file.empty()) {
            picDesc = Eyes::Describe(file);
            if (picDesc.empty()) picDesc = Snap::Describe(file);
        }
        const auto runFallback = [=]() {
            if (phase == "open") {
                std::string msg;
                if (kind == "nude_ask") msg = accused + ", did " + affected + " consent to you posting that naked picture of them? " + affected + ", speak plainly.";
                else if (kind == "nude_nc") msg = accused + ", " + affected + " has reported you for sharing a naked picture of them without consent. Explain yourself.";
                else if (kind == "scam") msg = accused + ", you have been reported for a predatory trade bid. State your side.";
                else if (kind == "appeal") msg = "I have reopened this matter to hear your objection, " + reporter + ". Speak briefly.";
                else msg = accused + ", this matter has been brought before me: " + deed + ". Both sides may speak.";
                json push;
                {
                    std::scoped_lock lock(g_mx);
                    if (g_room && g_room->id == roomId && g_room->status == "open") {
                        g_room->busy = false;
                        g_room->msgs.push_back({ god, "mod", msg, NowMs() });
                        g_room->round = 1;
                        g_room->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer ? 22 : 5);
                        push = CaseStateUnlocked();
                    }
                }
                if (involvesPlayer && push.is_object()) PushCaseState(push);
            } else if (phase == "reply") {
                json push;
                {
                    std::scoped_lock lock(g_mx);
                    if (g_room && g_room->id == roomId && g_room->status == "open") {
                        g_room->busy = false;
                        for (const auto& sp : npcSpeakers) {
                            const bool isAcc = Util::Lower(sp) == Util::Lower(accused);
                            std::string line = isAcc
                                ? (kind == "nude_ask" ? "I thought they didn't mind, though I never asked directly." : "I heard you. I'll keep it in mind.")
                                : (kind == "nude_nc" || kind == "nude_ask" ? "I did not agree to that picture being shared. Take it down." : "I stand by my report.");
                            g_room->msgs.push_back({ sp, isAcc ? "accused" : "affected", line, NowMs() });
                        }
                        g_room->round = 2;
                        g_room->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer && !g_room->playerSpoke ? 20 : 5);
                        push = CaseStateUnlocked();
                    }
                }
                if (involvesPlayer && push.is_object()) PushCaseState(push);
            } else {
                const bool guilty = kind != "report";
                const bool removeImg = kind == "nude_nc" || kind == "nude_ask";
                FinishRoomVerdict(roomId, {}, guilty ? "warning" : "nothing", removeImg, {});
            }
        };
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) {
            runFallback();
            return;
        }
        const json ctx = {
            { "phase", phase }, { "kind", kind }, { "god", god },
            { "accused", accused }, { "affected", affected }, { "reporter", reporter },
            { "deed", deed }, { "lines", lines }, { "caption", Util::Utf8Prefix(caption, 200) },
            { "pic_desc", Util::Utf8Prefix(picDesc, 220) }, { "transcript", transcript },
            { "npc_speakers", npcSpeakers }, { "player_name", Util::PlayerName() },
            { "before", before }, { "can", can }, { "was_verdict", wasVerdict }
        };
        const bool queued = PublicSendCustomPromptToLLM("oculory_mod_case", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
            [roomId, phase, god, accused, affected, involvesPlayer, npcSpeakers, runFallback](const char* a_resp, int a_ok) {
                const std::string raw = a_resp ? a_resp : "";
                Util::RunOnGameThread([roomId, phase, god, accused, affected, involvesPlayer, npcSpeakers, raw, a_ok, runFallback]() {
                    if (!a_ok || raw.empty()) {
                        runFallback();
                        return;
                    }
                    if (phase == "open") {
                        std::string line;
                        std::istringstream iss(raw);
                        std::string ln;
                        while (std::getline(iss, ln)) {
                            const auto t = Util::Trim(ln);
                            if (t.empty()) continue;
                            const auto col = t.find(':');
                            line = WorldChat::CleanText(col != std::string::npos ? t.substr(col + 1) : t);
                            if (!line.empty()) break;
                        }
                        if (line.empty()) { runFallback(); return; }
                        json push;
                        {
                            std::scoped_lock lock(g_mx);
                            if (!g_room || g_room->id != roomId || g_room->status != "open") return;
                            g_room->busy = false;
                            g_room->msgs.push_back({ god, "mod", line, NowMs() });
                            g_room->round = 1;
                            g_room->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer ? 22 : 5);
                            push = CaseStateUnlocked();
                        }
                        if (involvesPlayer && push.is_object()) PushCaseState(push);
                        return;
                    }
                    if (phase == "reply") {
                        std::vector<CaseMsg> parsed;
                        const auto pl = Util::Lower(Util::PlayerName());
                        std::istringstream iss(raw);
                        std::string ln;
                        while (std::getline(iss, ln) && parsed.size() < 2) {
                            const auto t = Util::Trim(ln);
                            const auto col = t.find(':');
                            if (col == std::string::npos || col == 0) continue;
                            auto sp = Util::Trim(t.substr(0, col));
                            auto msg = WorldChat::CleanText(t.substr(col + 1));
                            if (sp.empty() || msg.empty() || Util::Lower(sp) == pl) continue;
                            // Match against allowed NPC speakers
                            std::string matched;
                            for (const auto& allowed : npcSpeakers) {
                                if (Util::Lower(allowed) == Util::Lower(sp) || Util::Lower(allowed).find(Util::Lower(sp)) == 0) { matched = allowed; break; }
                            }
                            if (matched.empty()) continue;
                            const std::string role = Util::Lower(matched) == Util::Lower(accused) ? "accused" : "affected";
                            parsed.push_back({ matched, role, msg, NowMs() });
                        }
                        if (parsed.empty()) { runFallback(); return; }
                        json push;
                        {
                            std::scoped_lock lock(g_mx);
                            if (!g_room || g_room->id != roomId || g_room->status != "open") return;
                            g_room->busy = false;
                            for (auto& m : parsed) g_room->msgs.push_back(std::move(m));
                            g_room->round = 2;
                            g_room->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer && !g_room->playerSpoke ? 20 : 5);
                            push = CaseStateUnlocked();
                        }
                        if (involvesPlayer && push.is_object()) PushCaseState(push);
                        return;
                    }
                    // phase == "verdict"
                    std::string godLine, verdictRaw, summaryRaw;
                    bool removeImg = false;
                    std::istringstream iss(raw);
                    std::string ln;
                    while (std::getline(iss, ln)) {
                        const auto t = Util::Trim(ln);
                        if (t.empty()) continue;
                        const auto low = Util::Lower(t);
                        if (low.starts_with("verdict:")) {
                            verdictRaw = Util::Trim(t.substr(8));
                        } else if (low.starts_with("remove_image:") || low.starts_with("remove image:")) {
                            const auto val = Util::Lower(Util::Trim(t.substr(t.find(':') + 1)));
                            removeImg = val.find("yes") != std::string::npos || val.find("true") != std::string::npos || val.find("remove") != std::string::npos;
                        } else if (low.starts_with("summary:")) {
                            summaryRaw = Util::Trim(t.substr(8));
                        } else if (godLine.empty()) {
                            const auto col = t.find(':');
                            godLine = WorldChat::CleanText(col != std::string::npos ? t.substr(col + 1) : t);
                        }
                    }
                    FinishRoomVerdict(roomId, godLine, verdictRaw, removeImg, summaryRaw);
                });
            });
        if (!queued) runFallback();
    }
}

namespace
{
    // 2.7.2: a post that objects to a verdict, said to the god or naming them: by whoever got it, whom it was about, or you.
    void Objection(const std::string& a_name, const std::string& a_text, const std::string& a_to)
    {
        if (!ModCore::Objects(a_text)) return;
        const bool useRoom = Flag("mdCaseRooms", true);
        const auto by = Key(a_name), low = Util::Lower(a_text), to = Util::Lower(a_to);
        std::scoped_lock lock(g_mx);
        for (auto it = g_judged.rbegin(); it != g_judged.rend(); ++it) {
            auto& j = *it;
            const auto god = Util::Lower(j.god);
            if (Days() - j.day > 1.05 || j.day > Days() || (to != god && low.find(god) == std::string::npos)) continue;
            const bool owner = !j.about.empty() && Key(j.about) == by;
            if (!owner && by != Key(j.who) && !by.empty()) continue;
            const bool waived = owner && j.kind == "doxxing" && !ModCore::Minds(a_text);
            if (j.again >= 2 && !waived) return;   // twice is enough
            if (std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return c.kind == "appeal" && c.must == j.god && Key(c.who) == Key(j.who); })) return;
            if (std::any_of(g_roomQueue.begin(), g_roomQueue.end(), [&](const Case& c) { return c.kind == "appeal" && c.must == j.god && Key(c.who) == Key(j.who); })) return;
            if (g_room && g_room->c.kind == "appeal" && g_room->god == j.god && Key(g_room->c.who) == Key(j.who)) return;
            ++j.again;
            Case c{ "appeal", j.who, j.about, Spelt(a_name), j.lines };
            c.text = j.text, c.doubt = j.doubt, c.must = j.god, c.said = Util::Utf8Prefix(a_text, 300), c.was = j.what, c.waived = waived;
            logger::info("Moderators: {} objects to {}'s verdict on {}: {} looks again", c.by, j.god, j.who, j.god);
            if (useRoom) g_roomQueue.push_front(std::move(c));
            else g_cases.push_front(std::move(c));
            return;
        }
    }
}

namespace Moderators
{
    bool On() { return Flag("mdOn", true); }
    // Whether that god is about to look at a verdict of theirs again: what they would answer meanwhile is left out.
    bool LooksAgain(const std::string& a_god)
    {
        std::scoped_lock lock(g_mx);
        return std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return c.kind == "appeal" && c.must == a_god; }) ||
               std::any_of(g_roomQueue.begin(), g_roomQueue.end(), [&](const Case& c) { return c.kind == "appeal" && c.must == a_god; }) ||
               (g_room && g_room->status == "open" && g_room->c.kind == "appeal" && g_room->god == a_god);
    }
    std::pair<std::string, std::string> Duty() { return ModCore::Duty(static_cast<int>(Days())); }

    void Read(const std::string& a_name, const std::string& a_text, const std::string& a_to, const std::string& a_chan, bool a_reply)
    {
        if (!On() || a_text.empty() || God(a_name)) return;
        Objection(a_name, a_text, a_to);
        std::optional<ModCore::Found> f;
        {
            std::scoped_lock lock(g_mx);
            f = g_watch.Read({ Key(a_name), a_text, a_to.empty() ? std::string("-") : Key(a_to), std::chrono::duration<double>(Clock::now().time_since_epoch()).count(), a_chan.empty() ? std::string("chat") : a_chan, a_reply }, Flag("mdStrict", false));
        }
        if (!f) return;
        if (f->kind == "offtopic") {
            Case c{ "offtopic", Spelt(a_name), f->about, "", f->lines };
            c.doubt = f->lines.size() < 2;
            Open(std::move(c));
            return;
        }
        if (f->about == "-") {
            f->about.clear();
            if (f->kind == "cruelty") return;
        }
        Case c{ f->kind, Spelt(a_name), a_to, f->kind == "cruelty" ? Spelt(a_to) : std::string{}, f->lines };
        Open(std::move(c));
    }
    void GaveAway(const std::string& a_name, const std::string& a_whom, const std::string& a_share, const std::string& a_line, bool a_plain)
    {
        Case c{ "doxxing", Spelt(a_name), a_whom, "", { a_line } };
        c.doubt = !a_plain;
        const auto keeps = a_whom + " shows where they are to " + (a_share == "friends" ? "friends only" : "nobody");
        c.text = a_plain ? c.who + " told the whole channel where " + a_whom + " is. " + keeps + ". That is doxxing" : c.who + " wrote something with " + a_whom + " and a place in it, and " + keeps;
        Open(std::move(c));
    }
    std::string Report(const std::string& a_name, const std::string& a_why)   // by you; what to tell you
    {
        if (!On()) return "Nobody moderates World chat (the menu: World chat > The moderators).";
        if (Key(a_name).empty()) return "You can't report yourself. The gods appreciate the thought.";
        if (God(a_name)) return a_name + " has been told, and is amused.";
        Case c{ "report", a_name, "", Util::PlayerName(), {} };
        {
            std::scoped_lock lock(g_mx);
            c.lines = g_watch.Lately(Key(a_name), 5);
            if (const auto it = g_last.find(Key(a_name)); it != g_last.end() && Clock::now() - it->second < std::chrono::minutes(1)) return a_name + " has only just been looked at.";
        }
        if (c.lines.empty()) return a_name + " has written nothing lately that anyone could look at.";
        c.text = Util::PlayerName() + " has reported " + a_name + (a_why.empty() ? std::string{} : ": " + Util::Utf8Prefix(a_why, 160));
        Open(std::move(c));
        return "Reported. The gods will look at what " + a_name + " wrote.";
    }
    std::string ReportScam(const std::string& a_name, const std::string& a_item, int a_bid, int a_asked)
    {
        if (!On()) return "Nobody moderates World chat (the menu: World chat > The moderators).";
        if (Key(a_name).empty()) return "You can't report yourself. The gods appreciate the thought.";
        if (God(a_name)) return a_name + " laughs off your scam report.";
        {
            std::scoped_lock lock(g_mx);
            if (const auto it = g_last.find(Key(a_name)); it != g_last.end() && Clock::now() - it->second < std::chrono::minutes(1)) {
                return a_name + " has only just been looked at.";
            }
        }
        const auto evidence = std::format("Bid {} gold on {} (seller asked {} gold)", a_bid, a_item, a_asked);
        Case c{ "scam", Spelt(a_name), "trade", Util::PlayerName(), { evidence } };
        c.text = std::format("{} reported {} for a trade scam: bidding {} gold on {} when {} gold was asked", Util::PlayerName(), c.who, a_bid, a_item, a_asked);
        Open(std::move(c));
        return std::format("Reported {} to the moderators for a {}g scam bid.", c.who, a_bid);
    }

    void ReportNude(const std::string& a_poster, const std::string& a_subject, const std::string& a_file, std::uint32_t a_postId, const std::string& a_caption, const std::string& a_why)
    {
        if (!On() || a_poster.empty() || a_subject.empty() || God(a_poster)) return;
        Case c{ "nude_nc", Spelt(a_poster), Spelt(a_subject), Spelt(a_subject), {} };
        if (!a_caption.empty()) c.lines.push_back("Post caption: \"" + Util::Utf8Prefix(a_caption, 180) + "\"");
        if (!a_why.empty()) c.lines.push_back(Spelt(a_subject) + " says: \"" + Util::Utf8Prefix(a_why, 180) + "\"");
        c.file = a_file;
        c.postId = a_postId;
        c.caption = a_caption;
        c.text = Spelt(a_subject) + " reported " + c.who + " for posting a naked picture of " + Spelt(a_subject) + " without consent";
        Open(std::move(c));
    }

    void AskNudeConsent(const std::string& a_poster, const std::string& a_subject, const std::string& a_file, std::uint32_t a_postId, const std::string& a_caption)
    {
        if (!On() || a_poster.empty() || a_subject.empty() || God(a_poster)) return;
        Case c{ "nude_ask", Spelt(a_poster), Spelt(a_subject), "", {} };
        if (!a_caption.empty()) c.lines.push_back("Post caption: \"" + Util::Utf8Prefix(a_caption, 180) + "\"");
        c.file = a_file;
        c.postId = a_postId;
        c.caption = a_caption;
        c.doubt = true;
        c.text = c.who + " posted a naked picture of " + Spelt(a_subject) + "; moderator asks whether " + Spelt(a_subject) + " consented";
        Open(std::move(c));
    }

    void CaseSay(const std::string& a_text)
    {
        const auto clean = WorldChat::CleanText(a_text);
        if (clean.empty()) return;
        json push;
        {
            std::scoped_lock lock(g_mx);
            if (!g_room || !g_room->involvesPlayer || g_room->status != "open") return;
            g_room->msgs.push_back({ Util::PlayerName(), "player", clean, NowMs() });
            g_room->playerSpoke = true;
            if (!g_room->busy) g_room->nextStep = Clock::now() + std::chrono::milliseconds(1500);
            push = CaseStateUnlocked();
        }
        PushCaseState(push);
    }

    void DismissCase()
    {
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            if (g_room && g_room->status == "closed") {
                g_room.reset();
                changed = true;
            }
        }
        if (changed) PushCaseState({ { "active", false } });
    }

    json CaseState()
    {
        std::scoped_lock lock(g_mx);
        return CaseStateUnlocked();
    }

    void PushCase()
    {
        PushCaseState(CaseState());
    }

    bool Waiting()
    {
        std::scoped_lock lock(g_mx);
        return std::any_of(g_cases.begin(), g_cases.end(), [](const Case& c) { return c.god.empty(); });
    }
    // The next case, for a god who speaks now (World chat's divine turn), or nothing. World chat's lock may be held.
    std::optional<json> Next(const std::vector<std::string>& a_activeGods)
    {
        const auto [divine, prince] = Duty();
        // 2.8.3: Today's Hosts are on duty, while EVERY Divine & Daedric Prince active in chat has moderator rights.
        std::vector<std::string> pool;
        const auto addGod = [&](const std::string& g) {
            if (g.empty()) return;
            for (const auto& x : pool) if (Util::Lower(x) == Util::Lower(g)) return;
            pool.push_back(g);
        };
        addGod(divine);
        addGod(prince);
        for (const auto& ag : a_activeGods) addGod(ag);
        json ad;
        std::string god, who;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [](const Case& c) { return c.god.empty(); });
            if (it == g_cases.end()) return std::nullopt;
            if (!it->must.empty()) {
                god = it->must;
            } else if (pool.size() > 2 && (g_rng() % 100) < 55) {
                // Prefer an active god/Prince currently participating in chat (beyond just the 2 daily hosts)
                god = pool[2 + (g_rng() % (pool.size() - 2))];
            } else {
                god = (g_rng() % 2) ? divine : prince;
            }
            it->god = god, it->given = Clock::now();
            who = it->who;
            json lines = json::array();
            for (std::size_t i = it->lines.size() > 5 ? it->lines.size() - 5 : 0; i < it->lines.size(); ++i) lines.push_back(Util::Utf8Prefix(it->lines[i], 200));
            ad = { { "god", god }, { "target", it->who }, { "self", false }, { "reprimand", true }, { "kind", it->kind }, { "deed", it->text + (it->kind == "report" || it->kind == "appeal" || it->doubt ? "" : ", and those who keep the network do not allow it.") }, { "lines", lines }, { "before", Before(Key(it->who)) }, { "grave", it->kind == "doxxing" && !it->doubt }, { "reporter", it->by },
                { "doubt", it->doubt }, { "about", it->about }, { "objection", it->said }, { "verdict", it->was }, { "waived", it->waived } };
            if (it->kind == "appeal") {
                ad["can"] = json::array();
                return std::optional<json>(std::in_place, std::move(ad));
            }
        }
        json can = json::array();
        if (ad.value("grave", false) || ad.value("before", 0) > 0)   // a first time ends with a warning: no curse to promise
            for (const auto& id : Curses::ForGod(god, who)) can.push_back({ { "id", id }, { "what", Curses::What(id) } });
        ad["can"] = can;
        return std::optional<json>(std::in_place, std::move(ad));
    }
    // The god has answered: the verdict is taken off the text and done. Any thread.
    void Decide(const json& a_ad, std::string& a_text)
    {
        std::vector<std::string> can;
        for (const auto& c : a_ad.value("can", json::array())) can.push_back(Util::JStr(c, "id"));
        const bool appeal = Util::JStr(a_ad, "kind") == "appeal";
        const auto second = appeal ? ModCore::ReadAgain(a_text) : std::string{};
        const auto v = appeal ? ModCore::Verdict{} : ModCore::Read(a_text, can);
        const auto god = Util::JStr(a_ad, "god"), who = Util::JStr(a_ad, "target");
        Case c;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [&](const Case& x) { return x.who == who && x.god == god; });
            if (it == g_cases.end()) return;
            c = *it;
            g_cases.erase(it);
        }
        if (appeal) {   // 2.7.2: nothing readable: a doubt goes to whoever wrote it
            const bool lifted = c.waived || second == "lifted" || (second.empty() && c.doubt);
            Util::RunOnGameThread([god, c, lifted]() { Again(god, c, lifted); });
            return;
        }
        const auto what = ModCore::Ladder(v.what, a_ad.value("before", 0), a_ad.value("grave", false), !can.empty());
        Util::RunOnGameThread([god, c, what, curse = v.curse]() { Do(god, c, what, curse); });
    }

    bool Silenced(const std::string& a_name)
    {
        if (!On()) return false;
        std::scoped_lock lock(g_mx);
        const auto it = g_silent.find(Key(a_name));
        return it != g_silent.end() && it->second > Days();
    }
    void Pardoned(const std::string& a_name, const std::string& a_god, bool a_over)
    {
        Write({ static_cast<int>(Days()), a_god, Spelt(a_name), "apology", a_over ? "The curse is over." : "What is left of the curse is halved." });
    }

    // Game thread, about once a second: cases nobody spoke about (no model, the gods' remarks off): settled with ready words.
    void Tick(bool a_godsSpeak)
    {
        if (On() && Flag("mdMotd", true)) Morning();   // 2.6.0
        StepRoom();                                     // 2.8.9: drive active temporary private moderator case group chat
        std::optional<Case> c;
        {
            std::scoped_lock lock(g_mx);
            const auto now = Clock::now();
            for (auto& x : g_cases) {
                if (!x.god.empty() && now - x.given > std::chrono::minutes(4)) x.god.clear(), x.at = now - std::chrono::minutes(10);   // the turn came to nothing
            }
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [&](const Case& x) { return x.god.empty() && now - x.at > (a_godsSpeak ? std::chrono::seconds(400) : std::chrono::seconds(20)); });
            if (it != g_cases.end()) c = *it, g_cases.erase(it);
            std::erase_if(g_silent, [&](const auto& s) { return s.second <= Days(); });
        }
        if (!c) return;
        const auto [divine, prince] = Duty();
        const auto god = !c->must.empty() ? c->must : g_rng() % 2 ? divine : prince;
        if (c->kind == "appeal") {   // 2.7.2
            const bool lifted = c->waived || c->doubt;
            WorldChat::SaysNow(god, lifted ? "I have read it again, " + c->who + ". It was no wrong of yours. I take it back." : "I have read it again, " + c->who + ". It stands.");
            Again(god, *c, lifted);
            return;
        }
        int before = 0;
        {
            std::scoped_lock lock(g_mx);
            before = Before(Key(c->who));
        }
        if (c->kind == "report") {   // nobody judges a report without reading it: noted, no more
            Write({ static_cast<int>(Days()), god, c->who, "nothing", c->text });
            return;
        }
        if (c->doubt) {   // nobody judges a doubt without reading it either
            Write({ static_cast<int>(Days()), god, c->who, "nothing", c->text });
            return;
        }
        const auto what = ModCore::Ladder("", before, c->kind == "doxxing", !Curses::ForGod(god, c->who).empty());
        static constexpr const char* kWarn[] = { "%w. Enough. I keep this network, and I am watching.", "I have read it all, %w, and once was too often. Stop.", "%w, there is one rule about this, and you have found it. Do not find it again." };
        static constexpr const char* kCurse[] = { "%w was warned. Now %w is cursed. I trust everyone will enjoy it more than %w does.", "Words did not help, %w. Perhaps this will.", "So be it, %w. A day of this, and then we speak again." };
        static constexpr const char* kSilence[] = { "Three hours of silence, %w. Listen to how pleasant it is." };
        std::string text = what == "curse" ? kCurse[g_rng() % 3] : what == "silence" ? kSilence[0] : kWarn[g_rng() % 3];
        for (std::size_t at; (at = text.find("%w")) != std::string::npos;) text.replace(at, 2, c->who);
        WorldChat::SaysNow(god, text);
        Do(god, *c, what, {});
    }

    json Page()
    {
        const auto [divine, prince] = Duty();
        json log = json::array(), silent = json::array();
        const int today = static_cast<int>(Days());
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) log.push_back({ { "ago", std::max(0, today - it->day) }, { "god", it->god }, { "who", it->who }, { "what", it->what }, { "why", it->why } });
            for (const auto& [k, u] : g_silent) {
                if (u > Days()) silent.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "hours", static_cast<int>(std::ceil((u - Days()) * 24)) } });
            }
        }
        json motd = nullptr;   // 2.6.0
        if (Flag("mdMotd", true)) {
            std::scoped_lock lock(g_mx);
            if (g_motd.day == today) motd = { { "divine", g_motd.divine }, { "prince", g_motd.prince } };
        }
        return { { "on", On() }, { "divine", divine }, { "prince", prince }, { "motd", motd }, { "log", log }, { "silent", silent }, { "cursed", Curses::List() }, { "book", Curses::Book() } };
    }
    json Today()
    {
        if (!On() || !Flag("mdMotd", true)) return nullptr;
        const auto [divine, prince] = Duty();
        const int today = static_cast<int>(Days());
        std::scoped_lock lock(g_mx);
        if (g_motd.day != today) return nullptr;
        return { { "divine", divine }, { "prince", prince }, { "divineSays", g_motd.divine }, { "princeSays", g_motd.prince } };
    }
    json Save()
    {
        std::scoped_lock lock(g_mx);
        json log = json::array();
        for (const auto& e : g_log) log.push_back({ { "d", e.day }, { "g", e.god }, { "w", e.who }, { "v", e.what }, { "y", e.why } });
        json judged = json::array();
        for (const auto& x : g_judged) judged.push_back({ { "g", x.god }, { "w", x.who }, { "a", x.about }, { "k", x.kind }, { "v", x.what }, { "t", x.text }, { "l", x.lines }, { "d", x.day }, { "u", x.doubt }, { "n", x.again } });
        return { { "judged", judged }, { "log", log }, { "before", g_before }, { "silent", g_silent }, { "motd", { { "day", g_motd.day }, { "divine", g_motd.divine }, { "prince", g_motd.prince }, { "before", g_motdBefore } } } };
    }
    void Clear()
    {
        bool hadPlayerRoom = false;
        {
            std::scoped_lock lock(g_mx);
            hadPlayerRoom = g_room && g_room->involvesPlayer;
            g_watch.Clear(), g_cases.clear(), g_roomQueue.clear(), g_room.reset(), g_log.clear(), g_before.clear(), g_silent.clear(), g_last.clear(), g_judged.clear();
            g_motd = {}, g_motdBefore.clear();
        }
        if (hadPlayerRoom) PushCaseState({ { "active", false } });
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        for (const auto& e : a_j.value("log", json::array())) g_log.push_back({ e.value("d", 0), e.value("g", std::string{}), e.value("w", std::string{}), e.value("v", std::string{}), e.value("y", std::string{}) });
        try {
            for (const auto& x : a_j.value("judged", json::array()))
                g_judged.push_back({ x.value("g", std::string{}), x.value("w", std::string{}), x.value("a", std::string{}), x.value("k", std::string{}), x.value("v", std::string{}), x.value("t", std::string{}), x.value("l", std::vector<std::string>{}), x.value("d", 0.0), x.value("u", false), x.value("n", 0) });
            if (!a_j.contains("judged")) {   // a save from before 2.7.2, whose check was a coarse one: those can be looked at again too
                for (const auto& e : g_log) {
                    const auto a = e.why.find(" where "), b = e.why.find(" is, though ");
                    if (e.what == "nothing" || e.what == "apology" || e.why.find("told the whole channel where") == std::string::npos || b == std::string::npos || a + 7 >= b) continue;
                    g_judged.push_back({ e.god, e.who, e.why.substr(a + 7, b - a - 7), "doxxing", e.what, e.why, {}, static_cast<double>(e.day), true });
                }
                while (g_judged.size() > 8) g_judged.pop_front();
            }
        } catch (...) {}
        try {
            g_before = a_j.value("before", json::object()).get<std::map<std::string, std::vector<int>>>();
            g_silent = a_j.value("silent", json::object()).get<std::map<std::string, double>>();
            const auto m = a_j.value("motd", json::object());
            g_motd = { m.value("day", -1), m.value("divine", std::string{}), m.value("prince", std::string{}) };
            g_motdBefore = m.value("before", json::array()).get<std::deque<std::string>>();
        } catch (...) {}
    }
}
