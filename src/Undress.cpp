#include "Oculory.h"

#include "PublicAPI.h"

#include <cmath>
#include <format>
#include <map>
#include <random>
#include <set>

// Taking something off for a reason (1.16.0; NSFW on and wcNsfwSelfies only). 1.13.0 to 1.15.0 took a piece or two off
// NPCs at random for undressed meme pictures and selfies, out of the player's sight, and hid it from SkyrimNet: followers
// seemed to strip for no reason and did nothing with it. Now nothing comes off unless the NPC has a reason of their own:
//
//  - Once in a selfie session (at most once a game day per NPC, and only now and then), the NPC is asked through
//    SkyrimNet (oculory_undress_decision, their character profile, where they are, who can see, what the selfie is of,
//    and what they wear, piece by piece, with the body slots each covers) whether they would take anything off for these
//    selfies, and if so which pieces, why, and for how many selfies. Most of the time the answer is no.
//  - Once they stand where the selfie is taken, before the pose, the pieces they chose come off by their slots, and what was in each slot is remembered (enchantment, tempering).
//    SkyrimNet sees the unequip events as usual (they are not hidden any more), and gets an event saying what came off,
//    what that leaves bare, and why. Phantasm then draws them as they are, and SkyrimNet's vision row describes that
//    (oculory_describe_look); the description goes to SkyrimNet as another event, so they know how they look.
//  - The selfies come within a minute (wcUndressSeconds); after the number they wanted, the session's end or a pause,
//    or that minute without one, everything goes back on in its own slot, and SkyrimNet is told.
//  - Saved with the game while it lasts: a load puts it all back on.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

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
    double GameDay()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }

    // The body slots (30 + bit) by what they mean to a reader.
    std::string SlotName(int a_slot)
    {
        switch (a_slot) {
        case 30: return "head";
        case 31: return "hair";
        case 32: return "body (the main outfit: torso and hips)";
        case 33: return "hands";
        case 34: return "forearms";
        case 35: return "neck jewellery";
        case 36: return "ring";
        case 37: return "feet";
        case 38: return "calves";
        case 39: return "shield";
        case 40: return "tail";
        case 41: return "long hair";
        case 42: return "circlet";
        case 43: return "ears";
        case 44: return "face or mouth";
        case 45: return "neck";
        case 46: return "chest outer layer or cape";
        case 47: return "back";
        case 48: return "misc";
        case 49: return "pelvis outer layer (skirt, loincloth)";
        case 52: return "underwear (pelvis)";
        case 53: return "legs outer";
        case 54: return "legs (stockings, leggings)";
        case 55: return "face alternate";
        case 56: return "chest underwear (bra, undershirt)";
        case 57: return "shoulders";
        case 58: return "arms inner";
        case 59: return "arms outer";
        default: return "slot " + std::to_string(a_slot);
        }
    }
    std::string SlotsOf(std::uint32_t a_mask)
    {
        std::string out;
        for (int b = 0; b < 32; ++b) {
            if (!(a_mask & (1u << b))) continue;
            out += (out.empty() ? "" : ", ") + std::to_string(30 + b) + " " + SlotName(30 + b);
        }
        return out;
    }

    struct Piece
    {
        RE::FormID armor = 0;
        std::string name;
        std::uint32_t mask = 0;
        RE::FormID enchantment = 0;
        float health = 1.0f;
    };
    struct Off
    {
        RE::FormID fid = 0;
        std::string name;
        std::vector<Piece> pieces;
        std::string reason, what, bare, look;
        int selfies = 1, taken = 0;
        Clock::time_point since{};
        std::uint32_t session = 0;
    };
    std::mutex g_mx;                          // all of it (the answers come on SkyrimNet's threads)
    std::map<RE::FormID, Off> g_off;          // who has something off now
    std::set<RE::FormID> g_pending;           // asked, no answer yet
    std::map<RE::FormID, Clock::time_point> g_askedAt;
    struct Decision
    {
        json answer;
        std::uint32_t session = 0;
        Clock::time_point at{};
    };
    std::map<RE::FormID, Decision> g_decided;   // answered yes: applied once they stand where the selfie is taken
    std::map<RE::FormID, double> g_asked;     // when each was last asked (game day)
    std::set<std::uint32_t> g_sessionsAsked;  // a session asks once
    std::atomic<bool> g_worldReady{ false };
    std::vector<RE::FormID> g_dressFromSave;  // in the save as undressed: dressed once the world is there

    struct Worn
    {
        RE::TESObjectARMO* armor;
        RE::ExtraDataList* list;
        std::uint32_t mask;
    };
    std::vector<Worn> WornOf(RE::Actor* a_actor)   // game thread
    {
        std::vector<Worn> out;
        auto inv = a_actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
        for (auto& [obj, data] : inv) {
            auto& entry = data.second;
            if (!entry || !entry->IsWorn()) continue;
            auto* armor = obj ? obj->As<RE::TESObjectARMO>() : nullptr;
            if (!armor) continue;
            RE::ExtraDataList* list = nullptr;
            if (entry->extraLists) {
                for (auto* x : *entry->extraLists) {
                    if (x && (x->HasType<RE::ExtraWorn>() || x->HasType<RE::ExtraWornLeft>())) {
                        list = x;
                        break;
                    }
                }
            }
            const char* n = armor->GetName();
            if (!n || !*n) continue;
            const auto mask = armor->GetSlotMask().underlying();
            if (mask == (1u << 1)) continue;   // a wig (hair only) is no clothing
            out.push_back({ armor, list, mask });
        }
        return out;
    }

    std::string Join(const std::vector<std::string>& a_list)
    {
        std::string out;
        for (std::size_t i = 0; i < a_list.size(); ++i) out += (i == 0 ? "" : i + 1 == a_list.size() ? " and " : ", ") + a_list[i];
        return out;
    }

    // Tells SkyrimNet (those near hear of it; the NPC most of all). Any thread.
    void Tell(RE::FormID a_fid, const std::string& a_text)
    {
        if (!PublicRegisterEvent || !SkyNet::Available()) return;
        PublicRegisterEvent("persistent_generic", a_text.c_str(), a_fid, 0, nullptr, 0);
    }

    void WriteBack(Off& a_off, RE::Actor* a_actor, const char* a_why)   // game thread: everything back in its slot
    {
        auto* mgr = RE::ActorEquipManager::GetSingleton();
        std::vector<std::string> names;
        if (a_actor && mgr) {
            auto inv = a_actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
            for (const auto& p : a_off.pieces) {
                auto* armor = RE::TESForm::LookupByID<RE::TESObjectARMO>(p.armor);
                if (!armor) continue;
                const auto it = inv.find(armor);
                if (it == inv.end() || it->second.first <= 0) continue;   // given away or sold meanwhile
                RE::ExtraDataList* list = nullptr;
                if (it->second.second && it->second.second->extraLists) {
                    for (auto* x : *it->second.second->extraLists) {
                        if (!x) continue;
                        const auto* e = x->GetByType<RE::ExtraEnchantment>();
                        const auto* h = x->GetByType<RE::ExtraHealth>();
                        if ((e && e->enchantment ? e->enchantment->GetFormID() : 0) == p.enchantment && std::abs((h ? h->health : 1.0f) - p.health) < 0.001f) {
                            list = x;
                            break;
                        }
                    }
                }
                mgr->EquipObject(a_actor, armor, list, 1, nullptr, false, false, true, true);
                names.push_back(p.name);
            }
        }
        logger::info("Undress: {} puts {} back on ({})", a_off.name, names.empty() ? std::string("nothing") : Join(names), a_why);
        if (!names.empty()) Tell(a_off.fid, a_off.name + " puts " + Join(names) + " back on (" + a_why + ").");
    }

    // Game thread, g_mx held: the answer applied, once they stand where the selfie is taken (before the pose), if they
    // are still there and still in their session. Whether anything came off.
    bool Apply(RE::FormID a_fid, json a_answer, std::uint32_t a_session)
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_fid);
        if (!actor || !actor->Is3DLoaded() || actor->IsDead() || actor->IsInCombat() || !Selfies::Has(actor)) return false;
        const auto name = Util::GameText(actor->GetDisplayFullName());
        const auto worn = WornOf(actor);
        std::vector<int> ids;   // by id as asked; a name or a number in a string is taken too
        const json list = a_answer.contains("take_off") && a_answer["take_off"].is_array() ? a_answer["take_off"] : json::array();
        for (const auto& v : list) {
            if (v.is_number()) {
                ids.push_back(static_cast<int>(v.get<double>()));
            } else if (v.is_string()) {
                const auto text = Util::Lower(Util::Trim(v.get<std::string>()));
                int id = 0;
                if (!text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; })) id = std::stoi(text.substr(0, 3));
                for (std::size_t i = 0; !id && i < worn.size(); ++i) {
                    if (Util::Lower(Util::GameText(worn[i].armor->GetName())) == text) id = static_cast<int>(i + 1);
                }
                if (id) ids.push_back(id);
            }
        }
        const auto reason = Util::Trim(Util::JStr(a_answer, "reason"));
        if (ids.empty()) return false;
        if (reason.size() < 8) {   // no reason, no undressing
            logger::info("Undress: {} would take something off but gave no reason: nothing comes off", name);
            return false;
        }
        auto* mgr = RE::ActorEquipManager::GetSingleton();
        Off off;
        off.fid = a_fid;
        off.name = name;
        off.reason = reason;
        off.selfies = std::clamp(a_answer.contains("selfies") && a_answer["selfies"].is_number() ? static_cast<int>(a_answer["selfies"].get<double>()) : 1, 1, 4);
        off.since = Clock::now();
        off.session = a_session;
        std::vector<std::string> names, slots;
        std::uint32_t freed = 0;
        for (const int id : ids) {
            if (id < 1 || id > static_cast<int>(worn.size())) continue;
            const auto& w = worn[static_cast<std::size_t>(id - 1)];
            Piece p{ w.armor->GetFormID(), Util::GameText(w.armor->GetName()), w.mask, 0, 1.0f };
            if (w.list) {
                if (const auto* e = w.list->GetByType<RE::ExtraEnchantment>(); e && e->enchantment) p.enchantment = e->enchantment->GetFormID();
                if (const auto* h = w.list->GetByType<RE::ExtraHealth>()) p.health = h->health;
            }
            if (!mgr || !mgr->UnequipObject(actor, w.armor, w.list, 1, nullptr, false, false, true, true)) continue;
            freed |= w.mask;
            names.push_back(p.name);
            off.pieces.push_back(std::move(p));
        }
        if (off.pieces.empty()) return false;
        for (int b = 0; b < 32; ++b) {
            if (freed & (1u << b)) slots.push_back(SlotName(30 + b));
        }
        // What is still on, to say what is bare now.
        std::vector<std::string> still;
        for (const auto& w : WornOf(actor)) still.push_back(Util::GameText(w.armor->GetName()));
        off.what = Join(names);
        off.bare = Join(slots);
        Tell(a_fid, name + " takes off " + off.what + " (" + off.bare + ") for a few selfies: " + reason + ". " + name +
                        (still.empty() ? " is now wearing nothing at all." : " is now wearing only " + Join(still) + "."));
        logger::info("Undress: {} takes off {} ({}) for {} selfie(s): {}", name, off.what, off.bare, off.selfies, reason.substr(0, 200));
        g_off[a_fid] = std::move(off);
        // Phantasm draws them as they are now; the vision row says how they look, and they are told.
        const auto wearingNow = still.empty() ? std::string("nothing") : Join(still);
        auto describe = [a_fid, name, wearingNow](std::vector<std::uint8_t> a_rgba, int a_w, int a_h) {
            if (!SkyNet::Available() || !PublicSendCustomPromptToLLM || !PublicGetVersion || PublicGetVersion() < 8) return;   // pictures need 8+
            const auto jpg = Pictures::Jpeg(a_rgba.data(), a_w, a_h, 85);
            if (jpg.empty()) return;
            std::string off;
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_off.find(a_fid); it != g_off.end()) off = it->second.what;
            }
            const auto rowValue = Config::Get("wcVisionRow");
            auto row = rowValue.is_string() ? Util::Trim(rowValue.get<std::string>()) : std::string{};
            if (row.empty()) row = "vision";
            json ctx = { { "imageDataUrl", "data:image/jpeg;base64," + Screen::Base64Of(jpg) }, { "npc_name", name }, { "off", off },
                { "wearing", wearingNow }, { "nsfw", Flag("wcNsfw", false) } };
            PublicSendCustomPromptToLLM("oculory_describe_look", row.c_str(), Util::Dump(ctx).c_str(), [a_fid, name](const char* a_response, int a_success) {
                auto text = Util::Trim(a_response ? a_response : "");
                std::replace(text.begin(), text.end(), '\n', ' ');
                if (!a_success || text.empty()) return;
                if (text.size() > 600) text = text.substr(0, 600);
                {
                    std::scoped_lock lock(g_mx);
                    const auto it = g_off.find(a_fid);
                    if (it == g_off.end()) return;   // dressed again meanwhile
                    it->second.look = text;
                }
                logger::info("Undress: how {} looks now: {}", name, text.substr(0, 200));
                Tell(a_fid, "How " + name + " looks right now: " + text);
            });
        };
        // A moment first: the game puts the new look on their 3D a frame or more after the change.
        Util::Spawn("Undress look", [a_fid, describe = std::move(describe)]() mutable {
            std::this_thread::sleep_for(1500ms);
            Util::RunOnGameThread([a_fid, describe = std::move(describe)]() mutable {
                {
                    std::scoped_lock lock(g_mx);
                    if (!g_off.contains(a_fid)) return;   // dressed again already
                }
                Pictures::RenderLook(a_fid, std::move(describe));
            });
        });
        return true;
    }
}

namespace Undress
{
    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        Util::RunOnGameThread([a_ready]() {
            std::scoped_lock lock(g_mx);
            if (!a_ready) {   // a load coming: everything back on first
                for (auto& [fid, off] : g_off) WriteBack(off, RE::TESForm::LookupByID<RE::Actor>(fid), "a load");
                g_off.clear();
                g_pending.clear();
                g_decided.clear();
                g_sessionsAsked.clear();
                return;
            }
            for (const auto fid : g_dressFromSave) {   // saved while undressed
                if (const auto it = g_off.find(fid); it != g_off.end()) {
                    WriteBack(it->second, RE::TESForm::LookupByID<RE::Actor>(fid), "the game was loaded");
                    g_off.erase(it);
                }
            }
            g_dressFromSave.clear();
        });
    }

    void Consider(RE::Actor* a_actor, const std::string& a_subject, std::uint32_t a_session)
    {
        if (!a_actor || !Flag("wcNsfw", false) || !Flag("wcNsfwSelfies", true) || !Pictures::AdultNpc(a_actor)) return;
        if (!SkyNet::Available() || !PublicSendCustomPromptToLLM) return;
        const auto fid = a_actor->GetFormID();
        {
            std::scoped_lock lock(g_mx);
            if (!g_sessionsAsked.insert(a_session).second || g_off.contains(fid) || g_pending.contains(fid)) return;
            if (const auto it = g_asked.find(fid); it != g_asked.end() && GameDay() - it->second < Num("wcUndressAskDays", 1, 0, 30) && GameDay() >= it->second) return;
        }
        static std::mt19937 rng{ std::random_device{}() };
        if (std::uniform_int_distribution<int>(0, 99)(rng) >= Num("wcUndressAskChance", 35, 0, 100)) return;
        const auto worn = WornOf(a_actor);
        if (worn.empty()) return;
        json pieces = json::array();
        for (std::size_t i = 0; i < worn.size(); ++i) {
            pieces.push_back({ { "id", static_cast<int>(i + 1) }, { "name", Util::GameText(worn[i].armor->GetName()) }, { "slots", SlotsOf(worn[i].mask) } });
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        json nearby = json::array();
        bool playerSees = false;
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& h : lists->highActorHandles) {
                auto b = h.get();
                if (Util::Gone(b.get()) || b.get() == a_actor || b->IsDead() || b->GetPosition().GetDistance(a_actor->GetPosition()) > 1500.0f) continue;
                const char* n = b->GetDisplayFullName();
                if (n && *n && nearby.size() < 8) nearby.push_back(Util::GameText(n));
            }
        }
        if (player && player->GetPosition().GetDistance(a_actor->GetPosition()) < 2000.0f) playerSees = Pictures::InSightOfPlayer(a_actor);
        const auto uuid = PublicFormIDToUUID ? PublicFormIDToUUID(fid) : 0;
        auto* loc = a_actor->GetCurrentLocation();
        json ctx = { { "npc_name", Util::GameText(a_actor->GetDisplayFullName()) }, { "npc_uuid", uuid }, { "player_name", Util::PlayerName() },
            { "place", loc && loc->GetName() ? Util::GameText(loc->GetName()) : std::string{} }, { "time", Eyes::When() }, { "subject", a_subject },
            { "pieces", pieces }, { "near", nearby }, { "player_near", player && player->GetPosition().GetDistance(a_actor->GetPosition()) < 1500.0f },
            { "player_sees", playerSees }, { "follower", a_actor->IsPlayerTeammate() } };
        {
            std::scoped_lock lock(g_mx);
            g_pending.insert(fid);
            g_askedAt[fid] = Clock::now();
            g_asked[fid] = GameDay();
        }
        const auto variantValue = Config::Get("wcVariant");
        auto variant = variantValue.is_string() ? Util::Trim(variantValue.get<std::string>()) : std::string{};
        if (variant.empty()) variant = "oculory_network";   // 2.0.8: Oculory's own row (was oculory_world_chat)
        logger::debug("Undress: asking whether {} would take anything off for these selfies", ctx.value("npc_name", std::string{}));
        const bool queued = PublicSendCustomPromptToLLM("oculory_undress_decision", variant.c_str(), Util::Dump(ctx).c_str(),
            [fid, a_session](const char* a_response, int a_success) {
                json answer = json::object();
                if (a_success && a_response) {
                    std::string text = a_response;
                    const auto open = text.find('{'), close = text.rfind('}');
                    if (open != std::string::npos && close != std::string::npos && close > open) {
                        try {
                            answer = json::parse(text.substr(open, close - open + 1));
                        } catch (...) {}
                    }
                }
                if (!answer.is_object()) answer = json::object();
                const bool yes = answer.contains("take_off") && answer["take_off"].is_array() && !answer["take_off"].empty();
                std::scoped_lock lock(g_mx);
                const bool waited = g_pending.erase(fid) > 0;
                if (!yes) {
                    logger::info("Undress: the NPC keeps everything on{}", Util::JStr(answer, "reason").empty() ? std::string{} : " (" + Util::JStr(answer, "reason").substr(0, 160) + ")");
                    return;
                }
                if (!waited) return;   // given up on meanwhile (they went on with their selfies)
                g_decided[fid] = Decision{ std::move(answer), a_session, Clock::now() };
            });
        if (!queued) {
            std::scoped_lock lock(g_mx);
            g_pending.erase(fid);
        }
    }

    int Prepare(RE::Actor* a_actor, std::uint32_t a_session)
    {
        if (!a_actor) return 0;
        const auto fid = a_actor->GetFormID();
        const auto now = Clock::now();
        std::scoped_lock lock(g_mx);
        if (g_pending.contains(fid)) {
            const auto it = g_askedAt.find(fid);
            if (it != g_askedAt.end() && now - it->second < 12s) return 1;   // a moment more for their answer
            g_pending.erase(fid);                                            // too slow: they go on dressed as they are
            logger::info("Undress: no answer in time; the selfies go on as they are");
            return 0;
        }
        const auto it = g_decided.find(fid);
        if (it == g_decided.end()) return 0;
        auto d = std::move(it->second);
        g_decided.erase(it);
        if (d.session != a_session || now - d.at > 90s) return 0;
        return Apply(fid, std::move(d.answer), a_session) ? 2 : 0;
    }

    bool Active(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        std::scoped_lock lock(g_mx);
        return g_off.contains(a_actor->GetFormID());
    }

    std::string What(RE::Actor* a_actor)
    {
        if (!a_actor) return {};
        std::scoped_lock lock(g_mx);
        const auto it = g_off.find(a_actor->GetFormID());
        return it == g_off.end() ? std::string{} : it->second.what + " (" + it->second.bare + ")";
    }

    std::string Look(RE::Actor* a_actor)
    {
        if (!a_actor) return {};
        std::scoped_lock lock(g_mx);
        const auto it = g_off.find(a_actor->GetFormID());
        return it == g_off.end() ? std::string{} : it->second.look;
    }

    void Shot(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        std::scoped_lock lock(g_mx);
        const auto it = g_off.find(a_actor->GetFormID());
        if (it == g_off.end() || ++it->second.taken < it->second.selfies) return;
        WriteBack(it->second, a_actor, "the selfies are done");
        g_off.erase(it);
    }

    void Dress(RE::Actor* a_actor, const char* a_why)
    {
        if (!a_actor) return;
        std::scoped_lock lock(g_mx);
        const auto it = g_off.find(a_actor->GetFormID());
        if (it == g_off.end()) return;
        WriteBack(it->second, a_actor, a_why);
        g_off.erase(it);
    }

    void Tick()
    {
        if (!g_worldReady.load()) return;
        const auto now = Clock::now();
        const auto limit = std::chrono::seconds(Num("wcUndressSeconds", 60, 20, 600));
        std::scoped_lock lock(g_mx);
        for (auto it = g_off.begin(); it != g_off.end();) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
            const bool gone = !actor || !actor->Is3DLoaded();
            // a minute for the first undressed selfie; then a minute for each one after it
            const bool late = now - it->second.since > limit * (1 + it->second.taken);
            const bool fight = actor && actor->IsInCombat();
            if (gone || late || fight || (actor && !Selfies::Has(actor) && now - it->second.since > 5s)) {
                WriteBack(it->second, actor, gone ? "they left" : fight ? "a fight" : late ? "the time ran out" : "the selfies are over");
                it = g_off.erase(it);
            } else {
                ++it;
            }
        }
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json out = json::array();
        for (const auto& [fid, off] : g_off) {
            json pieces = json::array();
            for (const auto& p : off.pieces) pieces.push_back({ p.armor, p.name, p.mask, p.enchantment, p.health });
            out.push_back({ { "fid", fid }, { "name", off.name }, { "pieces", pieces } });
        }
        return out;
    }

    void Load(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        std::scoped_lock lock(g_mx);
        g_off.clear();
        g_dressFromSave.clear();
        if (!a_j.is_array()) return;
        for (const auto& e : a_j) {
            RE::FormID fid = e.value("fid", 0u), resolved = 0;
            if (!fid || !a_intfc || !a_intfc->ResolveFormID(fid, resolved) || !resolved) continue;
            Off off;
            off.fid = resolved;
            off.name = e.value("name", std::string{});
            for (const auto& p : e.value("pieces", json::array())) {
                if (!p.is_array() || p.size() != 5) continue;
                RE::FormID a = p[0].get<RE::FormID>(), ra = 0, en = p[3].get<RE::FormID>(), ren = 0;
                if (!a_intfc->ResolveFormID(a, ra) || !ra) continue;
                if (en && !a_intfc->ResolveFormID(en, ren)) ren = 0;
                off.pieces.push_back({ ra, p[1].get<std::string>(), p[2].get<std::uint32_t>(), ren, p[4].get<float>() });
            }
            if (off.pieces.empty()) continue;
            g_dressFromSave.push_back(resolved);
            g_off[resolved] = std::move(off);
        }
    }

    void Revert()
    {
        std::scoped_lock lock(g_mx);
        g_off.clear();
        g_pending.clear();
        g_decided.clear();
        g_asked.clear();
        g_sessionsAsked.clear();
        g_dressFromSave.clear();
    }

    std::string Status()
    {
        std::scoped_lock lock(g_mx);
        if (g_off.empty()) return "nobody has anything off";
        std::string out;
        for (const auto& [fid, off] : g_off) out += (out.empty() ? "" : "; ") + off.name + ": " + off.what + " off (" + off.reason.substr(0, 80) + ")";
        return out;
    }
}
