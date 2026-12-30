#include "Oculory.h"

#include "DealsCore.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// Deals (2.3.0): people of the channel agree on things in whispers, and it counts.
//  - Someone asks for a thing or for work (WTB); whoever has it or does it answers, in public or in a whisper; a minute
//    or two later the two settle it between themselves (one turn: they haggle and close it, DEAL: 120, or not). The gold
//    changes hands in Oculory's own books (Economy), the work takes its time by the game's clock, and most deals are
//    kept. The others have a story: a late cart, a wrong size, somebody who took the gold and went fishing.
//  - A grudge may be put in other hands (dlBeatings): someone wronged whispers to a sellsword or a thief, who may say no.
//    Whoever is beaten up is laid up for some days, and says so, not knowing who paid. Anyone but children, the gods and
//    you; nothing happens to them in the world itself, and nothing at all while they are near you.
//  - Bounties (dlBounties) go only on bandits: a camp's worth of nameless ones, or, with dlDeaths (off by default), now
//    and then a named nobody far away who is no one's friend, essential to nothing and not of the channel. Those die.
//  - An offer whispered to you can be taken with /deal: your real gold for the real thing out of the merchant's chest.
// Game thread, but for the turns' answers (SkyrimNet's thread); g_mx, never held while calling out.

namespace
{
    using Clock = std::chrono::steady_clock;
    struct Deal
    {
        std::string buyer, seller, what, kind, victim, why;   // kind: thing, work, beating, bounty
        int gold = 0;
        double due = 0;       // the game's days
        RE::FormID target = 0;   // bounty on somebody real
    };
    struct Talk   // two people who still have to settle it
    {
        json ad;
        Clock::time_point at;
    };
    struct Story
    {
        std::string who, text;
        Clock::time_point until;
    };
    struct Grudge
    {
        std::string who, against, why;
        double day = 0;
    };
    struct Offer   // to you
    {
        std::string who, item;
        int price = 0;
        Clock::time_point until;
    };
    std::mutex g_mx;
    std::deque<Deal> g_deals;
    std::deque<Talk> g_talks;
    std::deque<Story> g_stories;
    std::deque<Grudge> g_grudges;
    std::optional<Offer> g_offer;
    Clock::time_point g_nextJob{}, g_nextTick{};

    bool Flag(const char* a_key)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() && v.get<bool>();
    }
    float Rand(float a, float b)
    {
        thread_local std::mt19937 rng{ std::random_device{}() };
        return std::uniform_real_distribution<float>(a, b)(rng);
    }
    template <std::size_t N>
    const char* One(const char* const (&a_of)[N]) { return a_of[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(N) - 0.01f))]; }
    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    void Tell(const std::string& a_who, const std::string& a_text)   // g_mx held: they may bring it up in World
    {
        g_stories.push_back({ a_who, a_text, Clock::now() + 45min });
        while (g_stories.size() > 8) g_stories.pop_front();
    }
    // Someone in front of you is not beaten up on paper.
    bool Near(const std::string& a_name)
    {
        const auto who = WorldChat::Who(a_name);
        auto* actor = who.ref ? RE::TESForm::LookupByID<RE::Actor>(who.ref) : nullptr;
        return actor && (actor->Is3DLoaded() || actor->IsPlayerTeammate());
    }

    // dlDeaths: a named nobody for a bounty: unique, grown up, a bandit, far away, essential and protected to nothing, in
    // no quest, selling nothing, not of the channel and nobody you have met. 0 when there is none.
    RE::FormID Nobody(std::string& a_name)
    {
        std::set<std::string> known;
        for (const auto& p : WorldChat::Network()) known.insert(Util::Lower(p.name));
        for (const auto& n : WorldChat::MetNames()) known.insert(Util::Lower(n));
        std::vector<RE::Actor*> can;
        const auto [map, formLock] = RE::TESForm::GetAllForms();
        const RE::BSReadLockGuard guard(formLock);
        for (const auto& [id, form] : *map) {
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            auto* base = actor && !actor->IsPlayerRef() ? actor->GetActorBase() : nullptr;
            if (!base || !base->IsUnique() || !base->GetName() || !*base->GetName() || base->IsEssential() || base->IsProtected() || actor->IsDead() || actor->IsDisabled() || actor->Is3DLoaded() ||
                actor->IsPlayerTeammate() || (base->race && base->race->IsChildRace()) || known.contains(Util::Lower(Util::GameText(base->GetName())))) continue;
            if (const auto* aliases = actor->extraList.GetByType<RE::ExtraAliasInstanceArray>(); aliases && !aliases->aliases.empty()) continue;
            bool bandit = false, sells = false;
            for (const auto& f : base->factions) {
                if (!f.faction) continue;
                bandit = bandit || f.faction->GetFormID() == 0x0001BCC0;   // BanditFaction
                sells = sells || f.faction->IsVendor();
            }
            if (bandit && !sells) can.push_back(actor);
        }
        if (can.empty()) return 0;
        auto* pick = can[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(can.size()) - 0.01f))];
        a_name = Util::GameText(pick->GetActorBase()->GetName());
        return pick->GetFormID();
    }
    void Kill(RE::FormID a_ref)
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_ref);
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!actor || actor->IsDead() || actor->Is3DLoaded() || !vm) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, actor);
        if (!self.IsObject()) return;
        auto object = self.GetObject();
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        if (object) vm->DispatchMethodCall(object, "Kill", RE::MakeFunctionArguments(static_cast<RE::Actor*>(nullptr)), none);
    }

    json TalkOf(const std::string& a_from, const std::string& a_to, const std::string& a_why, json a_deal)
    {
        return { { "from", a_from }, { "target", a_to }, { "between", true }, { "answer", false }, { "why", a_why }, { "item", "" }, { "price", 0 }, { "where", "" }, { "deal", std::move(a_deal) } };
    }

    void Finish(const Deal& a_d)
    {
        const bool rough = a_d.kind == "beating" || a_d.kind == "bounty";
        const float wrong = rough ? 0.2f : Economy::TradeOf(a_d.seller) == "thief" ? 0.3f : 0.11f;
        const bool kept = Rand(0.0f, 1.0f) >= wrong;
        logger::info("Deals: {} and {}: {} ({} gold): {}", a_d.buyer, a_d.seller, a_d.what, a_d.gold, kept ? "done" : "went wrong");
        if (kept) {
            Ledger::Count(a_d.seller, "deals");
            if (!rough) Ledger::Count(a_d.buyer, "deals");
            if (Economy::TradeOf(a_d.seller) == "mercenary") Ledger::Count(a_d.seller, "errands");
            Ledger::Took(a_d.seller, 1, 20, "a deal kept");
        }
        if (a_d.kind == "beating") {
            if (kept) {
                Economy::LaidUp(a_d.victim, static_cast<int>(Rand(2, 6)));
                Whereabouts::Hide(a_d.victim, 14);   // found once: not again
                Ledger::Count(a_d.victim, "beaten"), Ledger::Count(a_d.buyer, "ordered");
                Activity::Note(a_d.victim, "was beaten up on someone's orders");
                static constexpr const char* kHow[] = { "was jumped last night by someone in a hood, and has a black eye, a loose tooth and no idea who sent them", "was beaten up behind the stables and is walking with a stick for some days; nothing was stolen, which is the odd part",
                    "got a thorough hiding from a stranger who said only \"you know what for\"; they do not", "was thrown into a trough by two people who seemed to have been paid for it, ribs and pride both cracked" };
                std::scoped_lock lock(g_mx);
                Tell(a_d.victim, One(kHow));
            } else {
                static constexpr const char* kHow[] = { "was hired for a rough job last night and lost: the one they were sent to scare hits back", "took coin for a quiet bit of work and was chased off by a dog; the coin is spent" };
                Economy::LaidUp(a_d.seller, static_cast<int>(Rand(1, 4)));
                Ledger::Count(a_d.buyer, "deals_broken");
                std::scoped_lock lock(g_mx);
                Tell(a_d.seller, One(kHow));
            }
            return;
        }
        if (a_d.kind == "bounty") {
            if (kept) {
                if (a_d.target && Flag("dlDeaths")) Kill(a_d.target);
                WorldChat::Announce({ a_d.seller }, std::format("{} has dealt with {}. {} paid the bounty.", a_d.seller, a_d.victim, a_d.buyer), true);
            } else {
                Economy::LaidUp(a_d.seller, static_cast<int>(Rand(2, 7)));
                std::scoped_lock lock(g_mx);
                Tell(a_d.seller, "went after " + a_d.victim + " for a bounty and came back limping, without it");
            }
            return;
        }
        std::scoped_lock lock(g_mx);
        if (kept) {
            if (Rand(0, 1) < 0.35f) Tell(a_d.buyer, "got what they had agreed on with " + a_d.seller + " (" + a_d.what + ", " + std::to_string(a_d.gold) + " gold), and has an opinion on how good it is");
            return;
        }
        Ledger::Count(a_d.seller, "deals_broken"), Ledger::Count(a_d.buyer, "deals_broken");
        static constexpr const char* kThing[] = { "it came three sizes wrong", "it never came, and neither did an answer", "it broke the first day", "what came was something else entirely, and it bites", "the cart lost it in a river" };
        static constexpr const char* kWork[] = { "the work was done half and paid whole", "it is worse now than before", "nobody turned up", "it was done, on somebody else's house", "it held for exactly one day" };
        const std::string how = a_d.kind == "thing" ? One(kThing) : One(kWork);
        Tell(a_d.buyer, "paid " + a_d.seller + " " + std::to_string(a_d.gold) + " gold for " + a_d.what + ", and it went badly: " + how);
        g_grudges.push_back({ a_d.buyer, a_d.seller, "paid " + std::to_string(a_d.gold) + " gold for " + a_d.what + ": " + how, Days() });
    }
}

namespace Deals
{
    bool On() { return Flag("dlOn") && Economy::On(); }

    // Someone has answered a request of a_buyer's: the two settle it in a whisper soon.
    void Answered(const std::string& a_buyer, const std::string& a_seller, const json& a_ad)
    {
        if (!On() || a_buyer.empty() || a_seller.empty() || Util::Lower(a_buyer) == Util::Lower(Util::PlayerName())) return;
        const auto item = Util::JStr(a_ad, "item");
        const int price = a_ad.value("price", 0);
        json deal = { { "what", item.empty() ? std::string("the work asked for") : item }, { "kind", item.empty() ? "work" : "thing" }, { "low", item.empty() ? a_ad.value("low", 10) : price * 7 / 10 },
            { "high", item.empty() ? a_ad.value("high", 100) : price }, { "victim", "" } };
        std::scoped_lock lock(g_mx);
        g_talks.push_back({ TalkOf(a_buyer, a_seller, Util::JStr(a_ad, "why") + " " + a_seller + " answered.", std::move(deal)), Clock::now() + std::chrono::seconds(static_cast<int>(Rand(50, 150))) });
        while (g_talks.size() > 5) g_talks.pop_front();
    }
    // The next two who have something to settle: World chat's whisper turn, or nothing. Game thread.
    std::optional<json> Next()
    {
        if (!On()) return std::nullopt;
        const auto now = Clock::now();
        std::scoped_lock lock(g_mx);
        for (auto it = g_talks.begin(); it != g_talks.end(); ++it) {
            if (it->at > now) continue;
            auto ad = it->ad;
            g_talks.erase(it);
            return ad;
        }
        return std::nullopt;
    }
    bool Waiting()
    {
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        return std::any_of(g_talks.begin(), g_talks.end(), [&](const Talk& t) { return t.at <= now; });
    }

    // The two have talked: what they agreed on. The answer without its closing line. SkyrimNet's thread.
    std::string Settled(const json& a_ad, const std::string& a_text)
    {
        const auto deal = a_ad.value("deal", json::object());
        if (!deal.is_object() || deal.empty()) return a_text;
        const auto out = DealsCore::Read(a_text);
        const auto buyer = Util::JStr(a_ad, "from"), seller = Util::JStr(a_ad, "target");
        if (!out.agreed) {
            logger::info("Deals: {} and {} do not agree on {}", buyer, seller, Util::JStr(deal, "what"));
            return out.rest;
        }
        Deal d{ buyer, seller, Util::JStr(deal, "what"), Util::JStr(deal, "kind"), Util::JStr(deal, "victim"), Util::JStr(a_ad, "why") };
        d.gold = DealsCore::Price(out.gold, deal.value("low", 10), deal.value("high", 100));
        d.target = deal.value("target", 0u);
        if (const int purse = Economy::GoldOf(buyer); purse >= 0 && purse < d.gold) d.gold = std::max(1, purse);   // what they have
        d.due = Days() + (d.kind == "thing" ? Rand(0.1f, 1.5f) : Rand(0.4f, 3.0f));
        Economy::Pay(buyer, seller, d.gold);
        if (d.kind != "beating") Ledger::Count(seller, "answers");
        logger::info("Deals: {} and {} agree: {} for {} gold", buyer, seller, d.what, d.gold);
        Activity::Note(buyer, std::format("agreed with {} in a whisper: {} for {} gold", seller, d.what, d.gold));
        std::scoped_lock lock(g_mx);
        g_deals.push_back(std::move(d));
        while (g_deals.size() > 40) g_deals.pop_front();
        return out.rest;
    }

    void Forgiven(const std::string& a_who, const std::string& a_by)
    {
        std::scoped_lock lock(g_mx);
        std::erase_if(g_grudges, [&](const auto& g) { return Util::Lower(g.who) == Util::Lower(a_who) && Util::Lower(g.against) == Util::Lower(a_by); });
    }
    void Wronged(const std::string& a_who, const std::string& a_by, const std::string& a_why)
    {
        if (!On() || a_who.empty() || a_by.empty() || Util::Lower(a_who) == Util::Lower(a_by) || Util::Lower(a_by) == Util::Lower(Util::PlayerName()) || Util::Lower(a_who) == Util::Lower(Util::PlayerName())) return;
        std::scoped_lock lock(g_mx);
        for (auto& g : g_grudges) {
            if (Util::Lower(g.who) == Util::Lower(a_who) && Util::Lower(g.against) == Util::Lower(a_by)) {
                g.why = a_why, g.day = Days();
                return;
            }
        }
        g_grudges.push_back({ a_who, a_by, a_why, Days() });
        while (g_grudges.size() > 24) g_grudges.pop_front();
    }

    // Something that happened to one of these people and that they may bring up: {who, text} or null, once.
    json TakeStory(const std::vector<std::string>& a_can)
    {
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        std::erase_if(g_stories, [&](const Story& s) { return s.until < now; });
        for (auto it = g_stories.begin(); it != g_stories.end(); ++it) {
            if (std::none_of(a_can.begin(), a_can.end(), [&](const std::string& n) { return Util::Lower(n) == Util::Lower(it->who); })) continue;
            json out = { { "who", it->who }, { "text", it->text } };
            g_stories.erase(it);
            return out;
        }
        return nullptr;
    }
    std::vector<std::string> WithStories()
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_mx);
        for (const auto& s : g_stories) out.push_back(s.who);
        return out;
    }

    void Tick()   // game thread
    {
        const auto now = Clock::now();
        if (!On() || now < g_nextTick) return;
        g_nextTick = now + 5s;
        const double days = Days();
        std::vector<Deal> due;
        std::optional<Grudge> grudge;
        bool job = false;
        std::set<std::string> close_;   // whoever is due a beating and in front of you: asked outside our lock (World chat's own)
        {
            std::vector<std::string> victims;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& d : g_deals) {
                    if (d.kind == "beating" && d.due <= days) victims.push_back(d.victim);
                }
            }
            for (auto& v : victims) {
                if (Near(v)) close_.insert(std::move(v));
            }
        }
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_deals.begin(); it != g_deals.end();) {
                if (it->due > days || (it->kind == "beating" && close_.contains(it->victim))) ++it;
                else due.push_back(std::move(*it)), it = g_deals.erase(it);
            }
            std::erase_if(g_grudges, [&](const Grudge& g) { return days - g.day > 12; });
            if (now >= g_nextJob) {
                g_nextJob = now + std::chrono::minutes(static_cast<int>(Rand(14, 30)));
                job = true;
                if (Flag("dlBeatings") && !g_grudges.empty() && Rand(0, 1) < 0.7f) {
                    const auto i = static_cast<std::ptrdiff_t>(Rand(0, static_cast<float>(g_grudges.size()) - 0.01f));
                    grudge = g_grudges[static_cast<std::size_t>(i)];
                    g_grudges.erase(g_grudges.begin() + i);
                }
            }
        }
        for (const auto& d : due) Finish(d);
        if (!job) return;
        auto hands = Economy::Known({ "mercenary", "thief" });
        if (hands.empty()) return;
        if (grudge) {
            std::erase_if(hands, [&](const std::string& n) { return Util::Lower(n) == Util::Lower(grudge->who) || Util::Lower(n) == Util::Lower(grudge->against); });
            if (hands.empty()) return;
            const auto hand = hands[static_cast<std::size_t>(Rand(0, static_cast<float>(hands.size()) - 0.01f))];
            json deal = { { "what", "a beating for " + grudge->against }, { "kind", "beating" }, { "low", 60 }, { "high", 300 }, { "victim", grudge->against } };
            std::scoped_lock lock(g_mx);
            g_talks.push_back({ TalkOf(grudge->who, hand, grudge->who + " has a score to settle with " + grudge->against + ": " + grudge->why + ".", std::move(deal)), now });
            return;
        }
        if (!Flag("dlBounties")) return;
        auto payers = Economy::Known({ "merchant", "farmer", "innkeeper", "miner", "lumberjack", "blacksmith" });
        if (payers.empty()) return;
        const auto payer = payers[static_cast<std::size_t>(Rand(0, static_cast<float>(payers.size()) - 0.01f))];
        std::erase_if(hands, [&](const std::string& n) { return Economy::TradeOf(n) != "mercenary" || Util::Lower(n) == Util::Lower(payer); });
        if (hands.empty()) return;
        const auto hand = hands[static_cast<std::size_t>(Rand(0, static_cast<float>(hands.size()) - 0.01f))];
        static constexpr const char* kWho[] = { "the bandits who take a toll at the old bridge", "the three bandits sleeping in the watchtower up the road", "a bandit who sells back what he stole last week", "the bandits who burned a cart for the fun of it",
            "a bandit chief whose people have been counting the houses" };
        std::string victim = One(kWho);
        RE::FormID target = 0;
        if (Flag("dlDeaths") && Rand(0, 1) < 0.4f) {
            std::string name;
            if ((target = Nobody(name))) victim = name + ", a bandit";
        }
        json deal = { { "what", "a bounty on " + victim }, { "kind", "bounty" }, { "low", 80 }, { "high", 500 }, { "victim", victim }, { "target", target } };
        std::scoped_lock lock(g_mx);
        g_talks.push_back({ TalkOf(payer, hand, payer + " has had enough of " + victim + ".", std::move(deal)), now });
    }

    // ---- you ------------------------------------------------------------------------------------------------------------
    void Offered(const std::string& a_who, const std::string& a_item, int a_price)
    {
        if (!On() || a_item.empty() || a_price <= 0) return;
        {
            std::scoped_lock lock(g_mx);
            g_offer = Offer{ a_who, a_item, a_price, Clock::now() + 30min };
        }
        Chat::System(std::format("{} offers you {} for {} gold. /deal takes it.", a_who, a_item, a_price));
    }
    void Take()   // /deal; game thread
    {
        std::optional<Offer> o;
        {
            std::scoped_lock lock(g_mx);
            if (g_offer && g_offer->until > Clock::now()) o = g_offer;
        }
        if (!o) return Chat::System("Nobody has offered you anything lately.");
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* chest = WorldChat::ChestOf(o->who);
        auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
        if (!player || !chest || !gold) return Chat::System(o->who + " has nothing to sell right now.");
        if (player->GetGoldAmount() < o->price) return Chat::System(std::format("You have {} gold; {} asks {}.", player->GetGoldAmount(), o->who, o->price));
        RE::TESBoundObject* item = nullptr;
        for (auto& [obj, data] : chest->GetInventory()) {
            if (!obj || data.first <= 0 || (data.second && data.second->IsQuestObject())) continue;
            const char* n = data.second && data.second->GetDisplayName() ? data.second->GetDisplayName() : obj->GetName();
            if (n && Util::Lower(Util::GameText(n)) == Util::Lower(o->item)) {
                item = obj;
                break;
            }
        }
        if (!item) return Chat::System(o->who + " has sold " + o->item + " to somebody else.");
        player->RemoveItem(gold, o->price, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, chest);
        chest->RemoveItem(item, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, player);
        {
            std::scoped_lock lock(g_mx);
            g_offer.reset();
        }
        Ledger::Count({}, "deals"), Ledger::Count(o->who, "deals"), Ledger::Count(o->who, "answers");
        Economy::Traded(item->GetFormID(), -1);
        Chat::System(std::format("Done: {} from {} for {} gold. A courier drops it in your pack.", o->item, o->who, o->price));
        logger::info("Deals: you bought {} from {} for {} gold", o->item, o->who, o->price);
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json deals = json::array(), grudges = json::array();
        for (const auto& d : g_deals) deals.push_back({ { "buyer", d.buyer }, { "seller", d.seller }, { "what", d.what }, { "kind", d.kind }, { "victim", d.victim }, { "gold", d.gold }, { "due", d.due } });   // a named target is not kept
        for (const auto& g : g_grudges) grudges.push_back({ g.who, g.against, g.why, g.day });
        return { { "deals", deals }, { "grudges", grudges } };
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        for (const auto& j : a_j.value("deals", json::array())) {
            if (!j.is_object()) continue;
            Deal d{ j.value("buyer", ""), j.value("seller", ""), j.value("what", ""), j.value("kind", ""), j.value("victim", ""), {} };
            d.gold = j.value("gold", 0), d.due = j.value("due", 0.0);
            if (!d.buyer.empty() && !d.seller.empty()) g_deals.push_back(std::move(d));
        }
        for (const auto& g : a_j.value("grudges", json::array())) {
            if (g.is_array() && g.size() == 4) g_grudges.push_back({ g[0].get<std::string>(), g[1].get<std::string>(), g[2].get<std::string>(), g[3].get<double>() });
        }
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_deals.clear(), g_talks.clear(), g_stories.clear(), g_grudges.clear(), g_offer.reset();
        g_nextJob = Clock::now() + 9min;
    }
}
