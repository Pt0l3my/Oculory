#include "Oculory.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <mutex>
#include <optional>
#include <regex>
#include <string>
#include <vector>

// Meetings & Scheduling (2.8.5, Meetings.cpp): NPCs can be told in Whispers, chat, or via /meet (and SkyBook's Meet up
// button) to step outside, come to you, or meet at a named Skyrim venue at a specific time.
//  - Zero .esp required: uses live interior->exterior ExtraTeleport door lookup, TESObjectCELL / map-marker venue
//    resolution, distance-based game-clock travel timing, MoveTo door staging, and Actor.PathToReference walking.
//  - Co-save persisted (survives save/load via WorldChat::OnSave/OnLoad with FormID resolution).
//  - Optional IntelEngine bridge: when IntelEngine.esp is loaded, future named-place meetings can delegate cleanly to
//    IntelEngine_Schedule.RequestPlayerMeeting while falling back seamlessly to Oculory's native engine when absent.

namespace
{
    using Clock = Util::PlayClock;
    using namespace std::chrono_literals;

    struct Meeting
    {
        std::uint32_t id = 0;
        std::string who;
        std::string key;
        RE::FormID actorFid = 0;
        std::string place;
        std::string placeRaw;
        std::string whenText;
        double createdAt = 0.0;
        double departAt = 0.0;
        double meetAt = 0.0;
        double expireAt = 0.0;
        RE::FormID destRef = 0;
        RE::FormID destCell = 0;
        RE::NiPoint3 destPos{};
        bool hasDestPos = false;
        bool comeToPlayer = false;
        bool stepOutside = false;
        bool intelDelegated = false;
        std::string state = "scheduled";   // scheduled | traveling | waiting | met | missed | cancelled
        bool sentDepart = false;
        bool sentArrive = false;
        RE::ObjectRefHandle marker;
        Clock::time_point lastPath{};
    };

    std::mutex g_mx;
    std::vector<Meeting> g_meetings;
    std::uint32_t g_nextId = 1;
    Clock::time_point g_nextTick{};

    double GameDays()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }

    std::string FormatGameClock(double a_days)
    {
        const double frac = a_days - std::floor(a_days);
        const int totalMin = static_cast<int>(std::lround(std::clamp(frac, 0.0, 0.9999) * 24.0 * 60.0));
        const int h = (totalMin / 60) % 24;
        const int m = totalMin % 60;
        return std::format("{:02d}:{:02d}", h, m);
    }

    std::string FormatEta(double a_nowDays, double a_targetDays)
    {
        const double hrs = (a_targetDays - a_nowDays) * 24.0;
        if (hrs <= 0.05) return "now";
        if (hrs < 1.0) return std::format("in {} min", std::max(1, static_cast<int>(std::lround(hrs * 60.0))));
        if (hrs < 24.0) return std::format("in {:.1f} h ({})", hrs, FormatGameClock(a_targetDays));
        return std::format("in {:.1f} d ({})", hrs / 24.0, FormatGameClock(a_targetDays));
    }

    void DropMarker(RE::ObjectRefHandle& a_h)
    {
        if (auto ref = a_h.get()) {
            ref->Disable();
            ref->SetDelete(true);
        }
        a_h.reset();
    }

    RE::ObjectRefHandle PlaceMarker(RE::TESObjectREFR* a_near, const RE::NiPoint3& a_at)
    {
        auto* xmarker = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000003B);   // XMarker (Skyrim.esm)
        if (!xmarker || !a_near) return {};
        auto ref = a_near->PlaceObjectAtMe(xmarker, false);
        if (!ref) return {};
        ref->SetPosition(a_at);
        return ref->GetHandle();
    }

    bool PathTo(RE::Actor* a_actor, RE::TESObjectREFR* a_target, float a_speed = 0.7f)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm || !a_actor || !a_target) return false;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);
        if (!self.IsObject()) return false;
        auto obj = self.GetObject();
        if (!obj) return false;
        auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(a_target), float{ std::clamp(a_speed, 0.0f, 1.0f) });
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        return vm->DispatchMethodCall(obj, "PathToReference", args, none);
    }

    RE::Actor* FindActor(const std::string& a_name, RE::FormID a_hint = 0)
    {
        if (a_hint) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(a_hint); a && !a->IsDead()) return a;
        }
        const auto info = WorldChat::Who(a_name);
        if (info.ref) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(info.ref); a && !a->IsDead()) return a;
        }
        const auto key = Util::Lower(Util::Trim(a_name));
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) return nullptr;
        RE::Actor* best = nullptr;
        const auto scan = [&](const RE::BSTArray<RE::ActorHandle>& arr) {
            for (const auto& h : arr) {
                auto a = h.get();
                if (!a || a->IsPlayerRef() || a->IsDead()) continue;
                if (info.base && a->GetActorBase() && a->GetActorBase()->GetFormID() == info.base) {
                    best = a.get();
                    return;
                }
                const char* raw = a->GetDisplayFullName();
                if (raw && *raw && Util::Lower(Util::GameText(raw)) == key) {
                    best = a.get();
                    return;
                }
            }
        };
        scan(lists->highActorHandles);
        if (!best) scan(lists->middleHighActorHandles);
        if (!best) scan(lists->middleLowActorHandles);
        if (!best) scan(lists->lowActorHandles);
        return best;
    }

    struct ResolvedDest
    {
        std::string label;
        RE::FormID ref = 0;
        RE::FormID cell = 0;
        RE::NiPoint3 pos{};
        bool hasPos = false;
        bool comeToPlayer = false;
        bool stepOutside = false;
    };

    // Finds the exterior load door out of an interior cell (e.g., Ysolda's House -> Whiterun front doorstep).
    std::optional<ResolvedDest> FindExteriorDoor(RE::TESObjectCELL* a_interior, RE::Actor* a_player)
    {
        if (!a_interior || !a_interior->IsInteriorCell()) return std::nullopt;
        ResolvedDest best;
        float bestDist = 1.0e30f;
        a_interior->ForEachReference([&](RE::TESObjectREFR* ref) -> RE::BSContainer::ForEachResult {
            if (!ref) return RE::BSContainer::ForEachResult::kContinue;
            auto* xTel = ref->extraList.GetByType<RE::ExtraTeleport>();
            if (!xTel || !xTel->teleportData) return RE::BSContainer::ForEachResult::kContinue;
            auto linked = xTel->teleportData->linkedDoor.get();
            if (!linked || !linked->GetParentCell() || linked->GetParentCell()->IsInteriorCell()) return RE::BSContainer::ForEachResult::kContinue;
            const auto pos = xTel->teleportData->position;
            float d = 1.0e9f;
            if (a_player && a_player->GetParentCell() && !a_player->GetParentCell()->IsInteriorCell()) {
                d = a_player->GetPosition().GetDistance(pos);
            }
            if (!best.ref || d < bestDist) {
                bestDist = d;
                best.ref = linked->GetFormID();
                best.cell = linked->GetParentCell()->GetFormID();
                best.pos = pos;
                best.hasPos = true;
                best.comeToPlayer = true;
                best.stepOutside = true;
                const char* cname = a_interior->GetFullName();
                best.label = cname && *cname ? std::string("outside ") + Util::GameText(cname) : "outside";
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        if (!best.ref) return std::nullopt;
        return best;
    }

    // Finds a good interior entrance door or reference inside a target interior cell.
    RE::TESObjectREFR* FindCellAnchor(RE::TESObjectCELL* a_cell)
    {
        if (!a_cell) return nullptr;
        RE::TESObjectREFR* door = nullptr;
        RE::TESObjectREFR* fallback = nullptr;
        a_cell->ForEachReference([&](RE::TESObjectREFR* ref) -> RE::BSContainer::ForEachResult {
            if (!ref || ref->IsDisabled() || ref->IsDeleted()) return RE::BSContainer::ForEachResult::kContinue;
            if (auto* xTel = ref->extraList.GetByType<RE::ExtraTeleport>(); xTel && xTel->teleportData) {
                door = ref;
                return RE::BSContainer::ForEachResult::kStop;
            }
            if (!fallback && ref->GetBaseObject() && (ref->GetBaseObject()->Is(RE::FormType::Furniture) || ref->GetBaseObject()->Is(RE::FormType::Door))) {
                fallback = ref;
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return door ? door : fallback;
    }

    std::string CleanVenueQuery(std::string a_raw)
    {
        a_raw = Util::Trim(a_raw);
        while (!a_raw.empty() && (a_raw.back() == '.' || a_raw.back() == '!' || a_raw.back() == '?' || a_raw.back() == ',')) a_raw.pop_back();
        a_raw = Util::Trim(a_raw);
        const auto low = Util::Lower(a_raw);
        for (const char* p : { "at the ", "in the ", "by the ", "near the ", "outside the ", "to the ", "at ", "in ", "by ", "near ", "to " }) {
            if (low.starts_with(p) && a_raw.size() > std::strlen(p) + 2) {
                a_raw = Util::Trim(a_raw.substr(std::strlen(p)));
                break;
            }
        }
        return a_raw;
    }

    std::string PlayerPlaceName(RE::Actor* a_player)
    {
        if (!a_player) return "here";
        if (auto* cell = a_player->GetParentCell()) {
            if (const char* n = cell->GetFullName(); n && *n) return Util::GameText(n);
        }
        if (auto* loc = a_player->GetCurrentLocation()) {
            if (const char* n = loc->GetFullName(); n && *n) return Util::GameText(n);
        }
        return "here";
    }

    ResolvedDest ResolveDestination(const std::string& a_placeRaw, RE::Actor* a_npc, RE::Actor* a_player)
    {
        ResolvedDest out;
        const auto low = Util::Lower(Util::Trim(a_placeRaw));
        const bool wantsOutside = low.empty() || low == "outside" || low.find("front door") != std::string::npos ||
                                  low.find("step out") != std::string::npos || low.find("come out") != std::string::npos ||
                                  low == "outside your place" || low == "outside your house" || low == "doorstep";
        const bool wantsHere = low == "here" || low == "come here" || low == "my location" || low == "where i am";

        if (wantsOutside && a_npc && a_npc->GetParentCell() && a_npc->GetParentCell()->IsInteriorCell()) {
            if (auto door = FindExteriorDoor(a_npc->GetParentCell(), a_player)) return *door;
        }
        if (wantsOutside || wantsHere) {
            out.comeToPlayer = true;
            out.stepOutside = wantsOutside;
            if (a_player) {
                out.label = wantsOutside ? "outside" : PlayerPlaceName(a_player);
                if (auto* cell = a_player->GetParentCell()) out.cell = cell->GetFormID();
                out.pos = a_player->GetPosition();
                out.hasPos = true;
                out.ref = a_player->GetFormID();
            } else {
                out.label = "here";
            }
            return out;
        }

        const auto query = CleanVenueQuery(a_placeRaw);
        const auto qLow = Util::Lower(query);

        // "your place" / "home" -> NPC's current interior cell if indoors
        if ((qLow == "home" || qLow == "your place" || qLow == "your house" || qLow == "my place" || qLow == "my house") && a_npc) {
            if (auto* cell = a_npc->GetParentCell(); cell && cell->IsInteriorCell()) {
                if (auto* anchor = FindCellAnchor(cell)) {
                    out.ref = anchor->GetFormID();
                    out.cell = cell->GetFormID();
                    out.pos = anchor->GetPosition();
                    out.hasPos = true;
                    const char* n = cell->GetFullName();
                    out.label = n && *n ? Util::GameText(n) : query;
                    return out;
                }
            }
        }

        auto* dh = RE::TESDataHandler::GetSingleton();
        if (dh && qLow.size() >= 3) {
            // 1. Search interior/named TESObjectCELL records (inns, taverns, halls, keeps, shops, houses)
            RE::TESObjectCELL* bestCell = nullptr;
            int bestScore = 0;
            for (auto* cell : dh->GetFormArray<RE::TESObjectCELL>()) {
                if (!cell) continue;
                const char* fn = cell->GetFullName();
                if (!fn || !*fn) continue;
                const auto name = Util::GameText(fn);
                const auto nLow = Util::Lower(name);
                int score = 0;
                if (nLow == qLow || nLow == "the " + qLow || "the " + nLow == qLow) score = 100;
                else if (nLow.starts_with(qLow) || nLow.starts_with("the " + qLow)) score = 75;
                else if (nLow.find(qLow) != std::string::npos) score = 50;
                else continue;
                if (cell->IsInteriorCell()) score += 15;   // prefer interior venues (Bannered Mare, Dragonsreach, etc.)
                if (score > bestScore) bestScore = score, bestCell = cell;
            }
            if (bestCell) {
                if (auto* anchor = FindCellAnchor(bestCell)) {
                    out.ref = anchor->GetFormID();
                    out.cell = bestCell->GetFormID();
                    out.pos = anchor->GetPosition();
                    out.hasPos = true;
                    out.label = Util::GameText(bestCell->GetFullName());
                    return out;
                }
            }

            // 2. Search Tamriel & exterior worldspace map markers (Western Watchtower, Whiterun, Riverwood, etc.)
            RE::TESObjectREFR* bestMarker = nullptr;
            std::string bestLabel;
            bestScore = 0;
            for (auto* ws : dh->GetFormArray<RE::TESWorldSpace>()) {
                if (!ws || !ws->persistentCell) continue;
                ws->persistentCell->ForEachReference([&](RE::TESObjectREFR* ref) -> RE::BSContainer::ForEachResult {
                    if (!ref) return RE::BSContainer::ForEachResult::kContinue;
                    auto* mm = ref->extraList.GetByType<RE::ExtraMapMarker>();
                    if (!mm || !mm->mapData) return RE::BSContainer::ForEachResult::kContinue;
                    const char* mn = mm->mapData->locationName.GetFullName();
                    if (!mn || !*mn) return RE::BSContainer::ForEachResult::kContinue;
                    const auto name = Util::GameText(mn);
                    const auto nLow = Util::Lower(name);
                    int score = 0;
                    if (nLow == qLow || nLow == "the " + qLow || "the " + nLow == qLow) score = 100;
                    else if (nLow.starts_with(qLow) || nLow.starts_with("the " + qLow)) score = 75;
                    else if (nLow.find(qLow) != std::string::npos) score = 50;
                    else return RE::BSContainer::ForEachResult::kContinue;
                    if (ws->GetFormID() == 0x0000003C) score += 10;   // Tamriel
                    if (score > bestScore) bestScore = score, bestMarker = ref, bestLabel = name;
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            }
            if (bestMarker) {
                out.ref = bestMarker->GetFormID();
                if (auto* cell = bestMarker->GetParentCell()) out.cell = cell->GetFormID();
                out.pos = bestMarker->GetPosition();
                out.hasPos = true;
                out.label = bestLabel;
                return out;
            }
        }

        // Fallback: meet at player's current spot if destination wasn't recognized
        out.comeToPlayer = true;
        out.label = query.empty() ? PlayerPlaceName(a_player) : query;
        if (a_player) {
            if (auto* cell = a_player->GetParentCell()) out.cell = cell->GetFormID();
            out.pos = a_player->GetPosition();
            out.hasPos = true;
            out.ref = a_player->GetFormID();
        }
        return out;
    }

    // Parses natural time expressions ("now", "in 2 hours", "tonight", "at sunset", "tomorrow morning", "today 18:00").
    double ParseWhen(const std::string& a_when, double a_nowDays)
    {
        const auto low = Util::Lower(Util::Trim(a_when));
        if (low.empty() || low == "now" || low == "right now" || low == "soon" || low == "immediately" || low == "a moment" || low == "a minute" || low == "two minutes") {
            return a_nowDays;
        }
        const double dayStart = std::floor(a_nowDays);
        const double curHour = (a_nowDays - dayStart) * 24.0;
        const bool tomorrow = low.find("tomorrow") != std::string::npos;

        // "in N minutes / hours / days"
        static const std::regex kInNum(R"(in\s+(\d+|an?|one|two|three|four|five|six)\s*(min|minute|minutes|hr|hrs|hour|hours|day|days))");
        std::smatch m;
        if (std::regex_search(low, m, kInNum)) {
            const auto tok = m[1].str();
            double n = 1.0;
            if (tok == "two") n = 2.0;
            else if (tok == "three") n = 3.0;
            else if (tok == "four") n = 4.0;
            else if (tok == "five") n = 5.0;
            else if (tok == "six") n = 6.0;
            else if (std::isdigit(static_cast<unsigned char>(tok[0]))) n = std::stod(tok);
            const auto unit = m[2].str();
            if (unit.starts_with("min")) return a_nowDays + std::clamp(n, 1.0, 240.0) / (60.0 * 24.0);
            if (unit.starts_with("d")) return a_nowDays + std::clamp(n, 1.0, 7.0);
            return a_nowDays + std::clamp(n, 0.25, 48.0) / 24.0;
        }

        // Explicit clock hour: "18:00", "at 8 pm", "9am"
        static const std::regex kClock(R"((\d{1,2})(?::(\d{2}))?\s*(am|pm)?)");
        if (std::regex_search(low, m, kClock)) {
            const bool hasColon = m[2].matched;
            const bool hasAmPm = m[3].matched;
            if (hasColon || hasAmPm || low.find("at ") != std::string::npos) {
                int h = std::stoi(m[1].str());
                int min = hasColon ? std::stoi(m[2].str()) : 0;
                if (hasAmPm) {
                    const auto ap = m[3].str();
                    if (ap == "pm" && h < 12) h += 12;
                    if (ap == "am" && h == 12) h = 0;
                }
                h = std::clamp(h, 0, 23);
                min = std::clamp(min, 0, 59);
                const double targetHour = h + min / 60.0;
                double d = dayStart + (tomorrow ? 1.0 : 0.0) + targetHour / 24.0;
                if (!tomorrow && d <= a_nowDays + 0.01) d += 1.0;
                return d;
            }
        }

        auto targetClock = [&](double a_hour) {
            double d = dayStart + (tomorrow ? 1.0 : 0.0) + a_hour / 24.0;
            if (!tomorrow && d <= a_nowDays + 0.01) d += 1.0;
            return d;
        };
        if (low.find("dawn") != std::string::npos || low.find("sunrise") != std::string::npos) return targetClock(6.0);
        if (low.find("morning") != std::string::npos) return targetClock(8.0);
        if (low.find("noon") != std::string::npos || low.find("midday") != std::string::npos) return targetClock(12.0);
        if (low.find("afternoon") != std::string::npos) return targetClock(15.0);
        if (low.find("sunset") != std::string::npos || low.find("dusk") != std::string::npos || low.find("sundown") != std::string::npos) return targetClock(19.0);
        if (low.find("evening") != std::string::npos) return targetClock(20.0);
        if (low.find("tonight") != std::string::npos || low.find("night") != std::string::npos) {
            if (!tomorrow && curHour >= 19.0 && curHour < 23.0) return a_nowDays + 0.5 / 24.0;
            return targetClock(21.0);
        }
        if (low.find("midnight") != std::string::npos) return targetClock(24.0);
        if (tomorrow) return targetClock(10.0);
        return a_nowDays;
    }

    // Optional IntelEngine.esp bridge: delegates future named-place meetings to IntelEngine_Schedule.RequestPlayerMeeting.
    bool TryIntelEngine(RE::Actor* a_npc, const std::string& a_dest, const std::string& a_when)
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh || !dh->LookupModByName("IntelEngine.esp")) return false;
        auto* quest = RE::TESForm::LookupByEditorID<RE::TESQuest>("IntelEngine");
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!quest || !vm || !a_npc) return false;
        auto* policy = vm->GetObjectHandlePolicy();
        if (!policy) return false;
        const auto handle = policy->GetHandleForObject(quest->GetFormType(), quest);
        if (!handle || handle == policy->EmptyHandle()) return false;
        RE::BSTSmartPointer<RE::BSScript::Object> scriptObj;
        if (!vm->FindBoundObject(handle, "IntelEngine_Schedule", scriptObj) || !scriptObj) return false;
        auto* args = RE::MakeFunctionArguments(static_cast<RE::Actor*>(a_npc), RE::BSFixedString(a_dest), RE::BSFixedString(a_when), RE::BSFixedString("Schedule"));
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        const bool ok = vm->DispatchMethodCall(scriptObj, "RequestPlayerMeeting", args, none);
        if (ok) logger::info("Meetings: delegated {} @ '{}' ({}) to IntelEngine", Util::GameText(a_npc->GetDisplayFullName()), a_dest, a_when);
        return ok;
    }

    bool SamePlace(RE::Actor* a_a, RE::Actor* a_b)
    {
        if (!a_a || !a_b) return false;
        auto* ca = a_a->GetParentCell();
        auto* cb = a_b->GetParentCell();
        if (!ca || !cb) return false;
        if (ca == cb) return true;
        return !ca->IsInteriorCell() && !cb->IsInteriorCell() && a_a->GetWorldspace() == a_b->GetWorldspace();
    }

    void NotifyMeetChanged()
    {
        WorldChat::PushPage();
    }

    // Heuristic check for when an LLM forgot to emit a MEET: line even though the player asked to meet/step outside
    // and the NPC clearly agreed in their whisper.
    std::optional<std::pair<std::string, std::string>> InferFromConversation(const std::string& a_asked, const std::string& a_reply)
    {
        const auto q = Util::Lower(a_asked);
        const auto r = Util::Lower(a_reply);
        // Check if player asked them to come out / come over / meet somewhere
        const bool askOut = q.find("come out") != std::string::npos || q.find("step out") != std::string::npos ||
                            q.find("come outside") != std::string::npos || q.find("meet me outside") != std::string::npos ||
                            q.find("front door") != std::string::npos;
        const bool askMeet = askOut || q.find("meet me") != std::string::npos || q.find("come here") != std::string::npos ||
                             q.find("come over") != std::string::npos || q.find("meet at") != std::string::npos ||
                             q.find("meet up") != std::string::npos;
        if (!askMeet) return std::nullopt;
        // Skip obvious refusals
        for (const char* no : { "can't", "cannot", "won't", "busy right now", "not now", "no thanks", "leave me alone", "stay away", "forget it", "too busy" }) {
            if (r.find(no) != std::string::npos) return std::nullopt;
        }
        const bool agrees = r.find("stepping out") != std::string::npos || r.find("coming out") != std::string::npos ||
                            r.find("on my way") != std::string::npos || r.find("be right") != std::string::npos ||
                            r.find("see you there") != std::string::npos || r.find("meet you") != std::string::npos ||
                            r.find("give me") != std::string::npos || r.find("front door") != std::string::npos ||
                            r.find("head over") != std::string::npos || r.find("i'll be there") != std::string::npos ||
                            r.find("sure") != std::string::npos || r.find("alright") != std::string::npos ||
                            r.find("fine") != std::string::npos || r.find("wait for me") != std::string::npos;
        if (!agrees) return std::nullopt;
        if (askOut) return std::pair<std::string, std::string>{ "outside", "now" };

        // Try to pull "at <place>" from player's message
        std::string place = "here";
        std::string when = "now";
        static const std::regex kAt(R"(\bat\s+(?:the\s+)?([a-z][a-z'\-\s]{2,36}))");
        std::smatch m;
        if (std::regex_search(q, m, kAt)) {
            place = Util::Trim(m[1].str());
            for (const char* cut : { " tonight", " tomorrow", " at ", " in ", " dawn", " dusk", " sunset", " noon", " morning", " evening", " midnight", " now" }) {
                if (const auto pos = place.find(cut); pos != std::string::npos) {
                    when = Util::Trim(place.substr(pos));
                    place = Util::Trim(place.substr(0, pos));
                    break;
                }
            }
        }
        if (when == "now") {
            for (const char* tw : { "tomorrow morning", "tomorrow evening", "tomorrow night", "tomorrow", "tonight", "at sunset", "at dusk", "at dawn", "at noon", "at midnight", "this evening" }) {
                if (q.find(tw) != std::string::npos) {
                    when = tw;
                    break;
                }
            }
            static const std::regex kIn(R"(in\s+\d+\s*(?:min|minute|minutes|hour|hours|hr|hrs))");
            if (std::regex_search(q, m, kIn)) when = m[0].str();
        }
        return std::pair<std::string, std::string>{ place, when };
    }
}

namespace Meetings
{
    std::string Schedule(const std::string& a_who, const std::string& a_place, const std::string& a_when, bool a_announce)
    {
        auto who = Util::Trim(a_who);
        if (who.empty()) return "Meet whom?";
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* npc = FindActor(who);
        if (!npc) return who + " could not be found in Skyrim right now.";
        if (npc->IsDead()) return who + " is dead.";
        if (const char* raw = npc->GetDisplayFullName(); raw && *raw) who = Util::GameText(raw);

        const double now = GameDays();
        const double meetAt = ParseWhen(a_when, now);
        const auto dest = ResolveDestination(a_place, npc, player);
        const bool immediate = meetAt <= now + (5.0 / (60.0 * 24.0));

        // Estimate realistic travel duration in game days (near/doorstep: ~1 min; across Skyrim: 0.25–3.5 hours)
        double travelDays = 0.0;
        if (!immediate && !dest.stepOutside) {
            float dist = 12000.0f;
            if (dest.hasPos && SamePlace(npc, player)) dist = npc->GetPosition().GetDistance(dest.pos);
            travelDays = std::clamp(static_cast<double>(dist) / 35000.0, 0.20, 3.5) / 24.0;
        }
        const double departAt = immediate ? now : std::max(now, meetAt - travelDays);

        bool delegated = false;
        if (!immediate && !dest.comeToPlayer && !dest.label.empty()) {
            delegated = TryIntelEngine(npc, dest.label, a_when.empty() ? FormatGameClock(meetAt) : a_when);
        }

        Meeting m;
        m.who = who;
        m.key = Util::Lower(who);
        m.actorFid = npc->GetFormID();
        m.place = dest.label;
        m.placeRaw = a_place;
        m.whenText = a_when.empty() ? "now" : a_when;
        m.createdAt = now;
        m.departAt = departAt;
        m.meetAt = meetAt;
        m.expireAt = meetAt + 6.0 / 24.0;   // 6 game-hour grace window
        m.destRef = dest.ref;
        m.destCell = dest.cell;
        m.destPos = dest.pos;
        m.hasDestPos = dest.hasPos;
        m.comeToPlayer = dest.comeToPlayer;
        m.stepOutside = dest.stepOutside;
        m.intelDelegated = delegated;
        m.state = immediate ? "traveling" : "scheduled";

        {
            std::scoped_lock lock(g_mx);
            // Replace any active meeting with this same NPC
            for (auto& old : g_meetings) {
                if (old.key == m.key && (old.state == "scheduled" || old.state == "traveling" || old.state == "waiting")) {
                    DropMarker(old.marker);
                    old.state = "cancelled";
                }
            }
            m.id = g_nextId++;
            g_meetings.push_back(m);
            while (g_meetings.size() > 30) {
                DropMarker(g_meetings.front().marker);
                g_meetings.erase(g_meetings.begin());
            }
        }

        const auto eta = FormatEta(now, meetAt);
        const auto msg = std::format("Meeting arranged with {} at {} ({}{}).",
            who, m.place, eta, delegated ? ", via IntelEngine" : "");
        logger::info("Meetings: {}", msg);
        Activity::Note(who, std::format("agreed to meet {} at {} ({})", Util::PlayerName(), m.place, eta));
        OcEvents::NoteNamed(who, "meeting", std::format("{} agreed to meet {} at {} ({}).", who, Util::PlayerName(), m.place, eta));
        if (a_announce) Chat::System(msg);
        NotifyMeetChanged();
        return msg;
    }

    std::string Cancel(const std::string& a_whoOrId)
    {
        const auto q = Util::Lower(Util::Trim(a_whoOrId));
        std::string found;
        RE::FormID fid = 0;
        {
            std::scoped_lock lock(g_mx);
            for (auto& m : g_meetings) {
                if (m.state != "scheduled" && m.state != "traveling" && m.state != "waiting") continue;
                if (m.key == q || std::to_string(m.id) == q) {
                    DropMarker(m.marker);
                    m.state = "cancelled";
                    found = m.who;
                    fid = m.actorFid;
                    break;
                }
            }
        }
        if (found.empty()) return "No active meeting found for '" + a_whoOrId + "'.";
        if (auto* a = FindActor(found, fid)) a->EvaluatePackage(true, false);
        NotifyMeetChanged();
        return "Cancelled meeting with " + found + ".";
    }

    // Strips any trailing "MEET: <place> | <when>" line from a whisper answer and schedules the meeting on the game thread.
    void FromWhisper(const std::string& a_who, const std::string& a_asked, std::string& a_reply)
    {
        if (a_who.empty() || a_reply.empty()) return;
        std::string place, when;
        bool matched = false;
        std::vector<std::string> kept;
        std::size_t pos = 0;
        while (pos <= a_reply.size()) {
            const auto nl = a_reply.find('\n', pos);
            const auto line = nl == std::string::npos ? a_reply.substr(pos) : a_reply.substr(pos, nl - pos);
            const auto trimmed = Util::Trim(line);
            const auto low = Util::Lower(trimmed);
            if (low.starts_with("meet:")) {
                auto rest = Util::Trim(trimmed.substr(5));
                const auto bar = rest.find('|');
                if (bar != std::string::npos) {
                    place = Util::Trim(rest.substr(0, bar));
                    when = Util::Trim(rest.substr(bar + 1));
                } else {
                    place = rest;
                    when = "now";
                }
                if (!place.empty() && Util::Lower(place) != "none") matched = true;
            } else {
                kept.push_back(line);
            }
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
        if (matched) {
            std::string rebuilt;
            for (const auto& k : kept) {
                if (!rebuilt.empty()) rebuilt += '\n';
                rebuilt += k;
            }
            a_reply = Util::Trim(rebuilt);
        } else if (auto inferred = InferFromConversation(a_asked, a_reply)) {
            place = inferred->first;
            when = inferred->second;
            matched = true;
        }
        if (!matched) return;
        Util::RunOnGameThread([who = a_who, place, when]() {
            Schedule(who, place, when, true);
        });
    }

    // Parses "/meet <Name> [at <Place>] [when]" from the chatbox.
    void Command(const std::string& a_rest)
    {
        const auto rest = Util::Trim(a_rest);
        if (rest.empty()) {
            Chat::System("Usage: /meet <Name> [at <Place>] [now | in 2 hours | tonight | at sunset] — or /meetings, /cancelmeet <Name>");
            return;
        }
        const auto lower = Util::Lower(rest);
        std::string who;
        std::string tail;
        // Match against known World chat roster names first (supports multi-word names like "Jarl Balgruuf")
        for (const auto& p : WorldChat::People()) {
            const auto pn = Util::JStr(p, "name");
            const auto n = Util::Lower(pn);
            if (n.size() > who.size() && lower.starts_with(n) && (lower.size() == n.size() || lower[n.size()] == ' ')) {
                who = pn;
            }
        }
        if (who.empty()) {
            const auto sp = rest.find(' ');
            who = sp == std::string::npos ? rest : rest.substr(0, sp);
        }
        tail = rest.size() > who.size() ? Util::Trim(rest.substr(who.size())) : std::string{};
        std::string place = "outside";
        std::string when = "now";
        if (!tail.empty()) {
            const auto tLow = Util::Lower(tail);
            // Split place vs time keywords
            place = tail;
            for (const char* tw : { " tomorrow morning", " tomorrow evening", " tomorrow night", " tomorrow", " tonight", " at sunset", " at dusk", " at dawn", " at noon", " at midnight", " this evening", " in ", " now" }) {
                if (const auto idx = tLow.find(tw); idx != std::string::npos) {
                    when = Util::Trim(tail.substr(idx));
                    place = Util::Trim(tail.substr(0, idx));
                    break;
                }
            }
            if (place.empty()) place = "here";
        }
        Util::RunOnGameThread([who, place, when]() {
            Schedule(who, place, when, true);
        });
    }

    void ListCommand()
    {
        const double now = GameDays();
        std::vector<std::string> lines;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& m : g_meetings) {
                if (m.state != "scheduled" && m.state != "traveling" && m.state != "waiting") continue;
                lines.push_back(std::format("#{} {} at {} — {} ({})", m.id, m.who, m.place, m.state, FormatEta(now, m.meetAt)));
            }
        }
        if (lines.empty()) {
            Chat::System("No upcoming meetings. Whisper someone to come out or use /meet <Name> [at <Place>] [when].");
            return;
        }
        for (const auto& l : lines) Chat::System("Meeting: " + l);
    }

    void Tick()
    {
        const auto nowWall = Clock::now();
        if (nowWall < g_nextTick) return;
        g_nextTick = nowWall + 1500ms;

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return;
        const double nowDays = GameDays();

        struct Action
        {
            std::uint32_t id = 0;
            std::string who, place, whisper, eventText;
            bool changed = false;
        };
        std::vector<Action> actions;

        {
            std::scoped_lock lock(g_mx);
            for (auto& m : g_meetings) {
                if (m.state != "scheduled" && m.state != "traveling" && m.state != "waiting") continue;
                auto* npc = FindActor(m.who, m.actorFid);
                if (!npc || npc->IsDead()) {
                    DropMarker(m.marker);
                    m.state = "cancelled";
                    actions.push_back({ m.id, m.who, m.place, {}, {}, true });
                    continue;
                }
                m.actorFid = npc->GetFormID();

                // If IntelEngine owns the travel, just mirror completion when you meet them
                if (m.intelDelegated) {
                    if (SamePlace(npc, player) && npc->GetPosition().GetDistance(player->GetPosition()) < 360.0f && nowDays >= m.departAt) {
                        m.state = "met";
                        Ledger::Count("", "meetings_kept");
                        Ledger::Count(m.who, "meetings_kept");
                        actions.push_back({ m.id, m.who, m.place, {}, std::format("{} met {} at {}.", m.who, Util::PlayerName(), m.place), true });
                    } else if (nowDays >= m.expireAt) {
                        m.state = "missed";
                        actions.push_back({ m.id, m.who, m.place, {}, {}, true });
                    }
                    continue;
                }

                // 1. Scheduled -> Traveling
                if (m.state == "scheduled" && nowDays >= m.departAt) {
                    m.state = "traveling";
                    std::string wh;
                    if (!m.sentDepart && (m.meetAt - m.createdAt) > 0.06) {
                        m.sentDepart = true;
                        wh = "Heading over to " + m.place + " now.";
                    }
                    actions.push_back({ m.id, m.who, m.place, wh, {}, true });
                }

                // 2. Traveling -> Move/Walk to destination -> Waiting
                if (m.state == "traveling") {
                    const bool playerAtDest = m.destCell && player->GetParentCell() && player->GetParentCell()->GetFormID() == m.destCell;
                    const bool timeToArrive = nowDays >= m.meetAt || (playerAtDest && nowDays >= m.meetAt - 0.5 / 24.0);
                    if (m.comeToPlayer) {
                        // Step out of interior door if NPC is indoors and player is outdoors/elsewhere
                        if (npc->GetParentCell() && npc->GetParentCell()->IsInteriorCell() && !SamePlace(npc, player)) {
                            if (auto door = FindExteriorDoor(npc->GetParentCell(), player); door && door->ref) {
                                if (auto* doorRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(door->ref)) {
                                    npc->MoveTo(doorRef);
                                    npc->SetPosition(door->pos, true);
                                    m.place = door->label;
                                }
                            } else {
                                const float yaw = player->GetAngleZ();
                                npc->MoveTo(player);
                                npc->SetPosition(player->GetPosition() + RE::NiPoint3{ std::sin(yaw), std::cos(yaw), 0.0f } * 260.0f, true);
                            }
                        } else if (!SamePlace(npc, player)) {
                            // Bring NPC into player's exterior/interior entrance or nearby
                            if (auto* pCell = player->GetParentCell(); pCell && pCell->IsInteriorCell()) {
                                if (auto* anchor = FindCellAnchor(pCell)) npc->MoveTo(anchor);
                                else npc->MoveTo(player);
                            } else {
                                const float yaw = player->GetAngleZ();
                                npc->MoveTo(player);
                                npc->SetPosition(player->GetPosition() + RE::NiPoint3{ std::sin(yaw), std::cos(yaw), 0.0f } * 340.0f, true);
                            }
                        }
                        // Now walk them up toward the player
                        if (SamePlace(npc, player)) {
                            const float d = npc->GetPosition().GetDistance(player->GetPosition());
                            if (d > 220.0f) {
                                DropMarker(m.marker);
                                const auto toNpc = npc->GetPosition() - player->GetPosition();
                                const float len = std::max(1.0f, toNpc.Length());
                                const auto stopAt = player->GetPosition() + toNpc * (150.0f / len);
                                m.marker = PlaceMarker(player, stopAt);
                                if (auto mr = m.marker.get()) PathTo(npc, mr.get(), d > 900.0f ? 0.9f : 0.65f);
                                m.lastPath = nowWall;
                            }
                        }
                        m.state = "waiting";
                        std::string wh;
                        if (!m.sentArrive) {
                            m.sentArrive = true;
                            wh = m.stepOutside ? "Just stepped outside — coming over to you." : "I'm here.";
                        }
                        actions.push_back({ m.id, m.who, m.place, wh, {}, true });
                    } else if (timeToArrive) {
                        auto* destObj = m.destRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(m.destRef) : nullptr;
                        const bool alreadyThere = m.destCell && npc->GetParentCell() && npc->GetParentCell()->GetFormID() == m.destCell;
                        if (!alreadyThere && destObj) {
                            npc->MoveTo(destObj);
                            if (m.hasDestPos) npc->SetPosition(m.destPos, true);
                        }
                        m.state = "waiting";
                        m.lastPath = nowWall;
                        if (SamePlace(npc, player) && npc->GetPosition().GetDistance(player->GetPosition()) > 220.0f) {
                            DropMarker(m.marker);
                            const auto toNpc = npc->GetPosition() - player->GetPosition();
                            const float len = std::max(1.0f, toNpc.Length());
                            m.marker = PlaceMarker(player, player->GetPosition() + toNpc * (150.0f / len));
                            if (auto mr = m.marker.get()) PathTo(npc, mr.get(), 0.7f);
                        }
                        std::string wh;
                        if (!m.sentArrive) {
                            m.sentArrive = true;
                            wh = std::format("I'm here at {}.", m.place);
                        }
                        actions.push_back({ m.id, m.who, m.place, wh, {}, true });
                    }
                }

                // 3. Waiting -> Met (when player approaches) or Missed (past 6h grace window)
                if (m.state == "waiting") {
                    if (SamePlace(npc, player) && npc->GetPosition().GetDistance(player->GetPosition()) <= 320.0f) {
                        DropMarker(m.marker);
                        m.state = "met";
                        Ledger::Count("", "meetings_kept");
                        Ledger::Count(m.who, "meetings_kept");
                        npc->EvaluatePackage(true, false);
                        actions.push_back({ m.id, m.who, m.place, {}, std::format("{} met {} at {}.", m.who, Util::PlayerName(), m.place), true });
                    } else if (nowDays >= m.expireAt) {
                        DropMarker(m.marker);
                        m.state = "missed";
                        npc->EvaluatePackage(true, false);
                        actions.push_back({ m.id, m.who, m.place, std::format("Waited for you at {}, heading back now.", m.place),
                            std::format("{} waited for {} at {} but they never showed up.", m.who, Util::PlayerName(), m.place), true });
                    } else if (nowWall - m.lastPath > 10s && npc->Is3DLoaded()) {
                        // Gently keep them walking toward the player/meeting spot while waiting
                        m.lastPath = nowWall;
                        if (m.comeToPlayer && SamePlace(npc, player) && npc->GetPosition().GetDistance(player->GetPosition()) > 360.0f) {
                            DropMarker(m.marker);
                            const auto toNpc = npc->GetPosition() - player->GetPosition();
                            const float len = std::max(1.0f, toNpc.Length());
                            m.marker = PlaceMarker(player, player->GetPosition() + toNpc * (150.0f / len));
                            if (auto mr = m.marker.get()) PathTo(npc, mr.get(), 0.7f);
                        } else if (!m.comeToPlayer && m.hasDestPos && m.destCell && npc->GetParentCell() &&
                                   npc->GetParentCell()->GetFormID() == m.destCell && npc->GetPosition().GetDistance(m.destPos) > 450.0f) {
                            DropMarker(m.marker);
                            m.marker = PlaceMarker(npc, m.destPos);
                            if (auto mr = m.marker.get()) PathTo(npc, mr.get(), 0.5f);
                        }
                    }
                }
            }
        }

        bool anyChanged = false;
        for (const auto& a : actions) {
            if (a.changed) anyChanged = true;
            if (!a.whisper.empty()) WorldChat::WhisperFromNpc(a.who, a.whisper);
            if (!a.eventText.empty()) {
                Activity::Note(a.who, a.eventText);
                OcEvents::NoteNamed(a.who, "meeting", a.eventText);
            }
        }
        if (anyChanged) NotifyMeetChanged();
    }

    std::string ForPrompt(const std::vector<std::string>& a_writers)
    {
        if (a_writers.empty()) return {};
        const double now = GameDays();
        std::string out;
        std::scoped_lock lock(g_mx);
        for (const auto& w : a_writers) {
            const auto k = Util::Lower(w);
            for (const auto& m : g_meetings) {
                if (m.key != k) continue;
                if (m.state != "scheduled" && m.state != "traveling" && m.state != "waiting") continue;
                if (!out.empty()) out += "\n";
                out += std::format("{} has a meeting arranged with {} at {} ({}, status: {}).",
                    m.who, Util::PlayerName(), m.place, FormatEta(now, m.meetAt), m.state);
            }
        }
        return out;
    }

    json Page()
    {
        const double now = GameDays();
        json arr = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& m : g_meetings) {
            if (m.state != "scheduled" && m.state != "traveling" && m.state != "waiting") continue;
            arr.push_back({ { "id", m.id }, { "who", m.who }, { "place", m.place }, { "when", m.whenText },
                { "eta", FormatEta(now, m.meetAt) }, { "clock", FormatGameClock(m.meetAt) },
                { "state", m.state }, { "intel", m.intelDelegated } });
        }
        return arr;
    }

    json Save()
    {
        json arr = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& m : g_meetings) {
            if (m.state != "scheduled" && m.state != "traveling" && m.state != "waiting") continue;
            arr.push_back({ { "id", m.id }, { "who", m.who }, { "af", m.actorFid }, { "place", m.place }, { "raw", m.placeRaw },
                { "when", m.whenText }, { "c", m.createdAt }, { "d", m.departAt }, { "m", m.meetAt }, { "e", m.expireAt },
                { "dr", m.destRef }, { "dc", m.destCell }, { "dp", { m.destPos.x, m.destPos.y, m.destPos.z } },
                { "hp", m.hasDestPos }, { "cp", m.comeToPlayer }, { "so", m.stepOutside }, { "ie", m.intelDelegated },
                { "st", m.state }, { "sd", m.sentDepart }, { "sa", m.sentArrive } });
        }
        return { { "next", g_nextId }, { "list", arr } };
    }

    void Load(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_nextId = std::max(1u, a_j.value("next", 1u));
        for (const auto& e : a_j.value("list", json::array())) {
            if (!e.is_object()) continue;
            Meeting m;
            m.id = e.value("id", g_nextId++);
            m.who = Util::JStr(e, "who");
            m.key = Util::Lower(m.who);
            const auto resolve = [&](RE::FormID id) {
                RE::FormID r = 0;
                return id && a_intfc && a_intfc->ResolveFormID(id, r) ? r : 0u;
            };
            m.actorFid = resolve(e.value("af", 0u));
            m.place = Util::JStr(e, "place");
            m.placeRaw = Util::JStr(e, "raw");
            m.whenText = Util::JStr(e, "when");
            m.createdAt = e.value("c", 0.0);
            m.departAt = e.value("d", 0.0);
            m.meetAt = e.value("m", 0.0);
            m.expireAt = e.value("e", 0.0);
            m.destRef = resolve(e.value("dr", 0u));
            m.destCell = resolve(e.value("dc", 0u));
            if (e.contains("dp") && e["dp"].is_array() && e["dp"].size() == 3) {
                m.destPos = { e["dp"][0].get<float>(), e["dp"][1].get<float>(), e["dp"][2].get<float>() };
            }
            m.hasDestPos = e.value("hp", false);
            m.comeToPlayer = e.value("cp", false);
            m.stepOutside = e.value("so", false);
            m.intelDelegated = e.value("ie", false);
            m.state = Util::JStr(e, "st", "scheduled");
            m.sentDepart = e.value("sd", false);
            m.sentArrive = e.value("sa", false);
            if (!m.who.empty()) g_meetings.push_back(std::move(m));
        }
    }

    void Clear()
    {
        std::scoped_lock lock(g_mx);
        for (auto& m : g_meetings) DropMarker(m.marker);
        g_meetings.clear();
        g_nextId = 1;
    }
}
