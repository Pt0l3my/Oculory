#include "Oculory.h"

#ifdef GetObject
#    undef GetObject
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <unordered_map>
#include <vector>

// 2.9.7: Oculory Merchant Storefronts, Real Skyrim Vendor Inventories, 1-3 Day Distance Delivery,
// Automatic Receipt Ledger (1,000 receipts / business, 100 receipts / NPC), Lost-in-Transit Refunds,
// and Resolution Center Trade Disputes (http://skyrim.net/store & http://skyrim.net/store/<slug>).
//
// Lock discipline: g_mx protects only this module's containers; NEVER held while calling into other modules.

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t kMaxReceiptsPerBusiness = 1000;
    constexpr std::size_t kMaxReceiptsPerNpc = 100;
    constexpr std::size_t kMaxTotalReceipts = 6000;

    struct TransitEntry
    {
        double day = 0.0;
        std::string text;
    };

    struct Receipt
    {
        std::uint32_t id = 0;               // displayed as RCP-0001
        std::string channel = "store";      // "store" | "direct"
        std::string seller;                 // NPC display name (or player name)
        std::string sellerRole = "personal"; // "owner" | "employee" | "personal"
        std::string businessName;           // empty if personal / self-employed
        std::string businessSlug;           // empty if personal / self-employed
        std::string storeSlug;              // canonical slug for http://skyrim.net/store/<slug>
        std::string buyer;                  // buyer display name
        bool buyerIsPlayer = false;
        bool sellerIsPlayer = false;
        std::uint32_t form = 0;             // Skyrim TESBoundObject FormID
        std::string item;
        std::string kind = "thing";
        int qty = 1;
        int unitPrice = 1;
        int totalGold = 1;
        std::string originHold;
        std::string destHold;
        int etaDays = 1;                    // 1..3 in-game days
        double orderedDay = 0.0;
        double etaDay = 0.0;
        double resolvedDay = 0.0;
        std::int64_t ms = 0;
        // "in_transit" | "delivered" | "lost" | "issue" | "refund_requested" | "refunded" | "refund_rejected" | "disputed" | "resolved_buyer" | "resolved_seller"
        std::string status = "in_transit";
        // 2.9.8: Realistic delivery discrepancy fields (partial loss, full loss, short-shipped, wrong item, swapped order)
        int deliveredQty = 0;
        int missingQty = 0;
        std::string issueKind;              // "" | "lost_all" | "lost_partial" | "short_shipped" | "wrong_item" | "swapped_order"
        std::uint32_t receivedForm = 0;     // actual FormID delivered if wrong_item / swapped_order
        std::string receivedItem;           // display name of wrong/swapped item
        int receivedQty = 0;
        std::string swappedOwner;           // other Skyrim NPC whose parcel was delivered by mistake
        std::string issueDetail;            // arrival inspection discrepancy report
        int requestedRefundGold = 0;        // full or proportional partial refund amount
        bool returnedWrongItem = false;
        std::string lostReason;
        std::string refundReason;
        std::string sellerReply;
        std::uint32_t disputeCaseId = 0;
        std::string disputeWinner;          // "buyer" | "seller" | "split"
        std::string disputeVerdict;
        int refundedGold = 0;
        Clock::time_point npcReplyAt{};     // pending NPC seller response to refund request
        std::vector<TransitEntry> log;
    };

    std::mutex g_mx;
    std::vector<Receipt> g_receipts;
    std::uint32_t g_nextReceiptId = 1;
    std::map<std::string, int> g_storeStrikes;   // lower(storeSlug) -> moderator dispute strikes
    Clock::time_point g_nextTick{};
    Clock::time_point g_nextNpcOrder{};

    std::mt19937& Rng()
    {
        thread_local std::mt19937 rng{ std::random_device{}() };
        return rng;
    }
    float Rand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(Rng()); }
    int RandInt(int a, int b) { return std::uniform_int_distribution<int>(a, b)(Rng()); }
    std::int64_t NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    bool Flag(const char* a_key, bool a_def = true)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_def;
    }
    int Num(const char* a_key, int a_def, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(std::lround(v.get<double>())) : a_def, a_lo, a_hi);
    }

    std::string SlugOf(std::string_view a_name)
    {
        std::string out;
        bool dash = false;
        for (const char c : a_name) {
            const auto u = static_cast<unsigned char>(c);
            if (std::isalnum(u)) {
                out += static_cast<char>(std::tolower(u));
                dash = false;
            } else if (!out.empty() && !dash) {
                out += '-';
                dash = true;
            }
        }
        while (!out.empty() && out.back() == '-') out.pop_back();
        return out.empty() ? std::string("shop") : out;
    }

    std::string ReceiptCode(std::uint32_t a_id) { return std::format("RCP-{:04d}", a_id); }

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

    // Approximate Tamriel hold coordinates (in normalized hold units) for 1-3 day courier ETA calculation
    struct HoldPos { const char* key; const char* hold; float x; float y; };
    constexpr HoldPos kHolds[] = {
        { "whiterun", "Whiterun Hold", 0.0f, 0.0f },
        { "riverwood", "Whiterun Hold", 0.1f, -0.5f },
        { "rorikstead", "Whiterun Hold", -1.1f, 0.1f },
        { "falkreath", "Falkreath Hold", -0.5f, -1.5f },
        { "helgen", "Falkreath Hold", 0.1f, -1.2f },
        { "markarth", "The Reach", -2.5f, 0.2f },
        { "karthwasten", "The Reach", -2.0f, 0.6f },
        { "reach", "The Reach", -2.3f, 0.3f },
        { "solitude", "Haafingar", -1.6f, 1.9f },
        { "dragon bridge", "Haafingar", -1.8f, 1.4f },
        { "haafingar", "Haafingar", -1.6f, 1.8f },
        { "morthal", "Hjaalmarch", -0.8f, 1.2f },
        { "hjaalmarch", "Hjaalmarch", -0.8f, 1.2f },
        { "dawnstar", "The Pale", 0.1f, 2.0f },
        { "pale", "The Pale", 0.1f, 1.8f },
        { "winterhold", "Winterhold", 1.5f, 2.1f },
        { "college", "Winterhold", 1.5f, 2.1f },
        { "windhelm", "Eastmarch", 1.8f, 0.8f },
        { "kynesgrove", "Eastmarch", 1.7f, 0.4f },
        { "eastmarch", "Eastmarch", 1.8f, 0.7f },
        { "riften", "The Rift", 2.2f, -1.6f },
        { "ivarstead", "The Rift", 1.0f, -1.1f },
        { "shor's stone", "The Rift", 2.1f, -0.9f },
        { "rift", "The Rift", 2.0f, -1.4f },
        { "raven rock", "Solstheim", 4.5f, 2.0f },
        { "tel mithryn", "Solstheim", 5.0f, 1.6f },
        { "solstheim", "Solstheim", 4.7f, 1.8f },
        { "volkihar", "Haafingar", -2.2f, 2.4f },
        { "dawnguard", "The Rift", 2.7f, -1.7f },
    };

    std::tuple<std::string, float, float> HoldOfPlace(const std::string& a_place)
    {
        const auto low = Util::Lower(a_place);
        for (const auto& h : kHolds) {
            if (low.find(h.key) != std::string::npos) return { h.hold, h.x, h.y };
        }
        return { a_place.empty() ? std::string("Skyrim") : a_place, 0.0f, 0.0f };
    }

    std::string CurrentPlayerPlace()
    {
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (auto* loc = player->GetCurrentLocation()) {
                for (auto* l = loc; l; l = l->parentLoc) {
                    const char* n = l->GetName();
                    if (n && *n) {
                        const auto s = Util::GameText(n);
                        const auto low = Util::Lower(s);
                        for (const auto& h : kHolds) {
                            if (low.find(h.key) != std::string::npos) return s;
                        }
                    }
                }
                if (const char* n = loc->GetName(); n && *n) return Util::GameText(n);
            }
            if (auto* cell = player->GetParentCell(); cell && cell->GetName() && *cell->GetName()) {
                return Util::GameText(cell->GetName());
            }
        }
        return "Whiterun";
    }

    int ComputeEtaDays(const std::string& a_origin, const std::string& a_dest)
    {
        const auto [h1, x1, y1] = HoldOfPlace(a_origin);
        const auto [h2, x2, y2] = HoldOfPlace(a_dest);
        if (h1 == h2 && h1 != "Skyrim") return 1;
        const float dist = std::hypot(x1 - x2, y1 - y2);
        if (dist < 1.15f) return 1;
        if (dist < 2.35f) return 2;
        return 3;
    }

    struct StoreItem
    {
        std::uint32_t form = 0;
        std::string name;
        std::string kind = "thing";
        int stock = 1;
        int price = 1;
        bool fromChest = false;
        std::string pic;
    };

    bool SellableObj(const RE::TESBoundObject* a_obj)
    {
        if (!a_obj || !a_obj->GetPlayable() || a_obj->GetFormID() == 0xF || a_obj->GetGoldValue() <= 0) return false;
        if (a_obj->Is(RE::FormType::KeyMaster) || a_obj->Is(RE::FormType::LeveledItem)) return false;
        if (const auto* kw = a_obj->As<RE::BGSKeywordForm>(); kw && kw->HasKeywordString("VendorNoSale")) return false;
        const char* n = a_obj->GetName();
        return n && n[0] && n[0] != '[' && n[0] != '<' && std::strlen(n) < 70;
    }

    // Collect real Skyrim inventory items for a store (merchant chest first, then actor inventory, then real Skyrim trade stock fallback)
    std::vector<StoreItem> CollectInventory(const Store::SellerInfo& a_info, const std::vector<std::string>& a_staffNames)
    {
        std::vector<StoreItem> out;
        std::set<std::uint32_t> seen;

        auto addContainer = [&](RE::TESObjectREFR* a_ref, bool a_chest, bool a_skipWorn) {
            if (!a_ref) return;
            for (auto& [obj, data] : a_ref->GetInventory()) {
                if (!obj || data.first <= 0 || !SellableObj(obj)) continue;
                if (data.second && data.second->IsQuestObject()) continue;
                if (a_skipWorn && data.second && data.second->IsWorn()) continue;
                const auto fid = obj->GetFormID();
                if (!seen.insert(fid).second) continue;
                const char* dn = (data.second && data.second->GetDisplayName()) ? data.second->GetDisplayName() : obj->GetName();
                const auto name = Util::GameText(dn ? dn : "");
                if (name.empty()) continue;
                const int baseVal = std::max(1, obj->GetGoldValue());
                const int price = std::max(1, static_cast<int>(std::lround(baseVal * (a_chest ? 1.05 : 1.0))));
                out.push_back({ fid, name, KindOf(obj), std::min(data.first, 99), price, a_chest, Pictures::ItemPicture(fid) });
                if (out.size() >= 80) return;
            }
        };

        // 1. Real Skyrim vendor chest (business staff chests first, then seller's own chest)
        std::vector<std::string> whoList = a_staffNames;
        if (!a_info.sellerName.empty()) whoList.insert(whoList.begin(), a_info.sellerName);
        for (const auto& nm : whoList) {
            if (auto* chest = WorldChat::ChestOf(nm)) addContainer(chest, true, false);
            if (out.size() >= 80) break;
        }

        // 2. If chest had nothing (personal/self-employed seller or modded merchant without vendor chest), check real actor inventory
        if (out.size() < 4) {
            for (const auto& nm : whoList) {
                const auto refId = WorldChat::ActorRefOf(nm);
                if (auto* actor = refId ? RE::TESForm::LookupByID<RE::Actor>(refId) : nullptr) {
                    addContainer(actor, false, true);
                }
                if (out.size() >= 40) break;
            }
        }

        // 3. Curated real-Skyrim catalog fallback matched strictly to the seller's trade/category (e.g., clothiers like Eriana)
        if (out.empty()) {
            const auto trade = Util::Lower(Economy::TradeOf(a_info.sellerName));
            const auto cat = Util::Lower(a_info.category);
            const auto bizLow = Util::Lower(a_info.businessName + " " + a_info.tagline + " " + a_info.sellerName);
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (dh) {
                const bool wantCloth = trade == "tailor" || cat == "tailor" || bizLow.find("silk") != std::string::npos || bizLow.find("cloth") != std::string::npos || bizLow.find("raiment") != std::string::npos || bizLow.find("tailor") != std::string::npos;
                const bool wantAlchemy = trade == "alchemist" || trade == "herbalist" || cat == "alchemy" || bizLow.find("apothecar") != std::string::npos;
                const bool wantForge = trade == "blacksmith" || cat == "forge" || bizLow.find("smith") != std::string::npos || bizLow.find("forge") != std::string::npos;
                const bool wantFood = trade == "innkeeper" || trade == "farmer" || cat == "inn" || cat == "farm";
                const bool wantArcane = trade == "enchanter" || cat == "arcane" || bizLow.find("mage") != std::string::npos || bizLow.find("arcane") != std::string::npos;
                auto tryAdd = [&](RE::TESBoundObject* obj, int stock) {
                    if (!obj || !SellableObj(obj) || out.size() >= 24) return;
                    if (!seen.insert(obj->GetFormID()).second) return;
                    const auto nm = Util::GameText(obj->GetName());
                    if (nm.empty()) return;
                    const int price = std::max(5, obj->GetGoldValue());
                    out.push_back({ obj->GetFormID(), nm, KindOf(obj), stock, price, false, Pictures::ItemPicture(obj->GetFormID()) });
                };
                if (wantCloth) {
                    for (auto* a : dh->GetFormArray<RE::TESObjectARMO>()) {
                        if (a && a->IsClothing() && a->GetGoldValue() >= 8 && a->GetGoldValue() <= 400) tryAdd(a, 3);
                    }
                } else if (wantAlchemy) {
                    for (auto* p : dh->GetFormArray<RE::AlchemyItem>()) {
                        if (p && !p->IsFood() && p->GetGoldValue() >= 15 && p->GetGoldValue() <= 350) tryAdd(p, 4);
                    }
                    for (auto* g : dh->GetFormArray<RE::IngredientItem>()) {
                        if (g && g->GetGoldValue() >= 2 && g->GetGoldValue() <= 80 && out.size() < 24) tryAdd(g, 8);
                    }
                } else if (wantForge) {
                    for (auto* w : dh->GetFormArray<RE::TESObjectWEAP>()) {
                        if (w && w->GetGoldValue() >= 25 && w->GetGoldValue() <= 600 && out.size() < 12) tryAdd(w, 2);
                    }
                    for (auto* a : dh->GetFormArray<RE::TESObjectARMO>()) {
                        if (a && !a->IsClothing() && a->GetGoldValue() >= 30 && a->GetGoldValue() <= 650 && out.size() < 24) tryAdd(a, 2);
                    }
                } else if (wantFood) {
                    for (auto* p : dh->GetFormArray<RE::AlchemyItem>()) {
                        if (p && p->IsFood() && p->GetGoldValue() >= 2 && p->GetGoldValue() <= 60) tryAdd(p, 6);
                    }
                } else if (wantArcane) {
                    for (auto* s : dh->GetFormArray<RE::TESSoulGem>()) {
                        if (s && s->GetGoldValue() >= 10 && s->GetGoldValue() <= 500 && out.size() < 10) tryAdd(s, 3);
                    }
                    for (auto* b : dh->GetFormArray<RE::TESObjectBOOK>()) {
                        if (b && b->TeachesSpell() && b->GetGoldValue() >= 30 && b->GetGoldValue() <= 450 && out.size() < 24) tryAdd(b, 2);
                    }
                } else {
                    for (auto* m : dh->GetFormArray<RE::TESObjectMISC>()) {
                        if (m && m->GetGoldValue() >= 5 && m->GetGoldValue() <= 250 && out.size() < 16) tryAdd(m, 5);
                    }
                    for (auto* p : dh->GetFormArray<RE::AlchemyItem>()) {
                        if (p && p->GetGoldValue() >= 10 && p->GetGoldValue() <= 180 && out.size() < 24) tryAdd(p, 4);
                    }
                }
            }
        }

        std::sort(out.begin(), out.end(), [](const StoreItem& a, const StoreItem& b) {
            if (a.fromChest != b.fromChest) return a.fromChest > b.fromChest;
            if (a.kind != b.kind) return a.kind < b.kind;
            return a.name < b.name;
        });
        return out;
    }

    // Enforce retention limits: 1,000 receipts per business and 100 receipts per NPC (g_mx held)
    void PruneReceipts()
    {
        if (g_receipts.size() <= 100) return;
        std::map<std::string, std::size_t> bizCount;
        std::map<std::string, std::size_t> npcCount;
        std::vector<Receipt> kept;
        kept.reserve(g_receipts.size());
        // Walk newest-first so we keep the most recent receipts up to each quota
        for (auto it = g_receipts.rbegin(); it != g_receipts.rend(); ++it) {
            const auto& r = *it;
            // Always keep active in-transit, lost, issue, refund-requested, or disputed receipts
            const bool active = r.status == "in_transit" || r.status == "lost" || r.status == "issue" || r.status == "refund_requested" || r.status == "refund_rejected" || r.status == "disputed";
            if (!active) {
                if (!r.businessSlug.empty()) {
                    if (++bizCount[r.businessSlug] > kMaxReceiptsPerBusiness) continue;
                } else {
                    const auto sk = Util::Lower(r.seller);
                    if (!sk.empty() && ++npcCount[sk] > kMaxReceiptsPerNpc) continue;
                }
                const auto bk = Util::Lower(r.buyer);
                if (!bk.empty() && !r.buyerIsPlayer && ++npcCount["b:" + bk] > kMaxReceiptsPerNpc) continue;
            }
            kept.push_back(r);
            if (kept.size() >= kMaxTotalReceipts) break;
        }
        std::reverse(kept.begin(), kept.end());
        g_receipts = std::move(kept);
    }

    json ReceiptToJson(const Receipt& a_r, double a_nowDay)
    {
        json logArr = json::array();
        for (const auto& e : a_r.log) logArr.push_back({ { "day", e.day }, { "text", e.text } });
        const double remDays = std::max(0.0, a_r.etaDay - a_nowDay);
        return {
            { "id", a_r.id },
            { "code", ReceiptCode(a_r.id) },
            { "channel", a_r.channel },
            { "seller", a_r.seller },
            { "sellerRole", a_r.sellerRole },
            { "businessName", a_r.businessName },
            { "businessSlug", a_r.businessSlug },
            { "storeSlug", a_r.storeSlug },
            { "storeUrl", "http://skyrim.net/store/" + a_r.storeSlug },
            { "buyer", a_r.buyer },
            { "buyerIsPlayer", a_r.buyerIsPlayer },
            { "sellerIsPlayer", a_r.sellerIsPlayer },
            { "form", a_r.form },
            { "item", a_r.item },
            { "kind", a_r.kind },
            { "pic", a_r.form ? Pictures::ItemPicture(a_r.form) : std::string{} },
            { "qty", a_r.qty },
            { "unitPrice", a_r.unitPrice },
            { "totalGold", a_r.totalGold },
            { "originHold", a_r.originHold },
            { "destHold", a_r.destHold },
            { "etaDays", a_r.etaDays },
            { "remDays", std::round(remDays * 10.0) / 10.0 },
            { "orderedDay", a_r.orderedDay },
            { "etaDay", a_r.etaDay },
            { "resolvedDay", a_r.resolvedDay },
            { "ms", a_r.ms },
            { "status", a_r.status },
            { "deliveredQty", a_r.deliveredQty },
            { "missingQty", a_r.missingQty },
            { "issueKind", a_r.issueKind },
            { "receivedForm", a_r.receivedForm },
            { "receivedItem", a_r.receivedItem },
            { "receivedQty", a_r.receivedQty },
            { "swappedOwner", a_r.swappedOwner },
            { "issueDetail", a_r.issueDetail },
            { "requestedRefundGold", a_r.requestedRefundGold },
            { "returnedWrongItem", a_r.returnedWrongItem },
            { "lostReason", a_r.lostReason },
            { "refundReason", a_r.refundReason },
            { "sellerReply", a_r.sellerReply },
            { "disputeCaseId", a_r.disputeCaseId },
            { "disputeUrl", a_r.disputeCaseId ? ("http://skyrim.net/cases/" + std::to_string(a_r.disputeCaseId)) : std::string{} },
            { "disputeWinner", a_r.disputeWinner },
            { "disputeVerdict", a_r.disputeVerdict },
            { "refundedGold", a_r.refundedGold },
            { "log", logArr }
        };
    }

    void PushStoreRefresh()
    {
        if (auto* host = Hosts::Get()) host->CallBrowser("obStore", Util::Dump(Store::DirectoryPage()));
    }
}

namespace Store
{
    bool On() { return Flag("stOn", true); }

    SellerInfo SellerOf(const std::string& a_nameOrSlug)
    {
        SellerInfo info;
        const auto query = Util::Trim(a_nameOrSlug);
        if (query.empty()) return info;
        const auto lowQ = Util::Lower(query);
        const auto slugQ = SlugOf(query);
        const auto firms = Economy::Businesses();
        if (firms.is_array()) {
            for (const auto& f : firms) {
                const auto fSlug = Util::JStr(f, "slug");
                const auto fName = Util::JStr(f, "name");
                const auto fOwner = Util::JStr(f, "owner");
                const auto fTown = Util::JStr(f, "town");
                const auto fCat = Util::JStr(f, "category", "market");
                const auto fTag = Util::JStr(f, "tagline", "Local Business");
                const auto fKind = Util::JStr(f, "kind");
                // Match by business slug or name
                if (Util::Lower(fSlug) == lowQ || SlugOf(fSlug) == slugQ || Util::Lower(fName) == lowQ) {
                    info.businessName = fName;
                    info.businessSlug = fSlug;
                    info.storeSlug = fSlug;
                    info.town = fTown.empty() ? "Skyrim" : fTown;
                    info.hold = std::get<0>(HoldOfPlace(info.town));
                    info.category = fCat;
                    info.tagline = fTag;
                    info.isBusiness = true;
                    if (!fOwner.empty() && Util::Lower(fOwner) != "you") {
                        info.sellerName = fOwner;
                        info.sellerRole = "owner";
                    } else if (fKind == "yours") {
                        info.sellerName = Util::PlayerName();
                        info.sellerRole = "owner";
                    } else if (f.contains("staff") && f["staff"].is_array() && !f["staff"].empty()) {
                        info.sellerName = Util::JStr(f["staff"][0], "name");
                        info.sellerRole = "employee";
                    } else {
                        info.sellerName = fName;
                        info.sellerRole = "owner";
                    }
                    info.hasChest = WorldChat::ChestOf(info.sellerName) != nullptr;
                    if (!info.hasChest && f.contains("staff") && f["staff"].is_array()) {
                        for (const auto& st : f["staff"]) {
                            if (WorldChat::ChestOf(Util::JStr(st, "name"))) { info.hasChest = true; break; }
                        }
                    }
                    return info;
                }
                // Match by owner
                if (!fOwner.empty() && Util::Lower(fOwner) == lowQ) {
                    info.sellerName = fOwner;
                    info.sellerRole = "owner";
                    info.businessName = fName;
                    info.businessSlug = fSlug;
                    info.storeSlug = fSlug;
                    info.town = fTown.empty() ? "Skyrim" : fTown;
                    info.hold = std::get<0>(HoldOfPlace(info.town));
                    info.category = fCat;
                    info.tagline = fTag;
                    info.isBusiness = true;
                    info.hasChest = WorldChat::ChestOf(fOwner) != nullptr;
                    return info;
                }
                // Match by employee in staff[]
                if (f.contains("staff") && f["staff"].is_array()) {
                    for (const auto& st : f["staff"]) {
                        const auto sn = Util::JStr(st, "name");
                        if (Util::Lower(sn) == lowQ || SlugOf(sn) == slugQ) {
                            info.sellerName = sn;
                            info.sellerRole = (Util::Lower(fOwner) == Util::Lower(sn)) ? "owner" : "employee";
                            info.businessName = fName;
                            info.businessSlug = fSlug;
                            info.storeSlug = fSlug;
                            info.town = fTown.empty() ? Util::JStr(st, "town", "Skyrim") : fTown;
                            info.hold = std::get<0>(HoldOfPlace(info.town));
                            info.category = fCat;
                            info.tagline = fTag;
                            info.isBusiness = true;
                            info.hasChest = WorldChat::ChestOf(sn) != nullptr;
                            return info;
                        }
                    }
                }
            }
        }
        // Personal / Self-Employed seller (not attached to a SkyBook Business)
        info.sellerName = query;
        info.sellerRole = "personal";
        info.storeSlug = "npc-" + slugQ;
        info.isBusiness = false;
        const auto work = Economy::WorkOf(query);
        info.town = work.is_object() ? Util::JStr(work, "town") : std::string{};
        if (info.town.empty()) {
            const auto prof = WorldChat::Profile(query);
            info.town = prof.is_object() ? Util::JStr(prof, "where") : std::string{};
        }
        if (info.town.empty()) info.town = "Skyrim";
        info.hold = std::get<0>(HoldOfPlace(info.town));
        const auto trade = Economy::TradeOf(query);
        info.category = trade.empty() ? "market" : trade;
        info.tagline = trade.empty() ? "Independent / Self-Employed Seller" : ("Self-Employed " + std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(trade[0])))) + trade.substr(1));
        info.hasChest = WorldChat::ChestOf(query) != nullptr;
        return info;
    }

    int EtaDaysFor(const std::string& a_originPlace, const std::string& a_destPlace)
    {
        return ComputeEtaDays(a_originPlace, a_destPlace.empty() ? CurrentPlayerPlace() : a_destPlace);
    }

    json StoreDetail(const std::string& a_slugOrName)
    {
        std::string q = a_slugOrName;
        if (q.starts_with("npc-")) {
            // Try resolving npc-<slug> back to real NPC name via WorldChat/Economy
            const auto wantSlug = q.substr(4);
            for (const auto& w : WorldChat::Walkers()) {
                if (SlugOf(w.name) == wantSlug) { q = w.name; break; }
            }
        }
        const auto info = SellerOf(q);
        std::vector<std::string> staffNames;
        json staffArr = json::array();
        if (info.isBusiness) {
            for (const auto& f : Economy::Businesses()) {
                if (Util::JStr(f, "slug") == info.businessSlug && f.contains("staff") && f["staff"].is_array()) {
                    for (const auto& st : f["staff"]) {
                        const auto sn = Util::JStr(st, "name");
                        staffNames.push_back(sn);
                        staffArr.push_back({ { "name", sn }, { "role", Util::JStr(st, "role") }, { "isOwner", Util::Lower(sn) == Util::Lower(info.sellerName) && info.sellerRole == "owner" } });
                    }
                    break;
                }
            }
        }
        const auto inv = CollectInventory(info, staffNames);
        const auto playerPlace = CurrentPlayerPlace();
        const int eta = ComputeEtaDays(info.town, playerPlace);
        const double nowDay = Days();

        json itemsJson = json::array();
        for (const auto& it : inv) {
            itemsJson.push_back({
                { "form", it.form },
                { "name", it.name },
                { "kind", it.kind },
                { "stock", it.stock },
                { "price", it.price },
                { "fromChest", it.fromChest },
                { "pic", it.pic }
            });
        }

        json receiptsJson = json::array();
        int totalOrders = 0, deliveredCount = 0, lostCount = 0, strikes = 0;
        {
            std::scoped_lock lock(g_mx);
            strikes = g_storeStrikes[Util::Lower(info.storeSlug)];
            for (auto it = g_receipts.rbegin(); it != g_receipts.rend(); ++it) {
                const bool match = info.isBusiness
                    ? (!it->businessSlug.empty() && Util::Lower(it->businessSlug) == Util::Lower(info.businessSlug))
                    : (Util::Lower(it->seller) == Util::Lower(info.sellerName) && it->businessSlug.empty());
                if (!match) continue;
                ++totalOrders;
                if (it->status == "delivered") ++deliveredCount;
                if (it->status == "lost" || it->status == "refund_requested" || it->status == "refund_rejected" || it->status == "disputed" || it->status == "resolved_buyer") ++lostCount;
                if (receiptsJson.size() < 60) receiptsJson.push_back(ReceiptToJson(*it, nowDay));
            }
        }

        return {
            { "ok", true },
            { "slug", info.storeSlug },
            { "url", "http://skyrim.net/store/" + info.storeSlug },
            { "title", info.isBusiness ? info.businessName : (info.sellerName + "'s Stall") },
            { "seller", info.sellerName },
            { "sellerRole", info.sellerRole },
            { "isBusiness", info.isBusiness },
            { "businessName", info.businessName },
            { "businessSlug", info.businessSlug },
            { "businessUrl", info.isBusiness ? ("http://skyrim.net/skybook/business/" + info.businessSlug) : std::string{} },
            { "town", info.town },
            { "hold", info.hold },
            { "category", info.category },
            { "tagline", info.tagline },
            { "hasChest", info.hasChest },
            { "playerPlace", playerPlace },
            { "etaDays", eta },
            { "staff", staffArr },
            { "items", itemsJson },
            { "itemCount", itemsJson.size() },
            { "receipts", receiptsJson },
            { "stats", { { "orders", totalOrders }, { "delivered", deliveredCount }, { "lost", lostCount }, { "strikes", strikes } } },
            { "lostChancePct", Num("stLostChance", 8, 0, 35) }
        };
    }

    json DirectoryPage()
    {
        const auto playerPlace = CurrentPlayerPlace();
        const double nowDay = Days();
        json stores = json::array();
        std::set<std::string> seenSlugs;
        std::set<std::string> businessWorkers;

        // 1. All Business Stores from Economy::Businesses()
        for (const auto& f : Economy::Businesses()) {
            const auto slug = Util::JStr(f, "slug");
            if (slug.empty() || !seenSlugs.insert(Util::Lower(slug)).second) continue;
            const auto name = Util::JStr(f, "name");
            const auto owner = Util::JStr(f, "owner");
            const auto town = Util::JStr(f, "town", "Skyrim");
            const auto cat = Util::JStr(f, "category", "market");
            const auto tag = Util::JStr(f, "tagline", "Local Business");
            const auto kind = Util::JStr(f, "kind");
            bool hasChest = !owner.empty() && WorldChat::ChestOf(owner) != nullptr;
            bool hasSeller = (kind == "yours" || kind == "employer");
            int staffCnt = 0;
            if (f.contains("staff") && f["staff"].is_array()) {
                staffCnt = static_cast<int>(f["staff"].size());
                for (const auto& st : f["staff"]) {
                    const auto sn = Util::JStr(st, "name");
                    businessWorkers.insert(Util::Lower(sn));
                    if (!hasChest && WorldChat::ChestOf(sn)) hasChest = true;
                    const auto sr = Util::Lower(Util::JStr(st, "role"));
                    if (sr.find("merchant") != std::string::npos || sr.find("shopkeeper") != std::string::npos ||
                        sr.find("smith") != std::string::npos || sr.find("apothecary") != std::string::npos ||
                        sr.find("alchem") != std::string::npos || sr.find("innkeep") != std::string::npos ||
                        sr.find("spell") != std::string::npos || sr.find("trainer") != std::string::npos ||
                        sr.find("enchanter") != std::string::npos || sr.find("tailor") != std::string::npos ||
                        sr.find("clothier") != std::string::npos || sr.find("trader") != std::string::npos ||
                        sr.find("mill") != std::string::npos || sr.find("brewer") != std::string::npos ||
                        sr.find("pawn") != std::string::npos || sr.find("court wizard") != std::string::npos)
                        hasSeller = true;
                }
            }
            if (!hasChest && !hasSeller) continue;   // 2.10.3: exclude non-commercial locations from Storefronts directory
            if (!owner.empty()) businessWorkers.insert(Util::Lower(owner));
            int rCount = 0, strikes = 0;
            {
                std::scoped_lock lock(g_mx);
                strikes = g_storeStrikes[Util::Lower(slug)];
                for (const auto& r : g_receipts) {
                    if (Util::Lower(r.businessSlug) == Util::Lower(slug)) ++rCount;
                }
            }
            stores.push_back({
                { "slug", slug },
                { "url", "http://skyrim.net/store/" + slug },
                { "title", name },
                { "seller", owner.empty() ? name : owner },
                { "sellerRole", "owner" },
                { "isBusiness", true },
                { "businessSlug", slug },
                { "town", town },
                { "hold", std::get<0>(HoldOfPlace(town)) },
                { "category", cat },
                { "tagline", tag },
                { "staffCount", staffCnt },
                { "hasChest", hasChest },
                { "etaDays", ComputeEtaDays(town, playerPlace) },
                { "receiptCount", rCount },
                { "strikes", strikes }
            });
        }

        // 2. Personal / Self-Employed Sellers (independent merchants & active trade sellers)
        for (const auto& w : WorldChat::Walkers()) {
            const auto lk = Util::Lower(w.name);
            if (businessWorkers.contains(lk)) continue;
            const bool hasChest = WorldChat::ChestOf(w.name) != nullptr;
            const auto trade = Economy::TradeOf(w.name);
            if (!hasChest && trade.empty()) continue;
            const auto slug = "npc-" + SlugOf(w.name);
            if (!seenSlugs.insert(slug).second) continue;
            const auto info = SellerOf(w.name);
            int rCount = 0, strikes = 0;
            {
                std::scoped_lock lock(g_mx);
                strikes = g_storeStrikes[slug];
                for (const auto& r : g_receipts) {
                    if (r.businessSlug.empty() && Util::Lower(r.seller) == lk) ++rCount;
                }
            }
            stores.push_back({
                { "slug", slug },
                { "url", "http://skyrim.net/store/" + slug },
                { "title", w.name + "'s Personal Stall" },
                { "seller", w.name },
                { "sellerRole", "personal" },
                { "isBusiness", false },
                { "businessSlug", "" },
                { "town", info.town },
                { "hold", info.hold },
                { "category", info.category },
                { "tagline", info.tagline },
                { "staffCount", 1 },
                { "hasChest", hasChest },
                { "etaDays", ComputeEtaDays(info.town, playerPlace) },
                { "receiptCount", rCount },
                { "strikes", strikes }
            });
            if (stores.size() >= 140) break;
        }

        // 3. Player's Orders & Receipts + Recent Network Receipts
        json myOrders = json::array();
        json allReceipts = json::array();
        int activeCount = 0, lostCount = 0;
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_receipts.rbegin(); it != g_receipts.rend(); ++it) {
                const auto j = ReceiptToJson(*it, nowDay);
                if (it->buyerIsPlayer || it->sellerIsPlayer) {
                    if (myOrders.size() < 100) myOrders.push_back(j);
                    if (it->status == "in_transit") ++activeCount;
                    if (it->status == "lost" || it->status == "refund_requested" || it->status == "refund_rejected" || it->status == "disputed") ++lostCount;
                }
                if (allReceipts.size() < 80) allReceipts.push_back(j);
            }
        }

        return {
            { "on", On() },
            { "playerPlace", playerPlace },
            { "lostChancePct", Num("stLostChance", 8, 0, 35) },
            { "errorChancePct", Num("stErrorChance", 6, 0, 25) },
            { "stores", stores },
            { "myOrders", myOrders },
            { "recentReceipts", allReceipts },
            { "activeCount", activeCount },
            { "lostCount", lostCount },
            { "maxBizReceipts", kMaxReceiptsPerBusiness },
            { "maxNpcReceipts", kMaxReceiptsPerNpc }
        };
    }

    json LookupStorePreview(const std::string& a_slugOrName)
    {
        std::string q = a_slugOrName;
        if (q.starts_with("npc-")) {
            const auto wantSlug = q.substr(4);
            for (const auto& w : WorldChat::Walkers()) {
                if (SlugOf(w.name) == wantSlug) { q = w.name; break; }
            }
        }
        const auto info = SellerOf(q);
        const int eta = ComputeEtaDays(info.town, CurrentPlayerPlace());
        int orders = 0;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_receipts) {
                if (Util::Lower(r.storeSlug) == Util::Lower(info.storeSlug)) ++orders;
            }
        }
        return {
            { "slug", info.storeSlug },
            { "title", info.isBusiness ? (info.businessName + " · Store") : (info.sellerName + " · Personal Stall") },
            { "seller", info.sellerName },
            { "sellerRole", info.sellerRole },
            { "isBusiness", info.isBusiness },
            { "town", info.town },
            { "hold", info.hold },
            { "category", info.category },
            { "tagline", info.tagline },
            { "etaDays", eta },
            { "orders", orders }
        };
    }

    json ReceiptsForBusiness(const std::string& a_businessSlug)
    {
        const double nowDay = Days();
        json out = json::array();
        const auto low = Util::Lower(a_businessSlug);
        std::scoped_lock lock(g_mx);
        for (auto it = g_receipts.rbegin(); it != g_receipts.rend(); ++it) {
            if (Util::Lower(it->businessSlug) != low) continue;
            out.push_back(ReceiptToJson(*it, nowDay));
            if (out.size() >= 100) break;
        }
        return out;
    }

    json ReceiptsForNpc(const std::string& a_name)
    {
        const double nowDay = Days();
        json out = json::array();
        const auto low = Util::Lower(a_name);
        std::scoped_lock lock(g_mx);
        for (auto it = g_receipts.rbegin(); it != g_receipts.rend(); ++it) {
            if (Util::Lower(it->seller) != low && Util::Lower(it->buyer) != low) continue;
            out.push_back(ReceiptToJson(*it, nowDay));
            if (out.size() >= 50) break;
        }
        return out;
    }

    std::uint32_t RecordDirectSale(const std::string& a_seller, const std::string& a_buyer, std::uint32_t a_form,
        const std::string& a_item, int a_qty, int a_unitPrice, bool a_buyerIsPlayer, bool a_sellerIsPlayer)
    {
        if (a_item.empty() || a_qty <= 0 || a_unitPrice <= 0) return 0;
        const auto sellerDisplay = a_sellerIsPlayer ? Util::PlayerName() : a_seller;
        const auto buyerDisplay = a_buyerIsPlayer ? Util::PlayerName() : a_buyer;
        const auto info = a_sellerIsPlayer ? SellerInfo{ Util::PlayerName(), "personal", "", "", "npc-" + SlugOf(Util::PlayerName()), CurrentPlayerPlace(), std::get<0>(HoldOfPlace(CurrentPlayerPlace())), "market", "Personal Sale", false, false } : SellerOf(sellerDisplay);
        const double nowDay = Days();
        Receipt r;
        r.channel = "direct";
        r.seller = sellerDisplay;
        r.sellerRole = info.sellerRole;
        r.businessName = info.businessName;
        r.businessSlug = info.businessSlug;
        r.storeSlug = info.storeSlug;
        r.buyer = buyerDisplay;
        r.buyerIsPlayer = a_buyerIsPlayer;
        r.sellerIsPlayer = a_sellerIsPlayer;
        r.form = a_form;
        r.item = a_item;
        r.kind = KindOf(a_form ? RE::TESForm::LookupByID(a_form) : nullptr);
        r.qty = a_qty;
        r.unitPrice = a_unitPrice;
        r.totalGold = a_qty * a_unitPrice;
        r.originHold = info.hold;
        r.destHold = a_buyerIsPlayer ? std::get<0>(HoldOfPlace(CurrentPlayerPlace())) : info.hold;
        r.etaDays = 0;
        r.orderedDay = nowDay;
        r.etaDay = nowDay;
        r.resolvedDay = nowDay;
        r.ms = NowMs();
        r.status = "delivered";
        r.log.push_back({ nowDay, std::format("Direct Oculory Trade sale completed ({} x{} for {} gold).", a_item, a_qty, r.totalGold) });
        std::uint32_t id = 0;
        {
            std::scoped_lock lock(g_mx);
            r.id = g_nextReceiptId++;
            id = r.id;
            g_receipts.push_back(std::move(r));
            PruneReceipts();
        }
        return id;
    }

    std::string PlaceOrder(const std::string& a_storeSlug, std::uint32_t a_form, int a_qty, const std::string& a_buyer, bool a_buyerIsPlayer)
    {
        if (!On()) return "Oculory Storefronts are currently turned off in SKSE Menu.";
        a_qty = std::clamp(a_qty, 1, 50);
        auto* obj = a_form ? RE::TESForm::LookupByID<RE::TESBoundObject>(a_form) : nullptr;
        if (!obj || !SellableObj(obj)) return "That item is no longer available to order.";

        std::string q = a_storeSlug;
        if (q.starts_with("npc-")) {
            const auto wantSlug = q.substr(4);
            for (const auto& w : WorldChat::Walkers()) {
                if (SlugOf(w.name) == wantSlug) { q = w.name; break; }
            }
        }
        const auto info = SellerOf(q);
        std::vector<std::string> staffNames;
        if (info.isBusiness) {
            for (const auto& f : Economy::Businesses()) {
                if (Util::JStr(f, "slug") == info.businessSlug && f.contains("staff") && f["staff"].is_array()) {
                    for (const auto& st : f["staff"]) staffNames.push_back(Util::JStr(st, "name"));
                    break;
                }
            }
        }
        const auto inv = CollectInventory(info, staffNames);
        const auto it = std::find_if(inv.begin(), inv.end(), [&](const StoreItem& x) { return x.form == a_form; });
        if (it == inv.end()) return "That item is currently out of stock at this store.";
        a_qty = std::min(a_qty, std::max(1, it->stock));
        const int unitPrice = std::max(1, it->price);
        const int totalGold = a_qty * unitPrice;

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
        RE::TESObjectREFR* chest = WorldChat::ChestOf(info.sellerName);
        if (!chest) {
            for (const auto& sn : staffNames) {
                if (auto* ch = WorldChat::ChestOf(sn)) { chest = ch; break; }
            }
        }

        if (a_buyerIsPlayer) {
            if (!player || !coin) return "Cannot place order right now.";
            if (player->GetGoldAmount() < totalGold) {
                return std::format("Not enough gold ({}g needed, you have {}g).", totalGold, player->GetGoldAmount());
            }
            player->RemoveItem(coin, totalGold, chest ? RE::ITEM_REMOVE_REASON::kStoreInContainer : RE::ITEM_REMOVE_REASON::kRemove, nullptr, chest);
            if (chest && it->fromChest) {
                chest->RemoveItem(obj, a_qty, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }
            Economy::Traded(a_form, -a_qty);
        }
        Economy::Pay(a_buyerIsPlayer ? std::string{} : a_buyer, info.sellerName, totalGold);
        Ledger::Count(info.sellerName, "sold", a_qty);
        Ledger::Count(a_buyerIsPlayer ? std::string{} : a_buyer, "store_orders");

        const auto destPlace = a_buyerIsPlayer ? CurrentPlayerPlace() : (Economy::WorkOf(a_buyer).is_object() ? Util::JStr(Economy::WorkOf(a_buyer), "town", "Whiterun") : std::string("Whiterun"));
        const int etaDays = ComputeEtaDays(info.town, destPlace);
        const double nowDay = Days();

        Receipt r;
        r.channel = "store";
        r.seller = info.sellerName;
        r.sellerRole = info.sellerRole;
        r.businessName = info.businessName;
        r.businessSlug = info.businessSlug;
        r.storeSlug = info.storeSlug;
        r.buyer = a_buyerIsPlayer ? Util::PlayerName() : a_buyer;
        r.buyerIsPlayer = a_buyerIsPlayer;
        r.sellerIsPlayer = Util::Lower(info.sellerName) == Util::Lower(Util::PlayerName());
        r.form = a_form;
        r.item = it->name;
        r.kind = it->kind;
        r.qty = a_qty;
        r.unitPrice = unitPrice;
        r.totalGold = totalGold;
        r.originHold = info.hold;
        r.destHold = std::get<0>(HoldOfPlace(destPlace));
        r.etaDays = etaDays;
        r.orderedDay = nowDay;
        r.etaDay = nowDay + static_cast<double>(etaDays);
        r.ms = NowMs();
        r.status = "in_transit";
        r.log.push_back({ nowDay, std::format("Order placed at {} ({} seller: {}). Paid {} gold. Dispatched from {} to {} (ETA: {} day{}).",
            info.isBusiness ? info.businessName : (info.sellerName + "'s Stall"),
            info.isBusiness ? (info.sellerRole == "owner" ? "Business Owner" : "Business Employee") : "Personal / Self-Employed",
            info.sellerName, totalGold, r.originHold, r.destHold, etaDays, etaDays == 1 ? "" : "s") });

        std::uint32_t rid = 0;
        {
            std::scoped_lock lock(g_mx);
            r.id = g_nextReceiptId++;
            rid = r.id;
            g_receipts.push_back(std::move(r));
            PruneReceipts();
        }
        const auto code = ReceiptCode(rid);
        if (a_buyerIsPlayer) {
            Chat::System(std::format("Order {} placed: {} x{} from {} ({} gold). Delivery in {} day{}.",
                code, it->name, a_qty, info.isBusiness ? info.businessName : info.sellerName, totalGold, etaDays, etaDays == 1 ? "" : "s"));
        }
        Activity::Note(info.sellerName, std::format("received store order {} ({} x{} for {} gold from {}, ETA {}d)",
            code, it->name, a_qty, totalGold, a_buyerIsPlayer ? Util::PlayerName() : a_buyer, etaDays));
        logger::info("Store: {} ordered {} x{} from {} ({}g, {} -> {}, ETA {}d, {})",
            a_buyerIsPlayer ? "player" : a_buyer, it->name, a_qty, info.storeSlug, totalGold, info.hold, std::get<0>(HoldOfPlace(destPlace)), etaDays, code);
        PushStoreRefresh();
        return std::format("ok:{}", rid);
    }

    // 2.9.8: Route & terrain hazard multiplier factoring distance + dangerous holds/crossings
    float RouteHazard(const std::string& a_originHold, const std::string& a_destHold, int a_etaDays)
    {
        float mult = a_etaDays <= 1 ? 0.65f : a_etaDays == 2 ? 1.0f : 1.45f;
        const auto checkHold = [&](const std::string& a_h) {
            const auto l = Util::Lower(a_h);
            if (l.find("solstheim") != std::string::npos || l.find("raven rock") != std::string::npos) mult += 0.45f;
            else if (l.find("reach") != std::string::npos || l.find("markarth") != std::string::npos) mult += 0.40f;
            else if (l.find("pale") != std::string::npos || l.find("winterhold") != std::string::npos) mult += 0.30f;
            else if (l.find("rift") != std::string::npos) mult += 0.25f;
            else if (l.find("hjaalmarch") != std::string::npos) mult += 0.20f;
        };
        checkHold(a_originHold);
        if (Util::Lower(a_destHold) != Util::Lower(a_originHold)) checkHold(a_destHold);
        return std::clamp(mult, 0.5f, 2.6f);
    }

    std::string RouteIncidentReason(const std::string& a_originHold, const std::string& a_destHold, bool a_partial)
    {
        const auto both = Util::Lower(a_originHold + " " + a_destHold);
        if (both.find("solstheim") != std::string::npos || both.find("raven rock") != std::string::npos) {
            return a_partial ? "Crates broke loose during a rough Sea of Ghosts gale; part of the parcel washed overboard"
                             : "Cargo crate lost overboard during a violent Sea of Ghosts storm";
        }
        if (both.find("reach") != std::string::npos || both.find("markarth") != std::string::npos) {
            return a_partial ? "Forsworn skirmishers raided the courier wagon on the Reach switchbacks; part of the bundle was looted"
                             : "Courier ambushed by Forsworn along the Reach mountain pass";
        }
        if (both.find("pale") != std::string::npos || both.find("winterhold") != std::string::npos) {
            return a_partial ? "Pack satchel tore open in a northern blizzard; some items were lost in the snowdrifts"
                             : "Pack horse bolted during a blinding Pale blizzard";
        }
        if (both.find("rift") != std::string::npos) {
            return a_partial ? "Rift road bandits slashed the courier's saddlebags before guards chased them off; part of the order went missing"
                             : "Courier ambushed by Rift bandits outside the forest watchtower";
        }
        if (both.find("hjaalmarch") != std::string::npos) {
            return a_partial ? "Supply cart sank axle-deep in Hjaalmarch bog; several items were ruined in the mire"
                             : "Parcel sank in the misty Hjaalmarch marsh when the pack mule slipped";
        }
        static constexpr const char* kFull[] = {
            "Courier ambushed by bandits along the high road",
            "Pack horse bolted during a sudden mountain squall",
            "Supply cart overturned crossing a swollen river ford",
            "Parcel misplaced at the hold waystation depot",
            "Sabre cat scattered the caravan escort"
        };
        static constexpr const char* kPart[] = {
            "Bundle split open on a rocky trail; some items fell off the wagon",
            "Courier satchel tore crossing a river ford; part of the order was swept away",
            "Bandits rifled one crate before the road patrol arrived; remaining items salvaged",
            "Waystation clerk dropped the crate and only repacked the undamaged pieces"
        };
        return a_partial ? kPart[static_cast<std::size_t>(RandInt(0, 3))] : kFull[static_cast<std::size_t>(RandInt(0, 4))];
    }

    // 2.9.8: Pick a real Skyrim item (different from orderedForm) for wrong_item or swapped_order delivery mistakes
    std::pair<std::uint32_t, std::string> PickMistakenItem(const std::string& a_storeSlug, std::uint32_t a_orderedForm)
    {
        const auto detail = Store::StoreDetail(a_storeSlug);
        if (detail.contains("items") && detail["items"].is_array() && detail["items"].size() > 1) {
            std::vector<std::pair<std::uint32_t, std::string>> alts;
            for (const auto& it : detail["items"]) {
                const auto f = it.value("form", 0u);
                const auto nm = Util::JStr(it, "name");
                if (f && f != a_orderedForm && !nm.empty()) alts.emplace_back(f, nm);
            }
            if (!alts.empty()) {
                return alts[static_cast<std::size_t>(RandInt(0, static_cast<int>(alts.size()) - 1))];
            }
        }
        // Fallback real vanilla Skyrim item FormIDs (Iron Ingot, Cabbage, Sweetroll, Minor Healing Potion, Leather Strips, Torch, Steel Arrow, Cheese Wedge)
        static constexpr std::uint32_t kFallbacks[] = { 0x0005ACE4, 0x00064B3F, 0x00064B3D, 0x0003EADE, 0x000800E4, 0x0001D4EC, 0x0001397F, 0x00064B33 };
        std::vector<std::pair<std::uint32_t, std::string>> pool;
        for (const auto fid : kFallbacks) {
            if (fid == a_orderedForm) continue;
            if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(fid); obj && obj->GetName() && *obj->GetName()) {
                pool.emplace_back(fid, Util::GameText(obj->GetName()));
            }
        }
        if (!pool.empty()) return pool[static_cast<std::size_t>(RandInt(0, static_cast<int>(pool.size()) - 1))];
        return { 0u, "Assorted Misc Goods" };
    }

    std::string PickSwappedNpc(const std::string& a_buyer, const std::string& a_seller)
    {
        const auto walkers = WorldChat::Walkers();
        std::vector<std::string> names;
        for (const auto& w : walkers) {
            if (!w.name.empty() && Util::Lower(w.name) != Util::Lower(a_buyer) && Util::Lower(w.name) != Util::Lower(a_seller)) {
                names.push_back(w.name);
            }
        }
        if (!names.empty()) return names[static_cast<std::size_t>(RandInt(0, static_cast<int>(names.size()) - 1))];
        static constexpr const char* kDef[] = { "Belethor", "Ysolda", "Nazeem", "Lydia", "Arcadia", "Carlotta Valentia", "Alvor", "Madesi" };
        return kDef[static_cast<std::size_t>(RandInt(0, 7))];
    }

    std::string RequestRefund(std::uint32_t a_receiptId, const std::string& a_reason, bool a_returnWrong = false)
    {
        const double nowDay = Days();
        std::string seller, item, code;
        bool sellerIsPlayer = false;
        int wantRefund = 0;
        std::uint32_t wrongForm = 0;
        int wrongQty = 0;
        std::string wrongName;
        bool buyerIsPlayer = false;
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == a_receiptId; });
            if (it == g_receipts.end()) return "Receipt not found.";
            if (it->status != "lost" && it->status != "issue" && it->status != "in_transit") return "This order is not eligible for a refund request.";
            if (it->status == "in_transit" && nowDay < it->etaDay) return "This shipment is still within its delivery window.";
            // Compute fair refund amount: proportional for partial loss / short-shipped, full for full loss / wrong item / swapped order
            if ((it->issueKind == "lost_partial" || it->issueKind == "short_shipped") && it->missingQty > 0 && it->missingQty < it->qty) {
                wantRefund = std::max(1, it->missingQty * it->unitPrice);
            } else {
                wantRefund = it->totalGold;
            }
            it->requestedRefundGold = wantRefund;
            buyerIsPlayer = it->buyerIsPlayer;
            if (a_returnWrong && (it->issueKind == "wrong_item" || it->issueKind == "swapped_order") && !it->returnedWrongItem) {
                wrongForm = it->receivedForm;
                wrongQty = std::max(1, it->receivedQty);
                wrongName = it->receivedItem;
                it->returnedWrongItem = true;
            }
            it->status = "refund_requested";
            const std::string defReason = !it->issueDetail.empty() ? it->issueDetail : "Package was lost in transit and never delivered.";
            it->refundReason = a_reason.empty() ? defReason : Util::Utf8Prefix(Util::Trim(a_reason), 220);
            const std::string kindLabel = (wantRefund < it->totalGold) ? "partial refund" : (a_returnWrong ? "return & full refund" : "full refund");
            it->log.push_back({ nowDay, std::format("Buyer {} requested a {} ({}g): {}", it->buyer, kindLabel, wantRefund, it->refundReason) });
            if (!it->sellerIsPlayer) it->npcReplyAt = Clock::now() + std::chrono::seconds(RandInt(10, 24));
            seller = it->seller;
            item = it->item;
            code = ReceiptCode(it->id);
            sellerIsPlayer = it->sellerIsPlayer;
        }
        // Remove the mistaken item from player's inventory if returning wrong/swapped parcel
        if (a_returnWrong && buyerIsPlayer && wrongForm) {
            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(wrongForm)) {
                    player->RemoveItem(obj, wrongQty, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                }
            }
        }
        if (!sellerIsPlayer && buyerIsPlayer) {
            Chat::System(std::format("{} requested on {} ({} — {}g). Waiting for {}'s response.",
                a_returnWrong ? std::format("Returned {} x{} & refund", wrongName, wrongQty) : "Refund", code, item, wantRefund, seller));
        }
        PushStoreRefresh();
        return "ok";
    }

    std::string RequestReplacement(std::uint32_t a_receiptId)
    {
        const double nowDay = Days();
        std::string seller, item, code, wrongName;
        std::uint32_t wrongForm = 0;
        int wrongQty = 0, reshipQty = 1, eta = 1;
        bool buyerIsPlayer = false;
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == a_receiptId; });
            if (it == g_receipts.end()) return "Receipt not found.";
            if (it->status != "lost" && it->status != "issue") return "Only lost or discrepant orders can request a replacement shipment.";
            reshipQty = ((it->issueKind == "lost_partial" || it->issueKind == "short_shipped") && it->missingQty > 0) ? it->missingQty : it->qty;
            if ((it->issueKind == "wrong_item" || it->issueKind == "swapped_order") && !it->returnedWrongItem) {
                wrongForm = it->receivedForm;
                wrongQty = std::max(1, it->receivedQty);
                wrongName = it->receivedItem;
                it->returnedWrongItem = true;
            }
            buyerIsPlayer = it->buyerIsPlayer;
            seller = it->seller;
            item = it->item;
            code = ReceiptCode(it->id);
            eta = std::max(1, it->etaDays);
            // Seller dispatches replacement shipment cleanly (resetting issue flags for the re-shipped portion)
            it->qty = reshipQty;
            it->deliveredQty = 0;
            it->missingQty = 0;
            it->issueKind.clear();
            it->receivedForm = 0;
            it->receivedItem.clear();
            it->receivedQty = 0;
            it->swappedOwner.clear();
            it->issueDetail.clear();
            it->status = "in_transit";
            it->etaDay = nowDay + static_cast<double>(eta);
            it->log.push_back({ nowDay, std::format("Replacement shipment dispatched by {} ({} x{}, ETA {} day{}){}.",
                seller, item, reshipQty, eta, eta == 1 ? "" : "s",
                wrongForm ? std::format(" after returning {} x{}", wrongName, wrongQty) : std::string{}) });
        }
        if (buyerIsPlayer && wrongForm) {
            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(wrongForm)) {
                    player->RemoveItem(obj, wrongQty, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                }
            }
        }
        if (buyerIsPlayer) {
            Chat::System(std::format("{} dispatched a replacement for {} ({} x{}, ETA {} day{}).", seller, code, item, reshipQty, eta, eta == 1 ? "" : "s"));
        }
        PushStoreRefresh();
        return "ok";
    }

    std::string RespondRefund(std::uint32_t a_receiptId, bool a_approve, const std::string& a_reply)
    {
        const double nowDay = Days();
        int refundAmt = 0;
        bool buyerIsPlayer = false;
        std::string buyer, seller, item, code;
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == a_receiptId; });
            if (it == g_receipts.end()) return "Receipt not found.";
            if (it->status != "refund_requested" && it->status != "lost" && it->status != "issue") return "No pending refund request on this receipt.";
            it->npcReplyAt = {};
            buyer = it->buyer;
            seller = it->seller;
            item = it->item;
            code = ReceiptCode(it->id);
            buyerIsPlayer = it->buyerIsPlayer;
            const int dueAmt = it->requestedRefundGold > 0 ? std::min(it->requestedRefundGold, it->totalGold) : it->totalGold;
            if (a_approve) {
                it->status = "refunded";
                it->resolvedDay = nowDay;
                it->refundedGold = dueAmt;
                it->sellerReply = a_reply.empty() ? "Apologies for the delivery trouble — refund issued." : Util::Utf8Prefix(Util::Trim(a_reply), 220);
                it->log.push_back({ nowDay, std::format("Seller {} approved refund of {} gold: {}", seller, dueAmt, it->sellerReply) });
                refundAmt = dueAmt;
            } else {
                it->status = "refund_rejected";
                it->sellerReply = a_reply.empty() ? "We handed the goods to the courier in good faith; road losses are not our fault." : Util::Utf8Prefix(Util::Trim(a_reply), 220);
                it->log.push_back({ nowDay, std::format("Seller {} REJECTED refund request ({}g): {}", seller, dueAmt, it->sellerReply) });
            }
        }
        if (a_approve && refundAmt > 0) {
            if (buyerIsPlayer) {
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    if (auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF)) {
                        player->AddObjectToContainer(coin, nullptr, refundAmt, nullptr);
                    }
                }
                Chat::System(std::format("{} approved your refund on {} ({}): {} gold returned.", seller, code, item, refundAmt));
            }
            Economy::Pay(seller, buyerIsPlayer ? std::string{} : buyer, refundAmt);
        } else if (!a_approve && buyerIsPlayer) {
            Chat::System(std::format("{} REJECTED your refund request on {} ({}). You can open a dispute in the Resolution Center with your official receipt and arrival inspection report.", seller, code, item));
        }
        PushStoreRefresh();
        return "ok";
    }

    std::string OpenDispute(std::uint32_t a_receiptId, const std::string& a_statement)
    {
        Receipt snap;
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == a_receiptId; });
            if (it == g_receipts.end()) return "Receipt not found.";
            if (it->disputeCaseId != 0) return std::format("ok:{}", it->disputeCaseId);
            if (it->status != "refund_rejected" && it->status != "lost" && it->status != "issue" && it->status != "refund_requested") {
                return "Only lost, discrepant, or refund-rejected orders can be disputed in the Resolution Center.";
            }
            snap = *it;
        }
        const auto code = ReceiptCode(snap.id);
        const auto sellerTag = snap.businessName.empty()
            ? std::format("{} (Personal / Self-Employed)", snap.seller)
            : std::format("{} ({} of {})", snap.seller, snap.sellerRole == "owner" ? "Owner" : "Employee", snap.businessName);
        const auto receiptEvidence = std::format(
            "Official Oculory Receipt {} | Ordered: {} x{} | Total Paid: {} gold ({}g each) | Seller: {} | Buyer: {} | Route: {} -> {} (ETA {}d) | Status: {}{}",
            code, snap.item, snap.qty, snap.totalGold, snap.unitPrice, sellerTag, snap.buyer, snap.originHold, snap.destHold, snap.etaDays, snap.status,
            snap.issueDetail.empty() ? std::string{} : (" | Arrival Inspection: " + snap.issueDetail));
        std::string transitEvidence;
        for (const auto& e : snap.log) {
            if (!transitEvidence.empty()) transitEvidence += " | ";
            transitEvidence += std::format("Day {:.1f}: {}", e.day, e.text);
        }
        const auto buyerStmt = a_statement.empty()
            ? std::format("My order {} ({} x{}, {} gold) had a delivery problem ({}) and {} refused my claim.",
                code, snap.item, snap.qty, snap.totalGold,
                !snap.issueDetail.empty() ? snap.issueDetail : (snap.lostReason.empty() ? "never arrived" : snap.lostReason), snap.seller)
            : Util::Utf8Prefix(Util::Trim(a_statement), 240);

        const int disputeAmt = snap.requestedRefundGold > 0 ? snap.requestedRefundGold : snap.totalGold;
        const auto caseId = Moderators::OpenTradeDispute(snap.id, snap.seller, snap.buyer, snap.businessName, snap.item, snap.qty, disputeAmt, receiptEvidence, transitEvidence, buyerStmt);
        if (!caseId) return "Could not open Resolution Center dispute (check that Moderation is enabled in SKSE Menu).";
        const double nowDay = Days();
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == a_receiptId; });
            if (it != g_receipts.end()) {
                it->status = "disputed";
                it->disputeCaseId = caseId;
                it->log.push_back({ nowDay, std::format("Escalated to Resolution Center Case #{} with Official Receipt {} & Arrival Inspection Report attached as evidence.", caseId, code) });
            }
        }
        PushStoreRefresh();
        return std::format("ok:{}", caseId);
    }

    void OnDisputeVerdict(std::uint32_t a_receiptId, const std::string& a_winner, const std::string& a_verdictText, int a_refundPct)
    {
        if (!a_receiptId) return;
        const double nowDay = Days();
        int refundAmt = 0;
        bool buyerIsPlayer = false;
        std::string buyer, seller, item, code;
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == a_receiptId; });
            if (it == g_receipts.end()) return;
            buyer = it->buyer;
            seller = it->seller;
            item = it->item;
            code = ReceiptCode(it->id);
            buyerIsPlayer = it->buyerIsPlayer;
            const int pct = std::clamp(a_refundPct, 0, 100);
            refundAmt = (it->totalGold * pct) / 100;
            it->disputeWinner = a_winner;
            it->disputeVerdict = Util::Utf8Prefix(a_verdictText, 240);
            it->resolvedDay = nowDay;
            it->refundedGold = refundAmt;
            if (a_winner == "buyer" || a_winner == "split") {
                it->status = "resolved_buyer";
                if (a_winner == "buyer") ++g_storeStrikes[Util::Lower(it->storeSlug)];
            } else {
                it->status = "resolved_seller";
            }
            it->log.push_back({ nowDay, std::format("Resolution Center verdict (Winner: {}): {}{}",
                a_winner == "buyer" ? buyer : a_winner == "split" ? "Split (50/50)" : seller,
                it->disputeVerdict,
                refundAmt > 0 ? std::format(" — {} gold refunded.", refundAmt) : std::string{}) });
        }
        if (refundAmt > 0) {
            if (buyerIsPlayer) {
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    if (auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF)) {
                        player->AddObjectToContainer(coin, nullptr, refundAmt, nullptr);
                    }
                }
                Chat::System(std::format("Resolution Center enforced {} gold refund on {} ({}).", refundAmt, code, item));
            }
            Economy::Pay(seller, buyerIsPlayer ? std::string{} : buyer, refundAmt);
        }
        PushStoreRefresh();
    }

    std::string Act(const json& a_req)
    {
        const auto act = Util::JStr(a_req, "act");
        if (act == "order") {
            return PlaceOrder(Util::JStr(a_req, "slug"), a_req.value("form", 0u), a_req.value("qty", 1), Util::PlayerName(), true);
        }
        if (act == "refund_request") {
            return RequestRefund(a_req.value("receiptId", 0u), Util::JStr(a_req, "reason"), false);
        }
        if (act == "return_refund") {
            return RequestRefund(a_req.value("receiptId", 0u), Util::JStr(a_req, "reason"), true);
        }
        if (act == "request_replacement") {
            return RequestReplacement(a_req.value("receiptId", 0u));
        }
        if (act == "refund_approve") {
            return RespondRefund(a_req.value("receiptId", 0u), true, Util::JStr(a_req, "reply"));
        }
        if (act == "refund_reject") {
            return RespondRefund(a_req.value("receiptId", 0u), false, Util::JStr(a_req, "reply"));
        }
        if (act == "dispute") {
            return OpenDispute(a_req.value("receiptId", 0u), Util::JStr(a_req, "statement"));
        }
        return "Unknown store action.";
    }

    void Tick()
    {
        if (!On()) return;
        const auto now = Clock::now();
        if (now < g_nextTick) return;
        g_nextTick = now + std::chrono::seconds(4);

        const double nowDay = Days();
        const int lostBasePct = Num("stLostChance", 8, 0, 35);
        const int errBasePct = Num("stErrorChance", 6, 0, 25);

        struct DueDelivery { std::uint32_t id; std::uint32_t form; int qty; int unitPrice; std::string item, seller, buyer, storeSlug, origin, dest; bool buyerIsPlayer; int etaDays; };
        std::vector<DueDelivery> due;
        struct DueNpcReply { std::uint32_t id; std::string seller, buyer, issueKind; int totalGold; bool buyerIsPlayer, returnedWrong; };
        std::vector<DueNpcReply> replies;
        std::vector<std::uint32_t> npcDisputes;

        {
            std::scoped_lock lock(g_mx);
            for (auto& r : g_receipts) {
                if (r.status == "in_transit" && nowDay >= r.etaDay) {
                    due.push_back({ r.id, r.form, r.qty, r.unitPrice, r.item, r.seller, r.buyer, r.storeSlug, r.originHold, r.destHold, r.buyerIsPlayer, r.etaDays });
                } else if (r.status == "refund_requested" && !r.sellerIsPlayer && r.npcReplyAt != Clock::time_point{} && now >= r.npcReplyAt) {
                    replies.push_back({ r.id, r.seller, r.buyer, r.issueKind, r.totalGold, r.buyerIsPlayer, r.returnedWrongItem });
                    r.npcReplyAt = {};
                } else if (r.status == "refund_rejected" && !r.buyerIsPlayer && r.disputeCaseId == 0 && (nowDay - r.orderedDay) > 0.05) {
                    npcDisputes.push_back(r.id);
                }
            }
        }

        const auto grantItem = [](bool a_toPlayer, const std::string& a_buyer, std::uint32_t a_form, int a_qty) {
            if (!a_form || a_qty <= 0) return;
            auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(a_form);
            if (!obj) return;
            if (a_toPlayer) {
                if (auto* player = RE::PlayerCharacter::GetSingleton()) player->AddObjectToContainer(obj, nullptr, a_qty, nullptr);
            } else if (const auto refId = WorldChat::ActorRefOf(a_buyer)) {
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(refId); actor && actor->Is3DLoaded()) {
                    actor->AddObjectToContainer(obj, nullptr, a_qty, nullptr);
                }
            }
        };

        bool dirty = false;
        for (const auto& d : due) {
            const float hazard = RouteHazard(d.origin, d.dest, d.etaDays);
            const bool transitHit = lostBasePct > 0 && Rand(0.0f, 100.0f) < (static_cast<float>(lostBasePct) * hazard);
            const bool errorHit = !transitHit && errBasePct > 0 && Rand(0.0f, 100.0f) < static_cast<float>(errBasePct);
            const auto code = ReceiptCode(d.id);

            if (!transitHit && !errorHit) {
                // 100% Clean Delivery
                grantItem(d.buyerIsPlayer, d.buyer, d.form, d.qty);
                if (d.buyerIsPlayer) {
                    Chat::System(std::format("Courier delivered {}: {} x{} from {} — arrival inspection passed.", code, d.item, d.qty, d.seller));
                }
                {
                    std::scoped_lock lock(g_mx);
                    auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == d.id; });
                    if (it != g_receipts.end()) {
                        it->status = "delivered";
                        it->deliveredQty = d.qty;
                        it->missingQty = 0;
                        it->resolvedDay = nowDay;
                        it->log.push_back({ nowDay, std::format("Delivered to {} in {} ({} x{}). Inspection: complete.", d.buyer, d.dest, d.item, d.qty) });
                    }
                }
                Activity::Note(d.buyerIsPlayer ? std::string{} : d.buyer, std::format("received store delivery {} ({} x{} from {})", code, d.item, d.qty, d.seller));
                dirty = true;
            } else if (transitHit && d.qty >= 2 && Rand(0.0f, 1.0f) < 0.55f) {
                // Partial Loss in Transit: some items arrived, remainder lost on the road
                const int delivered = RandInt(1, d.qty - 1);
                const int missing = d.qty - delivered;
                const std::string why = RouteIncidentReason(d.origin, d.dest, true);
                const std::string detail = std::format("PARTIAL LOSS IN TRANSIT: Ordered {} x{}, received only {} x{} ({} missing). Route {} -> {}: {}.",
                    d.item, d.qty, d.item, delivered, missing, d.origin, d.dest, why);
                grantItem(d.buyerIsPlayer, d.buyer, d.form, delivered);
                {
                    std::scoped_lock lock(g_mx);
                    auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == d.id; });
                    if (it != g_receipts.end()) {
                        it->status = "issue";
                        it->issueKind = "lost_partial";
                        it->deliveredQty = delivered;
                        it->missingQty = missing;
                        it->lostReason = why;
                        it->issueDetail = detail;
                        it->log.push_back({ nowDay, detail });
                    }
                }
                if (d.buyerIsPlayer) {
                    const auto msg = std::format("Arrival Inspection [{}]: Partial delivery from {} — received {} of {} {} ({} lost in transit: {}). Open Store > My Orders to claim a partial refund or replacement.",
                        code, d.seller, delivered, d.qty, d.item, missing, why);
                    Chat::System(msg);
                    Notices::Add("trade", d.seller, msg);
                } else {
                    Activity::Note(d.buyer, std::format("received partial delivery on {} ({}/{} {}) and is claiming a partial refund", code, delivered, d.qty, d.item));
                    RequestRefund(d.id, detail, false);
                }
                dirty = true;
            } else if (transitHit) {
                // Full Loss in Transit
                const std::string why = RouteIncidentReason(d.origin, d.dest, false);
                const std::string detail = std::format("LOST IN TRANSIT ({} -> {}): {} x{} never arrived — {}.", d.origin, d.dest, d.item, d.qty, why);
                {
                    std::scoped_lock lock(g_mx);
                    auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == d.id; });
                    if (it != g_receipts.end()) {
                        it->status = "lost";
                        it->issueKind = "lost_all";
                        it->deliveredQty = 0;
                        it->missingQty = d.qty;
                        it->lostReason = why;
                        it->issueDetail = detail;
                        it->log.push_back({ nowDay, detail });
                    }
                }
                if (d.buyerIsPlayer) {
                    const auto msg = std::format("Shipment {} ({} x{} from {}) was LOST IN TRANSIT ({})! Open Store > My Orders & Receipts to request a refund or replacement.",
                        code, d.item, d.qty, d.seller, why);
                    Chat::System(msg);
                    Notices::Add("trade", d.seller, msg);
                } else {
                    Activity::Note(d.buyer, std::format("lost shipment {} ({} x{} from {}) in transit", code, d.item, d.qty, d.seller));
                    RequestRefund(d.id, detail, false);
                }
                dirty = true;
            } else {
                // Packing / Dispatch Error: short_shipped | wrong_item | swapped_order
                const float roll = Rand(0.0f, 1.0f);
                if (d.qty >= 2 && roll < 0.40f) {
                    // Short-Shipped (merchant packing error)
                    const int delivered = RandInt(1, d.qty - 1);
                    const int missing = d.qty - delivered;
                    const std::string detail = std::format("SHORT-SHIPPED BY MERCHANT: Ordered {} x{}, sealed crate contained only {} ({} missing from packing slip).",
                        d.item, d.qty, delivered, missing);
                    grantItem(d.buyerIsPlayer, d.buyer, d.form, delivered);
                    {
                        std::scoped_lock lock(g_mx);
                        auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == d.id; });
                        if (it != g_receipts.end()) {
                            it->status = "issue";
                            it->issueKind = "short_shipped";
                            it->deliveredQty = delivered;
                            it->missingQty = missing;
                            it->issueDetail = detail;
                            it->log.push_back({ nowDay, detail });
                        }
                    }
                    if (d.buyerIsPlayer) {
                        const auto msg = std::format("Arrival Inspection [{}]: {} SHORT-SHIPPED your order — crate held {} of {} {} ({} missing). Open Store > My Orders to claim a partial refund or replacement.",
                            code, d.seller, delivered, d.qty, d.item, missing);
                        Chat::System(msg);
                        Notices::Add("trade", d.seller, msg);
                    } else {
                        Activity::Note(d.buyer, std::format("was short-shipped on {} by {} ({}/{} {})", code, d.seller, delivered, d.qty, d.item));
                        RequestRefund(d.id, detail, false);
                    }
                } else if (roll < 0.75f) {
                    // Wrong Item Packed
                    const auto [wForm, wName] = PickMistakenItem(d.storeSlug, d.form);
                    const int wQty = std::max(1, d.qty);
                    const std::string detail = std::format("WRONG ITEM SHIPPED: Ordered {} x{}, but {} packed {} x{} instead.",
                        d.item, d.qty, d.seller, wName, wQty);
                    grantItem(d.buyerIsPlayer, d.buyer, wForm, wQty);
                    {
                        std::scoped_lock lock(g_mx);
                        auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == d.id; });
                        if (it != g_receipts.end()) {
                            it->status = "issue";
                            it->issueKind = "wrong_item";
                            it->deliveredQty = 0;
                            it->missingQty = d.qty;
                            it->receivedForm = wForm;
                            it->receivedItem = wName;
                            it->receivedQty = wQty;
                            it->issueDetail = detail;
                            it->log.push_back({ nowDay, detail });
                        }
                    }
                    if (d.buyerIsPlayer) {
                        const auto msg = std::format("Arrival Inspection [{}]: WRONG ITEM from {}! Ordered {} x{}, received {} x{}. Open Store > My Orders to return for refund or request replacement.",
                            code, d.seller, d.item, d.qty, wName, wQty);
                        Chat::System(msg);
                        Notices::Add("trade", d.seller, msg);
                    } else {
                        Activity::Note(d.buyer, std::format("received the wrong item ({}) instead of {} on {}", wName, d.item, code));
                        RequestRefund(d.id, detail, true);
                    }
                } else {
                    // Swapped Order (somebody else's parcel & waybill!)
                    const auto [wForm, wName] = PickMistakenItem(d.storeSlug, d.form);
                    const int wQty = RandInt(1, 3);
                    const auto otherNpc = PickSwappedNpc(d.buyer, d.seller);
                    const std::string detail = std::format("SWAPPED PARCEL: Ordered {} x{}, but courier delivered {}'s parcel ({} x{}) by mistake (waybill addressed to {}).",
                        d.item, d.qty, otherNpc, wName, wQty, otherNpc);
                    grantItem(d.buyerIsPlayer, d.buyer, wForm, wQty);
                    {
                        std::scoped_lock lock(g_mx);
                        auto it = std::find_if(g_receipts.begin(), g_receipts.end(), [&](const Receipt& r) { return r.id == d.id; });
                        if (it != g_receipts.end()) {
                            it->status = "issue";
                            it->issueKind = "swapped_order";
                            it->deliveredQty = 0;
                            it->missingQty = d.qty;
                            it->receivedForm = wForm;
                            it->receivedItem = wName;
                            it->receivedQty = wQty;
                            it->swappedOwner = otherNpc;
                            it->issueDetail = detail;
                            it->log.push_back({ nowDay, detail });
                        }
                    }
                    if (d.buyerIsPlayer) {
                        const auto msg = std::format("Arrival Inspection [{}]: SWAPPED ORDER from {}! You received {}'s parcel ({} x{}) instead of your {} x{}. Open Store > My Orders to return it for refund or replacement.",
                            code, d.seller, otherNpc, wName, wQty, d.item, d.qty);
                        Chat::System(msg);
                        Notices::Add("trade", d.seller, msg);
                    } else {
                        Activity::Note(d.buyer, std::format("received {}'s swapped parcel ({}) instead of {} on {}", otherNpc, wName, d.item, code));
                        RequestRefund(d.id, detail, true);
                    }
                }
                dirty = true;
            }
        }

        for (const auto& rp : replies) {
            const bool friendly = Friends::Are(rp.seller, rp.buyerIsPlayer ? std::string{} : rp.buyer);
            const bool merchantFault = rp.issueKind == "short_shipped" || rp.issueKind == "wrong_item" || rp.issueKind == "swapped_order";
            float approveProb = friendly ? 0.80f : (merchantFault ? 0.72f : (rp.totalGold > 250 ? 0.42f : 0.60f));
            if (rp.returnedWrong) approveProb = std::min(0.92f, approveProb + 0.16f);
            const bool approve = Rand(0.0f, 1.0f) < approveProb;
            static constexpr const char* kYes[] = {
                "Fair enough — my ledger checks out and that was not what you paid for. Refund sent.",
                "My apologies for the shipping mix-up. I have returned your coin promptly.",
                "A merchant's word matters. Your refund has been processed."
            };
            static constexpr const char* kNo[] = {
                "I handed the parcel to the courier sealed and intact. Road troubles are not my liability — no refund.",
                "Our store policy is final once dispatched. Take it up with the courier guild, not my ledger.",
                "My clerk swears the count was right when it left the shop. Claim denied."
            };
            RespondRefund(rp.id, approve, approve ? kYes[RandInt(0, 2)] : kNo[RandInt(0, 2)]);
            dirty = true;
        }

        for (const auto rid : npcDisputes) {
            OpenDispute(rid, {});
            dirty = true;
            break;   // at most one autonomous NPC dispute escalation per tick
        }

        // Ambient NPC store orders (keeps business receipts alive organically)
        if (Flag("stNpcOrders", true) && now >= g_nextNpcOrder) {
            g_nextNpcOrder = now + std::chrono::seconds(RandInt(180, 360));
            const auto shoppers = WorldChat::Shoppers();
            const auto firms = Economy::Businesses();
            if (!shoppers.empty() && firms.is_array() && !firms.empty()) {
                const auto& buyer = shoppers[static_cast<std::size_t>(RandInt(0, static_cast<int>(shoppers.size()) - 1))];
                const auto& f = firms[static_cast<std::size_t>(RandInt(0, static_cast<int>(firms.size()) - 1))];
                const auto slug = Util::JStr(f, "slug");
                const auto owner = Util::JStr(f, "owner");
                if (!slug.empty() && Util::Lower(owner) != Util::Lower(buyer)) {
                    const auto detail = StoreDetail(slug);
                    if (detail.contains("items") && detail["items"].is_array() && !detail["items"].empty()) {
                        const auto& it = detail["items"][static_cast<std::size_t>(RandInt(0, static_cast<int>(detail["items"].size()) - 1))];
                        const int price = it.value("price", 0);
                        const int purse = Economy::GoldOf(buyer);
                        if (price > 0 && (purse < 0 || purse >= price)) {
                            PlaceOrder(slug, it.value("form", 0u), 1, buyer, false);
                        }
                    }
                }
            }
        }

        if (dirty) PushStoreRefresh();
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json arr = json::array();
        for (const auto& r : g_receipts) {
            json logArr = json::array();
            for (const auto& e : r.log) logArr.push_back({ e.day, e.text });
            arr.push_back({
                { "id", r.id }, { "ch", r.channel }, { "s", r.seller }, { "sr", r.sellerRole },
                { "bn", r.businessName }, { "bs", r.businessSlug }, { "ss", r.storeSlug },
                { "b", r.buyer }, { "bp", r.buyerIsPlayer }, { "sp", r.sellerIsPlayer },
                { "f", r.form }, { "it", r.item }, { "k", r.kind },
                { "q", r.qty }, { "up", r.unitPrice }, { "tg", r.totalGold },
                { "oh", r.originHold }, { "dh", r.destHold }, { "ed", r.etaDays },
                { "od", r.orderedDay }, { "et", r.etaDay }, { "rd", r.resolvedDay }, { "ms", r.ms },
                { "st", r.status }, { "dq", r.deliveredQty }, { "mq", r.missingQty }, { "ik", r.issueKind },
                { "rf", r.receivedForm }, { "ri", r.receivedItem }, { "rq", r.receivedQty }, { "so", r.swappedOwner },
                { "idtl", r.issueDetail }, { "rrg", r.requestedRefundGold }, { "rwi", r.returnedWrongItem },
                { "lr", r.lostReason }, { "rr", r.refundReason }, { "rp", r.sellerReply },
                { "dc", r.disputeCaseId }, { "dw", r.disputeWinner }, { "dv", r.disputeVerdict }, { "rg", r.refundedGold },
                { "lg", logArr }
            });
        }
        return { { "nextId", g_nextReceiptId }, { "receipts", arr }, { "strikes", json(g_storeStrikes) } };
    }

    void Load(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_nextReceiptId = std::max(1u, a_j.value("nextId", 1u));
        if (a_j.contains("strikes") && a_j["strikes"].is_object()) {
            for (const auto& [k, v] : a_j["strikes"].items()) {
                if (v.is_number_integer()) g_storeStrikes[k] = v.get<int>();
            }
        }
        if (a_j.contains("receipts") && a_j["receipts"].is_array()) {
            for (const auto& x : a_j["receipts"]) {
                if (!x.is_object()) continue;
                Receipt r;
                r.id = x.value("id", 0u);
                if (!r.id) continue;
                r.channel = Util::JStr(x, "ch", "store");
                r.seller = Util::JStr(x, "s");
                r.sellerRole = Util::JStr(x, "sr", "personal");
                r.businessName = Util::JStr(x, "bn");
                r.businessSlug = Util::JStr(x, "bs");
                r.storeSlug = Util::JStr(x, "ss");
                r.buyer = Util::JStr(x, "b");
                r.buyerIsPlayer = x.value("bp", false);
                r.sellerIsPlayer = x.value("sp", false);
                const auto rawForm = x.value("f", 0u);
                RE::FormID resolved = rawForm;
                if (a_intfc && rawForm) a_intfc->ResolveFormID(rawForm, resolved);
                r.form = resolved;
                r.item = Util::JStr(x, "it");
                r.kind = Util::JStr(x, "k", "thing");
                r.qty = std::max(1, x.value("q", 1));
                r.unitPrice = std::max(1, x.value("up", 1));
                r.totalGold = std::max(1, x.value("tg", r.qty * r.unitPrice));
                r.originHold = Util::JStr(x, "oh");
                r.destHold = Util::JStr(x, "dh");
                r.etaDays = std::clamp(x.value("ed", 1), 0, 5);
                r.orderedDay = x.value("od", 0.0);
                r.etaDay = x.value("et", 0.0);
                r.resolvedDay = x.value("rd", 0.0);
                r.ms = x.value("ms", std::int64_t{ 0 });
                r.status = Util::JStr(x, "st", "delivered");
                r.deliveredQty = x.value("dq", r.status == "delivered" ? r.qty : 0);
                r.missingQty = x.value("mq", 0);
                r.issueKind = Util::JStr(x, "ik");
                const auto rawRecForm = x.value("rf", 0u);
                RE::FormID resolvedRec = rawRecForm;
                if (a_intfc && rawRecForm) a_intfc->ResolveFormID(rawRecForm, resolvedRec);
                r.receivedForm = resolvedRec;
                r.receivedItem = Util::JStr(x, "ri");
                r.receivedQty = x.value("rq", 0);
                r.swappedOwner = Util::JStr(x, "so");
                r.issueDetail = Util::JStr(x, "idtl");
                r.requestedRefundGold = x.value("rrg", 0);
                r.returnedWrongItem = x.value("rwi", false);
                r.lostReason = Util::JStr(x, "lr");
                r.refundReason = Util::JStr(x, "rr");
                r.sellerReply = Util::JStr(x, "rp");
                r.disputeCaseId = x.value("dc", 0u);
                r.disputeWinner = Util::JStr(x, "dw");
                r.disputeVerdict = Util::JStr(x, "dv");
                r.refundedGold = x.value("rg", 0);
                if (x.contains("lg") && x["lg"].is_array()) {
                    for (const auto& e : x["lg"]) {
                        if (e.is_array() && e.size() >= 2) r.log.push_back({ e[0].get<double>(), e[1].get<std::string>() });
                    }
                }
                if (r.status == "refund_requested" && !r.sellerIsPlayer) r.npcReplyAt = Clock::now() + std::chrono::seconds(20);
                g_nextReceiptId = std::max(g_nextReceiptId, r.id + 1);
                g_receipts.push_back(std::move(r));
            }
        }
    }

    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_receipts.clear();
        g_storeStrikes.clear();
        g_nextReceiptId = 1;
        g_nextTick = Clock::now() + std::chrono::seconds(8);
        g_nextNpcOrder = Clock::now() + std::chrono::seconds(90);
    }
}
