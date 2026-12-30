#include "Oculory.h"

#include "AdText.h"
#include "OffersCore.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// Offer cards (2.3.0): a deal made up ready in a post: the thing itself (its picture, by Phantasm), how many, the price,
// and Deal, Haggle and Refuse under it.
//  - Merchants' and makers' ads in Trade carry one, anyone may take some, and when all are gone it says SOLD OUT. A
//    request ("WTB") is answered with one, in Trade with the asker's name or in a whisper.
//  - Whatever happens to it changes the card where it stands, haggling too: nothing new is posted.
//  - No model writes any of it: the words come from a list and the haggling from OffersCore.h, so trade costs no tokens
//    (dcWords has the model write the ads' words, as before).
//  - What you buy is real: your gold goes in the merchant's chest and the thing comes out of it; a maker's goods are made
//    for you. You offer things too (dcSell): people of the channel buy them, at what they are worth to them.
//  - 2.6.0: a post in plain words gets one as well (AdText.h reads it, and the game's own things are looked up by name):
//    several things as a row of small buttons, each opening its own card; a request ("WTB") as a card that buys from you;
//    a room or a lesson with Rent and Train, which are the game's own; other work with Whisper.
//  - One for you also opens a window beside your avatar (dcPop, dcSide).
// Game thread, but for the JSON; g_mx, never held while calling World chat.

namespace
{
    using Clock = std::chrono::steady_clock;
    namespace Core = OffersCore;
    using Core::Say;

    struct Step
    {
        std::string who, text;   // who "" you
    };
    struct Card
    {
        std::uint32_t id = 0;
        std::string seller, to;      // "" you (seller), anyone (to)
        bool byYou = false, toYou = false, whisper = false, chest = false;   // chest: out of a merchant's own
        bool want = false;           // 2.6.0: the "seller" asks for it and pays; you may sell
        std::string service;         // 2.6.0: room, training, ride, hire: work, not a thing
        std::vector<std::uint32_t> with;   // 2.6.0: the cards of the same post, this one first (on the first only)
        std::uint32_t form = 0;
        std::string item, kind;      // kind: for a drawn picture when there is no other
        int qty = 1, left = 1, price = 1, floor = 1, worth = 1;   // each
        std::string state = "open";  // open, sold, refused, over
        bool passed = false;         // you said no to one that is open to all
        int bought = 0;              // by you
        std::deque<Step> log;
        std::map<std::string, Core::Talk> talks;   // small letters, "" you
        int named = 0;               // 2.7.2: what the one it is for had said they would pay, each
        std::string bidder;          // on yours: who bids now
        int bidQty = 0;
        std::int64_t ms = 0;
        Clock::time_point until{}, next{};
    };
    struct Event   // what happens to a card in a moment: a bid, an answer, a purchase
    {
        Clock::time_point at;
        std::uint32_t card = 0;
        std::string who, text;
        int buy = 0, price = 0;      // buy: how many change hands at price
    };
    std::mutex g_mx;
    std::map<std::uint32_t, Card> g_cards;
    std::vector<Event> g_events;
    std::uint32_t g_nextId = 1;
    std::set<std::uint32_t> g_dirty;
    Clock::time_point g_nextTick{};

    std::mt19937& Rng()
    {
        thread_local std::mt19937 rng{ std::random_device{}() };
        return rng;
    }
    float Rand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(Rng()); }
    template <std::size_t N>
    const char* One(const char* const (&a_of)[N]) { return a_of[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(N) - 0.01f))]; }
    bool Flag(const char* a_key)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() && v.get<bool>();
    }
    std::int64_t WallMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    Clock::duration Secs(float a_s) { return std::chrono::milliseconds(static_cast<int>(a_s * 1000)); }

    // What they say. Few words, since the card has the rest.
    constexpr const char* kTails[] = { "First come, first served.", "No credit. You know who you are.", "I will not be undersold. I will also not be rushed.", "Fair price, ask anyone but my cousin.", "Going fast.",
        "Good stuff, honest weight.", "Last I checked, the best in the hold.", "Buy it before I get attached.", "Coin on the table, please.", "Cheaper than a trip to Solitude.", "It has to go, my shelf is groaning.",
        "Fresh in today.", "If you find it cheaper, it is stolen.", "No, I do not trade for sweetrolls.", "Pick it up or have it sent.", "One of my better ones.", "My loss, your luck.", "You will not see this price again until spring.",
        "Tested by me, survived by me.", "Serious buyers only. Haggling allowed, whining not.", "Ask for me.", "Looks better in person." };
    constexpr const char* kLists[] = { "WTS, all of it on the table.", "WTS what you see below.", "WTS. Pick one, or be bold and pick two.", "WTS the lot, one by one.", "Clearing the shelf. WTS these.", "WTS a few good things today." };   // 2.6.0
    constexpr const char* kFor[] = { "I have just what you asked for.", "You were looking for this?", "Saw you asking. Here.", "Say no more, I have it here.", "This one is for you, if you want it.", "Put it aside for you." };
    constexpr const char* kSayCounter[] = { "Make it {p}.", "{p}, and I am being kind.", "I can do {p}.", "Meet me at {p}.", "{p}. My children eat, too.", "For you, {p}." };
    constexpr const char* kSayLast[] = { "{p}. That is my last word.", "{p} or it goes back on the shelf.", "{p}, take it or leave it.", "I stop at {p}." };
    constexpr const char* kSayInsult[] = { "Is that a joke? {p}.", "I have been robbed more politely. {p}.", "For that you can look at it. {p}.", "Ha. No. {p}." };
    constexpr const char* kSayAgree[] = { "Done.", "Deal.", "Sold.", "You have it.", "Fine. Fine! Done." };
    constexpr const char* kSayNoMore[] = { "I said {p}.", "Still {p}.", "{p}. My hearing is fine, is yours?" };
    constexpr const char* kSayBid[] = { "I would give {p}.", "{p}?", "Would you take {p}?", "{p}, and we shake on it.", "How about {p}?" };
    constexpr const char* kSayLeave[] = { "Then no.", "I will think about it. No, I will not.", "Never mind, then.", "Not today.", "I have seen better." };
    constexpr const char* kSayDear[] = { "Too rich for me.", "Not at that price.", "My purse just laughed.", "I would have to sell the goat for that." };   // 2.7.2: only when it is
    std::string Words(std::string a_text, int a_price)
    {
        if (const auto at = a_text.find("{p}"); at != std::string::npos) a_text.replace(at, 3, std::to_string(a_price));
        return a_text;
    }
    std::string Said(Say a_say, int a_price)
    {
        return Words(a_say == Say::Agree ? One(kSayAgree) : a_say == Say::LastWord ? One(kSayLast) : a_say == Say::Insulted ? One(kSayInsult) : a_say == Say::NoMore ? One(kSayNoMore) : One(kSayCounter), a_price);
    }
    std::string Named(const Card& a_c, int a_n) { return a_n > 1 ? std::to_string(a_n) + " " + a_c.item : a_c.item; }

    void Log(Card& a_c, const std::string& a_who, const std::string& a_text)   // g_mx held
    {
        a_c.log.push_back({ a_who, a_text });
        while (a_c.log.size() > 12) a_c.log.pop_front();
        g_dirty.insert(a_c.id);
    }
    bool ForYou(const Card& a_c) { return a_c.state == "open" && ((a_c.toYou && !a_c.byYou) || (a_c.byYou && !a_c.bidder.empty())); }

    std::string KindOf(const RE::TESForm* a_form)
    {
        if (!a_form) return "thing";
        switch (a_form->GetFormType()) {
        case RE::FormType::Weapon: return "weapon";
        case RE::FormType::Ammo: return "arrow";
        case RE::FormType::Armor: return a_form->As<RE::TESObjectARMO>()->IsClothing() ? "cloth" : "armour";
        case RE::FormType::AlchemyItem: return a_form->As<RE::AlchemyItem>()->IsFood() ? "food" : "potion";
        case RE::FormType::Ingredient: return "herb";
        case RE::FormType::Book: return "book";
        case RE::FormType::SoulGem: return "gem";
        default: return "thing";
        }
    }
    int YouHave(std::uint32_t a_form)   // plain ones only: not worn, nothing you have improved. Game thread.
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !a_form) return 0;
        for (auto& [obj, data] : player->GetInventory([&](RE::TESBoundObject& a_o) { return a_o.GetFormID() == a_form; })) {
            if (data.second && (data.second->IsQuestObject() || data.second->IsWorn() || (data.second->extraLists && !data.second->extraLists->empty()))) return 0;
            return std::max(0, data.first);
        }
        return 0;
    }
    json CardJson(const Card& a_c)   // g_mx held
    {
        const auto shown = [](const std::string& a_name) { return a_name.empty() ? Util::PlayerName() : a_name; };
        json log = json::array();
        for (const auto& s : a_c.log) log.push_back({ shown(s.who), s.text });
        const auto mine = a_c.talks.find("");
        json out = { { "want", a_c.want }, { "service", a_c.service }, { "with", a_c.with }, { "id", a_c.id }, { "seller", shown(a_c.seller) }, { "to", a_c.toYou ? Util::PlayerName() : a_c.to }, { "byYou", a_c.byYou }, { "toYou", a_c.toYou }, { "whisper", a_c.whisper }, { "item", a_c.item },
            { "kind", a_c.kind }, { "pic", a_c.form ? Pictures::ItemPicture(a_c.form) : std::string{} }, { "qty", a_c.qty }, { "left", a_c.left }, { "price", a_c.price }, { "state", a_c.state }, { "passed", a_c.passed },
            { "bought", a_c.bought }, { "log", log }, { "ms", a_c.ms }, { "forYou", ForYou(a_c) } };
        if (a_c.want && a_c.state == "open") out["have"] = YouHave(a_c.form);
        if (!a_c.byYou && mine != a_c.talks.end() && mine->second.stands > 0) out["yours"] = mine->second.stands, out["last"] = mine->second.closed, out["bid"] = mine->second.bid;
        if (a_c.byYou && !a_c.bidder.empty()) {
            const auto t = a_c.talks.find(Util::Lower(a_c.bidder));
            out["bidder"] = a_c.bidder, out["bid"] = t == a_c.talks.end() ? 0 : t->second.bid, out["bidQty"] = a_c.bidQty, out["last"] = t != a_c.talks.end() && t->second.closed;
        }
        return out;
    }
    void Send(const std::vector<json>& a_cards)
    {
        if (a_cards.empty()) return;
        if (auto* host = Hosts::Get()) host->Call("cbDeals", Util::Dump(json{ { "cards", a_cards } }));
    }

    // The thing a merchant has under that name, and how many. Game thread.
    std::pair<RE::TESBoundObject*, int> InChest(RE::TESObjectREFR* a_chest, const std::string& a_item, std::uint32_t a_form)
    {
        if (!a_chest) return {};
        for (auto& [obj, data] : a_chest->GetInventory()) {
            if (!obj || data.first <= 0 || (data.second && data.second->IsQuestObject())) continue;
            if (a_form) {
                if (obj->GetFormID() == a_form) return { obj, data.first };
                continue;
            }
            const char* n = data.second && data.second->GetDisplayName() ? data.second->GetDisplayName() : obj->GetName();
            if (n && Util::Lower(Util::GameText(n)) == Util::Lower(a_item)) return { obj, data.first };
        }
        return {};
    }
    // Its picture, when there is none yet; the card is drawn again once it is there. Not under g_mx: the answer may come at once.
    void Shutter(std::uint32_t a_card, std::uint32_t a_form)
    {
        if (!a_form || !Pictures::ItemPicture(a_form).empty()) return;
        Pictures::Item(a_form, [id = a_card]() {
            std::scoped_lock lock(g_mx);
            g_dirty.insert(id);
        });
    }
    // ---- 2.6.0: posts in plain words -------------------------------------------------------------------------------
    // Everything in the game that somebody could sell, by the words of its name. Made once, on a worker.
    struct Index
    {
        std::vector<AdText::Good> goods;
        std::unordered_map<std::string, std::vector<std::uint32_t>> by;
        AdText::Names names;
        void Add(const std::string& a_name, AdText::Good a_g)
        {
            names.Add(a_name, a_g.form);
            const auto n = static_cast<std::uint32_t>(goods.size());
            for (const auto& w : std::set<std::string>(a_g.words.begin(), a_g.words.end())) by[w].push_back(n);
            goods.push_back(std::move(a_g));
        }
        const AdText::Good* Of(std::uint32_t a_form) const
        {
            const auto it = std::find_if(goods.begin(), goods.end(), [&](const auto& g) { return g.form == a_form; });
            return it == goods.end() ? nullptr : &*it;
        }
        AdText::Found Find(const AdText::Thing& a_t, const Index& a_all) const   // a_all: the game, whose names tell things apart
        {
            return AdText::Match(a_t, [&](const std::string& a_word, auto a_f) {
                if (const auto it = by.find(a_word); it != by.end()) {
                    for (const auto n : it->second) a_f(goods[n]);
                }
            }, [&](const std::string& a_word) { return a_all.names.words.contains(a_word); });
        }
    };
    std::atomic<std::shared_ptr<const Index>> g_index;
    bool Common(const RE::TESBoundObject* a_obj)   // something anybody could have for sale
    {
        if (!a_obj || !a_obj->GetPlayable() || a_obj->GetFormID() == 0xF || a_obj->GetGoldValue() <= 0) return false;
        if (const auto* kw = a_obj->As<RE::BGSKeywordForm>(); kw && kw->HasKeywordString("VendorNoSale")) return false;
        if (const auto* e = a_obj->As<RE::TESEnchantableForm>(); e && e->formEnchanting) return false;
        const auto* n = a_obj->GetName();
        return n && n[0] && n[0] != '[' && n[0] != '<' && std::strlen(n) < 60 && Requests::Sellable(n);
    }
    void Learn()
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) return;
        auto index = std::make_shared<Index>();
        const auto all = [&]<class T>(RE::BSTArray<T*>& a_of) {
            for (auto* f : a_of) {
                if (!Common(f)) continue;
                const auto name = Util::GameText(f->GetName());
                index->Add(name, AdText::GoodOf(name, f->GetFormID(), f->GetGoldValue(), f->Is(RE::FormType::Book)));
            }
        };
        all(dh->GetFormArray<RE::AlchemyItem>()), all(dh->GetFormArray<RE::IngredientItem>()), all(dh->GetFormArray<RE::TESObjectMISC>()), all(dh->GetFormArray<RE::TESObjectWEAP>());
        all(dh->GetFormArray<RE::TESObjectARMO>()), all(dh->GetFormArray<RE::TESAmmo>()), all(dh->GetFormArray<RE::TESSoulGem>()), all(dh->GetFormArray<RE::TESObjectBOOK>());
        logger::info("Offers: {} things of the game known by name, for posts that sell or ask for them", index->goods.size());
        g_index = std::move(index);
    }
    std::uint32_t Keep(Card a_c)   // on the shelf, with a number
    {
        const auto thing = a_c.form;
        std::uint32_t id = 0;
        {
            std::scoped_lock lock(g_mx);
            id = a_c.id = g_nextId++;
            g_dirty.insert(id);
            g_cards[id] = std::move(a_c);
            while (g_cards.size() > 260) g_cards.erase(g_cards.begin());
        }
        Shutter(id, thing);
        return id;
    }
    void Together(const std::vector<std::uint32_t>& a_ids)   // the cards of one post
    {
        if (a_ids.size() < 2) return;
        std::scoped_lock lock(g_mx);
        if (const auto it = g_cards.find(a_ids.front()); it != g_cards.end()) it->second.with = a_ids, g_dirty.insert(a_ids.front());
    }
    Card Blank(const std::string& a_who)
    {
        Card c;
        c.seller = a_who, c.ms = WallMs();
        const auto now = Clock::now();
        c.until = now + 50min, c.next = now + Secs(Rand(15, 60));
        return c;
    }
    Card ThingCard(const std::string& a_who, RE::TESBoundObject* a_obj, const std::string& a_name, int a_have, int a_qty, int a_price)
    {
        auto c = Blank(a_who);
        c.form = a_obj->GetFormID(), c.item = a_name, c.kind = KindOf(a_obj);
        c.worth = std::max(1, a_obj->GetGoldValue());
        c.price = a_price > 0 ? a_price : std::max(1, static_cast<int>(std::lround(c.worth * Rand(0.95f, 1.3f))));
        c.chest = a_have > 0;
        // Far under its worth ("Daedric sword 10g"): one, not a cartload of them.
        const int most = c.price * 3 < c.worth ? 1 : c.price < 20 ? 10 : c.price < 120 ? 4 : c.price < 500 ? 2 : 1;
        c.qty = a_qty > 0 ? std::min(a_qty, 50) : std::clamp(static_cast<int>(Rand(1.0f, static_cast<float>(most) + 0.99f)), 1, most);
        if (a_have > 0) c.qty = std::min(c.qty, a_have);
        c.left = c.qty;
        c.floor = Core::Floor(c.price, a_who, static_cast<double>(c.price) / c.worth, false);
        return c;
    }
    // Some of what a merchant has on the shelf, the dearer half first: for an ad that names nothing the game knows.
    std::vector<Card> Shelf(const std::string& a_who, RE::TESObjectREFR* a_chest, std::size_t a_most, const std::string& a_not)
    {
        std::vector<Card> out;
        if (!a_chest) return out;
        std::vector<std::tuple<int, RE::TESBoundObject*, int, std::string>> stock;
        for (auto& [obj, data] : a_chest->GetInventory()) {
            if (!Common(obj) || data.first <= 0 || (data.second && data.second->IsQuestObject())) continue;
            const char* n = data.second && data.second->GetDisplayName() ? data.second->GetDisplayName() : obj->GetName();
            const auto name = Util::GameText(n ? n : "");
            if (!name.empty() && Util::Lower(name) != Util::Lower(a_not)) stock.emplace_back(obj->GetGoldValue(), obj, data.first, name);
        }
        std::sort(stock.begin(), stock.end(), [](const auto& a, const auto& b) { return std::get<0>(a) > std::get<0>(b); });
        if (stock.size() > 24) stock.resize(24);
        std::shuffle(stock.begin(), stock.end(), Rng());
        for (const auto& [worth, obj, have, name] : stock) {
            if (out.size() >= a_most) break;
            out.push_back(ThingCard(a_who, obj, name, have, 0, 0));
        }
        return out;
    }
    std::uint32_t ServiceCard(const std::string& a_who, const AdText::Ad& a_ad, const WorldChat::Trader& a_t)
    {
        auto c = Blank(a_who);
        c.service = a_ad.service, c.kind = a_ad.service;
        c.price = c.worth = c.floor = std::max(0, a_ad.price);
        if (a_ad.service == "room") {
            c.item = "A room for the night";
            if (!c.price) c.price = 10;
        } else if (a_ad.service == "training") c.item = a_t.skill.empty() ? "Training" : a_t.skill + " training";
        else if (a_ad.service == "ride") c.item = "A ride";
        else c.item = "A sword for hire";
        c.until = Clock::now() + 90min;
        return Keep(std::move(c));
    }

    // A script on a form, for a call to one of its functions.
    RE::BSTSmartPointer<RE::BSScript::Object> ScriptOf(RE::TESForm* a_form, const char* a_script)
    {
        RE::BSTSmartPointer<RE::BSScript::Object> out;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
        if (!policy || !a_form) return out;
        const auto handle = policy->GetHandleForObject(static_cast<RE::VMTypeID>(a_form->GetFormType()), a_form);
        if (handle != policy->EmptyHandle()) vm->FindBoundObject(handle, a_script, out);
        return out;
    }
    struct OneObject : RE::BSScript::IFunctionArguments
    {
        explicit OneObject(RE::BSTSmartPointer<RE::BSScript::Object> a_o) : object(std::move(a_o)) {}
        bool operator()(RE::BSScrapArray<RE::BSScript::Variable>& a_dst) const override
        {
            a_dst.resize(1);
            a_dst[0].SetObject(object);
            return true;
        }
        RE::BSTSmartPointer<RE::BSScript::Object> object;
    };
    // Rent and Train: the game's own doing, as when you ask them in person. "" begun, else why not. Game thread.
    std::string Serve(const Card& a_c)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        const auto t = WorldChat::TraderOf(a_c.seller);
        auto* actor = t.ref ? RE::TESForm::LookupByID<RE::Actor>(t.ref) : nullptr;
        if (!player || !vm || !actor || actor->IsDead()) return a_c.seller + " can't do that from here. Whisper to them, or go and see them.";
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        if (a_c.service == "training") {
            if (t.skill.empty()) return a_c.seller + " trains nobody. Whisper to them.";
            if (player->IsInCombat()) return "Not in the middle of a fight.";
            UIState::Close();
            Browser::Close();
            if (!vm->DispatchStaticCall("Game", "ShowTrainingMenu", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none)) return "The training menu could not be opened.";
            logger::info("Offers: training with {} ({})", a_c.seller, t.skill);
            return {};
        }
        // A room: the innkeeper's own script (RentRoomScript.RentRoom), which takes the gold and gives you the bed.
        auto* quest = RE::TESForm::LookupByEditorID<RE::TESQuest>("DialogueGeneric");
        if (!quest) quest = RE::TESForm::LookupByID<RE::TESQuest>(0x00013EB3);
        auto rents = ScriptOf(actor, "RentRoomScript"), asks = ScriptOf(quest, "DialogueGenericScript");
        if (!rents || !asks) return a_c.seller + " can only do that across the counter. Whisper to them, or go and see them.";
        const int gold = player->GetGoldAmount();
        if (gold < a_c.price) return std::format("You have {} gold; a room is {}.", gold, a_c.price);
        if (!vm->DispatchMethodCall(rents, "RentRoom", new OneObject(asks), none)) return "The room could not be rented.";
        Util::Spawn("Offers: a room rented", [id = a_c.id, who = a_c.seller, gold] {   // the gold gone is the proof of it
            std::this_thread::sleep_for(std::chrono::milliseconds(1500));
            Util::RunOnGameThread([id, who, gold] {
                auto* pc = RE::PlayerCharacter::GetSingleton();
                const int paid = pc ? gold - pc->GetGoldAmount() : 0;
                {
                    std::scoped_lock lock(g_mx);
                    const auto it = g_cards.find(id);
                    if (it == g_cards.end()) return;
                    if (paid > 0) {
                        it->second.state = "yours", it->second.bought = 1;
                        Log(it->second, {}, std::format("Rented for {}.", paid));
                    } else Log(it->second, who, "Come to the counter for it, will you.");
                }
                if (paid > 0) {
                    Economy::Pay({}, who, paid);
                    Activity::Note(who, std::format("rented a room to {} for {} gold", Util::PlayerName(), paid));
                    Chat::System(std::format("The room is yours for a day: {} gold to {}.", paid, who));
                    logger::info("Offers: you rent a room from {} for {} gold", who, paid);
                }
                Offers::Flush();
            });
        });
        return {};
    }

    // The card of an ad or an answer of World chat's ("sell", or an item and a price): 0 when there is nothing to sell.
    std::uint32_t Make(const std::string& a_who, const json& a_ad, const std::string& a_to, bool a_whisper)
    {
        Card c;
        c.seller = a_who, c.whisper = a_whisper;
        c.toYou = !a_to.empty() && Util::Lower(a_to) == Util::Lower(Util::PlayerName());
        c.to = c.toYou ? std::string{} : a_to;
        c.form = a_ad.value("form", 0u);
        c.item = Util::JStr(a_ad, "name_each").empty() ? Util::JStr(a_ad, "item") : Util::JStr(a_ad, "name_each");
        c.price = std::max(1, a_ad.contains("each") ? a_ad.value("each", 1) : a_ad.value("price", 1));
        c.qty = std::max(1, a_ad.value("count", 1));
        if (!c.form) {
            const auto [obj, count] = InChest(WorldChat::ChestOf(a_who), c.item, 0);
            if (obj) {
                c.form = obj->GetFormID(), c.chest = true;
                const int most = c.price < 20 ? 10 : c.price < 120 ? 4 : c.price < 500 ? 2 : 1;
                c.qty = std::clamp(static_cast<int>(Rand(1.0f, static_cast<float>(most) + 0.99f)), 1, count);
            }
        }
        if (c.item.empty()) return 0;
        const auto* form = c.form ? RE::TESForm::LookupByID(c.form) : nullptr;
        c.kind = KindOf(form);
        c.left = c.qty;
        c.worth = form && form->GetGoldValue() > 0 ? form->GetGoldValue() : c.price;
        const double dear = static_cast<double>(c.price) / std::max(1, c.worth);
        c.floor = Core::Floor(c.price, a_who, dear, Friends::Are(a_who, c.toYou ? std::string{} : a_to));
        c.ms = WallMs();
        const auto now = Clock::now();
        c.until = now + (a_to.empty() ? 50min : 25min);
        c.next = now + Secs(Rand(12, 50));
        if (!c.to.empty()) {   // 2.7.2: the price in their own request
            const auto why = Util::Lower(Util::JStr(a_ad, "why"));
            if (const auto at = why.find(": \""); at != std::string::npos) {
                for (const auto& p : AdText::Prices(why.substr(at + 2))) if (!p.all && !c.named) c.named = p.gold;
            }
        }
        return Keep(std::move(c));
    }

    // 2.6.0: something for whoever asked for it (a card with want). a_seller "" you.
    std::string Sold(const Card& a_c, const std::string& a_seller, int a_n, int a_each)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
        auto* thing = RE::TESForm::LookupByID<RE::TESBoundObject>(a_c.form);
        if (!player || !coin || !thing) return "Not now.";
        a_n = std::min(a_n, a_c.left);
        if (a_seller.empty()) {
            a_n = std::min(a_n, YouHave(a_c.form));
            if (a_n <= 0) return "You have no " + a_c.item + " to spare.";
            auto* chest = WorldChat::ChestOf(a_c.seller);
            player->RemoveItem(thing, a_n, chest ? RE::ITEM_REMOVE_REASON::kStoreInContainer : RE::ITEM_REMOVE_REASON::kRemove, nullptr, chest);
            player->AddObjectToContainer(coin, nullptr, a_n * a_each, nullptr);
            Economy::Traded(a_c.form, a_n);
        }
        Economy::Pay(a_c.seller, a_seller, a_n * a_each);
        Ledger::Count(a_seller, "sold", a_n), Ledger::Count(a_seller, "answers");
        if (Ledger::Once(a_seller, std::format("card:{}", a_c.id))) Ledger::Count(a_c.seller, "deals"), Ledger::Count(a_seller, "deals");
        const auto who = a_seller.empty() ? Util::PlayerName() : a_seller;
        Activity::Note(a_c.seller, std::format("bought {} from {} for {} gold", Named(a_c, a_n), who, a_n * a_each));
        if (!a_seller.empty()) Activity::Note(a_seller, std::format("sold {} to {} for {} gold", Named(a_c, a_n), a_c.seller, a_n * a_each));
        else Chat::System(std::format("You sold {} to {} for {} gold.", Named(a_c, a_n), a_c.seller, a_n * a_each));
        logger::info("Offers: {} sells {} to {} at {} each", who, Named(a_c, a_n), a_c.seller, a_each);
        std::scoped_lock lock(g_mx);
        auto& card = g_cards[a_c.id];
        card.left -= a_n;
        if (a_seller.empty()) card.bought += a_n;
        Log(card, a_seller, a_c.qty > 1 ? std::format("Sold {} at {}.", a_n, a_each) : std::format("Sold it for {}.", a_each));
        if (card.left <= 0) card.state = "sold", card.left = 0;
        return {};
    }
    // Things change hands. a_buyer "" you. Real for you, on the books for everyone else. Game thread, no lock held.
    // "" done, else why not.
    std::string Trade(std::uint32_t a_id, const std::string& a_buyer, int a_n, int a_each)
    {
        Card c;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_cards.find(a_id);
            if (it == g_cards.end() || it->second.state != "open") return "That offer is over.";
            c = it->second;
        }
        a_n = std::clamp(a_n, 1, c.left);
        const int gold = a_n * a_each;
        if (!c.service.empty()) return a_buyer.empty() ? Serve(c) : std::string{};
        if (c.want) return Sold(c, a_buyer, a_n, a_each);
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
        auto* thing = c.form ? RE::TESForm::LookupByID<RE::TESBoundObject>(c.form) : nullptr;
        if (!player || !coin) return "Not now.";
        if (a_buyer.empty()) {
            if (!thing) return "That can't be sent to you.";
            if (player->GetGoldAmount() < gold) return std::format("You have {} gold; it comes to {}.", player->GetGoldAmount(), gold);
            auto* chest = c.chest ? WorldChat::ChestOf(c.seller) : nullptr;
            if (c.chest) {
                const auto [obj, count] = InChest(chest, c.item, c.form);
                if (!obj || !chest) {
                    std::scoped_lock lock(g_mx);
                    auto& card = g_cards[a_id];
                    card.left = 0, card.state = "sold";
                    Log(card, c.seller, "Somebody else was quicker, sorry.");
                    return c.seller + " has none left.";
                }
                a_n = std::min(a_n, count);
            }
            player->RemoveItem(coin, a_n * a_each, chest ? RE::ITEM_REMOVE_REASON::kStoreInContainer : RE::ITEM_REMOVE_REASON::kRemove, nullptr, chest);
            if (chest) chest->RemoveItem(thing, a_n, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, player);
            else player->AddObjectToContainer(thing, nullptr, a_n, nullptr);
            Economy::Traded(c.form, -a_n);
        } else if (c.byYou) {
            const auto inv = player->GetInventory([&](RE::TESBoundObject& a_o) { return a_o.GetFormID() == c.form; });
            const int have = inv.empty() ? 0 : inv.begin()->second.first;
            if (!thing || have < a_n) {
                std::scoped_lock lock(g_mx);
                auto& card = g_cards[a_id];
                card.state = "over", card.bidder.clear();
                Log(card, {}, "I no longer have it.");
                return "You no longer have " + Named(c, a_n) + ".";
            }
            auto* chest = WorldChat::ChestOf(a_buyer);   // a merchant puts it on the shelf
            player->RemoveItem(thing, a_n, chest ? RE::ITEM_REMOVE_REASON::kStoreInContainer : RE::ITEM_REMOVE_REASON::kRemove, nullptr, chest);
            player->AddObjectToContainer(coin, nullptr, a_n * a_each, nullptr);
            Economy::Traded(c.form, a_n);
        }
        Economy::Pay(a_buyer, c.seller, a_n * a_each);
        Ledger::Count(c.seller, "sold", a_n);
        if (Ledger::Once(a_buyer, std::format("card:{}", a_id))) Ledger::Count(c.seller, "deals"), Ledger::Count(a_buyer, "deals");
        if (!c.to.empty() || c.toYou) Ledger::Count(c.seller, "answers");
        const auto who = a_buyer.empty() ? Util::PlayerName() : a_buyer;
        if (!c.byYou) Activity::Note(c.seller, std::format("sold {} to {} for {} gold", Named(c, a_n), who, a_n * a_each));
        if (!a_buyer.empty()) Activity::Note(a_buyer, std::format("bought {} from {} for {} gold", Named(c, a_n), c.byYou ? Util::PlayerName() : c.seller, a_n * a_each));
        if (a_buyer.empty() || c.byYou) Chat::System(a_buyer.empty() ? std::format("You bought {} from {} for {} gold.", Named(c, a_n), c.seller, a_n * a_each) : std::format("{} bought {} from you for {} gold.", a_buyer, Named(c, a_n), a_n * a_each));
        logger::info("Offers: {} buys {} from {} at {} each", who, Named(c, a_n), c.byYou ? "you" : c.seller, a_each);
        std::scoped_lock lock(g_mx);
        auto& card = g_cards[a_id];
        card.left -= a_n;
        if (a_buyer.empty()) card.bought += a_n;
        card.bidder.clear(), card.bidQty = 0;
        Log(card, a_buyer, c.qty > 1 ? std::format("Bought {} at {}.", a_n, a_each) : std::format("Bought it for {}.", a_each));
        if (card.left <= 0) card.state = "sold", card.left = 0;
        return {};
    }

    // An NPC looks at somebody's card: buys, haggles (over a few moments, in the card) or goes on. g_mx held.
    void Look(Card& a_c, const std::string& a_buyer, bool a_must)
    {
        const int purse = Economy::GoldOf(a_buyer);
        const double worth = a_c.worth * Rand(0.8f, 1.2f);
        if (!a_must && Rand(0, 1) > Core::Wants(a_c.price, worth)) return;
        const double top = std::max<double>(worth * 1.1, a_c.named);
        const int most = std::max(1, static_cast<int>(purse >= 0 ? std::min<double>(top, purse) : top));
        const int n = std::clamp(static_cast<int>(Rand(1.0f, a_c.price < 15 ? static_cast<float>(a_c.left) + 0.99f : 1.99f)), 1, a_c.left);
        auto at = Clock::now();
        if (a_c.byYou) {   // on yours: a bid, or your price at once
            auto& t = a_c.talks[Util::Lower(a_buyer)];
            a_c.bidder = a_buyer, a_c.bidQty = n;
            t.bid = a_c.price <= most && Rand(0, 1) < 0.5f ? a_c.price : std::clamp(static_cast<int>(std::lround(std::min(most, a_c.price) * Rand(0.6f, 0.9f))), 1, a_c.price);
            if (t.bid >= a_c.price) {
                a_c.bidder.clear();
                g_events.push_back({ at + Secs(1), a_c.id, a_buyer, {}, n, a_c.price });
                return;
            }
            Log(a_c, a_buyer, (n > 1 ? std::to_string(n) + " of them. " : std::string{}) + Words(One(kSayBid), t.bid));
            return;
        }
        if ((a_must && Core::TakesIt(a_c.price, a_c.named, worth, most, true)) || Core::TakesIt(a_c.price, 0, worth, most, false) || (a_c.price <= most && Rand(0, 1) < 0.55f)) {
            g_events.push_back({ at + Secs(Rand(1, 5)), a_c.id, a_buyer, {}, n, a_c.price });
            return;
        }
        auto& t = a_c.talks[Util::Lower(a_buyer)];
        int bid = std::max(1, static_cast<int>(std::lround(std::min(most, a_c.price) * Rand(0.55f, 0.85f))));
        for (int k = 0; k < 6; ++k) {
            at += Secs(Rand(4, 11));
            g_events.push_back({ at, a_c.id, a_buyer, Words(One(kSayBid), bid) });
            const auto r = Core::Bid(t, a_c.price, a_c.floor, bid, Rng());
            at += Secs(Rand(4, 11));
            g_events.push_back({ at, a_c.id, a_c.seller, Said(r.say, r.price) });
            if (r.say == Say::Agree) {
                g_events.push_back({ at + Secs(1), a_c.id, a_buyer, {}, n, r.price });
                return;
            }
            if (r.price <= most && (r.say == Say::LastWord || r.say == Say::NoMore || Rand(0, 1) < 0.4f)) {
                g_events.push_back({ at + Secs(Rand(3, 8)), a_c.id, a_buyer, {}, n, r.price });
                return;
            }
            if (r.say == Say::LastWord || r.say == Say::NoMore || r.say == Say::Insulted) {
                g_events.push_back({ at + Secs(Rand(3, 8)), a_c.id, a_buyer, r.price > most ? One(kSayDear) : One(kSayLeave) });
                return;
            }
            bid = std::clamp(bid + std::max(1, (r.price - bid) / 2), 1, std::max(1, most));
        }
    }
}

namespace Offers
{
    bool On() { return Flag("dcOn"); }

    void Init() { Util::Spawn("Offers: what the game has", [] { Learn(); }); }

    // 2.6.0: a post in Trade in somebody's own words: its card (the first of them), or 0 when it sells and asks for nothing
    // that can be told. Game thread, no lock held.
    std::uint32_t FromText(const std::string& a_who, const std::string& a_text)
    {
        const auto index = g_index.load();
        if (!On() || !Flag("dcPlain") || !index || a_who.empty() || a_text.empty()) return 0;
        auto* chest = WorldChat::ChestOf(a_who);
        Index own;   // their own shelf goes before the rest of the game
        std::map<std::uint32_t, std::pair<int, std::string>> shelf;
        if (chest) {
            for (auto& [obj, data] : chest->GetInventory()) {
                if (!obj || data.first <= 0 || obj->GetFormID() == 0xF || obj->GetGoldValue() <= 0 || (data.second && data.second->IsQuestObject())) continue;
                const char* n = data.second && data.second->GetDisplayName() ? data.second->GetDisplayName() : obj->GetName();
                const auto name = Util::GameText(n ? n : "");
                if (name.empty() || !Requests::Sellable(name)) continue;
                auto g = AdText::GoodOf(name, obj->GetFormID(), obj->GetGoldValue(), obj->Is(RE::FormType::Book));
                g.have = data.first;
                shelf[g.form] = { data.first, name };
                own.Add(name, std::move(g));
            }
        }
        const auto ad = AdText::Read(a_text, { &own.names, &index->names });
        if (!ad.mode) return 0;
        if (!ad.service.empty()) return ServiceCard(a_who, ad, WorldChat::TraderOf(a_who));
        if (ad.mode != 1) chest = nullptr, own = {}, shelf.clear();   // what they ask for need not be what they have
        std::vector<Card> cards;
        std::set<std::uint32_t> had;
        for (const auto& t : ad.things) {
            // 2.7.1: the very thing they name, theirs or the game's; only then something of theirs that the words fit
            const auto* g = t.form ? own.Of(t.form) : nullptr;
            if (!g && t.form) g = index->Of(t.form);
            if (!g) {
                const auto theirs = own.Find(t, *index), any = theirs.score >= AdText::kVery ? AdText::Found{} : index->Find(t, *index);
                g = theirs.good && any.score < AdText::kVery ? theirs.good : any.good;
            }
            auto* obj = g ? RE::TESForm::LookupByID<RE::TESBoundObject>(g->form) : nullptr;
            if (!obj || !had.insert(g->form).second) continue;
            const auto on = shelf.find(g->form);
            const auto name = on != shelf.end() ? on->second.second : Util::GameText(obj->GetName());
            if (ad.mode == 1) {
                cards.push_back(ThingCard(a_who, obj, name, g->have, t.qty, t.price));
                continue;
            }
            auto c = Blank(a_who);
            c.want = true, c.form = g->form, c.item = name, c.kind = KindOf(obj), c.worth = std::max(1, obj->GetGoldValue());
            c.price = t.price > 0 ? t.price : std::max(1, static_cast<int>(std::lround(c.worth * Rand(1.0f, 1.25f))));
            if (c.price > c.worth * 4 + 20) continue;   // a slip of the pen, not a price
            c.qty = t.qty > 0 ? std::min(t.qty, 50) : c.price < 20 ? static_cast<int>(Rand(3, 10.9f)) : c.price < 120 ? static_cast<int>(Rand(1, 4.9f)) : 1;
            if (const int purse = Economy::GoldOf(a_who); purse >= 0) c.qty = std::min(c.qty, purse / c.price);   // no more than they can pay
            if (c.qty <= 0) continue;
            c.left = c.qty, c.floor = c.price;
            cards.push_back(std::move(c));
        }
        if (cards.empty() && ad.mode == 1 && AdText::Vague(ad)) cards = Shelf(a_who, chest, 4, {});   // "decent stuff, DM for a list": some of what is on it
        if (cards.empty()) {
            logger::debug("Offers: nothing the game has in {}'s post: {}", a_who, a_text.substr(0, 120));
            return 0;
        }
        if (ad.total > 0) {
            std::vector<std::pair<int, int>> each;
            for (const auto& c : cards) each.push_back({ c.worth, c.qty });
            const auto shares = AdText::Shares(ad.total, each);
            for (std::size_t i = 0; i < cards.size(); ++i) cards[i].price = shares[i], cards[i].floor = Core::Floor(shares[i], a_who, static_cast<double>(shares[i]) / cards[i].worth, false);
        }
        std::vector<std::uint32_t> ids;
        for (auto& c : cards) ids.push_back(Keep(std::move(c)));
        Together(ids);
        logger::info("Offers: {}'s post {} {} thing(s) with a card", a_who, ad.mode == 1 ? "sells" : "asks for", ids.size());
        return ids.front();
    }

    std::uint32_t FromAd(const std::string& a_who, const json& a_ad, const std::string& a_to, bool a_whisper) { return On() ? Make(a_who, a_ad, a_to, a_whisper) : 0; }

    // An ad or an answer that needs no model: its card and a few words, posted. false: nothing to sell.
    bool Post(const std::string& a_who, const json& a_ad, const std::string& a_to, bool a_whisper, std::uint32_t a_re)
    {
        const auto id = FromAd(a_who, a_ad, a_to, a_whisper);
        if (!id) return false;
        std::string text, what;
        {
            std::scoped_lock lock(g_mx);
            const auto& c = g_cards[id];
            what = std::format("{}, {} gold{}", Named(c, c.qty), c.price, c.qty > 1 ? " each" : "");
        }
        const auto firm = Util::JStr(a_ad, "firm");
        if (a_to.empty() && Rand(0, 1) < 0.45f) {   // 2.6.0: more than one thing: a line, and a button for each under it
            std::vector<std::uint32_t> ids{ id };
            std::string first;
            {
                std::scoped_lock lock(g_mx);
                first = g_cards[id].item;
            }
            for (auto& c : Shelf(a_who, WorldChat::ChestOf(a_who), static_cast<std::size_t>(Rand(1, 4.99f)), first)) ids.push_back(Keep(std::move(c)));
            Together(ids);
            if (ids.size() > 1) text = std::string(One(kLists)) + " " + (firm.empty() ? One(kTails) : ("From " + firm + "."));
        }
        if (!text.empty()) {
        } else if (a_to.empty()) text = "WTS " + what + ". " + (firm.empty() ? One(kTails) : ("From " + firm + "."));
        else text = (a_whisper ? std::string{} : "@" + a_to + " ") + One(kFor) + " " + what + ".";
        WorldChat::PostOffer(a_who, text, id, a_whisper ? a_to : std::string{}, a_whisper ? 0 : a_re);
        logger::info("Offers: {} offers {}{}", a_who, what, a_to.empty() ? "" : " to " + a_to);
        return true;
    }

    // ---- you -----------------------------------------------------------------------------------------------------------
    // From a page: {id, act: take | haggle | refuse | withdraw, n, price}. Game thread.
    void Act(const json& a_j)
    {
        const auto id = a_j.value("id", 0u);
        const auto act = Util::JStr(a_j, "act");
        const int n = std::max(1, a_j.value("n", 1)), price = std::max(1, a_j.value("price", 1));
        std::string buyer, why;
        int each = 0, count = n;
        bool trade = false;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_cards.find(id);
            if (it == g_cards.end()) return;
            auto& c = it->second;
            if (c.state != "open") return;
            if (c.byYou) {
                const auto t = c.talks.find(Util::Lower(c.bidder));
                const bool bid = !c.bidder.empty() && t != c.talks.end();
                if (act == "withdraw") {
                    c.state = "over", c.bidder.clear();
                    Log(c, {}, "Taken back.");
                } else if (act == "take" && bid) {
                    buyer = c.bidder, each = t->second.bid, count = c.bidQty, trade = true;
                } else if (act == "refuse" && bid) {
                    Log(c, {}, "No.");
                    c.bidder.clear(), c.next = Clock::now() + Secs(Rand(20, 60));
                } else if (act == "haggle" && bid) {
                    Log(c, {}, std::format("{} each.", price));
                    const int most = std::max(t->second.bid, static_cast<int>(c.worth * (0.85 + 0.35 * static_cast<double>(std::hash<std::string>{}(c.bidder + std::to_string(c.id)) % 100) / 100.0)));
                    const auto r = Core::Ask(t->second, most, price, Rng());
                    if (r.say == Say::Agree) buyer = c.bidder, each = r.price, count = c.bidQty, trade = true;
                    else if (r.say == Say::NoMore) Log(c, c.bidder, One(kSayDear)), c.bidder.clear();
                    else Log(c, c.bidder, r.say == Say::LastWord ? Words(One(kSayLast), r.price) : Words(One(kSayBid), r.price));
                }
            } else {
                auto& t = c.talks[""];
                if (act == "refuse") {
                    Log(c, {}, c.want ? "Not from me." : "No, thank you.");
                    if (c.toYou) c.state = "refused";
                    else c.passed = true;
                } else if (act == "take") {
                    each = t.stands > 0 ? t.stands : c.price, trade = true, c.passed = false;
                } else if (act == "haggle" && c.service.empty() && !c.want) {
                    c.passed = false;
                    Log(c, {}, Words(One(kSayBid), price));
                    const auto r = Core::Bid(t, c.price, c.floor, price, Rng());
                    Log(c, c.seller, Said(r.say, r.price));
                    if (r.say == Say::Agree) each = r.price, t.stands = r.price, trade = true;
                }
            }
        }
        if (trade) why = Trade(id, buyer, count, each);
        if (!why.empty()) {
            Chat::System(why);
            std::scoped_lock lock(g_mx);
            g_dirty.insert(id);
        }
        Flush();
    }
    // /deal: the last one offered to you, as it stands.
    void TakeLast()
    {
        std::uint32_t id = 0;
        int n = 1;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [k, c] : g_cards) {
                if (ForYou(c) && !c.want && c.service.empty()) id = k, n = c.byYou ? c.bidQty : c.left;
            }
        }
        if (!id) return Chat::System("Nobody has offered you anything lately.");
        Act({ { "id", id }, { "act", "take" }, { "n", n } });
    }
    // What you could offer: plain things of yours, the dearest first. Not worn, no quest items, nothing you have improved or
    // enchanted (its card could not carry that). Game thread.
    void Cheaper(const std::string& a_who)   // 2.4.0 (Haggles Against Themselves): a septim less on what they have for sale
    {
        const auto who = Util::Lower(a_who), me = Util::Lower(Util::PlayerName());
        std::scoped_lock lock(g_mx);
        for (auto& [id, c] : g_cards) {
            if (c.want || !c.service.empty() || c.state != "open" || c.left <= 0 || c.price <= 1 || Util::Lower(c.seller) != who || (c.byYou && who != me)) continue;
            --c.price, c.floor = std::min(c.floor, c.price);
            g_dirty.insert(id);
        }
    }
    json Yours()
    {
        json out = json::array();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !On() || !Flag("dcSell")) return out;
        struct Thing
        {
            int value;
            json j;
        };
        std::vector<Thing> all;
        for (auto& [obj, data] : player->GetInventory()) {
            const auto& [count, entry] = data;
            if (!obj || count <= 0 || obj->GetFormID() == 0xF || !obj->GetName() || !*obj->GetName() || obj->Is(RE::FormType::KeyMaster)) continue;
            if (entry && (entry->IsQuestObject() || entry->IsWorn() || (entry->extraLists && !entry->extraLists->empty()))) continue;
            const int value = obj->GetGoldValue();
            if (value <= 0) continue;
            all.push_back({ value, { { "form", obj->GetFormID() }, { "item", Util::GameText(obj->GetName()) }, { "have", count }, { "worth", value }, { "kind", KindOf(obj) }, { "pic", Pictures::ItemPicture(obj->GetFormID()) } } });
        }
        std::sort(all.begin(), all.end(), [](const Thing& a, const Thing& b) { return a.value > b.value; });
        for (auto& t : all) {
            if (out.size() >= 200) break;
            out.push_back(std::move(t.j));
        }
        return out;
    }
    // {form, n, price, to, whisper}. Game thread.
    void Offer(const json& a_j)
    {
        if (!On() || !Flag("dcSell")) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(a_j.value("form", 0u));
        if (!player || !form || form->GetFormID() == 0xF) return;
        int have = 0;
        for (auto& [obj, data] : player->GetInventory([&](RE::TESBoundObject& a_o) { return a_o.GetFormID() == form->GetFormID(); })) {
            if (!data.second || !data.second->IsQuestObject()) have = data.first;
        }
        if (have <= 0) return Chat::System("You no longer have that.");
        Card c;
        c.byYou = true;
        c.to = Util::Trim(Util::JStr(a_j, "to"));
        c.whisper = !c.to.empty() && Util::JBool(a_j, "whisper");
        c.form = form->GetFormID(), c.item = Util::GameText(form->GetName()), c.kind = KindOf(form);
        c.qty = c.left = std::clamp(a_j.value("n", 1), 1, have);
        c.price = c.floor = std::clamp(a_j.value("price", 1), 1, 1000000);
        c.worth = std::max(1, form->GetGoldValue());
        c.ms = WallMs();
        const auto now = Clock::now();
        c.until = now + 60min, c.next = now + (c.to.empty() ? Secs(Rand(15, 45)) : Secs(Rand(4, 10)));
        const auto what = std::format("{}, {} gold{}", Named(c, c.qty), c.price, c.qty > 1 ? " each" : "");
        const auto to = c.to;
        const bool whisper = c.whisper;
        std::uint32_t id = 0;
        {
            std::scoped_lock lock(g_mx);
            id = c.id = g_nextId++;
            g_dirty.insert(id);
            g_cards[id] = std::move(c);
        }
        Shutter(id, form->GetFormID());
        WorldChat::PostOffer({}, to.empty() ? "WTS " + what + "." : (whisper ? std::string{} : "@" + to + " ") + what + "?", id, whisper ? to : std::string{}, 0);
    }

    // What a prompt reads after a post with a card: "[offer: Iron Ore, 4 gold each, 2 of 6 left]". Any thread.
    std::string Told(std::uint32_t a_id)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_cards.find(a_id);
        if (it == g_cards.end()) return {};
        const auto& c = it->second;
        if (!c.service.empty()) return std::format(" [offer: {}{}]", c.item, c.price > 0 ? std::format(", {} gold", c.price) : std::string{});
        if (c.want) return std::format(" [asks for: {}, pays {} gold{}, {}]", c.item, c.price, c.qty > 1 ? " each" : "", c.state != "open" ? std::string("has it now") : std::format("{} still wanted", c.left));
        if (c.with.size() > 1) {
            std::string all;
            for (const auto id : c.with) {
                if (const auto o = g_cards.find(id); o != g_cards.end()) all += (all.empty() ? "" : "; ") + std::format("{}, {} gold{}", o->second.item, o->second.price, o->second.state == "sold" ? " (sold out)" : "");
            }
            return " [offers: " + all + "]";
        }
        return std::format(" [offer: {}, {} gold{}, {}]", c.item, c.price, c.qty > 1 ? " each" : "", c.state == "sold" ? std::string("sold out") : c.state != "open" ? std::string("over") : std::format("{} of {} left", c.left, c.qty));
    }

    void Flush()   // the changed cards to the pages
    {
        std::vector<json> out;
        {
            std::scoped_lock lock(g_mx);
            for (const auto id : g_dirty) {
                if (const auto it = g_cards.find(id); it != g_cards.end()) out.push_back(CardJson(it->second));
            }
            g_dirty.clear();
        }
        Send(out);
    }
    void PushAll()
    {
        std::vector<json> out;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [id, c] : g_cards) out.push_back(CardJson(c));
        }
        Send(out);
    }

    void Tick()   // game thread
    {
        const auto now = Clock::now();
        if (now < g_nextTick) return;
        g_nextTick = now + 1s;
        if (!On()) return;
        std::vector<Event> due;
        std::vector<std::uint32_t> looks;
        {
            std::scoped_lock lock(g_mx);
            std::stable_sort(g_events.begin(), g_events.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
            for (auto it = g_events.begin(); it != g_events.end() && it->at <= now; it = g_events.erase(it)) due.push_back(*it);
            for (auto& [id, c] : g_cards) {
                if (c.state != "open") continue;
                if (now >= c.until) {
                    c.state = "over", c.bidder.clear();
                    g_dirty.insert(id);
                    continue;
                }
                if (c.toYou || !c.service.empty() || now < c.next || !c.bidder.empty()) continue;
                if (std::any_of(g_events.begin(), g_events.end(), [&](const Event& e) { return e.card == id; })) continue;   // somebody is at it
                c.next = now + Secs(Rand(35, 110));
                looks.push_back(id);
            }
        }
        for (const auto& e : due) {
            if (e.buy) {
                Trade(e.card, e.who, e.buy, e.price);
                continue;
            }
            std::scoped_lock lock(g_mx);
            if (const auto it = g_cards.find(e.card); it != g_cards.end() && it->second.state == "open") Log(it->second, e.who, e.text);
        }
        if (!looks.empty()) {
            const auto shoppers = WorldChat::Shoppers();
            for (const auto id : looks) {
                std::scoped_lock lock(g_mx);
                const auto it = g_cards.find(id);
                if (it == g_cards.end()) continue;
                auto& c = it->second;
                if (!c.to.empty()) {   // for one person: theirs to take, once
                    if (const auto key = Util::Lower(c.to); !c.talks.contains(key)) Look(c, c.to, !c.byYou), c.talks.try_emplace(key);
                    else {
                        if (c.log.empty() || Util::Lower(c.log.back().who) != key) Log(c, c.to, One(kSayLeave));   // 2.7.2: no second no after the first
                        c.state = c.byYou ? "refused" : "over";
                        g_dirty.insert(id);
                    }
                    continue;
                }
                if (shoppers.empty()) break;
                const auto& who = shoppers[static_cast<std::size_t>(Rand(0, static_cast<float>(shoppers.size()) - 0.01f))];
                if (c.want) {   // somebody has it and brings it round: not often, so there is something left for you
                    if (Util::Lower(who) != Util::Lower(c.seller) && Rand(0, 1) < 0.09f) g_events.push_back({ now + Secs(Rand(1, 6)), id, who, {}, std::clamp(static_cast<int>(Rand(1, static_cast<float>(c.left) + 0.99f)), 1, c.left), c.price });
                    continue;
                }
                if (Util::Lower(who) != Util::Lower(c.seller) && !c.talks.contains(Util::Lower(who))) Look(c, who, false);
            }
        }
        Flush();
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json cards = json::array();
        for (const auto& [id, c] : g_cards) {
            json log = json::array();
            for (const auto& s : c.log) log.push_back({ s.who, s.text });
            const auto you = c.talks.find("");
            cards.push_back({ { "id", id }, { "seller", c.seller }, { "to", c.to }, { "f", (c.byYou ? 1 : 0) | (c.toYou ? 2 : 0) | (c.whisper ? 4 : 0) | (c.chest ? 8 : 0) | (c.passed ? 16 : 0) | (c.want ? 32 : 0) }, { "sv", c.service }, { "with", c.with }, { "form", c.form }, { "item", c.item },
                { "kind", c.kind }, { "n", { c.qty, c.left, c.price, c.floor, c.worth, c.bought } }, { "state", c.state }, { "log", log }, { "ms", c.ms },
                { "you", you == c.talks.end() ? json::array() : json{ you->second.stands, you->second.bid, you->second.patience, you->second.closed ? 1 : 0 } } });
        }
        return { { "next", g_nextId }, { "cards", cards } };
    }
    void Load(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_nextId = std::max(1u, a_j.value("next", 1u));
        const auto now = Clock::now();
        for (const auto& j : a_j.value("cards", json::array())) {
            if (!j.is_object() || !j.contains("n") || !j["n"].is_array() || j["n"].size() < 6) continue;
            Card c;
            c.id = j.value("id", 0u), c.seller = j.value("seller", ""), c.to = j.value("to", "");
            const int f = j.value("f", 0);
            c.byYou = f & 1, c.toYou = f & 2, c.whisper = f & 4, c.chest = f & 8, c.passed = f & 16, c.want = f & 32, c.service = j.value("sv", "");
            for (const auto& w : j.value("with", json::array())) {
                if (w.is_number_unsigned()) c.with.push_back(w.get<std::uint32_t>());
            }
            RE::FormID form = j.value("form", 0u), resolved = 0;
            c.form = form && a_intfc->ResolveFormID(form, resolved) ? resolved : 0;
            c.item = j.value("item", ""), c.kind = j.value("kind", "thing");
            const auto& n = j["n"];
            c.qty = n[0].get<int>(), c.left = n[1].get<int>(), c.price = n[2].get<int>(), c.floor = n[3].get<int>(), c.worth = n[4].get<int>(), c.bought = n[5].get<int>();
            c.state = j.value("state", "over"), c.ms = j.value("ms", std::int64_t{ 0 });
            if (c.state == "open" && !c.form && (c.toYou || c.want)) c.state = "over";
            for (const auto& s : j.value("log", json::array())) {
                if (s.is_array() && s.size() == 2) c.log.push_back({ s[0].get<std::string>(), s[1].get<std::string>() });
            }
            if (const auto y = j.value("you", json::array()); y.size() == 4) c.talks[""] = { y[0].get<int>(), y[1].get<int>(), y[2].get<int>(), y[3].get<int>() != 0 };
            c.until = now + 30min, c.next = now + Secs(Rand(40, 120));
            if (c.id) g_cards[c.id] = std::move(c);
        }
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_cards.clear(), g_events.clear(), g_dirty.clear();
        g_nextId = 1;
    }
}
