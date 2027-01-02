#include "Oculory.h"
#include "ContestCore.h"
#include "ModCore.h"
#include "PublicAPI.h"

// The moderators & Resolution Center (2.4.0 – 2.9.1):
// Every Divine and Daedric Prince holds moderator rights across Oculory; each game day a Divine and a Prince serve as
// Today's Hosts. Beyond warnings, curses and 3-hour silence, moderators can issue targeted sanctions (gold restitution
// fines, renown deductions, channel/media posting restrictions, ordered public apologies, post/image redactions,
// binding truces, and 24-hour probation).
//
// Cases and disputes are handled in Oculory's Resolution Center (http://skyrim.net/cases) and synced to a temporary
// private Case tab in the chatbox whenever the player is a participant.
// 2.9.1:
//  - ZERO fabricated/synthetic NPC cases: every case originates strictly from a real committed Oculory infraction or a
//    real player/NPC report, with a dedicated structured Evidence section.
//  - No artificial 4-case cap on active sessions; resolved archive holds up to 1000 cases.
//  - Updates, apology fulfillments, and appeals stay attached to the SAME Case # (timeline updates + reopened review),
//    never spawning duplicate case numbers, and apologies never false-trigger verdict appeals.
//
// Lock discipline: g_mx protects only this module's containers; it is NEVER held while calling into other modules.

namespace
{
    using Clock = std::chrono::steady_clock;

    struct EvidenceItem
    {
        std::string kind;       // "post" | "image" | "trade" | "doxx" | "statement"
        std::string label;      // e.g. "[Trade] Post #142", "Trade Offer Bid", "Flagged Picture"
        std::string text;       // exact quote / bid / statement
        std::string file;       // optional picture filename
        std::uint32_t postId = 0;
    };

    struct CaseUpdate
    {
        int day = 0;
        std::string kind;       // "ruling" | "fulfillment" | "appeal" | "witness" | "offer"
        std::string by;
        std::string text;
    };

    struct Case
    {
        std::string kind, who, about, by;       // kind: spam|cruelty|doxxing|offtopic|scam|nude_nc|nude_ask|impersonation|contest|wall_abuse|dispute|report|appeal
        std::vector<std::string> lines;
        std::vector<EvidenceItem> evidence;
        std::string text;
        Clock::time_point at = Clock::now();
        std::string god;
        Clock::time_point given{};
        bool doubt = false;
        std::string must;                       // preferred or required moderator
        std::string said, was;                  // appeal: objection & prior verdict
        bool waived = false;
        std::string file;                       // evidence image file
        std::uint32_t postId = 0;               // World post id for redaction / image removal
        std::string caption;
        std::uint32_t appealOf = 0;             // resolved case id being appealed (0 none)
        std::uint32_t receiptId = 0;            // 2.9.7: Store receipt id for trade_dispute cases
    };

    struct CaseMsg
    {
        std::string who, role, text;            // role: "mod", "accused", "affected", "witness", "player", "system"
        std::int64_t ms = 0;
    };

    struct CaseRoom
    {
        std::uint32_t id = 0;
        Case c;
        std::string origKind;                   // preserved across appeals so case title stays coherent
        std::string god;
        std::vector<std::string> members;
        std::vector<std::string> witnesses;
        bool involvesPlayer = false;
        bool playerSpoke = false;
        bool dismissed = false;                 // chatbox HUD tab dismissed (still visible in Resolution Center)
        bool inAppeal = false;                  // currently reopened under appeal (same Case #)
        int openedDay = 0;
        int closedDay = 0;
        int appealCount = 0;
        int offeredGold = 0;
        std::vector<CaseMsg> msgs;
        std::vector<CaseUpdate> updates;
        std::string status = "open";            // "open" or "closed"
        std::string verdict, punishmentStatus, summary;
        std::string outcome, liable, winner, reason;   // 2.9.9: clear unambiguous ruling fields (Guilty/Dismissed/Settled + who won + why)
        std::vector<std::string> sanctions;
        int round = 0;                          // 0: open, 1: reply, 2: verdict
        bool busy = false;
        Clock::time_point lastStep{};
        Clock::time_point nextStep{};
        Clock::time_point closedAt{};
    };

    struct Judged
    {
        std::string god, who, about, kind, what, text;
        std::vector<std::string> lines;
        double day = 0;
        bool doubt = false;
        int again = 0;
        std::uint32_t caseId = 0;
    };

    struct Entry { int day = 0; std::string god, who, what, why; std::uint32_t caseId = 0; };

    struct Restriction { std::string scope, god, why; double until = 0; std::uint32_t caseId = 0; };
    struct Probation { std::string god, why; double until = 0; std::uint32_t caseId = 0; };
    struct ApologyOrder { std::string who, to, god, why; double until = 0; std::uint32_t caseId = 0; };
    struct Truce { std::string a, b, god; double until = 0; std::uint32_t caseId = 0; };

    struct Motd { int day = -1; std::string divine, prince; };

    constexpr std::size_t kMaxResolvedCases = 1000;

    std::mutex g_mx;
    ModCore::Watch g_watch;
    std::deque<Case> g_cases;                           // fast direct reprimands (spam, simple offtopic, or mdCaseRooms off)
    std::deque<Case> g_roomQueue;                       // cases waiting to open on game thread
    std::deque<CaseRoom> g_activeRooms;                 // unlimited concurrent open Resolution Center cases
    std::deque<CaseRoom> g_resolvedRooms;               // up to 1000 archived resolved cases (saved in co-save)
    std::uint32_t g_nextRoomId = 1;
    std::deque<Entry> g_log;
    std::deque<Judged> g_judged;
    std::map<std::string, std::vector<int>> g_before;   // small letters ("" you) -> days disciplined
    std::map<std::string, double> g_silent;             // until game day
    std::map<std::string, std::vector<Restriction>> g_restrict;
    std::map<std::string, Probation> g_probation;
    std::map<std::string, ApologyOrder> g_apologies;
    std::vector<Truce> g_truces;
    std::map<std::string, Clock::time_point> g_last;
    std::mt19937 g_rng{ std::random_device{}() };

    Motd g_motd;
    std::deque<std::string> g_motdBefore;
    std::atomic<bool> g_motdBusy{ false };
    Clock::time_point g_motdSince{};

    std::string ReadyWords(const std::string& a_god)
    {
        static const std::map<std::string, const char*> kWords{
            { "Akatosh", "You have been given this day once. Spend it as if you knew that." },
            { "Arkay", "Everyone who reads this will meet me. Be kind to each other on the way." },
            { "Dibella", "Look up from the lattice once today. Something beautiful is standing near you." },
            { "Julianos", "Before you write that you are certain, look it up. Before you look it up, think." },
            { "Kynareth", "The wind carries whatever you send it. Send something it can be proud of." },
            { "Mara", "Somebody is waiting for a word from you. You know who. Write it." },
            { "Stendarr", "Mercy costs nothing here, and still so few of you spend it." },
            { "Talos", "Stand up for somebody today. It is easier than you think, and harder than you say." },
            { "Zenithar", "An honest price needs no exclamation marks." },
            { "Azura", "I have seen how tonight ends. Some of you should go to bed early." },
            { "Boethiah", "If nobody disagrees with you, you have said nothing. Try again." },
            { "Clavicus Vile", "Ask me for anything today. Read what you asked for afterwards." },
            { "Hermaeus Mora", "I keep everything you have ever written here. Everything. Good morning." },
            { "Hircine", "Run. It does not matter from what. You will feel better, and so shall I." },
            { "Jyggalag", "Your posts are in no order. I have counted them. All of them." },
            { "Malacath", "They laughed at you. Good. Now work, and let them watch." },
            { "Mehrunes Dagon", "Change something today, before I do." },
            { "Mephala", "One of you has told a secret this week. The other knows it by now." },
            { "Meridia", "Clean your resonators. I can see the smudges from here." },
            { "Molag Bal", "Go on and argue. Each of you believes to be the one who is winning." },
            { "Namira", "Someone unwashed was kinder than you today. Remember who." },
            { "Nocturnal", "I know who has been out at night. So do your boots." },
            { "Peryite", "Everything in its place, everyone at their task. And wash your hands." },
            { "Sanguine", "Whatever you were going to do today, the tavern was a better idea." },
            { "Sheogorath", "Today is Fredas. Unless it is not. In that case, cheese." },
            { "Vaermina", "You dreamt of me. You will remember it around noon." }
        };
        const auto it = kWords.find(a_god);
        return it == kWords.end() ? "Behave. We are reading along." : it->second;
    }

    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    std::int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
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
        const auto k = Util::Lower(Util::Trim(a_name));
        return std::any_of(ModCore::kPrinces.begin(), ModCore::kPrinces.end(), [&](const char* g) { return Util::Lower(g) == k; }) ||
               std::any_of(ModCore::kDivines.begin(), ModCore::kDivines.end(), [&](const char* g) { return Util::Lower(g) == k; });
    }
    std::string CanonicalGod(const std::string& a_name)
    {
        const auto k = Util::Lower(Util::Trim(a_name));
        for (const char* g : ModCore::kDivines) if (Util::Lower(g) == k) return g;
        for (const char* g : ModCore::kPrinces) if (Util::Lower(g) == k) return g;
        return {};
    }
    bool IsChannelTag(const std::string& a_s)
    {
        const auto l = Util::Lower(Util::Trim(a_s));
        return l.empty() || l == "trade" || l == "lfm" || l == "guild" || l == "chat" || l == "world";
    }
    std::string ChanTagLabel(const std::string& a_c)
    {
        const auto l = Util::Lower(a_c);
        if (l == "trade") return "[Trade]";
        if (l == "lfm") return "[LFM]";
        if (l == "guild") return "[Recruit]";
        return "[World]";
    }
    int Before(const std::string& a_key)   // g_mx held: offenses in past week (+1 if currently on probation)
    {
        const double now = Days();
        const int today = static_cast<int>(now);
        auto& d = g_before[a_key];
        std::erase_if(d, [&](int x) { return today - x > 7 || x > today; });
        int count = static_cast<int>(d.size());
        if (const auto pit = g_probation.find(a_key); pit != g_probation.end() && pit->second.until > now) ++count;
        return count;
    }
    void Write(const Entry& a_e)
    {
        std::scoped_lock lock(g_mx);
        g_log.push_back(a_e);
        while (g_log.size() > 120) g_log.pop_front();
    }
    std::string ScopeLabel(const std::string& a_scope)
    {
        if (a_scope == "media") return "posting pictures";
        if (a_scope == "lfm") return "LFM channel";
        if (a_scope == "guild") return "Recruitment channel";
        return "Trade channel";
    }
    std::string TitleForKind(const std::string& a_kind, const std::string& a_about)
    {
        if (a_kind == "nude_ask") return "Consent Inquiry: " + Spelt(a_about);
        if (a_kind == "nude_nc") return "Non-Consensual Image Report";
        if (a_kind == "cruelty") return "Harassment Dispute";
        if (a_kind == "doxxing") return "Whereabouts / Doxxing Review";
        if (a_kind == "scam") return "Trade Fraud & Scam Dispute";
        if (a_kind == "trade_dispute") return "Store Order & Refund Dispute";
        if (a_kind == "impersonation") return "Faction Impersonation Claim";
        if (a_kind == "contest") return "Challenge & Contest Dispute";
        if (a_kind == "wall_abuse") return "SkyBook Wall Conduct Case";
        if (a_kind == "offtopic") return "Channel Conduct Review";
        if (a_kind == "spam") return "Spam & Flooding Review";
        if (a_kind == "appeal") return "Verdict Appeal";
        if (a_kind == "dispute") return "Two-Party Dispute";
        if (a_kind == "report") return "Moderation Report";
        return "Moderation Case";
    }
    std::string CaseTitle(const CaseRoom& a_r)
    {
        const auto& k = a_r.origKind.empty() ? a_r.c.kind : a_r.origKind;
        return TitleForKind(k, a_r.c.about) + (a_r.inAppeal ? " (Under Appeal)" : "");
    }
    std::string CaseTitle(const Case& a_c) { return TitleForKind(a_c.kind, a_c.about); }
    std::string Because(const Case& a_c)
    {
        if (!a_c.text.empty()) return a_c.text;
        if (a_c.kind == "spam") return a_c.who + " keeps posting the same thing over and over";
        if (a_c.kind == "cruelty") return a_c.who + " keeps coming back to " + Spelt(a_c.about) + " only to hurt them";
        if (a_c.kind == "nude_nc") return Spelt(a_c.about) + " reported " + a_c.who + " for posting a naked picture of them without consent";
        if (a_c.kind == "nude_ask") return a_c.who + " posted a naked picture of " + Spelt(a_c.about) + "; moderator asks whether " + Spelt(a_c.about) + " consented";
        if (a_c.kind == "offtopic") {
            if (a_c.about == "trade") return a_c.who + " posted off-topic chatter in the Trade channel (Trade is only for wares, services, and prices)";
            if (a_c.about == "lfm") return a_c.who + " posted off-topic chatter in the LFM channel (LFM is only for real quests, bounties, and doable tasks)";
            if (a_c.about == "guild") return a_c.who + " posted off-topic chatter in the Recruitment channel (Recruitment is only for factions and guilds seeking members)";
            return a_c.who + " posted off-topic chatter in a dedicated channel";
        }
        return a_c.who + " is the subject of a moderation review";
    }
    bool UsesCaseRoom(const Case& a_c)
    {
        if (!Flag("mdCaseRooms", true)) return false;
        return a_c.kind == "nude_ask" || a_c.kind == "nude_nc" || a_c.kind == "cruelty" || a_c.kind == "scam" ||
               a_c.kind == "report" || a_c.kind == "appeal" || a_c.kind == "dispute" || a_c.kind == "impersonation" ||
               a_c.kind == "contest" || a_c.kind == "wall_abuse" || (a_c.kind == "doxxing" && (a_c.doubt || !IsChannelTag(a_c.about)));
    }

    // Apply a moderation verdict on the game thread. Returns {doneLabel, punishmentStatus}.
    std::pair<std::string, std::string> Do(const std::string& a_god, const Case& a_c, ModCore::Verdict a_v, std::uint32_t a_caseId = 0)
    {
        const auto key = Key(a_c.who);
        const bool mdYou = Flag("mdYou", false);
        const bool expanded = Flag("mdExpandedActions", true);
        std::string what = a_v.what;
        if (!expanded && (what == "fine" || what == "renown" || what == "restrict" || what == "apology" || what == "redact" || what == "truce" || what == "probation")) {
            what = "warning";
        }
        if ((what == "silence" || what == "restrict" || what == "fine") && key.empty() && !mdYou) what = "warning";
        const std::string affected = IsChannelTag(a_c.about) ? std::string{} : a_c.about;
        const auto affKey = affected.empty() ? std::string{} : Key(affected);
        std::string done = what;
        std::string pStatus = what == "nothing" ? "Dismissed (no penalty)" : "Enforced";

        if (what == "curse") {
            auto can = Curses::ForGod(a_god, a_c.who);
            auto id = std::find(can.begin(), can.end(), a_v.curse) != can.end() ? a_v.curse : (can.empty() ? std::string{} : can[g_rng() % can.size()]);
            if (id.empty() || !Curses::Lay(a_c.who, id, a_c.text).empty()) done = "warning", pStatus = "Warning issued";
            else done = "curse: " + Curses::What(id).substr(0, Curses::What(id).find(':')), pStatus = "Active curse";
        } else if (what == "silence") {
            std::scoped_lock lock(g_mx);
            g_silent[key] = Days() + 3.0 / 24.0;
            done = "silence (3h)";
            pStatus = "Active (3 hours)";
        } else if (what == "fine") {
            const int amt = std::clamp(a_v.amount > 0 ? a_v.amount : 100, 25, 500);
            done = std::format("fine: {} gold{}", amt, affected.empty() ? "" : " to " + affected);
            pStatus = std::format("Paid ({} gold)", amt);
            if (key.empty()) {
                auto* pl = RE::PlayerCharacter::GetSingleton();
                auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
                const int have = pl ? pl->GetGoldAmount() : 0;
                const int paid = std::min(amt, std::max(0, have));
                if (pl && coin && paid > 0) pl->RemoveItem(coin, paid, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                if (!affected.empty() && paid > 0) Economy::Pay("", affected, paid);
                Chat::System(std::format("{} fined you {} gold{}.", a_god, paid, affected.empty() ? "" : " in restitution to " + affected));
            } else {
                Economy::Pay(a_c.who, affected, amt);
                if (!affected.empty() && affKey.empty()) {
                    auto* pl = RE::PlayerCharacter::GetSingleton();
                    auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
                    if (pl && coin) pl->AddObjectToContainer(coin, nullptr, amt, nullptr);
                    Chat::System(std::format("{} awarded you {} gold in restitution from {}.", a_god, amt, Spelt(a_c.who)));
                }
            }
        } else if (what == "renown") {
            const int amt = std::clamp(a_v.amount > 0 ? a_v.amount : 20, 10, 50);
            done = std::format("renown: -{}", amt);
            pStatus = std::format("Deducted (-{} renown)", amt);
            WorldChat::Give(key.empty() ? std::string{} : a_c.who, -amt);
            if (key.empty()) Chat::System(std::format("{} stripped {} renown from your standing.", a_god, amt));
        } else if (what == "restrict") {
            const std::string scope = a_v.target.empty() ? (a_c.kind == "nude_nc" || a_c.kind == "nude_ask" ? "media" : a_c.kind == "offtopic" && !a_c.about.empty() ? a_c.about : "trade") : a_v.target;
            const int hrs = std::clamp(a_v.amount > 0 ? a_v.amount : 6, 2, 24);
            done = std::format("restrict: {} ({}h)", ScopeLabel(scope), hrs);
            pStatus = std::format("Active ({}h restriction)", hrs);
            {
                std::scoped_lock lock(g_mx);
                auto& vec = g_restrict[key];
                std::erase_if(vec, [&](const Restriction& r) { return r.scope == scope; });
                vec.push_back({ scope, a_god, a_c.text, Days() + hrs / 24.0, a_caseId });
            }
            if (key.empty()) Chat::System(std::format("{} restricted you from {} for {} hours.", a_god, ScopeLabel(scope), hrs));
        } else if (what == "apology") {
            done = "apology ordered" + (affected.empty() ? std::string{} : " to " + affected);
            pStatus = "Pending public apology";
            {
                std::scoped_lock lock(g_mx);
                g_apologies[key] = { Spelt(a_c.who), affected, a_god, a_c.text, Days() + 12.0 / 24.0, a_caseId };
            }
            if (key.empty()) {
                Chat::System(std::format("{} ordered you to post a public apology in World chat{} within 12 hours.", a_god, affected.empty() ? "" : " to " + affected));
            } else {
                WorldChat::QueueApology(a_c.who, affected, a_god, a_c.text);
            }
        } else if (what == "redact") {
            done = "post redacted";
            pStatus = "Post redacted";
            WorldChat::RedactPost(a_c.postId, a_c.who, a_god, a_c.text);
        } else if (what == "truce") {
            done = affected.empty() ? "mediated settlement" : ("binding truce with " + affected);
            pStatus = "Active truce (12h)";
            if (!affected.empty()) {
                Deals::Forgiven(a_c.who, affected);
                Deals::Forgiven(affected, a_c.who);
                std::scoped_lock lock(g_mx);
                g_truces.push_back({ Spelt(a_c.who), affected, a_god, Days() + 12.0 / 24.0, a_caseId });
                while (g_truces.size() > 48) g_truces.erase(g_truces.begin());
            }
        } else if (what == "probation") {
            const int hrs = std::clamp(a_v.amount > 0 ? a_v.amount : 24, 6, 72);
            done = std::format("probation ({}h)", hrs);
            pStatus = std::format("Active ({}h probation)", hrs);
            {
                std::scoped_lock lock(g_mx);
                g_probation[key] = { a_god, a_c.text, Days() + hrs / 24.0, a_caseId };
            }
            if (key.empty()) Chat::System(std::format("{} placed you on moderator probation for {} hours.", a_god, hrs));
        } else if (what == "warning") {
            pStatus = "Warning on record";
        }

        if (what != "nothing" && what != "truce") {
            std::scoped_lock lock(g_mx);
            g_before[key].push_back(static_cast<int>(Days()));
        }
        logger::info("Moderators: {} on {} ({}): {}", a_god, a_c.who, a_c.kind, done);
        if (done != "nothing") {
            std::scoped_lock lock(g_mx);
            g_judged.push_back({ a_god, a_c.who, a_c.about, a_c.kind, done, a_c.text, a_c.lines, Days(), a_c.doubt, 0, a_caseId });
            while (g_judged.size() > 16) g_judged.pop_front();
            g_last[key] = Clock::now();
        }
        Write({ static_cast<int>(Days()), a_god, a_c.who, done, a_c.text, a_caseId });
        if (done != "nothing") {
            const auto noteText = a_god + " ruled on " + Spelt(a_c.who) + " on the resonance network (" + done + "): " + a_c.text;
            OcEvents::NoteNamed(key.empty() ? std::string{} : a_c.who, "curse", noteText);
        }
        if (key.empty() && what == "silence") Chat::System(a_god + " has silenced you in World for three hours.");
        WorldChat::PushPage();
        Browser::ModsAgain();
        return { done, pStatus };
    }

    void Again(const std::string& a_god, const Case& a_c, bool a_lifted, std::uint32_t a_caseId = 0)
    {
        const auto key = Key(a_c.who);
        std::optional<Judged> was;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_judged.rbegin(), g_judged.rend(), [&](const Judged& j) { return Key(j.who) == key && (j.god == a_god || (a_caseId && j.caseId == a_caseId)); });
            if (it != g_judged.rend()) {
                was = *it;
                if (a_lifted) g_judged.erase(std::next(it).base());
            }
            if (a_lifted) {
                g_silent.erase(key);
                g_restrict.erase(key);
                g_probation.erase(key);
                g_apologies.erase(key);
                if (auto& days = g_before[key]; !days.empty()) days.pop_back();
            }
        }
        logger::info("Moderators: {} reviewed appeal for {} (case #{}): {}", a_god, a_c.who, a_caseId, a_lifted ? "lifted" : "stands");
        Write({ static_cast<int>(Days()), a_god, a_c.who, a_lifted ? "taken back" : "stands", a_c.text, a_caseId });
        if (a_lifted) {
            if (!was || was->what.starts_with("curse")) Curses::Lift(a_c.who, a_god + " reviewed the appeal and lifted it");
            if (was && was->kind == "doxxing") WorldChat::Righted(key.empty() ? std::string{} : a_c.who, was->about, !was->doubt);
            OcEvents::NoteNamed(key.empty() ? std::string{} : a_c.who, "curse", a_god + " reviewed " + Spelt(a_c.who) + "'s appeal on the resonance network and lifted the sanction.");
        }
        WorldChat::PushPage();
        Browser::ModsAgain();
    }

    // 2.9.9: Derive clear unambiguous outcome/liable/winner/reason for both fresh rulings and legacy v2.9.8 saved cases.
    void FillClearRuling(const CaseRoom& r, std::string& outOutcome, std::string& outLiable, std::string& outWinner, std::string& outReason)
    {
        const std::string aff = IsChannelTag(r.c.about) ? std::string{} : r.c.about;
        const std::string acc = Spelt(r.c.who);
        const std::string vLow = Util::Lower(r.verdict + " " + r.punishmentStatus);
        outOutcome = r.outcome;
        outLiable = r.liable;
        outWinner = r.winner;
        outReason = r.reason;
        if (outOutcome.empty() && r.status == "closed") {
            if (vLow.find("lifted") != std::string::npos) {
                outOutcome = "OVERTURNED ON APPEAL";
                outWinner = acc;
            } else if (vLow.find("consensual") != std::string::npos) {
                outOutcome = "DISMISSED — Consensual";
                outWinner = acc;
            } else if (vLow.find("dismissed") != std::string::npos || r.verdict == "nothing") {
                outOutcome = "DISMISSED — No Violation";
                outWinner = acc;
            } else if (vLow.find("truce") != std::string::npos || vLow.find("settled") != std::string::npos || vLow.find("mediated") != std::string::npos) {
                outOutcome = "MEDIATED SETTLEMENT";
                outWinner = aff.empty() ? "Mutual Settlement" : (acc + " & " + aff);
            } else {
                outOutcome = "GUILTY — Violation Upheld";
                outLiable = acc;
                outWinner = !aff.empty() ? aff : (!r.c.by.empty() ? r.c.by : "Network Order");
            }
        }
        if (outReason.empty() && r.status == "closed") {
            if (!r.summary.empty()) outReason = r.summary;
            else if (!r.c.text.empty()) outReason = r.c.text;
        }
    }

    // Serialize a CaseRoom respecting strict participant privacy. g_mx held.
    json RoomJsonUnlocked(const CaseRoom& r, int today, bool includeMsgsIfAllowed)
    {
        const bool canSeeMsgs = r.involvesPlayer;
        const bool sealed = (r.status == "open") && !r.involvesPlayer;
        json evArr = json::array();
        for (const auto& ev : r.c.evidence) {
            evArr.push_back({ { "kind", ev.kind }, { "label", ev.label }, { "text", ev.text }, { "file", ev.file }, { "postId", ev.postId } });
        }
        json updArr = json::array();
        for (const auto& u : r.updates) {
            updArr.push_back({ { "ago", std::max(0, today - u.day) }, { "kind", u.kind }, { "by", u.by }, { "text", u.text } });
        }
        std::string rOutcome, rLiable, rWinner, rReason;
        FillClearRuling(r, rOutcome, rLiable, rWinner, rReason);
        json j = {
            { "id", r.id },
            { "title", CaseTitle(r) },
            { "kind", r.origKind.empty() ? r.c.kind : r.origKind },
            { "inAppeal", r.inAppeal },
            { "god", r.god },
            { "status", r.status },
            { "sealed", sealed },
            { "involvesPlayer", r.involvesPlayer },
            { "openedAgo", std::max(0, today - r.openedDay) },
            { "closedAgo", r.status == "closed" ? std::max(0, today - r.closedDay) : 0 },
            { "membersCount", static_cast<int>(r.members.size()) },
            { "verdict", r.verdict },
            { "outcome", rOutcome },
            { "liable", rLiable },
            { "winner", rWinner },
            { "reason", rReason },
            { "punishmentStatus", r.punishmentStatus },
            { "sanctions", r.sanctions },
            { "summary", r.summary },
            { "updates", updArr },
            { "canAppeal", r.status == "closed" && r.appealCount < 2 && r.verdict != "dismissed (no action)" && r.verdict != "dismissed (consensual)" && r.verdict != "nothing" && r.punishmentStatus != "Lifted on appeal" }
        };
        if (!sealed) {
            j["accused"] = r.c.who;
            j["affected"] = IsChannelTag(r.c.about) ? std::string{} : r.c.about;
            j["reporter"] = r.c.by;
            j["members"] = r.members;
            j["witnesses"] = r.witnesses;
            j["deed"] = r.c.text;
            j["file"] = r.c.file;
            j["lines"] = r.c.lines;
            j["evidence"] = evArr;
            j["canReply"] = r.status == "open" && r.involvesPlayer;
            j["canWitness"] = r.status == "open" && r.involvesPlayer && r.witnesses.size() < 2;
            j["canOffer"] = r.status == "open" && r.involvesPlayer && r.offeredGold == 0;
        }
        if (includeMsgsIfAllowed && canSeeMsgs) {
            json msgs = json::array();
            for (const auto& m : r.msgs) {
                msgs.push_back({ { "who", m.who }, { "role", m.role }, { "text", m.text }, { "ms", m.ms } });
            }
            j["msgs"] = msgs;
        }
        return j;
    }

    json ChatboxCaseUnlocked()
    {
        for (const auto& r : g_activeRooms) {
            if (r.involvesPlayer) {
                auto j = RoomJsonUnlocked(r, static_cast<int>(Days()), true);
                j["active"] = true;
                return j;
            }
        }
        const auto now = Clock::now();
        for (const auto& r : g_resolvedRooms) {
            if (r.involvesPlayer && !r.dismissed && now - r.closedAt < std::chrono::seconds(90)) {
                auto j = RoomJsonUnlocked(r, static_cast<int>(Days()), true);
                j["active"] = true;
                return j;
            }
        }
        return { { "active", false } };
    }

    void PushAllCaseViews(const json& a_chatboxState)
    {
        if (auto* host = Hosts::Get()) host->Call("cbModCase", Util::Dump(a_chatboxState));
        Browser::CasesAgain();
    }

    void Pin(int a_day, std::string a_divine, std::string a_prince)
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

    void Morning()
    {
        const int day = static_cast<int>(Days());
        {
            std::scoped_lock lock(g_mx);
            if (g_motd.day == day) return;
        }
        if (g_motdBusy.load()) {
            if (Clock::now() - g_motdSince > std::chrono::minutes(3)) Pin(day, {}, {});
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

    std::uint32_t StartRoomNow(Case a_c)   // game thread; returns new room id
    {
        const int today = static_cast<int>(Days());
        const auto [divine, prince] = ModCore::Duty(today);
        const std::string pref = CanonicalGod(a_c.must);
        const std::string god = !pref.empty() ? pref : ((g_rng() % 2) ? divine : prince);
        CaseRoom room;
        room.origKind = a_c.kind;
        room.c = std::move(a_c);
        room.c.text = Because(room.c);
        room.god = god;
        room.openedDay = today;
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
        room.msgs.push_back({ "System", "system", "Resolution Center case opened (" + membersText + "). Only participants and moderators can read this session.", NowMs() });
        const bool notifyPlayer = room.involvesPlayer;
        const std::string title = CaseTitle(room);
        std::uint32_t id = 0;
        json cbPush;
        {
            std::scoped_lock lock(g_mx);
            id = g_nextRoomId++;
            room.id = id;
            g_activeRooms.push_back(std::move(room));
            cbPush = ChatboxCaseUnlocked();
        }
        logger::info("Moderators: opened Resolution Center case #{} ({}) led by {} [player={}]", id, title, god, notifyPlayer ? "yes" : "no");
        PushAllCaseViews(cbPush);
        if (notifyPlayer) {
            Chat::System(std::format("{} opened Resolution Center Case #{} ({}). Reply in the Case tab or at http://skyrim.net/cases/{}.", god, id, title, id));
            Notices::Add("post", god, std::format("Opened Case #{} ({}) with you.", id, title));
        }
        return id;
    }

    // 2.9.1: Reopen an EXISTING resolved Case # under the same Case ID for an appeal (never spawn a duplicate Case #).
    std::uint32_t ReopenCaseForAppeal(std::uint32_t a_caseId, const std::string& a_by, const std::string& a_reason, bool a_waived = false)
    {
        const int today = static_cast<int>(Days());
        json cbPush;
        std::string god, title;
        bool involvesPlayer = false;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_resolvedRooms.begin(), g_resolvedRooms.end(), [&](const CaseRoom& r) { return r.id == a_caseId; });
            if (it == g_resolvedRooms.end()) return 0;
            if (it->appealCount >= 2 && !a_waived) return 0;
            CaseRoom room = std::move(*it);
            g_resolvedRooms.erase(it);
            ++room.appealCount;
            room.inAppeal = true;
            room.status = "open";
            room.dismissed = false;
            room.round = 0;
            room.busy = false;
            room.playerSpoke = false;
            room.nextStep = Clock::now();
            room.lastStep = Clock::now();
            room.c.kind = "appeal";
            room.c.by = Spelt(a_by);
            room.c.said = Util::Utf8Prefix(a_reason, 260);
            room.c.was = room.verdict;
            room.c.waived = a_waived;
            room.c.appealOf = room.id;
            const auto pl = Util::Lower(Util::PlayerName());
            if (!a_by.empty()) {
                bool has = false;
                for (const auto& m : room.members) if (Util::Lower(m) == Util::Lower(a_by)) has = true;
                if (!has) room.members.push_back(Spelt(a_by));
            }
            room.involvesPlayer = std::any_of(room.members.begin(), room.members.end(), [&](const std::string& m) { return Util::Lower(m) == pl; });
            room.updates.push_back({ today, "appeal", Spelt(a_by), "Appeal opened: \"" + Util::Utf8Prefix(a_reason, 200) + "\"" });
            room.msgs.push_back({ "System", "system", Spelt(a_by) + " reopened Case #" + std::to_string(room.id) + " for appeal: \"" + Util::Utf8Prefix(a_reason, 200) + "\"", NowMs() });
            god = room.god;
            title = CaseTitle(room);
            involvesPlayer = room.involvesPlayer;
            g_activeRooms.push_back(std::move(room));
            cbPush = ChatboxCaseUnlocked();
        }
        logger::info("Moderators: reopened Case #{} for appeal by {} (presiding: {})", a_caseId, a_by, god);
        PushAllCaseViews(cbPush);
        if (involvesPlayer) {
            Chat::System(std::format("Case #{} ({}) reopened for appeal before {}. http://skyrim.net/cases/{}", a_caseId, title, god, a_caseId));
        }
        return a_caseId;
    }

    void Open(Case a_c)
    {
        if (!Moderators::On() || God(a_c.who)) return;
        const auto key = Key(a_c.who);
        const bool toRoom = UsesCaseRoom(a_c);
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        const int cdMin = (a_c.kind == "report" || a_c.kind == "scam" || a_c.kind == "nude_nc" || a_c.kind == "nude_ask" || a_c.kind == "dispute") ? 1 : 6;
        if (const auto it = g_last.find(key); it != g_last.end() && now - it->second < std::chrono::minutes(cdMin)) return;
        if (toRoom) {
            if (std::any_of(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return Key(r.c.who) == key && r.c.kind == a_c.kind; })) return;
            if (std::any_of(g_roomQueue.begin(), g_roomQueue.end(), [&](const Case& c) { return Key(c.who) == key && c.kind == a_c.kind; })) return;
            g_last[key] = now;
            // 2.9.9: Immediately preserve any attached media into pictures/evidence/ (lock-free filesystem copy)
            if (!a_c.file.empty()) a_c.file = Pictures::ArchiveEvidence(a_c.file);
            for (auto& ev : a_c.evidence) {
                if (!ev.file.empty()) ev.file = Pictures::ArchiveEvidence(ev.file);
            }
            a_c.text = Because(a_c);
            logger::info("Moderators: queued Resolution Center case ({}): {}", a_c.kind, a_c.text);
            g_roomQueue.push_back(std::move(a_c));
            return;
        }
        if (g_cases.size() >= 12 || std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return Key(c.who) == key; })) return;
        g_last[key] = now;
        a_c.text = Because(a_c);
        logger::info("Moderators: taken up: {}", a_c.text);
        g_cases.push_back(std::move(a_c));
    }

    void FinishRoomVerdict(std::uint32_t a_roomId, std::string a_godLine, std::string a_verdictRaw, bool a_removeImage, std::string a_summaryRaw)
    {
        Case c;
        std::string god, affected, origKind, prevVerdict;
        int before = 0;
        bool isAppeal = false;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == a_roomId; });
            if (it == g_activeRooms.end() || it->status != "open") return;
            it->busy = false;
            c = it->c;
            god = it->god;
            origKind = it->origKind.empty() ? c.kind : it->origKind;
            prevVerdict = it->verdict;
            isAppeal = it->inAppeal || c.kind == "appeal";
            affected = IsChannelTag(c.about) ? std::string{} : c.about;
            before = Before(Key(c.who));
        }
        const bool expanded = Flag("mdExpandedActions", true);
        std::string doneLabel = prevVerdict.empty() ? "nothing" : prevVerdict;
        std::string pStatus = "Enforced";
        std::vector<std::string> sanctions;
        bool didRemoveImage = false;

        if (isAppeal) {
            std::string tmp = "VERDICT: " + a_verdictRaw;
            const auto second = ModCore::ReadAgain(tmp);
            const bool lifted = c.waived || second == "lifted" || (second.empty() && c.doubt);
            Again(god, c, lifted, a_roomId);
            pStatus = lifted ? "Lifted on appeal" : "Upheld on appeal";
            if (lifted) doneLabel = "verdict lifted";
            sanctions.push_back(lifted ? "verdict lifted" : ("upheld: " + (prevVerdict.empty() ? "original ruling" : prevVerdict)));
        } else {
            auto can = Curses::ForGod(god, c.who);
            std::string tmp = "VERDICT: " + a_verdictRaw;
            auto v = ModCore::Read(tmp, can);
            const bool grave = (c.kind == "doxxing" && !c.doubt) || c.kind == "nude_nc" || (c.kind == "nude_ask" && a_removeImage) || c.kind == "impersonation";
            v.what = ModCore::Ladder(v.what, before, grave, !can.empty(), expanded);
            const bool shouldRemove = !c.file.empty() && (a_removeImage || (v.what != "nothing" && (c.kind == "nude_nc" || c.kind == "nude_ask")));
            if (v.what == "nothing" && c.kind == "nude_ask" && !shouldRemove) {
                Write({ static_cast<int>(Days()), god, c.who, "nothing", c.text, a_roomId });
                doneLabel = "dismissed (consensual)";
                pStatus = "Dismissed (consent confirmed)";
                sanctions.push_back("dismissed");
            } else {
                auto [dl, ps] = Do(god, c, v, a_roomId);
                doneLabel = (dl == "nothing") ? "dismissed (no action)" : dl;
                pStatus = ps;
                sanctions.push_back(doneLabel);
            }
            if (shouldRemove) {
                WorldChat::RemovePostImage(c.postId, c.file, god, "non-consensual image");
                didRemoveImage = true;
                sanctions.push_back("image removed");
            }
        }
        std::string summary = WorldChat::CleanText(a_summaryRaw);
        if (summary.size() < 12) {
            summary = std::format("Case #{} ({}) — {} {}: {}{}.", a_roomId, god, Spelt(c.who),
                affected.empty() ? "" : "& " + affected, doneLabel, didRemoveImage ? "; offending image removed" : "");
        } else if (summary.find('#') == std::string::npos) {
            summary = std::format("Case #{} ({}): {}", a_roomId, god, summary);
        }
        if (a_godLine.empty()) {
            a_godLine = isAppeal
                ? (pStatus == "Lifted on appeal" ? "I have reviewed the appeal. The sanction is lifted." : "I have reviewed the appeal. The original verdict stands.")
                : ("This case is closed. Verdict: " + doneLabel + (didRemoveImage ? ". The picture has been removed." : "."));
        }
        std::string outcome, liable, winner, reason;
        const std::string accName = Spelt(c.who);
        if (isAppeal) {
            const bool lifted = (pStatus == "Lifted on appeal");
            outcome = lifted ? "OVERTURNED ON APPEAL" : "UPHELD ON APPEAL";
            liable = lifted ? std::string{} : accName;
            winner = lifted ? accName : (!affected.empty() ? affected : "Network Order");
        } else if (doneLabel == "dismissed (consensual)") {
            outcome = "DISMISSED — Consensual";
            winner = accName;
        } else if (doneLabel == "dismissed (no action)" || doneLabel == "nothing") {
            outcome = "DISMISSED — No Violation";
            winner = accName;
        } else if (doneLabel.find("truce") != std::string::npos || doneLabel.find("settled") != std::string::npos) {
            outcome = "MEDIATED SETTLEMENT";
            winner = affected.empty() ? "Mutual Settlement" : (accName + " & " + affected);
        } else {
            outcome = "GUILTY — Violation Upheld";
            liable = accName;
            winner = !affected.empty() ? affected : (!c.by.empty() ? c.by : "Network Order");
        }
        reason = !a_godLine.empty() ? WorldChat::CleanText(a_godLine) : summary;
        if (reason.size() > 280) reason = Util::Utf8Prefix(reason, 280);
        const int today = static_cast<int>(Days());
        json cbPush;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == a_roomId; });
            if (it != g_activeRooms.end()) {
                it->msgs.push_back({ god, "mod", a_godLine, NowMs() });
                it->msgs.push_back({ "System", "system", (isAppeal ? "Appeal resolved — " : "Case closed — ") + summary, NowMs() });
                it->updates.push_back({ today, "ruling", god, (isAppeal ? "Appeal ruling (" + pStatus + "): " : outcome + ": ") + summary });
                it->status = "closed";
                it->inAppeal = false;
                it->c.kind = origKind;
                it->closedDay = today;
                it->verdict = doneLabel;
                it->outcome = outcome;
                it->liable = liable;
                it->winner = winner;
                it->reason = reason;
                it->punishmentStatus = pStatus;
                if (!sanctions.empty()) {
                    if (isAppeal) {
                        for (const auto& s : sanctions) it->sanctions.push_back(s);
                    } else {
                        it->sanctions = sanctions;
                    }
                }
                it->summary = summary;
                it->closedAt = Clock::now();
                g_resolvedRooms.push_front(std::move(*it));
                g_activeRooms.erase(it);
                while (g_resolvedRooms.size() > kMaxResolvedCases) g_resolvedRooms.pop_back();
                cbPush = ChatboxCaseUnlocked();
            }
        }
        PushAllCaseViews(cbPush);
        // 2.9.7: Enforce binding Resolution Center verdict back onto the Store receipt & refund ledger
        if (c.receiptId != 0 && !isAppeal) {
            const auto vLow = Util::Lower(a_verdictRaw + " " + doneLabel + " " + summary);
            std::string winner = "buyer";
            int refundPct = 100;
            if (vLow.find("split") != std::string::npos || vLow.find("partial") != std::string::npos || vLow.find("half") != std::string::npos) {
                winner = "split";
                refundPct = 50;
            } else if (doneLabel.find("dismissed") != std::string::npos || doneLabel == "nothing" ||
                       vLow.find("seller upheld") != std::string::npos || vLow.find("in favor of seller") != std::string::npos) {
                winner = "seller";
                refundPct = 0;
            }
            Store::OnDisputeVerdict(c.receiptId, winner, summary, refundPct);
        }
        WorldChat::Notice(std::format("{} [{}] http://skyrim.net/cases/{}", summary, doneLabel, a_roomId));
        Browser::ModsAgain();
        logger::info("Moderators: closed Resolution Center case #{}: {} [{}]", a_roomId, summary, doneLabel);
    }

    void StepRoom()   // game thread
    {
        if (!Moderators::On()) return;
        // 1. Promote queued cases into active sessions immediately (no artificial concurrency cap)
        {
            std::optional<Case> nextCase;
            {
                std::scoped_lock lock(g_mx);
                if (!g_roomQueue.empty()) {
                    nextCase = std::move(g_roomQueue.front());
                    g_roomQueue.pop_front();
                }
            }
            if (nextCase) {
                StartRoomNow(std::move(*nextCase));
                return;
            }
        }
        // 2. Refresh chatbox if a closed player room aged past 90s
        {
            bool aged = false;
            json cbPush;
            {
                std::scoped_lock lock(g_mx);
                const auto now = Clock::now();
                for (auto& r : g_resolvedRooms) {
                    if (r.involvesPlayer && !r.dismissed && now - r.closedAt >= std::chrono::seconds(90)) {
                        r.dismissed = true;
                        aged = true;
                    }
                }
                if (aged) cbPush = ChatboxCaseUnlocked();
            }
            if (aged) PushAllCaseViews(cbPush);
        }
        // 3. Pick one ready active open room to advance
        std::uint32_t roomId = 0;
        std::string phase, god, accused, affected, reporter, kind, deed, caption, wasVerdict, file;
        std::vector<std::string> lines, npcSpeakers, witnesses;
        json transcript = json::array();
        int before = 0;
        bool involvesPlayer = false;
        {
            std::scoped_lock lock(g_mx);
            const auto now = Clock::now();
            const auto pl = Util::Lower(Util::PlayerName());
            for (auto& r : g_activeRooms) {
                if (r.status != "open") continue;
                if (r.busy) {
                    if (now - r.lastStep > std::chrono::seconds(45)) r.busy = false;
                    else continue;
                }
                if (now < r.nextStep) continue;
                for (const auto& m : r.members) {
                    if (Util::Lower(m) != Util::Lower(r.god) && Util::Lower(m) != pl) npcSpeakers.push_back(m);
                }
                if (r.round == 0) phase = "open";
                else if (r.round == 1 && !npcSpeakers.empty()) phase = "reply";
                else phase = "verdict";
                r.busy = true;
                r.lastStep = now;
                roomId = r.id;
                god = r.god;
                accused = r.c.who;
                affected = IsChannelTag(r.c.about) ? std::string{} : r.c.about;
                reporter = r.c.by;
                kind = r.inAppeal ? std::string("appeal") : r.c.kind;
                deed = r.c.text;
                caption = r.c.caption;
                wasVerdict = r.c.was;
                file = r.c.file;
                lines = r.c.lines;
                witnesses = r.witnesses;
                involvesPlayer = r.involvesPlayer;
                before = Before(Key(accused));
                for (const auto& m : r.msgs) {
                    if (m.role != "system") transcript.push_back({ { "who", m.who }, { "text", m.text } });
                }
                break;
            }
        }
        if (!roomId) return;

        json can = json::array();
        if (phase == "verdict" && kind != "appeal") {
            const bool grave = kind == "doxxing" || kind == "nude_nc" || kind == "nude_ask" || kind == "impersonation";
            if (grave || before > 0) {
                for (const auto& id : Curses::ForGod(god, accused)) can.push_back({ { "id", id }, { "what", Curses::What(id) } });
            }
        }
        std::string picDesc;
        if (!file.empty()) {
            picDesc = Eyes::Describe(file);
            if (picDesc.empty()) picDesc = Snap::Describe(file);
        }
        const bool expanded = Flag("mdExpandedActions", true);

        const auto runFallback = [=]() {
            if (phase == "open") {
                std::string msg;
                if (kind == "nude_ask") msg = accused + ", did " + affected + " consent to you posting that naked picture of them? " + affected + ", speak plainly.";
                else if (kind == "nude_nc") msg = accused + ", " + affected + " has reported you for sharing a naked picture of them without consent. Explain yourself.";
                else if (kind == "scam") msg = accused + ", you have been brought before the Resolution Center over a trade scam. State your side.";
                else if (kind == "appeal") msg = "I have reopened Case #" + std::to_string(roomId) + " to hear your appeal, " + reporter + ". Speak briefly.";
                else msg = accused + ", this dispute is before me: " + deed + ". Both sides may speak.";
                json cbPush;
                {
                    std::scoped_lock lock(g_mx);
                    const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == roomId; });
                    if (it != g_activeRooms.end() && it->status == "open") {
                        it->busy = false;
                        it->msgs.push_back({ god, "mod", msg, NowMs() });
                        it->round = 1;
                        it->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer ? 24 : 5);
                        cbPush = ChatboxCaseUnlocked();
                    }
                }
                PushAllCaseViews(cbPush);
            } else if (phase == "reply") {
                json cbPush;
                {
                    std::scoped_lock lock(g_mx);
                    const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == roomId; });
                    if (it != g_activeRooms.end() && it->status == "open") {
                        it->busy = false;
                        for (const auto& sp : npcSpeakers) {
                            const bool isAcc = Util::Lower(sp) == Util::Lower(accused);
                            const bool isWit = std::any_of(witnesses.begin(), witnesses.end(), [&](const std::string& w) { return Util::Lower(w) == Util::Lower(sp); });
                            std::string line = isWit ? "I saw how this played out, and I'm only telling what I witnessed."
                                : isAcc ? (kind == "nude_ask" ? "I thought they didn't mind, though I never asked directly." : "I heard the complaint. I have my own side to this.")
                                : (kind == "nude_nc" || kind == "nude_ask" ? "I did not agree to that picture being shared. Take it down." : "I stand by my complaint.");
                            it->msgs.push_back({ sp, isWit ? "witness" : isAcc ? "accused" : "affected", line, NowMs() });
                        }
                        it->round = 2;
                        it->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer && !it->playerSpoke ? 22 : 5);
                        cbPush = ChatboxCaseUnlocked();
                    }
                }
                PushAllCaseViews(cbPush);
            } else {
                std::string fallbackV = kind == "scam" ? "fine 100" : kind == "dispute" ? "truce" : kind == "report" ? "nothing" : "warning";
                const bool removeImg = kind == "nude_nc" || kind == "nude_ask";
                FinishRoomVerdict(roomId, {}, fallbackV, removeImg, {});
            }
        };

        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) {
            runFallback();
            return;
        }
        const json ctx = {
            { "phase", phase }, { "kind", kind }, { "god", god },
            { "accused", accused }, { "affected", affected }, { "reporter", reporter },
            { "witnesses", witnesses }, { "deed", deed }, { "lines", lines },
            { "caption", Util::Utf8Prefix(caption, 200) }, { "pic_desc", Util::Utf8Prefix(picDesc, 220) },
            { "transcript", transcript }, { "npc_speakers", npcSpeakers }, { "player_name", Util::PlayerName() },
            { "before", before }, { "can", can }, { "was_verdict", wasVerdict }, { "expanded", expanded }
        };
        const bool queued = PublicSendCustomPromptToLLM("oculory_mod_case", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
            [roomId, phase, god, accused, witnesses, involvesPlayer, npcSpeakers, runFallback](const char* a_resp, int a_ok) {
                const std::string raw = a_resp ? a_resp : "";
                Util::RunOnGameThread([roomId, phase, god, accused, witnesses, involvesPlayer, npcSpeakers, raw, a_ok, runFallback]() {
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
                        json cbPush;
                        {
                            std::scoped_lock lock(g_mx);
                            const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == roomId; });
                            if (it == g_activeRooms.end() || it->status != "open") return;
                            it->busy = false;
                            it->msgs.push_back({ god, "mod", line, NowMs() });
                            it->round = 1;
                            it->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer ? 24 : 5);
                            cbPush = ChatboxCaseUnlocked();
                        }
                        PushAllCaseViews(cbPush);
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
                            std::string matched;
                            for (const auto& allowed : npcSpeakers) {
                                if (Util::Lower(allowed) == Util::Lower(sp) || Util::Lower(allowed).find(Util::Lower(sp)) == 0) { matched = allowed; break; }
                            }
                            if (matched.empty()) continue;
                            const bool isWit = std::any_of(witnesses.begin(), witnesses.end(), [&](const std::string& w) { return Util::Lower(w) == Util::Lower(matched); });
                            const std::string role = isWit ? "witness" : (Util::Lower(matched) == Util::Lower(accused) ? "accused" : "affected");
                            parsed.push_back({ matched, role, msg, NowMs() });
                        }
                        if (parsed.empty()) { runFallback(); return; }
                        json cbPush;
                        {
                            std::scoped_lock lock(g_mx);
                            const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == roomId; });
                            if (it == g_activeRooms.end() || it->status != "open") return;
                            it->busy = false;
                            for (auto& m : parsed) it->msgs.push_back(std::move(m));
                            it->round = 2;
                            it->nextStep = Clock::now() + std::chrono::seconds(involvesPlayer && !it->playerSpoke ? 22 : 5);
                            cbPush = ChatboxCaseUnlocked();
                        }
                        PushAllCaseViews(cbPush);
                        return;
                    }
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

    void Objection(const std::string& a_name, const std::string& a_text, const std::string& a_to)
    {
        if (!ModCore::Objects(a_text)) return;
        const bool useRoom = Flag("mdCaseRooms", true);
        const auto by = Key(a_name), low = Util::Lower(a_text), to = Util::Lower(a_to);
        std::uint32_t reopenId = 0;
        bool reopenWaived = false;
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_judged.rbegin(); it != g_judged.rend(); ++it) {
                auto& j = *it;
                const auto god = Util::Lower(j.god);
                if (Days() - j.day > 1.05 || j.day > Days() || (to != god && low.find(god) == std::string::npos)) continue;
                const bool owner = !j.about.empty() && Key(j.about) == by;
                if (!owner && by != Key(j.who) && !by.empty()) continue;
                const bool waived = owner && j.kind == "doxxing" && !ModCore::Minds(a_text);
                if (j.again >= 2 && !waived) return;
                if (std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return c.kind == "appeal" && c.must == j.god && Key(c.who) == Key(j.who); })) return;
                if (std::any_of(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.inAppeal && r.god == j.god && Key(r.c.who) == Key(j.who); })) return;
                ++j.again;
                if (useRoom && j.caseId != 0) {
                    reopenId = j.caseId;
                    reopenWaived = waived;
                    break;
                }
                Case c{ "appeal", j.who, j.about, Spelt(a_name), j.lines };
                c.text = j.text, c.doubt = j.doubt, c.must = j.god, c.said = Util::Utf8Prefix(a_text, 300), c.was = j.what, c.waived = waived;
                logger::info("Moderators: {} objects to {}'s verdict on {}: {} looks again", c.by, j.god, j.who, j.god);
                g_cases.push_front(std::move(c));
                return;
            }
        }
        if (reopenId) {
            // Reopen the SAME Case # on game thread rather than spawning a duplicate case number
            Util::RunOnGameThread([reopenId, byName = Spelt(a_name), a_text, reopenWaived]() {
                ReopenCaseForAppeal(reopenId, byName, a_text, reopenWaived);
            });
        }
    }
}

namespace Moderators
{
    bool On() { return Flag("mdOn", true); }

    bool LooksAgain(const std::string& a_god)
    {
        std::scoped_lock lock(g_mx);
        return std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return c.kind == "appeal" && c.must == a_god; }) ||
               std::any_of(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.status == "open" && r.inAppeal && r.god == a_god; });
    }

    std::pair<std::string, std::string> Duty() { return ModCore::Duty(static_cast<int>(Days())); }

    void Read(const std::string& a_name, const std::string& a_text, const std::string& a_to, const std::string& a_chan, bool a_reply, std::uint32_t a_postId)
    {
        if (!On() || a_text.empty() || God(a_name)) return;
        // 2.9.1: If this post fulfills an ordered public apology, NEVER treat it as a verdict appeal/objection!
        if (CheckApology(a_name, a_text)) return;
        Objection(a_name, a_text, a_to);
        std::optional<ModCore::Found> f;
        {
            std::scoped_lock lock(g_mx);
            f = g_watch.Read({ Key(a_name), a_text, a_to.empty() ? std::string("-") : Key(a_to), std::chrono::duration<double>(Clock::now().time_since_epoch()).count(), a_chan.empty() ? std::string("chat") : a_chan, a_reply }, Flag("mdStrict", false));
        }
        if (!f) return;
        const std::string chanLbl = ChanTagLabel(a_chan);
        auto makePostEv = [&](const std::vector<std::string>& lns) {
            std::vector<EvidenceItem> ev;
            for (std::size_t i = 0; i < lns.size(); ++i) {
                const bool last = (i + 1 == lns.size());
                ev.push_back({ "post", chanLbl + (last && a_postId ? (" Post #" + std::to_string(a_postId)) : " Chat Post"), Util::Utf8Prefix(lns[i], 240), "", last ? a_postId : 0u });
            }
            return ev;
        };
        if (f->kind == "offtopic") {
            Case c{ "offtopic", Spelt(a_name), f->about, "", f->lines, makePostEv(f->lines) };
            c.postId = a_postId;
            c.doubt = f->lines.size() < 2;
            Open(std::move(c));
            return;
        }
        if (f->about == "-") {
            f->about.clear();
            if (f->kind == "cruelty") return;
        }
        Case c{ f->kind, Spelt(a_name), a_to, f->kind == "cruelty" ? Spelt(a_to) : std::string{}, f->lines, makePostEv(f->lines) };
        c.postId = a_postId;
        Open(std::move(c));
    }

    void GaveAway(const std::string& a_name, const std::string& a_whom, const std::string& a_share, const std::string& a_line, bool a_plain, std::uint32_t a_postId)
    {
        std::vector<EvidenceItem> ev{ { "doxx", a_postId ? ("World Post #" + std::to_string(a_postId)) : "World Chat Post", Util::Utf8Prefix(a_line, 240), "", a_postId } };
        Case c{ "doxxing", Spelt(a_name), a_whom, "", { a_line }, std::move(ev) };
        c.postId = a_postId;
        c.doubt = !a_plain;
        const auto keeps = a_whom + " shows where they are to " + (a_share == "friends" ? "friends only" : "nobody");
        c.text = a_plain ? c.who + " told the whole channel where " + a_whom + " is. " + keeps + ". That is doxxing" : c.who + " wrote something with " + a_whom + " and a place in it, and " + keeps;
        Open(std::move(c));
    }

    std::string Report(const std::string& a_name, const std::string& a_why)
    {
        if (!On()) return "Nobody moderates World chat (the menu: World chat > The moderators).";
        if (Key(a_name).empty()) return "You can't report yourself. The gods appreciate the thought.";
        if (God(a_name)) return a_name + " has been told, and is amused.";
        Case c{ "report", a_name, Util::PlayerName(), Util::PlayerName(), {} };
        {
            std::scoped_lock lock(g_mx);
            c.lines = g_watch.Lately(Key(a_name), 5);
            if (const auto it = g_last.find(Key(a_name)); it != g_last.end() && Clock::now() - it->second < std::chrono::minutes(1)) return a_name + " has only just been looked at.";
        }
        if (c.lines.empty() && a_why.empty()) return a_name + " has written nothing lately that anyone could look at. Add a reason or open a dispute in the Resolution Center.";
        if (!a_why.empty()) c.evidence.push_back({ "statement", "Complainant Statement (" + Util::PlayerName() + ")", Util::Utf8Prefix(a_why, 240), "", 0 });
        for (const auto& ln : c.lines) c.evidence.push_back({ "post", "Recent Chat Post by " + a_name, Util::Utf8Prefix(ln, 240), "", 0 });
        c.text = Util::PlayerName() + " reported " + a_name + (a_why.empty() ? std::string{} : ": " + Util::Utf8Prefix(a_why, 200));
        Open(std::move(c));
        return "Case opened in the Resolution Center. A moderator will summon " + a_name + " shortly.";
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
        const auto evidenceText = std::format("Bid {} gold on {} (seller asked {} gold)", a_bid, a_item, a_asked);
        Case c{ "scam", Spelt(a_name), Util::PlayerName(), Util::PlayerName(), { evidenceText },
            { { "trade", "Trade Offer Card Bid", evidenceText, "", 0 } } };
        c.text = std::format("{} reported {} for a trade scam: bidding {} gold on {} when {} gold was asked", Util::PlayerName(), c.who, a_bid, a_item, a_asked);
        Open(std::move(c));
        return std::format("Opened a trade scam case against {} ({}g bid) in the Resolution Center.", c.who, a_bid);
    }

    std::string FileCase(const std::string& a_accused, const std::string& a_category, const std::string& a_why, const std::string& a_preferredGod)
    {
        if (!On()) return "Moderation is currently turned off (SKSE Menu: World chat > The moderators).";
        const auto who = Util::Trim(a_accused);
        if (who.empty()) return "Choose who the report or dispute is about.";
        if (Key(who).empty()) return "You cannot open a case against yourself.";
        if (God(who)) return who + " is one of the keepers and cannot be summoned as a defendant.";
        const auto why = Util::Trim(a_why);
        if (why.size() < 4) return "Write a brief description of what happened.";
        static const std::set<std::string> kAllowed{ "dispute", "scam", "cruelty", "doxxing", "nude_nc", "offtopic", "impersonation", "contest", "wall_abuse", "report" };
        const auto cat = kAllowed.contains(a_category) ? a_category : std::string("dispute");
        Case c{ cat, who, Util::PlayerName(), Util::PlayerName(), {} };
        {
            std::scoped_lock lock(g_mx);
            c.lines = g_watch.Lately(Key(who), 5);
        }
        c.must = CanonicalGod(a_preferredGod);
        c.text = std::format("{} filed a {} case against {}: {}", Util::PlayerName(), CaseTitle(c), who, Util::Utf8Prefix(why, 240));
        c.evidence.push_back({ "statement", "Complainant Statement (" + Util::PlayerName() + ")", Util::Utf8Prefix(why, 240), "", 0 });
        for (const auto& ln : c.lines) c.evidence.push_back({ "post", "Recent Chat Post by " + who, Util::Utf8Prefix(ln, 240), "", 0 });
        c.lines.insert(c.lines.begin(), "Complainant statement: \"" + Util::Utf8Prefix(why, 240) + "\"");
        const auto id = StartRoomNow(std::move(c));
        return std::format("ok:{}", id);
    }

    std::uint32_t OpenTradeDispute(std::uint32_t a_receiptId, const std::string& a_seller, const std::string& a_buyer, const std::string& a_businessName,
        const std::string& a_item, int a_qty, int a_totalGold, const std::string& a_receiptEvidence, const std::string& a_transitEvidence, const std::string& a_buyerStatement)
    {
        if (!On() || a_seller.empty() || God(a_seller)) return 0;
        Case c;
        c.kind = "trade_dispute";
        c.who = Spelt(a_seller);
        c.about = Spelt(a_buyer);
        c.by = Spelt(a_buyer);
        c.receiptId = a_receiptId;
        c.evidence.push_back({ "receipt", std::format("Official Oculory Receipt RCP-{:04d}", a_receiptId), Util::Utf8Prefix(a_receiptEvidence, 300), "", 0 });
        if (!a_transitEvidence.empty()) {
            c.evidence.push_back({ "transit", "Courier Transit & Refund Log", Util::Utf8Prefix(a_transitEvidence, 300), "", 0 });
        }
        if (!a_buyerStatement.empty()) {
            c.evidence.push_back({ "statement", "Buyer Dispute Statement (" + Spelt(a_buyer) + ")", Util::Utf8Prefix(a_buyerStatement, 260), "", 0 });
        }
        c.lines.push_back("Official Receipt: " + Util::Utf8Prefix(a_receiptEvidence, 220));
        if (!a_transitEvidence.empty()) c.lines.push_back("Transit Log: " + Util::Utf8Prefix(a_transitEvidence, 220));
        if (!a_buyerStatement.empty()) c.lines.push_back(Spelt(a_buyer) + " says: \"" + Util::Utf8Prefix(a_buyerStatement, 220) + "\"");
        const auto shopLbl = a_businessName.empty() ? c.who : (c.who + " (" + a_businessName + ")");
        c.text = std::format("{} opened a Store Order & Refund Dispute against {} over Receipt RCP-{:04d} ({} x{}, {} gold). Both parties must answer moderator questions; the moderator will rule on winner, reasoning, and refund resolution.",
            Spelt(a_buyer), shopLbl, a_receiptId, a_item, a_qty, a_totalGold);
        return StartRoomNow(std::move(c));
    }

    void ReportNude(const std::string& a_poster, const std::string& a_subject, const std::string& a_file, std::uint32_t a_postId, const std::string& a_caption, const std::string& a_why)
    {
        if (!On() || a_poster.empty() || a_subject.empty() || God(a_poster)) return;
        std::vector<EvidenceItem> ev;
        ev.push_back({ "image", a_postId ? ("Flagged Picture (Post #" + std::to_string(a_postId) + ")") : "Flagged SkyBook Upload",
            a_caption.empty() ? ("Naked picture of " + Spelt(a_subject) + " posted by " + Spelt(a_poster)) : ("Caption: \"" + Util::Utf8Prefix(a_caption, 200) + "\""), a_file, a_postId });
        if (!a_why.empty()) ev.push_back({ "statement", Spelt(a_subject) + "'s Report", Util::Utf8Prefix(a_why, 200), "", 0 });
        Case c{ "nude_nc", Spelt(a_poster), Spelt(a_subject), Spelt(a_subject), {}, std::move(ev) };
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
        std::vector<EvidenceItem> ev{
            { "image", a_postId ? ("Flagged Picture (Post #" + std::to_string(a_postId) + ")") : "Flagged SkyBook Upload",
              a_caption.empty() ? ("Naked picture of " + Spelt(a_subject) + " posted by " + Spelt(a_poster)) : ("Caption: \"" + Util::Utf8Prefix(a_caption, 200) + "\""), a_file, a_postId }
        };
        Case c{ "nude_ask", Spelt(a_poster), Spelt(a_subject), "", {}, std::move(ev) };
        if (!a_caption.empty()) c.lines.push_back("Post caption: \"" + Util::Utf8Prefix(a_caption, 180) + "\"");
        c.file = a_file;
        c.postId = a_postId;
        c.caption = a_caption;
        c.doubt = true;
        c.text = c.who + " posted a naked picture of " + Spelt(a_subject) + "; moderator asks whether " + Spelt(a_subject) + " consented";
        Open(std::move(c));
    }

    void CaseSayId(std::uint32_t a_id, const std::string& a_text)
    {
        const auto clean = WorldChat::CleanText(a_text);
        if (clean.empty()) return;
        json cbPush;
        bool updated = false;
        {
            std::scoped_lock lock(g_mx);
            for (auto& r : g_activeRooms) {
                if (!r.involvesPlayer || r.status != "open") continue;
                if (a_id != 0 && r.id != a_id) continue;
                r.msgs.push_back({ Util::PlayerName(), "player", clean, NowMs() });
                r.playerSpoke = true;
                if (!r.busy) r.nextStep = Clock::now() + std::chrono::milliseconds(1500);
                updated = true;
                break;
            }
            if (updated) cbPush = ChatboxCaseUnlocked();
        }
        if (updated) PushAllCaseViews(cbPush);
    }

    void CaseSay(const std::string& a_text) { CaseSayId(0, a_text); }

    std::string CaseWitness(std::uint32_t a_id, const std::string& a_witness)
    {
        const auto wit = Util::Trim(a_witness);
        if (wit.empty() || God(wit) || Key(wit).empty()) return "Choose an NPC witness to summon.";
        const int today = static_cast<int>(Days());
        json cbPush;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == a_id && r.involvesPlayer && r.status == "open"; });
            if (it == g_activeRooms.end()) return "That case is no longer open.";
            if (it->witnesses.size() >= 2) return "At most two witnesses may be summoned per case.";
            for (const auto& m : it->members) if (Util::Lower(m) == Util::Lower(wit)) return wit + " is already in this case.";
            it->members.push_back(wit);
            it->witnesses.push_back(wit);
            it->updates.push_back({ today, "witness", Util::PlayerName(), "Summoned " + wit + " as witness." });
            it->msgs.push_back({ "System", "system", Util::PlayerName() + " summoned " + wit + " as a witness.", NowMs() });
            it->round = std::min(it->round, 1);
            if (!it->busy) it->nextStep = Clock::now() + std::chrono::seconds(2);
            cbPush = ChatboxCaseUnlocked();
        }
        PushAllCaseViews(cbPush);
        return "Summoned " + wit + " to testify in Case #" + std::to_string(a_id) + ".";
    }

    std::string CaseOffer(std::uint32_t a_id, const std::string& a_kind, int a_gold)
    {
        const int gold = std::clamp(a_gold, 0, 500);
        const int today = static_cast<int>(Days());
        json cbPush;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_activeRooms.begin(), g_activeRooms.end(), [&](const CaseRoom& r) { return r.id == a_id && r.involvesPlayer && r.status == "open"; });
            if (it == g_activeRooms.end()) return "That case is no longer open.";
            std::string line;
            if (a_kind == "settle" && gold > 0) {
                it->offeredGold = gold;
                line = std::format("I offer {} gold as a peaceful settlement to resolve this matter.", gold);
            } else {
                line = "I apologize for my part in this and ask for a peaceful truce so we can close this case.";
            }
            it->updates.push_back({ today, "offer", Util::PlayerName(), line });
            it->msgs.push_back({ Util::PlayerName(), "player", line, NowMs() });
            it->playerSpoke = true;
            if (!it->busy) it->nextStep = Clock::now() + std::chrono::milliseconds(1500);
            cbPush = ChatboxCaseUnlocked();
        }
        PushAllCaseViews(cbPush);
        return "Settlement offer submitted.";
    }

    std::string AppealCase(std::uint32_t a_id, const std::string& a_reason)
    {
        if (!On()) return "Moderation is turned off.";
        const auto why = Util::Trim(a_reason);
        if (why.size() < 4) return "Explain briefly why you are appealing this verdict.";
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_resolvedRooms.begin(), g_resolvedRooms.end(), [&](const CaseRoom& r) { return r.id == a_id; });
            if (it == g_resolvedRooms.end()) return "That resolved case could not be found.";
            if (it->appealCount >= 2) return "This case has already reached its appeal limit.";
        }
        const auto reopened = ReopenCaseForAppeal(a_id, Util::PlayerName(), why, false);
        if (!reopened) return "Could not reopen that case for appeal.";
        return std::format("ok:{}", reopened);
    }

    void DismissCase()
    {
        bool changed = false;
        json cbPush;
        {
            std::scoped_lock lock(g_mx);
            for (auto& r : g_resolvedRooms) {
                if (r.involvesPlayer && !r.dismissed) {
                    r.dismissed = true;
                    changed = true;
                }
            }
            if (changed) cbPush = ChatboxCaseUnlocked();
        }
        if (changed) PushAllCaseViews(cbPush);
    }

    json CaseState()
    {
        std::scoped_lock lock(g_mx);
        return ChatboxCaseUnlocked();
    }

    json CasesPage()
    {
        const double now = Days();
        const int today = static_cast<int>(now);
        const auto [divine, prince] = Duty();
        json active = json::array(), resolved = json::array();
        json silent = json::array(), restricted = json::array(), probation = json::array(), apologies = json::array(), truces = json::array();
        json motd = nullptr;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_activeRooms) active.push_back(RoomJsonUnlocked(r, today, true));
            for (const auto& r : g_resolvedRooms) resolved.push_back(RoomJsonUnlocked(r, today, true));
            for (const auto& [k, u] : g_silent) {
                if (u > now) silent.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "hours", static_cast<int>(std::ceil((u - now) * 24.0)) } });
            }
            for (const auto& [k, vec] : g_restrict) {
                for (const auto& r : vec) {
                    if (r.until > now) restricted.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "scope", ScopeLabel(r.scope) }, { "god", r.god }, { "hours", static_cast<int>(std::ceil((r.until - now) * 24.0)) } });
                }
            }
            for (const auto& [k, p] : g_probation) {
                if (p.until > now) probation.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "god", p.god }, { "hours", static_cast<int>(std::ceil((p.until - now) * 24.0)) }, { "why", p.why } });
            }
            for (const auto& [k, a] : g_apologies) {
                if (a.until > now) apologies.push_back({ { "who", a.who }, { "to", a.to }, { "god", a.god }, { "hours", static_cast<int>(std::ceil((a.until - now) * 24.0)) } });
            }
            for (const auto& t : g_truces) {
                if (t.until > now) truces.push_back({ { "a", t.a }, { "b", t.b }, { "god", t.god }, { "hours", static_cast<int>(std::ceil((t.until - now) * 24.0)) } });
            }
            if (Flag("mdMotd", true) && g_motd.day == today) motd = { { "divine", g_motd.divine }, { "prince", g_motd.prince } };
        }
        return {
            { "on", On() }, { "divine", divine }, { "prince", prince }, { "motd", motd },
            { "active", active }, { "resolved", resolved },
            { "sanctions", { { "cursed", Curses::List() }, { "silent", silent }, { "restricted", restricted }, { "probation", probation }, { "apologies", apologies }, { "truces", truces } } }
        };
    }

    json CaseDetail(std::uint32_t a_id)
    {
        const int today = static_cast<int>(Days());
        std::scoped_lock lock(g_mx);
        for (const auto& r : g_activeRooms) if (r.id == a_id) return RoomJsonUnlocked(r, today, true);
        for (const auto& r : g_resolvedRooms) if (r.id == a_id) return RoomJsonUnlocked(r, today, true);
        return nullptr;
    }

    json CasePreview(std::uint32_t a_id)
    {
        const int today = static_cast<int>(Days());
        std::scoped_lock lock(g_mx);
        for (const auto& r : g_activeRooms) if (r.id == a_id) return RoomJsonUnlocked(r, today, false);
        for (const auto& r : g_resolvedRooms) if (r.id == a_id) return RoomJsonUnlocked(r, today, false);
        return nullptr;
    }

    void PushCase()
    {
        PushAllCaseViews(CaseState());
    }

    bool Waiting()
    {
        std::scoped_lock lock(g_mx);
        return std::any_of(g_cases.begin(), g_cases.end(), [](const Case& c) { return c.god.empty(); });
    }

    std::optional<json> Next(const std::vector<std::string>& a_activeGods)
    {
        const auto [divine, prince] = Duty();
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
            if (!it->must.empty()) god = it->must;
            else if (pool.size() > 2 && (g_rng() % 100) < 55) god = pool[2 + (g_rng() % (pool.size() - 2))];
            else god = (g_rng() % 2) ? divine : prince;
            it->god = god, it->given = Clock::now();
            who = it->who;
            json lines = json::array();
            for (std::size_t i = it->lines.size() > 5 ? it->lines.size() - 5 : 0; i < it->lines.size(); ++i) lines.push_back(Util::Utf8Prefix(it->lines[i], 200));
            ad = { { "god", god }, { "target", it->who }, { "self", false }, { "reprimand", true }, { "kind", it->kind },
                { "deed", it->text + (it->kind == "report" || it->kind == "appeal" || it->doubt ? "" : ", and those who keep the network do not allow it.") },
                { "lines", lines }, { "before", Before(Key(it->who)) }, { "grave", it->kind == "doxxing" && !it->doubt }, { "reporter", it->by },
                { "doubt", it->doubt }, { "about", it->about }, { "objection", it->said }, { "verdict", it->was }, { "waived", it->waived },
                { "expanded", Flag("mdExpandedActions", true) } };
            if (it->kind == "appeal") {
                ad["can"] = json::array();
                return std::optional<json>(std::in_place, std::move(ad));
            }
        }
        json can = json::array();
        if (ad.value("grave", false) || ad.value("before", 0) > 0)
            for (const auto& id : Curses::ForGod(god, who)) can.push_back({ { "id", id }, { "what", Curses::What(id) } });
        ad["can"] = can;
        return std::optional<json>(std::in_place, std::move(ad));
    }

    void Decide(const json& a_ad, std::string& a_text)
    {
        std::vector<std::string> can;
        for (const auto& c : a_ad.value("can", json::array())) can.push_back(Util::JStr(c, "id"));
        const bool appeal = Util::JStr(a_ad, "kind") == "appeal";
        const auto second = appeal ? ModCore::ReadAgain(a_text) : std::string{};
        auto v = appeal ? ModCore::Verdict{} : ModCore::Read(a_text, can);
        const auto god = Util::JStr(a_ad, "god"), who = Util::JStr(a_ad, "target");
        Case c;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [&](const Case& x) { return x.who == who && x.god == god; });
            if (it == g_cases.end()) return;
            c = *it;
            g_cases.erase(it);
        }
        if (appeal) {
            const bool lifted = c.waived || second == "lifted" || (second.empty() && c.doubt);
            Util::RunOnGameThread([god, c, lifted]() { Again(god, c, lifted); });
            return;
        }
        v.what = ModCore::Ladder(v.what, a_ad.value("before", 0), a_ad.value("grave", false), !can.empty(), Flag("mdExpandedActions", true));
        Util::RunOnGameThread([god, c, v]() { Do(god, c, v); });
    }

    bool Silenced(const std::string& a_name)
    {
        if (!On()) return false;
        std::scoped_lock lock(g_mx);
        const auto it = g_silent.find(Key(a_name));
        return it != g_silent.end() && it->second > Days();
    }

    std::string Restricted(const std::string& a_name, const std::string& a_scope)
    {
        if (!On() || a_scope.empty()) return {};
        const double now = Days();
        std::scoped_lock lock(g_mx);
        const auto it = g_restrict.find(Key(a_name));
        if (it == g_restrict.end()) return {};
        for (const auto& r : it->second) {
            if (r.scope == a_scope && r.until > now) {
                const int hrs = std::max(1, static_cast<int>(std::ceil((r.until - now) * 24.0)));
                return std::format("{} restricted you from {} ({}h remaining).", r.god, ScopeLabel(r.scope), hrs);
            }
        }
        return {};
    }

    bool OnProbation(const std::string& a_name)
    {
        if (!On()) return false;
        std::scoped_lock lock(g_mx);
        const auto it = g_probation.find(Key(a_name));
        return it != g_probation.end() && it->second.until > Days();
    }

    bool TruceBetween(const std::string& a_a, const std::string& a_b)
    {
        if (!On() || a_a.empty() || a_b.empty()) return false;
        const auto ka = Key(a_a), kb = Key(a_b);
        const double now = Days();
        std::scoped_lock lock(g_mx);
        for (const auto& t : g_truces) {
            if (t.until <= now) continue;
            const auto ta = Key(t.a), tb = Key(t.b);
            if ((ta == ka && tb == kb) || (ta == kb && tb == ka)) return true;
        }
        return false;
    }

    bool CheckApology(const std::string& a_name, const std::string& a_text)
    {
        const auto key = Key(a_name);
        ApologyOrder ord;
        bool had = false;
        const int today = static_cast<int>(Days());
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_apologies.find(key);
            if (it == g_apologies.end() || it->second.until <= Days()) return false;
            const auto low = ModCore::Plain(a_text);
            if (!ModCore::HasAny(low, { "sorry", "apolog", "forgive", "regret", "my fault", "i was wrong", "won't happen again", "wont happen again" })) return false;
            ord = it->second;
            g_apologies.erase(it);
            had = true;
            // Attach apology fulfillment update onto the SAME Case #
            if (ord.caseId) {
                for (auto& r : g_resolvedRooms) {
                    if (r.id == ord.caseId) {
                        r.punishmentStatus = "Fulfilled (public apology posted)";
                        r.updates.push_back({ today, "fulfillment", ord.who, ord.who + " posted the ordered public apology in World chat: \"" + Util::Utf8Prefix(a_text, 160) + "\"" });
                        break;
                    }
                }
            }
        }
        if (had) {
            logger::info("Moderators: {} fulfilled ordered public apology for Case #{} (from {})", ord.who, ord.caseId, ord.god);
            Write({ today, ord.god, ord.who, "apology", "Fulfilled ordered public apology" + (ord.to.empty() ? "" : " to " + ord.to) + ".", ord.caseId });
            if (key.empty()) Chat::System(ord.god + " acknowledges your public apology. The order is fulfilled.");
            Browser::ModsAgain();
            Browser::CasesAgain();
        }
        return had;
    }

    json StandingOf(const std::string& a_name)
    {
        const auto key = Key(a_name);
        const double now = Days();
        json out = { { "probation", false }, { "restrictions", json::array() }, { "apology", "" } };
        if (!On()) return out;
        std::scoped_lock lock(g_mx);
        if (const auto pit = g_probation.find(key); pit != g_probation.end() && pit->second.until > now) {
            out["probation"] = true;
            out["probationGod"] = pit->second.god;
            out["probationHours"] = static_cast<int>(std::ceil((pit->second.until - now) * 24.0));
        }
        if (const auto rit = g_restrict.find(key); rit != g_restrict.end()) {
            for (const auto& r : rit->second) {
                if (r.until > now) out["restrictions"].push_back(ScopeLabel(r.scope) + " (" + std::to_string(std::max(1, static_cast<int>(std::ceil((r.until - now) * 24.0)))) + "h)");
            }
        }
        if (const auto ait = g_apologies.find(key); ait != g_apologies.end() && ait->second.until > now) {
            out["apology"] = ait->second.to.empty() ? "World chat" : ait->second.to;
        }
        return out;
    }

    void Pardoned(const std::string& a_name, const std::string& a_god, bool a_over)
    {
        Write({ static_cast<int>(Days()), a_god, Spelt(a_name), "apology", a_over ? "The curse is over." : "What is left of the curse is halved." });
    }

    void Tick(bool a_godsSpeak)
    {
        if (On() && Flag("mdMotd", true)) Morning();
        StepRoom();
        // 2.9.1: Zero synthetic/fabricated NPC disputes — every case must originate from a real committed Oculory event!
        std::optional<Case> c;
        {
            std::scoped_lock lock(g_mx);
            const auto now = Clock::now();
            const double day = Days();
            for (auto& x : g_cases) {
                if (!x.god.empty() && now - x.given > std::chrono::minutes(4)) x.god.clear(), x.at = now - std::chrono::minutes(10);
            }
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [&](const Case& x) { return x.god.empty() && now - x.at > (a_godsSpeak ? std::chrono::seconds(400) : std::chrono::seconds(20)); });
            if (it != g_cases.end()) c = *it, g_cases.erase(it);
            std::erase_if(g_silent, [&](const auto& s) { return s.second <= day; });
            for (auto rit = g_restrict.begin(); rit != g_restrict.end();) {
                std::erase_if(rit->second, [&](const Restriction& r) { return r.until <= day; });
                if (rit->second.empty()) rit = g_restrict.erase(rit); else ++rit;
            }
            std::erase_if(g_probation, [&](const auto& p) { return p.second.until <= day; });
            std::erase_if(g_apologies, [&](const auto& a) { return a.second.until <= day; });
            std::erase_if(g_truces, [&](const Truce& t) { return t.until <= day; });
        }
        if (!c) return;
        const auto [divine, prince] = Duty();
        const auto god = !c->must.empty() ? c->must : ((g_rng() % 2) ? divine : prince);
        if (c->kind == "appeal") {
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
        if (c->kind == "report" || c->doubt) {
            Write({ static_cast<int>(Days()), god, c->who, "nothing", c->text });
            return;
        }
        ModCore::Verdict v;
        v.what = ModCore::Ladder("", before, c->kind == "doxxing", !Curses::ForGod(god, c->who).empty(), Flag("mdExpandedActions", true));
        static constexpr const char* kWarn[] = { "%w. Enough. I keep this network, and I am watching.", "I have read it all, %w, and once was too often. Stop.", "%w, there is one rule about this, and you have found it. Do not find it again." };
        static constexpr const char* kCurse[] = { "%w was warned. Now %w is cursed. I trust everyone will enjoy it more than %w does.", "Words did not help, %w. Perhaps this will.", "So be it, %w. A day of this, and then we speak again." };
        static constexpr const char* kSilence[] = { "Three hours of silence, %w. Listen to how pleasant it is." };
        std::string text = v.what == "curse" ? kCurse[g_rng() % 3] : v.what == "silence" ? kSilence[0] : kWarn[g_rng() % 3];
        for (std::size_t at; (at = text.find("%w")) != std::string::npos;) text.replace(at, 2, c->who);
        WorldChat::SaysNow(god, text);
        Do(god, *c, v);
    }

    json Page()
    {
        const auto [divine, prince] = Duty();
        json log = json::array(), silent = json::array(), restricted = json::array(), probation = json::array(), apologies = json::array(), truces = json::array();
        const double now = Days();
        const int today = static_cast<int>(now);
        int activeCases = 0, resolvedCases = 0;
        {
            std::scoped_lock lock(g_mx);
            activeCases = static_cast<int>(g_activeRooms.size());
            resolvedCases = static_cast<int>(g_resolvedRooms.size());
            for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
                log.push_back({ { "ago", std::max(0, today - it->day) }, { "god", it->god }, { "who", it->who }, { "what", it->what }, { "why", it->why }, { "caseId", it->caseId } });
            }
            for (const auto& [k, u] : g_silent) if (u > now) silent.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "hours", static_cast<int>(std::ceil((u - now) * 24.0)) } });
            for (const auto& [k, vec] : g_restrict) {
                for (const auto& r : vec) if (r.until > now) restricted.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "scope", ScopeLabel(r.scope) }, { "god", r.god }, { "hours", static_cast<int>(std::ceil((r.until - now) * 24.0)) } });
            }
            for (const auto& [k, p] : g_probation) if (p.until > now) probation.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "god", p.god }, { "hours", static_cast<int>(std::ceil((p.until - now) * 24.0)) } });
            for (const auto& [k, a] : g_apologies) if (a.until > now) apologies.push_back({ { "who", a.who }, { "to", a.to }, { "god", a.god }, { "hours", static_cast<int>(std::ceil((a.until - now) * 24.0)) } });
            for (const auto& t : g_truces) if (t.until > now) truces.push_back({ { "a", t.a }, { "b", t.b }, { "god", t.god }, { "hours", static_cast<int>(std::ceil((t.until - now) * 24.0)) } });
        }
        json motd = nullptr;
        if (Flag("mdMotd", true)) {
            std::scoped_lock lock(g_mx);
            if (g_motd.day == today) motd = { { "divine", g_motd.divine }, { "prince", g_motd.prince } };
        }
        return {
            { "on", On() }, { "divine", divine }, { "prince", prince }, { "motd", motd },
            { "log", log }, { "silent", silent }, { "restricted", restricted }, { "probation", probation },
            { "apologies", apologies }, { "truces", truces }, { "cursed", Curses::List() }, { "book", Curses::Book() },
            { "activeCases", activeCases }, { "resolvedCases", resolvedCases }
        };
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

    // 2.9.9: Called right before Pictures::PostedRemove/Remove deletes a public image — preserves any file referenced
    // by an open, queued, or closed Resolution Center case into pictures/evidence/ and rewrites its evidence path.
    void PreserveEvidence(const std::string& a_file)
    {
        if (a_file.empty() || a_file.starts_with("evidence/")) return;
        bool referenced = false;
        {
            std::scoped_lock lock(g_mx);
            auto hasFile = [&](const Case& c) {
                if (c.file == a_file) return true;
                for (const auto& ev : c.evidence) if (ev.file == a_file) return true;
                return false;
            };
            for (const auto& c : g_roomQueue) if (hasFile(c)) { referenced = true; break; }
            if (!referenced) for (const auto& r : g_activeRooms) if (hasFile(r.c)) { referenced = true; break; }
            if (!referenced) for (const auto& r : g_resolvedRooms) if (hasFile(r.c)) { referenced = true; break; }
        }
        if (!referenced) return;
        const std::string archived = Pictures::ArchiveEvidence(a_file);
        if (archived == a_file) return;
        {
            std::scoped_lock lock(g_mx);
            auto rewrite = [&](Case& c) {
                if (c.file == a_file) c.file = archived;
                for (auto& ev : c.evidence) if (ev.file == a_file) ev.file = archived;
            };
            for (auto& c : g_roomQueue) rewrite(c);
            for (auto& r : g_activeRooms) rewrite(r.c);
            for (auto& r : g_resolvedRooms) rewrite(r.c);
        }
        Browser::ModsAgain();
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json log = json::array();
        for (const auto& e : g_log) log.push_back({ { "d", e.day }, { "g", e.god }, { "w", e.who }, { "v", e.what }, { "y", e.why }, { "c", e.caseId } });
        json judged = json::array();
        for (const auto& x : g_judged) judged.push_back({ { "g", x.god }, { "w", x.who }, { "a", x.about }, { "k", x.kind }, { "v", x.what }, { "t", x.text }, { "l", x.lines }, { "d", x.day }, { "u", x.doubt }, { "n", x.again }, { "c", x.caseId } });
        json resolved = json::array();
        for (const auto& r : g_resolvedRooms) {
            json msgs = json::array(), evs = json::array(), upds = json::array();
            if (r.involvesPlayer) {
                for (const auto& m : r.msgs) msgs.push_back({ { "w", m.who }, { "r", m.role }, { "t", m.text }, { "m", m.ms } });
            }
            for (const auto& e : r.c.evidence) evs.push_back({ { "k", e.kind }, { "l", e.label }, { "t", e.text }, { "f", e.file }, { "p", e.postId } });
            for (const auto& u : r.updates) upds.push_back({ { "d", u.day }, { "k", u.kind }, { "b", u.by }, { "t", u.text } });
            resolved.push_back({
                { "id", r.id }, { "k", r.origKind.empty() ? r.c.kind : r.origKind }, { "w", r.c.who }, { "a", r.c.about }, { "b", r.c.by },
                { "t", r.c.text }, { "f", r.c.file }, { "g", r.god }, { "mem", r.members }, { "wit", r.witnesses },
                { "ip", r.involvesPlayer }, { "od", r.openedDay }, { "cd", r.closedDay }, { "ac", r.appealCount },
                { "v", r.verdict }, { "out", r.outcome }, { "liab", r.liable }, { "win", r.winner }, { "rsn", r.reason },
                { "ps", r.punishmentStatus }, { "s", r.summary }, { "sn", r.sanctions },
                { "ev", evs }, { "up", upds }, { "msgs", msgs }
            });
        }
        json restr = json::object();
        for (const auto& [k, vec] : g_restrict) {
            json arr = json::array();
            for (const auto& r : vec) arr.push_back({ { "s", r.scope }, { "g", r.god }, { "y", r.why }, { "u", r.until }, { "c", r.caseId } });
            if (!arr.empty()) restr[k] = arr;
        }
        json prob = json::object();
        for (const auto& [k, p] : g_probation) prob[k] = { { "g", p.god }, { "y", p.why }, { "u", p.until }, { "c", p.caseId } };
        json apol = json::object();
        for (const auto& [k, a] : g_apologies) apol[k] = { { "w", a.who }, { "t", a.to }, { "g", a.god }, { "y", a.why }, { "u", a.until }, { "c", a.caseId } };
        json tru = json::array();
        for (const auto& t : g_truces) tru.push_back({ { "a", t.a }, { "b", t.b }, { "g", t.god }, { "u", t.until }, { "c", t.caseId } });
        return {
            { "judged", judged }, { "log", log }, { "before", g_before }, { "silent", g_silent },
            { "restrict", restr }, { "probation", prob }, { "apologies", apol }, { "truces", tru },
            { "resolved", resolved }, { "nextRoomId", g_nextRoomId },
            { "motd", { { "day", g_motd.day }, { "divine", g_motd.divine }, { "prince", g_motd.prince }, { "before", g_motdBefore } } }
        };
    }

    void Clear()
    {
        bool hadPlayerRoom = false;
        {
            std::scoped_lock lock(g_mx);
            hadPlayerRoom = std::any_of(g_activeRooms.begin(), g_activeRooms.end(), [](const CaseRoom& r) { return r.involvesPlayer; });
            g_watch.Clear(), g_cases.clear(), g_roomQueue.clear(), g_activeRooms.clear(), g_resolvedRooms.clear();
            g_log.clear(), g_before.clear(), g_silent.clear(), g_restrict.clear(), g_probation.clear(), g_apologies.clear(), g_truces.clear();
            g_last.clear(), g_judged.clear();
            g_nextRoomId = 1;
            g_motd = {}, g_motdBefore.clear();
        }
        if (hadPlayerRoom) PushAllCaseViews({ { "active", false } });
    }

    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        for (const auto& e : a_j.value("log", json::array())) {
            g_log.push_back({ e.value("d", 0), e.value("g", std::string{}), e.value("w", std::string{}), e.value("v", std::string{}), e.value("y", std::string{}), e.value("c", 0u) });
        }
        try {
            for (const auto& x : a_j.value("judged", json::array())) {
                g_judged.push_back({ x.value("g", std::string{}), x.value("w", std::string{}), x.value("a", std::string{}), x.value("k", std::string{}), x.value("v", std::string{}), x.value("t", std::string{}), x.value("l", std::vector<std::string>{}), x.value("d", 0.0), x.value("u", false), x.value("n", 0), x.value("c", 0u) });
            }
            g_before = a_j.value("before", json::object()).get<std::map<std::string, std::vector<int>>>();
            g_silent = a_j.value("silent", json::object()).get<std::map<std::string, double>>();
            if (a_j.contains("restrict") && a_j["restrict"].is_object()) {
                for (const auto& [k, arr] : a_j["restrict"].items()) {
                    if (!arr.is_array()) continue;
                    for (const auto& r : arr) g_restrict[k].push_back({ r.value("s", std::string{}), r.value("g", std::string{}), r.value("y", std::string{}), r.value("u", 0.0), r.value("c", 0u) });
                }
            }
            if (a_j.contains("probation") && a_j["probation"].is_object()) {
                for (const auto& [k, p] : a_j["probation"].items()) g_probation[k] = { p.value("g", std::string{}), p.value("y", std::string{}), p.value("u", 0.0), p.value("c", 0u) };
            }
            if (a_j.contains("apologies") && a_j["apologies"].is_object()) {
                for (const auto& [k, a] : a_j["apologies"].items()) g_apologies[k] = { a.value("w", std::string{}), a.value("t", std::string{}), a.value("g", std::string{}), a.value("y", std::string{}), a.value("u", 0.0), a.value("c", 0u) };
            }
            for (const auto& t : a_j.value("truces", json::array())) {
                g_truces.push_back({ t.value("a", std::string{}), t.value("b", std::string{}), t.value("g", std::string{}), t.value("u", 0.0), t.value("c", 0u) });
            }
            g_nextRoomId = std::max(1u, a_j.value("nextRoomId", 1u));
            for (const auto& rx : a_j.value("resolved", json::array())) {
                CaseRoom r;
                r.id = rx.value("id", 0u);
                if (!r.id) continue;
                r.origKind = rx.value("k", std::string("dispute"));
                r.c.kind = r.origKind;
                r.c.who = rx.value("w", std::string{});
                r.c.about = rx.value("a", std::string{});
                r.c.by = rx.value("b", std::string{});
                r.c.text = rx.value("t", std::string{});
                r.c.file = rx.value("f", std::string{});
                r.god = rx.value("g", std::string{});
                r.members = rx.value("mem", std::vector<std::string>{});
                r.witnesses = rx.value("wit", std::vector<std::string>{});
                r.involvesPlayer = rx.value("ip", false);
                r.dismissed = true;
                r.openedDay = rx.value("od", 0);
                r.closedDay = rx.value("cd", 0);
                r.appealCount = rx.value("ac", 0);
                r.status = "closed";
                r.verdict = rx.value("v", std::string{});
                r.outcome = rx.value("out", std::string{});
                r.liable = rx.value("liab", std::string{});
                r.winner = rx.value("win", std::string{});
                r.reason = rx.value("rsn", std::string{});
                r.punishmentStatus = rx.value("ps", std::string{});
                r.summary = rx.value("s", std::string{});
                r.sanctions = rx.value("sn", std::vector<std::string>{});
                for (const auto& ex : rx.value("ev", json::array())) {
                    r.c.evidence.push_back({ ex.value("k", std::string{}), ex.value("l", std::string{}), ex.value("t", std::string{}), ex.value("f", std::string{}), ex.value("p", 0u) });
                }
                for (const auto& ux : rx.value("up", json::array())) {
                    r.updates.push_back({ ux.value("d", 0), ux.value("k", std::string{}), ux.value("b", std::string{}), ux.value("t", std::string{}) });
                }
                for (const auto& mx : rx.value("msgs", json::array())) {
                    r.msgs.push_back({ mx.value("w", std::string{}), mx.value("r", std::string{}), mx.value("t", std::string{}), mx.value("m", std::int64_t{ 0 }) });
                }
                g_nextRoomId = std::max(g_nextRoomId, r.id + 1);
                g_resolvedRooms.push_back(std::move(r));
            }
            const auto m = a_j.value("motd", json::object());
            g_motd = { m.value("day", -1), m.value("divine", std::string{}), m.value("prince", std::string{}) };
            g_motdBefore = m.value("before", json::array()).get<std::deque<std::string>>();
        } catch (...) {}
    }
}
