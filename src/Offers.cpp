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
        std::string storeSlug, storeName, storeTown, sellerRole;   // 2.9.7: Storefront tab link metadata
        bool isBusiness = false;
        int storeEta = 0;
        int qty = 1, left = 1, price = 1, floor = 1, worth = 1;   // each
        std::string state = "open";  // open, sold, refused, over
        bool passed = false;         // you said no to one that is open to all
        int bought = 0;              // by you
        std::deque<Step> log;
        std::map<std::string, Core::Talk> talks;   // small letters, "" you
        int named = 0;               // 2.7.2: what the one it is for had said they would pay, each
        std::string bidder;          // on yours: who bids now
        int bidQty = 0;
        std::set<std::string> reported;   // 2.8.5: bidders reported for scam on this listing (blocked from re-bidding)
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
    // 2.8.0: the pieces of a stack of yours that carry something of their own. Game thread.
    struct Marked
    {
        RE::ExtraDataList* list = nullptr;
        Core::Piece piece;
    };
    std::vector<Marked> PiecesOf(const RE::InventoryEntryData* a_entry)
    {
        std::vector<Marked> out;
        if (!a_entry || !a_entry->extraLists) return out;
        auto* player = RE::PlayerCharacter::GetSingleton();
        for (auto* x : *a_entry->extraLists) {
            if (!x) continue;
            Core::Piece p;
            p.count = std::max(1, x->GetCount());
            p.worn = x->HasType(RE::ExtraDataType::kWorn) || x->HasType(RE::ExtraDataType::kWornLeft);
            const auto* health = x->GetByType<RE::ExtraHealth>();
            p.improved = (health && health->health > 1.001f) || x->HasType(RE::ExtraDataType::kEnchantment) || x->HasType(RE::ExtraDataType::kTextDisplayData) || x->HasType(RE::ExtraDataType::kPoison);
            p.favourite = x->HasType(RE::ExtraDataType::kHotkey);
            const auto* owner = x->GetOwner();
            p.stolen = owner && player && owner != player && owner != player->GetActorBase();
            out.push_back({ x, p });
        }
        return out;
    }
    Core::Spare SpareOf(const RE::InventoryEntryData* a_entry, int a_total)
    {
        std::vector<Core::Piece> pieces;
        for (const auto& m : PiecesOf(a_entry)) pieces.push_back(m.piece);
        return Core::SpareOf(a_total, pieces, Flag("dcFavourites"), Flag("dcStolen"));
    }
    int YouHave(std::uint32_t a_form)   // to spare: nothing worn, nothing you have improved. Game thread.
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !a_form) return 0;
        for (auto& [obj, data] : player->GetInventory([&](RE::TESBoundObject& a_o) { return a_o.GetFormID() == a_form; })) {
            if (data.second && data.second->IsQuestObject()) return 0;
            return SpareOf(data.second.get(), std::max(0, data.first)).all;
        }
        return 0;
    }
    // Yours goes to whoever bought it: the plain ones first, then those that may go, never one held back. Game thread.
    void HandOver(RE::TESBoundObject* a_thing, int a_n, RE::TESObjectREFR* a_chest)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !a_thing || a_n <= 0) return;
        const auto why = a_chest ? RE::ITEM_REMOVE_REASON::kStoreInContainer : RE::ITEM_REMOVE_REASON::kRemove;
        for (auto& [obj, data] : player->GetInventory([&](RE::TESBoundObject& a_o) { return a_o.GetFormID() == a_thing->GetFormID(); })) {
            const auto spare = SpareOf(data.second.get(), std::max(0, data.first));
            if (const int k = std::min(a_n, spare.plain); k > 0) player->RemoveItem(a_thing, k, why, nullptr, a_chest), a_n -= k;
            for (const auto& m : PiecesOf(data.second.get())) {
                if (a_n <= 0) break;
                if (!Core::Free(m.piece, Flag("dcFavourites"), Flag("dcStolen"))) continue;
                const int k = std::min(a_n, m.piece.count);
                player->RemoveItem(a_thing, k, why, m.list, a_chest), a_n -= k;
            }
            break;
        }
    }
    bool IsScamBid(int a_bid, int a_asked)
    {
        return (a_bid <= 1 && a_asked >= 10) || (a_asked >= 20 && a_bid * 10 <= a_asked);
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
        if (a_c.service == "spell_lesson" || a_c.service == "spell_want") {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* spell = a_c.form ? RE::TESForm::LookupByID<RE::SpellItem>(a_c.form) : nullptr;
            out["knows"] = (player && spell) ? player->HasSpell(spell) : false;
        }
        if (!a_c.storeSlug.empty()) {
            out["storeSlug"] = a_c.storeSlug;
            out["storeName"] = a_c.storeName;
            out["storeTown"] = a_c.storeTown;
            out["sellerRole"] = a_c.sellerRole;
            out["isBusiness"] = a_c.isBusiness;
            out["storeEta"] = a_c.storeEta;
        }
        if (a_c.want && a_c.service.empty() && a_c.state == "open") out["have"] = YouHave(a_c.form);
        if (!a_c.byYou && mine != a_c.talks.end() && mine->second.stands > 0) out["yours"] = mine->second.stands, out["last"] = mine->second.closed, out["bid"] = mine->second.bid;
        if (a_c.byYou && !a_c.bidder.empty()) {
            const auto t = a_c.talks.find(Util::Lower(a_c.bidder));
            const int bidAmt = t == a_c.talks.end() ? 0 : t->second.bid;
            out["bidder"] = a_c.bidder, out["bid"] = bidAmt, out["bidQty"] = a_c.bidQty, out["last"] = t != a_c.talks.end() && t->second.closed;
            if (IsScamBid(bidAmt, a_c.price)) out["scamBid"] = true;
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
            while (g_cards.size() > 400) g_cards.erase(g_cards.begin());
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
    void AttachStore(Card& a_c, bool a_always = false)   // 2.9.7: never called under g_mx
    {
        if (!Store::On() || a_c.byYou || a_c.seller.empty()) return;
        const auto info = Store::SellerOf(a_c.seller);
        if (info.storeSlug.empty()) return;
        if (!a_always && !info.isBusiness && !info.hasChest && Economy::TradeOf(a_c.seller).empty()) return;
        a_c.storeSlug = info.storeSlug;
        a_c.storeName = info.isBusiness ? info.businessName : (info.sellerName + "'s Stall");
        a_c.storeTown = info.town;
        a_c.sellerRole = info.sellerRole;
        a_c.isBusiness = info.isBusiness;
        a_c.storeEta = Store::EtaDaysFor(info.town);
    }
    std::uint32_t StoreCard(const std::string& a_who)   // 2.9.7: interactive Storefront tab for general merchandise WTS posts
    {
        auto c = Blank(a_who);
        c.service = "store", c.kind = "store";
        c.qty = c.left = 1, c.price = c.worth = c.floor = 0;
        c.until = Clock::now() + 90min;
        AttachStore(c, true);
        c.item = c.storeName.empty() ? (a_who + "'s Store") : c.storeName;
        logger::info("Offers: {}'s general WTS post linked to Storefront '{}' ({})", a_who, c.item, c.storeSlug);
        return Keep(std::move(c));
    }
    std::string ExtractWtbLabel(const std::string& a_text, const AdText::Ad& a_ad)
    {
        std::string label;
        for (const auto& t : a_ad.things) {
            if (t.words.empty()) continue;
            for (const auto& w : t.words) {
                if (w.empty()) continue;
                if (!label.empty()) label += ' ';
                label += static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
                if (w.size() > 1) label += w.substr(1);
                if (label.size() >= 42) break;
            }
            if (!label.empty()) break;
        }
        if (!label.empty()) return label;
        // Fallback: strip leading WTB / LF / Buying prefix up to punctuation
        std::string s = Util::Trim(a_text);
        const auto low = Util::Lower(s);
        for (const char* pfx : { "wtb:", "wtb ", "buying ", "looking for ", "lf ", "need ", "seeking ", "want to buy " }) {
            if (low.starts_with(pfx)) { s = Util::Trim(s.substr(std::strlen(pfx))); break; }
        }
        const auto cut = s.find_first_of(".,!?;:\n");
        if (cut != std::string::npos && cut >= 3) s = Util::Trim(s.substr(0, cut));
        if (s.size() > 48) s = Util::Utf8Prefix(s, 48);
        return s.empty() ? std::string("Requested Item") : s;
    }
    std::uint32_t WantFallbackCard(const std::string& a_who, const std::string& a_text, const AdText::Ad& a_ad, const Index& a_index)
    {
        int offered = a_ad.total > 0 ? a_ad.total : a_ad.price;
        int qty = 1;
        for (const auto& t : a_ad.things) {
            if (offered <= 0 && t.price > 0) offered = t.price;
            if (t.qty > 0) qty = std::clamp(t.qty, 1, 50);
        }
        // 2.10.0: Never match "WTB Flare name effects / frames / cosmetics" to a physical Skyrim mod item literally named "Flare"!
        const auto lowTxt = Util::Lower(a_text);
        if (lowTxt.find("flare") != std::string::npos &&
            (lowTxt.find("name") != std::string::npos || lowTxt.find("effect") != std::string::npos || lowTxt.find("frame") != std::string::npos ||
             lowTxt.find("adorn") != std::string::npos || lowTxt.find("badge") != std::string::npos || lowTxt.find("tint") != std::string::npos ||
             lowTxt.find("boost") != std::string::npos || lowTxt.find("cosmetic") != std::string::npos || lowTxt.find("shop") != std::string::npos ||
             lowTxt.find("swap") != std::string::npos || lowTxt.find("point") != std::string::npos)) {
            logger::info("Offers: skipped physical item match on {}'s Flare cosmetic post (belongs in Flare Market swaps/resale, not gold)", a_who);
            return 0;
        }
        // First try a relaxed single/multi-token normalized match in the real Skyrim item catalog
        const AdText::Good* best = nullptr;
        int bestScore = 0;
        for (const auto& t : a_ad.things) {
            if (t.words.empty()) continue;
            std::set<std::string> qNorm;
            for (const auto& w : t.words) {
                const auto nw = AdText::NormToken(w);
                if (nw.size() >= 3) qNorm.insert(nw);
            }
            if (qNorm.empty()) continue;
            for (const auto& g : a_index.goods) {
                if (g.written) continue;
                int hits = 0;
                for (const auto& gw : g.words) {
                    if (qNorm.contains(AdText::NormToken(gw))) ++hits;
                }
                if (hits <= 0) continue;
                const int score = hits * 100 - static_cast<int>(g.words.size()) * 12;
                if (score > bestScore) { bestScore = score; best = &g; }
            }
        }
        if (best && bestScore >= 70) {
            if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(best->form)) {
                auto c = Blank(a_who);
                c.want = true, c.form = best->form, c.item = Util::GameText(obj->GetName()), c.kind = KindOf(obj);
                c.worth = std::max(1, obj->GetGoldValue());
                c.price = offered > 0 ? offered : std::max(1, static_cast<int>(std::lround(c.worth * Rand(1.0f, 1.25f))));
                c.qty = c.left = qty;
                c.floor = c.price;
                logger::info("Offers: {}'s WTB fuzzy-matched to '{}' ({}g)", a_who, c.item, c.price);
                return Keep(std::move(c));
            }
        }
        // Guaranteed interactive WTB tab even for open/unmatched item requests
        auto c = Blank(a_who);
        c.want = true, c.service = "wtb_any", c.kind = "thing";
        c.item = ExtractWtbLabel(a_text, a_ad);
        c.price = c.worth = c.floor = std::max(0, offered);
        c.qty = c.left = qty;
        c.until = Clock::now() + 60min;
        AttachStore(c, false);
        logger::info("Offers: {}'s WTB post given guaranteed interactive card '{}' ({}g)", a_who, c.item, c.price);
        return Keep(std::move(c));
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
        } else if (a_ad.service == "training") {
            c.item = a_t.skill.empty() ? "Training" : a_t.skill + " training";
            c.next = Clock::now() + Secs(Rand(25, 75));   // 2.8.3: allow shopper NPCs to train on this card too
        }
        else if (a_ad.service == "ride") c.item = "A ride";
        else c.item = "A sword for hire";
        c.until = Clock::now() + 90min;
        AttachStore(c, false);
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
    // 2.8.3: map WorldChat's kSkillNames index (0..17) or trainer class to Skyrim's RE::ActorValue.
    RE::ActorValue SkillAVOf(const WorldChat::Trader& a_t, RE::Actor* a_trainer)
    {
        if (a_t.skillIdx >= 0 && a_t.skillIdx < 18) {
            return static_cast<RE::ActorValue>(static_cast<int>(RE::ActorValue::kOneHanded) + a_t.skillIdx);
        }
        if (a_trainer) {
            if (const auto* npc = a_trainer->GetActorBase(); npc && npc->npcClass && npc->npcClass->data.maximumTrainingLevel > 0) {
                const int idx = static_cast<int>(npc->npcClass->data.teaches.get());
                if (idx >= 0 && idx < 18) return static_cast<RE::ActorValue>(static_cast<int>(RE::ActorValue::kOneHanded) + idx);
            }
        }
        return RE::ActorValue::kNone;
    }
    int TrainingLevelCost(int a_curLevel)
    {
        const int lv = std::max(1, a_curLevel);
        return (lv < 51 ? 10 : lv < 76 ? 30 : 50) * lv;
    }
    std::string GoldText(int a_n)
    {
        const std::string s = std::to_string(std::max(0, a_n));
        std::string out;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (i && (s.size() - i) % 3 == 0) out += ',';
            out += s[i];
        }
        return out;
    }
    // Rent and Train: the game's own doing, as when you ask them in person. "" begun, else why not. Game thread.
    std::string Serve(const Card& a_c)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        // 2.8.8: Spell Teaching & Spell Learning services in [Trade] (work remotely through Oculory trade cards!)
        if (a_c.service == "spell_lesson") {
            auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
            auto* spell = a_c.form ? RE::TESForm::LookupByID<RE::SpellItem>(a_c.form) : nullptr;
            if (!player || !coin || !spell) return "That spell lesson is no longer available.";
            if (player->IsInCombat()) return "Not in the middle of a fight.";
            const std::string spName = Util::GameText(spell->GetName());
            if (player->HasSpell(spell)) return "You already know " + spName + ".";
            if (player->GetGoldAmount() < a_c.price) return std::format("You have {} gold; the lesson costs {}.", GoldText(player->GetGoldAmount()), GoldText(a_c.price));
            player->RemoveItem(coin, a_c.price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            player->AddSpell(spell);
            Economy::Pay({}, a_c.seller, a_c.price);
            Ledger::Count(a_c.seller, "deals");
            Ledger::Count("", "deals");
            Ledger::Count(a_c.seller, "spells_taught");
            Ledger::Count("", "trained");
            const std::string customer = Util::PlayerName();
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_cards.find(a_c.id); it != g_cards.end()) {
                    Log(it->second, customer, std::format("Learned {} for {} gold.", spName, GoldText(a_c.price)));
                }
            }
            Activity::Note(a_c.seller, std::format("taught {} the spell {} for {} gold", customer, spName, a_c.price));
            Chat::System(std::format("You learned {} from {} for {} gold.", spName, a_c.seller, GoldText(a_c.price)));
            logger::info("Offers: {} learned spell '{}' from {} for {} gold", customer, spName, a_c.seller, a_c.price);
            return {};
        }
        if (a_c.service == "spell_want") {
            auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
            auto* spell = a_c.form ? RE::TESForm::LookupByID<RE::SpellItem>(a_c.form) : nullptr;
            if (!player || !coin || !spell) return "That spell request is no longer available.";
            const std::string spName = Util::GameText(spell->GetName());
            if (!player->HasSpell(spell)) return "You don't know " + spName + " yet.";
            if (const auto npcRef = WorldChat::ActorRefOf(a_c.seller)) {
                if (auto* pupil = RE::TESForm::LookupByID<RE::Actor>(npcRef); pupil && !pupil->IsDead()) pupil->AddSpell(spell);
            }
            player->AddObjectToContainer(coin, nullptr, a_c.price, nullptr);
            Economy::Pay(a_c.seller, {}, a_c.price);
            Ledger::Count(a_c.seller, "spells", 1);
            Ledger::Count("", "spells_taught");
            Ledger::Count(a_c.seller, "trained");
            Ledger::Count("", "deals");
            Ledger::Count(a_c.seller, "deals");
            const std::string teacher = Util::PlayerName();
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_cards.find(a_c.id); it != g_cards.end()) {
                    it->second.left = 0, it->second.state = "sold", it->second.bought = 1;
                    Log(it->second, teacher, std::format("Taught {} for {} gold.", spName, GoldText(a_c.price)));
                }
            }
            Activity::Note(a_c.seller, std::format("learned {} from {} for {} gold", spName, teacher, a_c.price));
            Chat::System(std::format("You taught {} to {} for {} gold.", spName, a_c.seller, GoldText(a_c.price)));
            logger::info("Offers: {} taught spell '{}' to {} for {} gold", teacher, spName, a_c.seller, a_c.price);
            return {};
        }
        const auto t = WorldChat::TraderOf(a_c.seller);
        auto* actor = t.ref ? RE::TESForm::LookupByID<RE::Actor>(t.ref) : nullptr;
        if (!player || !vm || !actor || actor->IsDead()) return a_c.seller + " can't do that from here. Whisper to them, or go and see them.";
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        if (a_c.service == "training") {
            if (t.skill.empty()) return a_c.seller + " trains nobody. Whisper to them.";
            if (player->IsInCombat()) return "Not in the middle of a fight.";
            const int beforeGold = player->GetGoldAmount();
            const auto skillAv = SkillAVOf(t, actor);
            const auto* avOwner = player->AsActorValueOwner();
            const float beforeSkill = (avOwner && skillAv != RE::ActorValue::kNone) ? avOwner->GetBaseActorValue(skillAv) : -1.0f;
            UIState::Close();
            Browser::Close();
            if (!vm->DispatchStaticCall("Game", "ShowTrainingMenu", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none)) return "The training menu could not be opened.";
            logger::info("Offers: training with {} ({})", a_c.seller, t.skill);
            // 2.8.3: watch TrainingMenu close, then announce who trained, how many levels, and for how much inside the same card.
            Util::Spawn("Offers: training watched", [id = a_c.id, seller = a_c.seller, skill = t.skill, skillAv, beforeGold, beforeSkill] {
                bool sawOpen = false;
                const auto deadline = Clock::now() + std::chrono::minutes(10);
                for (int i = 0; i < 60 && !sawOpen; ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    auto* ui = RE::UI::GetSingleton();
                    if (ui && ui->IsMenuOpen(RE::TrainingMenu::MENU_NAME)) sawOpen = true;
                }
                if (!sawOpen) return;
                while (Clock::now() < deadline) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(150));
                    auto* ui = RE::UI::GetSingleton();
                    if (!ui || !ui->IsMenuOpen(RE::TrainingMenu::MENU_NAME)) break;
                }
                Util::RunOnGameThread([id, seller, skill, skillAv, beforeGold, beforeSkill] {
                    auto* pc = RE::PlayerCharacter::GetSingleton();
                    if (!pc) return;
                    const int paid = std::max(0, beforeGold - pc->GetGoldAmount());
                    int levels = 0;
                    if (beforeSkill >= 0.0f && skillAv != RE::ActorValue::kNone) {
                        if (const auto* av = pc->AsActorValueOwner()) {
                            levels = std::max(0, static_cast<int>(std::lround(av->GetBaseActorValue(skillAv) - beforeSkill)));
                        }
                    }
                    if (levels <= 0 && paid <= 0) return;
                    const std::string customer = Util::PlayerName();
                    const std::string msg = levels > 0
                        ? std::format("Trained {} {} {} for {} gold.", levels, skill, levels == 1 ? "level" : "levels", GoldText(paid))
                        : std::format("Trained {} for {} gold.", skill, GoldText(paid));
                    {
                        std::scoped_lock lock(g_mx);
                        if (const auto it = g_cards.find(id); it != g_cards.end()) Log(it->second, customer, msg);
                    }
                    if (paid > 0) Economy::Pay({}, seller, paid);
                    Ledger::Count(seller, "deals");
                    Activity::Note(seller, std::format("trained {} in {} (+{} {}) for {} gold", customer, skill, levels, levels == 1 ? "level" : "levels", paid));
                    Chat::System(std::format("{} trained {} {} {} with {} for {} gold.", customer, levels > 0 ? std::to_string(levels) : "some", skill, levels == 1 ? "level" : "levels", seller, GoldText(paid)));
                    logger::info("Offers: {} trained {} {} level(s) with {} for {} gold", customer, levels, skill, seller, paid);
                    Offers::Flush();
                });
            });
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
        AttachStore(c, false);
        return Keep(std::move(c));
    }

    constexpr std::size_t kMostInPost = 12;   // 2.8.0: things of yours in one post
    Card YourCard(RE::TESBoundObject* a_form, int a_n, int a_price, const std::string& a_to, bool a_whisper)
    {
        Card c;
        c.byYou = true, c.to = a_to, c.whisper = a_whisper;
        c.form = a_form->GetFormID(), c.item = Util::GameText(a_form->GetName()), c.kind = KindOf(a_form);
        c.qty = c.left = a_n;
        c.price = c.floor = a_price;
        c.worth = std::max(1, a_form->GetGoldValue());
        c.ms = WallMs();
        const auto now = Clock::now();
        c.until = now + 60min, c.next = now + (a_to.empty() ? Secs(Rand(15, 45)) : Secs(Rand(4, 10)));
        return c;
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
            HandOver(thing, a_n, chest);
            player->AddObjectToContainer(coin, nullptr, a_n * a_each, nullptr);
            Economy::Traded(a_c.form, a_n);
        }
        Economy::Pay(a_c.seller, a_seller, a_n * a_each);
        Store::RecordDirectSale(a_seller, a_c.seller, a_c.form, a_c.item, a_n, a_each, false, a_seller.empty());
        Ledger::Count(a_seller, "sold", a_n), Ledger::Count(a_seller, "answers");
        if (Ledger::Once(a_seller, std::format("card:{}", a_c.id))) Ledger::Count(a_c.seller, "deals"), Ledger::Count(a_seller, "deals");
        const auto who = a_seller.empty() ? Util::PlayerName() : a_seller;
        Activity::Note(a_c.seller, std::format("bought {} from {} for {} gold", Named(a_c, a_n), who, a_n * a_each));
        if (!a_seller.empty()) Activity::Note(a_seller, std::format("sold {} to {} for {} gold", Named(a_c, a_n), a_c.seller, a_n * a_each));
        else Chat::System(std::format("You sold {} to {} for {} gold.", Named(a_c, a_n), a_c.seller, a_n * a_each));
        logger::info("Offers: {} sells {} to {} at {} each", who, Named(a_c, a_n), a_c.seller, a_each);
        bool doneByYou = false;
        {
            std::scoped_lock lock(g_mx);
            auto& card = g_cards[a_c.id];
            card.left -= a_n;
            if (a_seller.empty()) card.bought += a_n;
            Log(card, a_seller, a_c.qty > 1 ? std::format("Sold {} at {}.", a_n, a_each) : std::format("Sold it for {}.", a_each));
            if (card.left <= 0) {
                card.state = "sold", card.left = 0;
                doneByYou = a_seller.empty();
            }
        }
        if (doneByYou) WorldChat::NotifyLfmDeal(a_c.id);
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
            const int have = YouHave(c.form);
            if (!thing || have < a_n) {
                std::scoped_lock lock(g_mx);
                auto& card = g_cards[a_id];
                card.state = "over", card.bidder.clear();
                Log(card, {}, "I no longer have it.");
                return "You no longer have " + Named(c, a_n) + ".";
            }
            auto* chest = WorldChat::ChestOf(a_buyer);   // a merchant puts it on the shelf
            HandOver(thing, a_n, chest);
            player->AddObjectToContainer(coin, nullptr, a_n * a_each, nullptr);
            Economy::Traded(c.form, a_n);
        }
        Economy::Pay(a_buyer, c.seller, a_n * a_each);
        Store::RecordDirectSale(c.seller, a_buyer, c.form, c.item, a_n, a_each, a_buyer.empty(), c.byYou);
        Ledger::Count(c.seller, "sold", a_n);
        if (a_each > 0 && a_each < c.price) Ledger::Count(a_buyer, "haggles_won");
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
        if (a_c.reported.contains(Util::Lower(a_buyer))) return;
        const int purse = Economy::GoldOf(a_buyer);
        const double worth = a_c.worth * Rand(0.8f, 1.2f);
        if (!a_must && Rand(0, 1) > Core::Wants(a_c.price, worth)) return;
        // 2.8.5: Broke NPCs usually skip listings they cannot afford, leaving a rare 12% chance of a cheeky 1g/lowball scammer
        if (a_c.byYou && purse >= 0 && purse * 3 < a_c.price && !a_must && Rand(0, 1) > 0.12f) return;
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
        {
            const auto lowTxt = Util::Lower(a_text);
            if (lowTxt.find("flare") != std::string::npos &&
                (lowTxt.find("name") != std::string::npos || lowTxt.find("effect") != std::string::npos || lowTxt.find("frame") != std::string::npos ||
                 lowTxt.find("adorn") != std::string::npos || lowTxt.find("badge") != std::string::npos || lowTxt.find("tint") != std::string::npos ||
                 lowTxt.find("boost") != std::string::npos || lowTxt.find("cosmetic") != std::string::npos || lowTxt.find("shop") != std::string::npos ||
                 lowTxt.find("swap") != std::string::npos || lowTxt.find("point") != std::string::npos)) {
                logger::info("Offers: skipped physical item card on {}'s Flare cosmetic post (Flare Market only, no gold)", a_who);
                return 0;
            }
        }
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
        if (cards.empty() && ad.mode == 1) {
            if (Store::On()) return StoreCard(a_who);
            if (AdText::Vague(ad)) cards = Shelf(a_who, chest, 4, {});
        }
        if (cards.empty() && ad.mode == 2) {
            return WantFallbackCard(a_who, a_text, ad, *index);
        }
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
        for (auto& c : cards) {
            if (ad.mode == 1) AttachStore(c, false);
            ids.push_back(Keep(std::move(c)));
        }
        Together(ids);
        logger::info("Offers: {}'s post {} {} thing(s) with a card", a_who, ad.mode == 1 ? "sells" : "asks for", ids.size());
        return ids.front();
    }

    std::uint32_t SpellLesson(const std::string& a_who, std::uint32_t a_spellForm, const std::string& a_spellName, int a_price)
    {
        if (!On() || a_who.empty() || !a_spellForm || a_spellName.empty() || a_price <= 0) return 0;
        auto c = Blank(a_who);
        c.service = "spell_lesson", c.kind = "spell", c.form = a_spellForm;
        c.item = "Spell Lesson: " + a_spellName;
        c.price = c.floor = c.worth = std::max(15, a_price);
        c.qty = c.left = 1;
        c.until = Clock::now() + 90min;
        AttachStore(c, false);
        return Keep(std::move(c));
    }

    std::uint32_t WantSpell(const std::string& a_who, std::uint32_t a_spellForm, const std::string& a_spellName, int a_price)
    {
        if (!On() || a_who.empty() || !a_spellForm || a_spellName.empty() || a_price <= 0) return 0;
        auto c = Blank(a_who);
        c.service = "spell_want", c.want = true, c.kind = "spell", c.form = a_spellForm;
        c.item = "Learn Spell: " + a_spellName;
        c.price = c.floor = c.worth = std::max(15, a_price);
        c.qty = c.left = 1;
        c.until = Clock::now() + 70min;
        AttachStore(c, false);
        return Keep(std::move(c));
    }

    std::uint32_t WantItem(const std::string& a_who, std::uint32_t a_form, int a_qty, int a_price)
    {
        if (!On() || a_who.empty() || !a_form || a_qty <= 0 || a_price <= 0) return 0;
        auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(a_form);
        if (!obj || obj->Is(RE::FormType::KeyMaster) || obj->Is(RE::FormType::LeveledItem) || a_form == 0xF) return 0;
        const auto name = Util::GameText(obj->GetName());
        if (name.empty()) return 0;
        auto c = Blank(a_who);
        c.want = true, c.form = a_form, c.item = name, c.kind = KindOf(obj);
        c.worth = std::max(1, obj->GetGoldValue());
        c.qty = c.left = std::clamp(a_qty, 1, 20);
        c.price = c.floor = std::max(1, a_price);
        AttachStore(c, false);
        return Keep(std::move(c));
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
        if (act == "open_store") {   // 2.9.7: open the merchant's live storefront tab in Oculory Browser
            std::string slug = Util::JStr(a_j, "slug");
            if (slug.empty() && id) {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_cards.find(id); it != g_cards.end()) slug = it->second.storeSlug;
            }
            Browser::Open(slug.empty() ? std::string("store:") : ("store:" + slug));
            return;
        }
        const int n = std::max(1, a_j.value("n", 1)), price = std::max(1, a_j.value("price", 1));
        const auto said = Util::Utf8Prefix(Util::JStr(a_j, "said"), 160);   // 2.8.0: in your own words (the trade window's line)
        std::string buyer, why, scamBidder, scamItem;
        int each = 0, count = n, scamBidAmt = 0, scamAsked = 0;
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
                    Log(c, {}, said.empty() ? "No." : said);
                    c.bidder.clear(), c.next = Clock::now() + Secs(Rand(20, 60));
                } else if (act == "report_scam" && bid) {
                    const int bAmt = t->second.bid;
                    if (IsScamBid(bAmt, c.price)) {
                        scamBidder = c.bidder, scamItem = c.item, scamBidAmt = bAmt, scamAsked = c.price;
                        c.reported.insert(Util::Lower(c.bidder));
                        Log(c, {}, std::format("Reported {} to the moderators for a {}g scam bid.", c.bidder, bAmt));
                        c.bidder.clear(), c.next = Clock::now() + Secs(Rand(15, 45));
                    } else {
                        why = "Only extreme lowball or 1-gold bids can be reported as a scam.";
                    }
                } else if (act == "haggle" && bid) {
                    Log(c, {}, said.empty() ? std::format("{} each.", price) : said);
                    const int most = std::max(t->second.bid, static_cast<int>(c.worth * (0.85 + 0.35 * static_cast<double>(std::hash<std::string>{}(c.bidder + std::to_string(c.id)) % 100) / 100.0)));
                    const auto r = Core::Ask(t->second, most, price, Rng());
                    if (r.say == Say::Agree) buyer = c.bidder, each = r.price, count = c.bidQty, trade = true;
                    else if (r.say == Say::NoMore) Log(c, c.bidder, One(kSayDear)), c.bidder.clear();
                    else Log(c, c.bidder, r.say == Say::LastWord ? Words(One(kSayLast), r.price) : Words(One(kSayBid), r.price));
                }
            } else {
                auto& t = c.talks[""];
                if (act == "refuse") {
                    Log(c, {}, !said.empty() ? said : c.want ? "Not from me." : "No, thank you.");
                    if (c.toYou) c.state = "refused";
                    else c.passed = true;
                } else if (act == "take") {
                    each = t.stands > 0 ? t.stands : c.price, trade = true, c.passed = false;
                } else if (act == "haggle" && c.service.empty() && !c.want) {
                    c.passed = false;
                    Log(c, {}, said.empty() ? Words(One(kSayBid), price) : said);
                    const auto r = Core::Bid(t, c.price, c.floor, price, Rng());
                    Log(c, c.seller, Said(r.say, r.price));
                    if (r.say == Say::Agree) each = r.price, t.stands = r.price, trade = true;
                }
            }
        }
        if (!scamBidder.empty()) why = Moderators::ReportScam(scamBidder, scamItem, scamBidAmt, scamAsked);
        if (trade) why = Trade(id, buyer, count, each);
        if (!why.empty()) {
            Chat::System(why);
            std::scoped_lock lock(g_mx);
            g_dirty.insert(id);
        }
        Flush();
    }
    // 2.8.0: what you write in the trade window: {id, text}. A price is your haggle, yes and no are the buttons, and
    // anything else goes to whoever you trade with: in a whisper if the offer came in one, else to them in Trade.
    void Answer(const json& a_j)
    {
        const auto id = a_j.value("id", 0u);
        const auto text = Util::Trim(Util::JStr(a_j, "text"));
        if (!id || text.empty()) return;
        std::string who;
        std::uint32_t post = id;
        int n = 1, table = 0;
        bool haggle = false, mine = false, whisper = false, open = false;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_cards.find(id);
            if (it == g_cards.end()) return;
            const auto& c = it->second;
            mine = c.byYou, whisper = c.whisper, open = c.state == "open";
            who = !mine ? c.seller : !c.bidder.empty() ? c.bidder : c.to;
            n = mine ? std::max(1, c.bidQty) : c.left;
            const auto t = c.talks.find(mine ? Util::Lower(c.bidder) : std::string{});
            table = t == c.talks.end() ? c.price : mine ? t->second.bid : t->second.stands > 0 ? t->second.stands : c.price;
            haggle = open && c.service.empty() && !c.want && (!mine || !c.bidder.empty());
            for (const auto& [k, o] : g_cards) if (std::find(o.with.begin(), o.with.end(), id) != o.with.end()) post = k;   // the card the post carries
        }
        if (who.empty()) return Chat::System("Nobody is bidding for it just now.");
        const auto r = Core::Read(text, table);
        const auto lowTxt = Util::Lower(text);
        if (open && mine && (lowTxt.find("scam") != std::string::npos || lowTxt == "report" || lowTxt.starts_with("report "))) {
            return Act({ { "id", id }, { "act", "report_scam" } });
        }
        if (open && r.kind == Core::Word::Yes) return Act({ { "id", id }, { "act", "take" }, { "n", n } });
        if (open && r.kind == Core::Word::No) return Act({ { "id", id }, { "act", "refuse" }, { "said", text } });
        if (haggle && r.kind == Core::Word::Price) return Act({ { "id", id }, { "act", "haggle" }, { "n", n }, { "price", r.price }, { "said", text } });
        {
            std::scoped_lock lock(g_mx);
            if (const auto it = g_cards.find(id); it != g_cards.end() && it->second.state == "open") {
                Log(it->second, {}, Util::Utf8Prefix(text, 160));
                it->second.until = std::max(it->second.until, Clock::now() + 10min);   // they are talking: it does not run out meanwhile
            }
        }
        if (whisper) WorldChat::PlayerWhispers(who, text);
        else WorldChat::PlayerSays((Util::Lower(text).find(Util::Lower(who)) == std::string::npos ? "@" + who + " " : std::string{}) + text, "trade", {}, WorldChat::PostOfCard(post));
        logger::info("Offers: you answer in the trade window, {}", whisper ? "in a whisper" : "in Trade");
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
    json Yours()   // {items, held}: 2.8.0: all of it, and what is held back and why
    {
        json out = { { "items", json::array() }, { "held", json::object() }, { "favourites", Flag("dcFavourites") }, { "stolen", Flag("dcStolen") }, { "most", kMostInPost } };
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !On() || !Flag("dcSell")) return out;
        Core::Spare held;
        int quest = 0;
        struct Thing
        {
            int value;
            json j;
        };
        std::vector<Thing> all;
        for (auto& [obj, data] : player->GetInventory()) {
            const auto& [count, entry] = data;
            if (!obj || count <= 0 || obj->GetFormID() == 0xF || !obj->GetName() || !*obj->GetName() || obj->Is(RE::FormType::KeyMaster) || !obj->GetPlayable()) continue;
            if (entry && entry->IsQuestObject()) {
                quest += count;
                continue;
            }
            const auto s = SpareOf(entry.get(), count);
            held.worn += s.worn, held.improved += s.improved, held.favourite += s.favourite, held.stolen += s.stolen;
            if (s.all <= 0) continue;
            const int value = std::max(0, obj->GetGoldValue());
            all.push_back({ value, { { "form", obj->GetFormID() }, { "item", Util::GameText(obj->GetName()) }, { "have", s.all }, { "worth", std::max(1, value) }, { "weight", std::round(obj->GetWeight() * 10) / 10 }, { "kind", KindOf(obj) }, { "pic", Pictures::ItemPicture(obj->GetFormID()) } } });
        }
        std::sort(all.begin(), all.end(), [](const Thing& a, const Thing& b) { return a.value > b.value; });
        for (auto& t : all) out["items"].push_back(std::move(t.j));
        out["held"] = { { "worn", held.worn }, { "improved", held.improved }, { "favourite", held.favourite }, { "stolen", held.stolen }, { "quest", quest } };
        logger::debug("Offers: {} kinds of things of yours to sell; held back: {} worn, {} improved, {} favourites, {} stolen, {} of a quest", all.size(), held.worn, held.improved, held.favourite, held.stolen, quest);
        return out;
    }
    // {items: [{form, n, price}], to, whisper} (2.8.0: several in one post), or {form, n, price, to, whisper}. Game thread.
    void Offer(const json& a_j)
    {
        if (!On() || !Flag("dcSell") || !RE::PlayerCharacter::GetSingleton()) return;
        const auto to = Util::Trim(Util::JStr(a_j, "to"));
        const bool whisper = !to.empty() && Util::JBool(a_j, "whisper");
        const auto some = a_j.contains("items") && a_j["items"].is_array() ? a_j["items"] : json::array({ a_j });
        std::vector<Card> cards;
        std::set<std::uint32_t> had;
        int gone = 0;
        for (const auto& j : some) {
            if (!j.is_object() || cards.size() >= kMostInPost) continue;
            auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(j.value("form", 0u));
            if (!form || form->GetFormID() == 0xF || !had.insert(form->GetFormID()).second) continue;
            const int have = YouHave(form->GetFormID());
            if (have <= 0) {
                ++gone;
                continue;
            }
            cards.push_back(YourCard(form, std::clamp(j.value("n", 1), 1, have), std::clamp(j.value("price", 1), 1, 1000000), to, whisper));
        }
        if (cards.empty()) return Chat::System(gone ? "You no longer have that." : "Nothing was picked to sell.");
        const auto line = [](const Card& a_c) { return std::format("{}, {} gold{}", Named(a_c, a_c.qty), a_c.price, a_c.qty > 1 ? " each" : ""); };
        std::string what = line(cards.front());
        if (cards.size() > 1) {   // the names; each has its price on its button
            what.clear();
            const std::size_t most = cards.size() > 5 ? 4 : cards.size();
            for (std::size_t i = 0; i < most; ++i) what += (i == 0 ? "" : i + 1 == cards.size() ? " and " : ", ") + Named(cards[i], cards[i].qty);
            if (cards.size() > most) what += std::format(" and {} more things", cards.size() - most);
        }
        const auto n = cards.size();
        std::vector<std::uint32_t> ids;
        for (auto& c : cards) ids.push_back(Keep(std::move(c)));
        Together(ids);
        WorldChat::PostOffer({}, to.empty() ? "WTS " + what + "." : (whisper ? std::string{} : "@" + to + " ") + what + "?", ids.front(), whisper ? to : std::string{}, 0);
        if (gone) Chat::System(std::format("{} of them you no longer have.", gone));
        logger::info("Offers: you offer {} thing(s){}", n, to.empty() ? "" : whisper ? " in a whisper" : " to somebody in Trade");
    }

    // What a prompt reads after a post with a card: "[offer: Iron Ore, 4 gold each, 2 of 6 left]". Any thread.
    std::string Told(std::uint32_t a_id)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_cards.find(a_id);
        if (it == g_cards.end()) return {};
        const auto& c = it->second;
        if (c.service == "store") return std::format(" [storefront: {}{}]", c.storeName.empty() ? c.item : c.storeName, c.storeTown.empty() ? std::string{} : (", " + c.storeTown));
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
                if (c.toYou || (!c.service.empty() && c.service != "training" && c.service != "spell_lesson" && c.service != "spell_want") || now < c.next || !c.bidder.empty()) continue;
                if (std::any_of(g_events.begin(), g_events.end(), [&](const Event& e) { return e.card == id; })) continue;   // somebody is at it
                const bool svc = !c.service.empty();
                c.next = now + Secs(Rand(svc ? 55.0f : 35.0f, svc ? 160.0f : 110.0f));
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
                std::unique_lock lock(g_mx);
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
                if (c.service == "spell_lesson") {   // 2.8.8: shopper NPCs can learn spells from Trade spell-teaching cards
                    const auto whoKey = Util::Lower(who);
                    if (whoKey == Util::Lower(c.seller) || c.talks.contains(whoKey) || Rand(0, 1) > 0.24f) continue;
                    const std::string seller = c.seller;
                    const auto spellForm = c.form;
                    const int price = c.price;
                    c.talks.try_emplace(whoKey);
                    lock.unlock();
                    auto* spell = spellForm ? RE::TESForm::LookupByID<RE::SpellItem>(spellForm) : nullptr;
                    const int purse = Economy::GoldOf(who);
                    if (spell && (purse < 0 || purse >= price)) {
                        const auto npcRef = WorldChat::ActorRefOf(who);
                        auto* pupil = npcRef ? RE::TESForm::LookupByID<RE::Actor>(npcRef) : nullptr;
                        if (!pupil || (!pupil->IsDead() && !pupil->HasSpell(spell))) {
                            if (pupil) pupil->AddSpell(spell);
                            const std::string spName = Util::GameText(spell->GetName());
                            Economy::Pay(who, seller, price);
                            Ledger::Count(who, "spells", 1);
                            Ledger::Count(seller, "deals");
                            Activity::Note(seller, std::format("taught {} the spell {} for {} gold", who, spName, price));
                            Activity::Note(who, std::format("learned {} from {} for {} gold", spName, seller, price));
                            logger::info("Offers: {} learns spell '{}' from {} for {} gold", who, spName, seller, price);
                            std::scoped_lock lk2(g_mx);
                            if (const auto it2 = g_cards.find(id); it2 != g_cards.end() && it2->second.state == "open") {
                                Log(it2->second, who, std::format("Learned {} for {} gold.", spName, GoldText(price)));
                            }
                        }
                    }
                    continue;
                }
                if (c.service == "spell_want") {   // 2.8.8: mage shopper NPCs can fulfill another NPC's WTB spell request
                    const auto whoKey = Util::Lower(who);
                    if (whoKey == Util::Lower(c.seller) || c.talks.contains(whoKey) || Rand(0, 1) > 0.14f) continue;
                    const std::string asker = c.seller;
                    const auto spellForm = c.form;
                    const int price = c.price;
                    c.talks.try_emplace(whoKey);
                    lock.unlock();
                    auto* spell = spellForm ? RE::TESForm::LookupByID<RE::SpellItem>(spellForm) : nullptr;
                    const auto teacherRef = WorldChat::ActorRefOf(who);
                    auto* teacher = teacherRef ? RE::TESForm::LookupByID<RE::Actor>(teacherRef) : nullptr;
                    if (spell && teacher && !teacher->IsDead() && teacher->HasSpell(spell)) {
                        if (const auto pupilRef = WorldChat::ActorRefOf(asker)) {
                            if (auto* pupil = RE::TESForm::LookupByID<RE::Actor>(pupilRef); pupil && !pupil->IsDead()) pupil->AddSpell(spell);
                        }
                        const std::string spName = Util::GameText(spell->GetName());
                        Economy::Pay(asker, who, price);
                        Ledger::Count(asker, "spells", 1);
                        Ledger::Count(who, "deals");
                        Activity::Note(who, std::format("taught {} the spell {} for {} gold", asker, spName, price));
                        Activity::Note(asker, std::format("learned {} from {} for {} gold", spName, who, price));
                        logger::info("Offers: {} teaches spell '{}' to {} for {} gold", who, spName, asker, price);
                        std::scoped_lock lk2(g_mx);
                        if (const auto it2 = g_cards.find(id); it2 != g_cards.end() && it2->second.state == "open") {
                            it2->second.left = 0, it2->second.state = "sold";
                            Log(it2->second, who, std::format("Taught {} for {} gold.", spName, GoldText(price)));
                        }
                    }
                    continue;
                }
                if (c.service == "training") {   // 2.8.3: NPCs can train their real in-game skills on training cards too
                    const auto whoKey = Util::Lower(who);
                    if (whoKey == Util::Lower(c.seller) || c.talks.contains(whoKey) || Rand(0, 1) > 0.28f) continue;
                    const std::string seller = c.seller;
                    c.talks.try_emplace(whoKey);
                    lock.unlock();
                    const auto tr = WorldChat::TraderOf(seller);
                    auto* trainer = tr.ref ? RE::TESForm::LookupByID<RE::Actor>(tr.ref) : nullptr;
                    const auto skillAv = SkillAVOf(tr, trainer);
                    const int cap = tr.maxLevel > 0 ? tr.maxLevel : (trainer && trainer->GetActorBase() && trainer->GetActorBase()->npcClass ? trainer->GetActorBase()->npcClass->data.maximumTrainingLevel : 0);
                    const auto npcRef = WorldChat::ActorRefOf(who);
                    auto* pupil = npcRef ? RE::TESForm::LookupByID<RE::Actor>(npcRef) : nullptr;
                    auto* avOwner = pupil && !pupil->IsDead() ? pupil->AsActorValueOwner() : nullptr;
                    if (!tr.skill.empty() && skillAv != RE::ActorValue::kNone && cap > 0 && avOwner) {
                        const int cur = std::max(0, static_cast<int>(std::lround(avOwner->GetBaseActorValue(skillAv))));
                        const int room = std::min(5, cap - cur);
                        if (room > 0) {
                            const int want = std::clamp(static_cast<int>(Rand(1.0f, static_cast<float>(room) + 0.99f)), 1, room);
                            const int purse = Economy::GoldOf(who);
                            int gained = 0, cost = 0;
                            for (int lv = 0; lv < want; ++lv) {
                                const int stepCost = TrainingLevelCost(cur + lv);
                                if (purse >= 0 && cost + stepCost > purse) break;
                                cost += stepCost;
                                ++gained;
                            }
                            if (gained > 0 && cost > 0) {
                                avOwner->SetBaseActorValue(skillAv, static_cast<float>(cur + gained));
                                Economy::Pay(who, seller, cost);
                                Ledger::Count(seller, "deals");
                                Activity::Note(seller, std::format("trained {} in {} (+{} {}, now {}) for {} gold", who, tr.skill, gained, gained == 1 ? "level" : "levels", cur + gained, cost));
                                Activity::Note(who, std::format("trained {} {} {} with {} for {} gold", gained, tr.skill, gained == 1 ? "level" : "levels", seller, cost));
                                logger::info("Offers: {} trains {} {} level(s) ({} -> {}) with {} for {} gold", who, gained, tr.skill, cur, cur + gained, seller, cost);
                                std::scoped_lock lk2(g_mx);
                                if (const auto it2 = g_cards.find(id); it2 != g_cards.end() && it2->second.state == "open") {
                                    Log(it2->second, who, std::format("Trained {} {} {} for {} gold.", gained, tr.skill, gained == 1 ? "level" : "levels", GoldText(cost)));
                                }
                            }
                        }
                    }
                    continue;
                }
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
            cards.push_back({ { "id", id }, { "seller", c.seller }, { "to", c.to }, { "f", (c.byYou ? 1 : 0) | (c.toYou ? 2 : 0) | (c.whisper ? 4 : 0) | (c.chest ? 8 : 0) | (c.passed ? 16 : 0) | (c.want ? 32 : 0) | (c.isBusiness ? 64 : 0) }, { "sv", c.service }, { "with", c.with }, { "form", c.form }, { "item", c.item },
                { "kind", c.kind }, { "stSlug", c.storeSlug }, { "stName", c.storeName }, { "stTown", c.storeTown }, { "stRole", c.sellerRole }, { "stEta", c.storeEta }, { "n", { c.qty, c.left, c.price, c.floor, c.worth, c.bought } }, { "state", c.state }, { "log", log }, { "ms", c.ms },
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
            c.byYou = f & 1, c.toYou = f & 2, c.whisper = f & 4, c.chest = f & 8, c.passed = f & 16, c.want = f & 32, c.isBusiness = f & 64, c.service = j.value("sv", "");
            c.storeSlug = j.value("stSlug", ""), c.storeName = j.value("stName", ""), c.storeTown = j.value("stTown", ""), c.sellerRole = j.value("stRole", ""), c.storeEta = j.value("stEta", 0);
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
