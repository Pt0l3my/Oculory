#include "Oculory.h"

#include "PublicAPI.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

// Showing the phone screen to others (2.8.5, ShowPhone.cpp):
//  1. Asked (player->NPC or NPC->NPC): Oculory.ShowPhone (when the asked NPC agrees or decides in dialogue) and
//     Oculory.AskToShowPhone (when an NPC asks another NPC to show something; if the asked NPC doesn't already invoke
//     ShowPhone, oculory_show_agree decides in-character whether they agree).
//  2. Autonomous initiative: free loaded World-chat NPCs near the player periodically decide to show fresh interesting
//     content (a selfie/photo, meme, World chat post, SkyTube short, or SkyBook page) to the player or another nearby
//     NPC, bring up the content, walk over, verbally notify them (direct_narration), and hold the phone out.
//  3. Live presentation (wcShowMinSeconds..wcShowMaxSeconds, default 10..30s):
//     - Displays the exact requested content cleanly on the live phone screen (LiveScreens::ShowContent / Page::Show).
//     - Extends the arm naturally (Poses::ArmUse::Show / ArmPose::HoldShow) so the screen faces perpendicularly at the
//       target's face (tracking live eye height, including 1st-person player camera or crouching/seated targets).
//     - Tracks distance closely (~85..115 units) via Actor.PathToReference when the target walks away or crowds close.
//     - Rotates the whole body naturally WITH LEGS via short navmesh pivot steps (PathToReference) + SetLookAt whenever
//       the target moves outside comfortable arm sweep — never robotically swiveling around the Z axis.

namespace
{
    using Clock = Util::PlayClock;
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
    float Flt(const char* a_key, float a_default, float a_lo, float a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<float>(v.get<double>()) : a_default, a_lo, a_hi);
    }
    Clock::duration Secs(float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); }

    std::string NameOf(RE::Actor* a_actor)
    {
        if (!a_actor) return {};
        if (a_actor->IsPlayerRef()) return Util::PlayerName();
        const char* n = a_actor->GetDisplayFullName();
        return n && *n ? Util::GameText(n) : std::string{};
    }

    bool Humanoid(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef() || a_actor->IsChild() || a_actor->IsDead()) return false;
        auto* race = a_actor->GetRace();
        auto* root = a_actor->Get3D(false);
        return race && race->HasKeywordString("ActorTypeNPC") && root && root->GetObjectByName("NPC R Hand [RHnd]") && root->GetObjectByName("NPC L Hand [LHnd]");
    }

    RE::NiPoint3 Flat(RE::NiPoint3 a_v)
    {
        a_v.z = 0.0f;
        const float len = std::hypot(a_v.x, a_v.y);
        return len > 1e-3f ? RE::NiPoint3{ a_v.x / len, a_v.y / len, 0.0f } : RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
    }
    float Dist2D(const RE::NiPoint3& a, const RE::NiPoint3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

    // Target's live viewing face / eye position (1st-person player camera eye pos when in 1st person, else head bone + eye offset).
    RE::NiPoint3 ViewerFace(RE::Actor* a_target)
    {
        if (!a_target) return {};
        if (a_target->IsPlayerRef()) {
            if (auto* cam = RE::PlayerCamera::GetSingleton(); cam && cam->IsInFirstPerson() && cam->cameraRoot) {
                const auto p = cam->cameraRoot->world.translate;
                if (std::isfinite(p.x + p.y + p.z) && p.GetDistance(a_target->GetPosition()) < 260.0f) return p;
            }
        }
        auto* root = a_target->Get3D(false);
        const float s = root ? std::clamp(root->world.scale, 0.5f, 2.0f) : 1.0f;
        return Eyes::Head(a_target) + RE::NiPoint3{ 0.0f, 0.0f, 3.0f * s };
    }

    // Papyrus Actor method helpers (zero .esp required)
    void CallActor(RE::Actor* a_actor, const char* a_fn, auto&&... a_args)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm || !a_actor) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);
        if (!self.IsObject()) return;
        auto obj = self.GetObject();
        if (!obj) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        vm->DispatchMethodCall(obj, a_fn, RE::MakeFunctionArguments(std::forward<decltype(a_args)>(a_args)...), none);
    }

    void DropMarker(RE::ObjectRefHandle& a_h)
    {
        if (auto ref = a_h.get()) {
            ref->Disable();
            ref->SetDelete(true);
        }
        a_h.reset();
    }

    RE::TESObjectREFR* EnsureMarker(RE::ObjectRefHandle& a_h, RE::Actor* a_near, const RE::NiPoint3& a_pos)
    {
        if (auto existing = a_h.get(); existing && !existing->IsDeleted()) {
            existing->SetPosition(a_pos);
            return existing.get();
        }
        auto* xmarker = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000003B);   // XMarker (Skyrim.esm)
        if (!xmarker || !a_near) return nullptr;
        auto ref = a_near->PlaceObjectAtMe(xmarker, false);
        if (!ref) return nullptr;
        ref->SetPosition(a_pos);
        a_h = ref->GetHandle();
        return ref.get();
    }

    void PathTo(RE::Actor* a_actor, RE::ObjectRefHandle& a_marker, const RE::NiPoint3& a_pos, float a_speed)
    {
        if (auto* m = EnsureMarker(a_marker, a_actor, a_pos)) {
            CallActor(a_actor, "PathToReference", static_cast<RE::TESObjectREFR*>(m), static_cast<float>(std::clamp(a_speed, 0.15f, 1.0f)));
        }
    }

    // 2.9.2: Native smooth backward stepping while keeping face toward target (no 180-deg spin away!)
    void KeepOffset(RE::Actor* a_actor, RE::Actor* a_target, float a_dist)
    {
        if (!a_actor || !a_target || a_actor->IsPlayerRef()) return;
        CallActor(a_actor, "KeepOffsetFromActor", static_cast<RE::Actor*>(a_target), 0.0f, static_cast<float>(a_dist), 0.0f, 0.0f, 0.0f, 180.0f, 28.0f, 10.0f);
    }

    void ClearKeepOffset(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);
        if (!self.IsObject()) return;
        auto obj = self.GetObject();
        if (!obj) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        vm->DispatchMethodCall(obj, "ClearKeepOffsetFromActor", RE::MakeFunctionArguments(), none);
    }

    void SetLook(RE::Actor* a_actor, RE::Actor* a_target)
    {
        if (!a_actor || !a_target || a_actor->IsPlayerRef()) return;
        CallActor(a_actor, "SetLookAt", static_cast<RE::TESObjectREFR*>(a_target), false);
    }

    void ClearLook(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);
        if (!self.IsObject()) return;
        auto obj = self.GetObject();
        if (!obj) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        vm->DispatchMethodCall(obj, "ClearLookAt", RE::MakeFunctionArguments(), none);
    }

    // ---- Content Resolution -----------------------------------------------------------------------------------------
    struct ResolvedContent
    {
        LiveScreens::ShowSpec spec;
        std::string summary;   // natural English description for direct_narration, SkyrimNet prompt & activity log
        std::string key;       // dedupe key so autonomous NPCs don't repeat the same item to the same viewer
    };

    std::vector<std::string> Tokens(const std::string& a_s)
    {
        static const std::set<std::string> kStop = { "the", "a", "an", "to", "of", "in", "on", "at", "for", "me", "my", "your", "their", "her", "his",
            "that", "this", "it", "show", "see", "look", "check", "out", "can", "you", "please", "phone", "resonator", "screen", "about", "from", "with" };
        std::vector<std::string> out;
        std::string cur;
        for (const char ch : Util::Lower(a_s)) {
            if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '\'') {
                cur.push_back(ch);
            } else {
                if (cur.size() >= 3 && !kStop.contains(cur)) out.push_back(cur);
                cur.clear();
            }
        }
        if (cur.size() >= 3 && !kStop.contains(cur)) out.push_back(cur);
        return out;
    }

    int ScoreMatch(const std::string& a_hay, const std::vector<std::string>& a_toks)
    {
        if (a_hay.empty() || a_toks.empty()) return 0;
        const auto low = Util::Lower(a_hay);
        int score = 0;
        for (const auto& t : a_toks) {
            if (low.find(t) != std::string::npos) score += 25;
        }
        return score;
    }

    // Finds a named person mentioned inside a content query (WorldChat roster or actor/target names).
    std::string MentionedPerson(const std::string& a_query, const std::string& a_actorName, const std::string& a_targetName)
    {
        const auto q = Util::Lower(a_query);
        if (q.empty()) return {};
        if (q.find("my ") != std::string::npos || q.starts_with("my ") || q.find("mine") != std::string::npos || q.find("myself") != std::string::npos ||
            q.find("your ") != std::string::npos || q.starts_with("your ")) {
            return a_actorName;
        }
        if (!a_targetName.empty()) {
            const auto tl = Util::Lower(a_targetName);
            const auto tfirst = tl.substr(0, tl.find(' '));
            if (q.find(tl) != std::string::npos || (tfirst.size() >= 4 && q.find(tfirst) != std::string::npos)) return a_targetName;
        }
        std::string best;
        for (const auto& row : WorldChat::Roster()) {
            const auto nl = Util::Lower(row.name);
            const auto first = nl.substr(0, nl.find(' '));
            if (q.find(nl) != std::string::npos) {
                if (row.name.size() > best.size()) best = row.name;
            } else if (best.empty() && first.size() >= 4 && q.find(first) != std::string::npos) {
                best = row.name;
            }
        }
        return best;
    }

    std::string ShortStillPath(const std::string& a_id)
    {
        if (a_id.empty() || !Util::IsLeafName(a_id)) return {};
        std::error_code ec;
        const auto picFile = "short_" + a_id + ".jpg";
        if (std::filesystem::exists(Pictures::FolderFs() / picFile, ec)) return picFile;
        const auto frame0 = Shorts::Folder() / a_id / "frame_000.jpg";
        if (std::filesystem::exists(frame0, ec)) return frame0.string();
        return {};
    }

    std::string ChannelLabel(const std::string& a_type)
    {
        const auto t = Util::Lower(a_type);
        if (t == "trade") return "Trade";
        if (t == "lfm") return "LFM";
        if (t == "recruit") return "Recruit";
        if (t == "news") return "News";
        if (t == "party") return "Party";
        if (t == "faction") return "Faction";
        return "World Chat";
    }

    ResolvedContent ResolveContent(const std::string& a_actorName, const std::string& a_targetName, const std::string& a_query,
        const std::string& a_kindHint, const std::set<std::string>* a_recentKeys = nullptr)
    {
        const auto qLow = Util::Lower(Util::Trim(a_query));
        const auto hint = Util::Lower(Util::Trim(a_kindHint));
        const auto toks = Tokens(a_query);
        const auto mentioned = MentionedPerson(a_query, a_actorName, a_targetName);

        const bool askProfile = hint == "profile" || qLow.find("skybook") != std::string::npos || qLow.find("profile") != std::string::npos || qLow.find(" page") != std::string::npos;
        const bool askShort = hint == "short" || qLow.find("short") != std::string::npos || qLow.find("skytube") != std::string::npos || qLow.find("video") != std::string::npos || qLow.find("clip") != std::string::npos;
        const bool askShop = hint == "shop" || qLow.find("flare") != std::string::npos || qLow.find("shop") != std::string::npos || qLow.find("adorn") != std::string::npos || qLow.find("badge") != std::string::npos;
        const bool askMeme = hint == "meme" || qLow.find("meme") != std::string::npos;
        const bool askSelfie = hint == "selfie" || qLow.find("selfie") != std::string::npos;
        const bool askPhoto = hint == "photo" || askSelfie || qLow.find("photo") != std::string::npos || qLow.find("pic") != std::string::npos || qLow.find("shot") != std::string::npos || qLow.find("snap") != std::string::npos || qLow.find("image") != std::string::npos;
        const bool askPost = hint == "post" || qLow.find("post") != std::string::npos || qLow.find("chat") != std::string::npos || qLow.find("message") != std::string::npos || qLow.find("wrote") != std::string::npos || qLow.find("said") != std::string::npos || qLow.find("trade") != std::string::npos || qLow.find("listing") != std::string::npos;

        struct Cand
        {
            int score = -1000;
            ResolvedContent rc;
        };
        std::vector<Cand> cands;
        const auto wasShown = [&](const std::string& k) { return a_recentKeys && a_recentKeys->contains(k); };

        // 1. SkyBook Profile
        if (askProfile || (!askShort && !askShop && !askMeme && !askPhoto && !askPost)) {
            const std::string whose = !mentioned.empty() ? mentioned : a_actorName;
            ResolvedContent rc;
            rc.spec.kind = "profile";
            rc.spec.title = "SkyBook";
            rc.spec.whose = whose;
            rc.summary = Util::Lower(whose) == Util::Lower(a_actorName) ? "their SkyBook page" : (whose + "'s SkyBook page");
            rc.key = "profile:" + Util::Lower(whose);
            int sc = askProfile ? 140 : 12;
            if (wasShown(rc.key)) sc -= 60;
            cands.push_back({ sc, std::move(rc) });
        }

        // 2. Selfies & Photos (Eyes::Of for actor, mentioned person, and recent photos across Eyes::List)
        {
            auto addPics = [&](const std::string& owner, int baseBonus) {
                const auto pics = Eyes::Of(owner);
                for (std::size_t i = 0; i < pics.size() && i < 12; ++i) {
                    const auto& p = pics[i];
                    if (p.file.empty()) continue;
                    const bool isSelfie = Util::Lower(p.id).find("selfie") != std::string::npos;
                    const int recency = std::max(0, 18 - static_cast<int>(i) * 3);
                    int sc = baseBonus + recency + ScoreMatch(owner + " " + p.description + " " + p.id, toks);
                    if (askSelfie) sc += isSelfie ? 120 : 40;
                    else if (askPhoto) sc += 95;
                    else if (askPost || askShort || askProfile || askShop || askMeme) sc -= 30;
                    else sc += 42;   // strong default for autonomous showing
                    if (!a_targetName.empty() && Util::Lower(p.description).find(Util::Lower(a_targetName)) != std::string::npos) sc += 30;
                    const std::string key = "pic:" + p.file;
                    if (wasShown(key)) sc -= 80;
                    ResolvedContent rc;
                    rc.spec.kind = "photo";
                    rc.spec.title = (isSelfie ? std::string("Selfie · ") : std::string("Photo · ")) + owner;
                    rc.spec.subtitle = owner;
                    rc.spec.text = p.description.empty() ? (isSelfie ? "A selfie taken on Skyrim.net" : "A photo taken on Skyrim.net") : Util::Utf8Prefix(p.description, 160);
                    rc.spec.imagePath = p.file;
                    const bool own = Util::Lower(owner) == Util::Lower(a_actorName);
                    rc.summary = (own ? (isSelfie ? std::string("a selfie they took") : std::string("a photo they took"))
                                      : (owner + (isSelfie ? "'s selfie" : "'s photo"))) +
                                 (p.description.empty() ? std::string{} : (": " + Util::Utf8Prefix(p.description, 110)));
                    rc.key = key;
                    cands.push_back({ sc, std::move(rc) });
                }
            };
            addPics(a_actorName, 30);
            if (!mentioned.empty() && Util::Lower(mentioned) != Util::Lower(a_actorName)) addPics(mentioned, 55);
            if (!a_targetName.empty() && Util::Lower(a_targetName) != Util::Lower(a_actorName) && Util::Lower(a_targetName) != Util::Lower(mentioned)) addPics(a_targetName, 20);
            if (askPhoto || !toks.empty()) {
                for (const auto& [who, entries] : Eyes::List()) {
                    if (Util::Lower(who) == Util::Lower(a_actorName) || Util::Lower(who) == Util::Lower(mentioned)) continue;
                    for (std::size_t i = 0; i < entries.size() && i < 4; ++i) {
                        const auto& e = entries[i];
                        if (e.file.empty()) continue;
                        const int m = ScoreMatch(who + " " + e.description + " " + e.subject + " " + e.place, toks);
                        if (m <= 0) continue;
                        int sc = 45 + m + (askPhoto ? 80 : 0);
                        const std::string key = "pic:" + e.file;
                        if (wasShown(key)) sc -= 80;
                        ResolvedContent rc;
                        rc.spec.kind = "photo";
                        rc.spec.title = (e.selfie ? std::string("Selfie · ") : std::string("Photo · ")) + who;
                        rc.spec.subtitle = who;
                        rc.spec.text = Util::Utf8Prefix(e.description.empty() ? e.subject : e.description, 160);
                        rc.spec.imagePath = e.file;
                        rc.summary = who + (e.selfie ? "'s selfie" : "'s photo") + (e.description.empty() ? std::string{} : (": " + Util::Utf8Prefix(e.description, 110)));
                        rc.key = key;
                        cands.push_back({ sc, std::move(rc) });
                    }
                }
            }
        }

        // 3. Memes (Pictures::PostedList)
        {
            const auto posted = Pictures::PostedList();
            for (std::size_t i = 0; i < posted.size() && i < 20; ++i) {
                const auto& m = posted[i];
                if (m.file.empty()) continue;
                int sc = (askMeme ? 130 : 28) + std::max(0, 15 - static_cast<int>(i) * 2) + ScoreMatch(m.who + " " + m.text + " " + m.cap, toks);
                if (!mentioned.empty() && Util::Lower(m.who) == Util::Lower(mentioned)) sc += 35;
                if (askProfile || askShort || askShop) sc -= 35;
                const std::string key = "meme:" + m.file;
                if (wasShown(key)) sc -= 80;
                ResolvedContent rc;
                rc.spec.kind = "meme";
                rc.spec.title = "Meme · " + m.who;
                rc.spec.subtitle = m.who;
                rc.spec.text = Util::Utf8Prefix(!m.cap.empty() ? m.cap : m.text, 160);
                rc.spec.imagePath = m.file;
                rc.summary = "a meme by " + m.who + (rc.spec.text.empty() ? std::string{} : (" (\"" + Util::Utf8Prefix(rc.spec.text, 90) + "\")"));
                rc.key = key;
                cands.push_back({ sc, std::move(rc) });
            }
        }

        // 4. World Chat / Trade / LFM / News Posts (WorldChat::Recent)
        {
            const auto recent = WorldChat::Recent(48);
            for (std::size_t i = 0; i < recent.size(); ++i) {
                const auto& fp = recent[i];
                if (!fp.id || (fp.text.empty() && fp.pic.empty())) continue;
                int sc = (askPost ? 115 : 22) + std::max(0, 20 - static_cast<int>(i));
                if (!fp.pic.empty()) sc += askPhoto ? 85 : 24;
                if (!mentioned.empty() && Util::Lower(fp.who) == Util::Lower(mentioned)) sc += 45;
                if (!a_targetName.empty() && Util::Lower(fp.text).find(Util::Lower(a_targetName)) != std::string::npos) sc += 30;
                if (Util::Lower(fp.who) == Util::Lower(a_actorName)) sc += 12;
                sc += ScoreMatch(fp.who + " " + fp.type + " " + fp.text, toks);
                if (askProfile || askShort || askShop) sc -= 35;
                const std::string key = "post:" + std::to_string(fp.id);
                if (wasShown(key)) sc -= 80;
                ResolvedContent rc;
                rc.spec.kind = (askPhoto && !fp.pic.empty() && !askPost) ? "photo" : "post";
                rc.spec.title = rc.spec.kind == "photo" ? ("Photo · " + (fp.who.empty() ? std::string("Skyrim.net") : fp.who)) : ChannelLabel(fp.type);
                rc.spec.subtitle = fp.who.empty() ? std::string("the Network") : fp.who;
                rc.spec.text = Util::Utf8Prefix(fp.text, 180);
                rc.spec.imagePath = fp.pic;
                rc.spec.postId = fp.id;
                rc.summary = (fp.who.empty() ? std::string("a Network post") : (fp.who + "'s post in " + ChannelLabel(fp.type))) +
                             (fp.text.empty() ? std::string{} : (": \"" + Util::Utf8Prefix(fp.text, 100) + "\""));
                rc.key = key;
                cands.push_back({ sc, std::move(rc) });
            }
        }

        // 5. SkyTube Shorts
        {
            const auto shorts = Shorts::PageList();
            if (shorts.is_array()) {
                for (std::size_t i = 0; i < shorts.size() && i < 16; ++i) {
                    const auto& sh = shorts[i];
                    if (!sh.is_object()) continue;
                    const auto id = Util::JStr(sh, "id");
                    const auto who = Util::JStr(sh, "who");
                    const auto title = Util::JStr(sh, "title");
                    if (id.empty()) continue;
                    int sc = (askShort ? 140 : 26) + std::max(0, 14 - static_cast<int>(i) * 2) + ScoreMatch(who + " " + title, toks);
                    if (!mentioned.empty() && Util::Lower(who) == Util::Lower(mentioned)) sc += 45;
                    if (Util::Lower(who) == Util::Lower(a_actorName)) sc += 18;
                    if (askProfile || askShop || askMeme) sc -= 35;
                    const std::string key = "short:" + id;
                    if (wasShown(key)) sc -= 80;
                    ResolvedContent rc;
                    rc.spec.kind = "short";
                    rc.spec.title = "SkyTube · " + who;
                    rc.spec.subtitle = who;
                    rc.spec.text = title.empty() ? "SkyTube Short" : title;
                    rc.spec.imagePath = ShortStillPath(id);
                    rc.summary = who + "'s SkyTube short" + (title.empty() ? std::string{} : (" \"" + Util::Utf8Prefix(title, 80) + "\""));
                    rc.key = key;
                    cands.push_back({ sc, std::move(rc) });
                }
            }
        }

        // 6. Flare Shop Item
        if (askShop) {
            const auto cat = Shop::Catalog();
            const auto items = cat.is_object() ? cat.value("items", json::array()) : json::array();
            const auto wish = Minds::WishOf(a_actorName);
            for (const auto& it : items) {
                if (!it.is_object()) continue;
                const auto name = Util::JStr(it, "name");
                const auto desc = Util::JStr(it, "desc");
                const auto kind = Util::JStr(it, "kind");
                if (name.empty()) continue;
                int sc = 120 + ScoreMatch(name + " " + kind + " " + desc, toks);
                if (!wish.empty() && Util::Lower(name) == Util::Lower(wish)) sc += 30;
                const std::string key = "shop:" + Util::Lower(name);
                if (wasShown(key)) sc -= 60;
                ResolvedContent rc;
                rc.spec.kind = "shop";
                rc.spec.title = "Flare Shop";
                rc.spec.whose = name;
                rc.spec.text = desc;
                rc.summary = "the \"" + name + "\" item in the Flare shop";
                rc.key = key;
                cands.push_back({ sc, std::move(rc) });
            }
        }

        if (!cands.empty()) {
            std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
            return std::move(cands.front().rc);
        }

        // Final fallback: the actor's own SkyBook page
        ResolvedContent fallback;
        fallback.spec.kind = "profile";
        fallback.spec.title = "SkyBook";
        fallback.spec.whose = a_actorName;
        fallback.summary = "their SkyBook page";
        fallback.key = "profile:" + Util::Lower(a_actorName);
        return fallback;
    }

    // ---- Session State Machine (game thread) ------------------------------------------------------------------------
    enum class Step { Seek, Prepare, Approach, Notify, Present };

    struct Session
    {
        RE::FormID fid = 0;
        RE::FormID targetFid = 0;
        std::string actorName, targetName;
        char hand = 'r';
        bool spontaneous = false;     // Scenario 2: NPC initiated -> verbally notify upon arrival
        bool phoneDrawn = false;      // 2.10.0: Seek-First gate — phone is only drawn & verbal/hold begins upon arrival!
        bool notified = false;
        bool ocNoted = false;
        bool targetLookSet = false;
        bool targetHeldStill = false;    // 2.8.8: target NPC held still facing the held-out screen so they don't wander away
        bool targetStepping = false;
        ResolvedContent content;
        Step step = Step::Prepare;
        Clock::time_point started{}, stepAt{}, presentEnd{};
        Clock::time_point nextMove{}, targetNextMove{}, turnBlockedSince{}, behindOrFarSince{}, backStart{};
        RE::NiPoint3 lastTargetPos{}, lastDest{};
        RE::ObjectRefHandle marker;
        RE::ObjectRefHandle targetMarker;
        float holdSeconds = 18.0f;
        bool stepping = false;
        bool closing = false;            // 2.9.1: hysteresis latch for 0.5m (35u) distance deadzone (prevents nonstop inching)
        bool backingUp = false;          // 2.9.2: smooth backward step-back while facing target (no spin/chest-pull)
        bool keepOffsetOn = false;
        int turnFlip = 1;
    };

    struct ShowSnap
    {
        RE::FormID fid = 0;
        RE::FormID targetFid = 0;
        std::string actorName, targetName, summary, kind;
        bool presenting = false;
    };

    // Pending NPC-to-NPC ask (Oculory.AskToShowPhone)
    struct PendingAsk
    {
        int serial = 0;
        RE::FormID askerFid = 0;
        RE::FormID askedFid = 0;
        std::string askerName, askedName, content, kind, said, reply;
        bool sent = false;
        Clock::time_point at{}, replied{};
    };

    struct QueuedStart
    {
        RE::FormID actorFid = 0;
        RE::FormID targetFid = 0;
        std::string content, kind;
        bool spontaneous = false;
    };

    std::vector<Session> g_sessions;                       // game thread only
    std::map<RE::FormID, std::set<std::string>> g_shown;   // game thread: target -> content keys shown recently
    std::map<RE::FormID, Clock::time_point> g_npcCool;     // game thread: per-NPC autonomous cooldown
    Clock::time_point g_nextAuto{};                        // game thread: global autonomous cooldown
    Clock::time_point g_nextSnap{};                        // game thread: publish snapshots & catalog to g_mx
    std::mt19937 g_rng{ std::random_device{}() };

    std::mutex g_mx;                                       // NEVER held while calling external modules
    std::vector<ShowSnap> g_snaps;
    std::vector<PendingAsk> g_pendingAsks;
    std::vector<QueuedStart> g_queued;
    std::vector<std::pair<RE::FormID, std::string>> g_nearPeople;   // game-thread snapshot of nearby targets for decorators
    std::map<RE::FormID, json> g_catalogs;                          // actorFid -> brief showable items for prompt
    std::string g_status;
    int g_askSerial = 1;

    constexpr float kIdealDist = 92.0f;       // ~1.3 m comfortable viewing distance
    constexpr float kDeadzone = 35.0f;        // 2.9.1: ~0.5 m (35 u) gap allowance before repositioning legs
    constexpr float kMaxApproach = kIdealDist + kDeadzone;   // 127 u (~1.8 m)
    constexpr float kFollowDist = kIdealDist + kDeadzone;    // 127 u: only begin running to close gap past +0.5 m
    constexpr float kTooCloseDist = kIdealDist - kDeadzone;  // 57 u: only back up if target crowds inside -0.5 m
    constexpr float kAbortDist = 1200.0f;     // give up if target runs far away (~17 m)

    float RollHoldSeconds()
    {
        const int mn = Num("wcShowMinSeconds", 10, 5, 60);
        const int mx = std::max(mn, Num("wcShowMaxSeconds", 30, 5, 120));
        if (mn >= mx) return static_cast<float>(mn);
        return std::uniform_real_distribution<float>(static_cast<float>(mn), static_cast<float>(mx))(g_rng);
    }

    const char* BusyReason(RE::Actor* a_actor)
    {
        if (!a_actor || !a_actor->Is3DLoaded() || a_actor->IsDead()) return "gone";
        if (a_actor->IsChild()) return "child";
        if (a_actor->IsInCombat()) return "in combat";
        if (auto* player = RE::PlayerCharacter::GetSingleton(); player && (player->IsInCombat() || a_actor->IsHostileToActor(player))) return "hostile or combat";
        if (const char* why = Util::Unavailable(a_actor)) return why;
        if (a_actor->IsOnMount() || a_actor->IsSneaking()) return "mounted or sneaking";
        if (const auto* st = a_actor->AsActorState(); st && (st->IsWeaponDrawn() || st->IsSwimming())) return "weapon drawn or swimming";
        if (Eyes::Busy(a_actor) || Selfies::Has(a_actor)) return "taking a picture";
        if (Scenes::In(a_actor)) return "in a scene";
        return nullptr;
    }

    bool IsSeated(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        if (a_actor->GetOccupiedFurniture().get()) return true;
        if (const auto* st = a_actor->AsActorState()) {
            const auto ss = st->GetSitSleepState();
            return ss == RE::SIT_SLEEP_STATE::kIsSitting || ss == RE::SIT_SLEEP_STATE::kWantToSit;
        }
        return false;
    }

    // Spot ~86 u directly in front of the presenter's facing so the viewer NPC lines up squarely with the held-out screen.
    RE::NiPoint3 ViewerLineupSpot(RE::Actor* a_presenter, RE::Actor* a_target)
    {
        const auto aPos = a_presenter->GetPosition();
        const float ay = a_presenter->GetHeading(false);
        const RE::NiPoint3 aFwd{ std::sin(ay), std::cos(ay), 0.0f };
        const auto tPos = a_target->GetPosition();
        // Bias ~80% directly in front of presenter's facing, 20% toward target's current approach side
        const auto dir = Flat(aFwd * 0.80f + Flat(tPos - aPos) * 0.20f);
        return { aPos.x + dir.x * 86.0f, aPos.y + dir.y * 86.0f, tPos.z };
    }

    void FinishSession(Session& a_s, const char* a_why)
    {
        DropMarker(a_s.marker);
        DropMarker(a_s.targetMarker);
        if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_s.fid)) {
            if (a_s.keepOffsetOn) ClearKeepOffset(actor);
            if (a_s.stepping) actor->StopMoving(0.0f);
            ClearLook(actor);
            if (!actor->IsDead() && actor->Is3DLoaded()) actor->EvaluatePackage(true, false);
            if (a_s.phoneDrawn) Slate::ShowPhoneEnd(actor, a_why);
        }
        if (auto* target = RE::TESForm::LookupByID<RE::Actor>(a_s.targetFid); target && !target->IsPlayerRef()) {
            if (a_s.targetHeldStill) Slate::Still(target, false);
            if (a_s.targetStepping) target->StopMoving(0.0f);
            if (a_s.targetLookSet) ClearLook(target);
            if ((a_s.targetHeldStill || a_s.targetStepping) && !target->IsDead() && target->Is3DLoaded()) target->EvaluatePackage(true, false);
        }
        logger::info("ShowPhone: {} finished showing {} to {} ({})", a_s.actorName, a_s.content.summary, a_s.targetName, a_why ? a_why : "done");
        a_s.fid = 0;
    }

    // Approach spot ~kIdealDist in front of target (or biased toward target's front hemisphere from actor's side).
    RE::NiPoint3 IdealSpot(RE::Actor* a_actor, RE::Actor* a_target)
    {
        const auto tPos = a_target->GetPosition();
        const auto aPos = a_actor->GetPosition();
        const float ty = a_target->GetHeading(false);
        const RE::NiPoint3 tFwd{ std::sin(ty), std::cos(ty), 0.0f };
        const auto fromT = Flat(aPos - tPos);
        // Bias toward the front of the target so the NPC naturally steps around to where the target can see them
        const auto dir = Flat(fromT * 0.65f + tFwd * 0.35f);
        return { tPos.x + dir.x * kIdealDist, tPos.y + dir.y * kIdealDist, tPos.z };
    }

    // Natural leg-turning pivot waypoint: produces 1-2 real footsteps so the NPC turns their whole body using their legs.
    RE::NiPoint3 PivotSpot(RE::Actor* a_actor, RE::Actor* a_target, bool a_turnRight, int a_flip)
    {
        const auto aPos = a_actor->GetPosition();
        const auto tPos = a_target->GetPosition();
        const float d = Dist2D(aPos, tPos);
        const auto dirToT = Flat(tPos - aPos);
        const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
        if (d >= 98.0f) {
            // Plenty of space ahead: one crisp forward step toward target turns legs & body cleanly to face them
            return { aPos.x + dirToT.x * 28.0f, aPos.y + dirToT.y * 28.0f, aPos.z };
        }
        // Close distance: arc gently sideways at comfortable ~90u radius so the legs step cleanly into facing target
        auto perp = Flat(a_turnRight ? Cross(dirToT, up) : Cross(up, dirToT));
        if (a_flip < 0) perp = perp * -1.0f;
        RE::NiPoint3 spot{ tPos.x - dirToT.x * 86.0f + perp.x * 30.0f, tPos.y - dirToT.y * 86.0f + perp.y * 30.0f, aPos.z };
        if (Dist2D(aPos, spot) < 24.0f) {
            spot.x += perp.x * 16.0f;
            spot.y += perp.y * 16.0f;
        }
        return spot;
    }

    void ApplyScreen(const Session& a_s, RE::Actor* a_actor)
    {
        LiveScreens::ShowContent(a_s.actorName, a_s.content.spec, a_s.holdSeconds + 18.0f);
        // Fallback for users with live screens disabled: if a .dds shot exists, nothing else needed (LiveScreens handles .jpg/.png)
        (void)a_actor;
    }

    // Publishes thread-safe snapshots, nearby people list, and per-NPC showable catalog to g_mx (~4x/sec).
    void PublishSnapshots()
    {
        std::vector<ShowSnap> snaps;
        std::string status;
        for (const auto& s : g_sessions) {
            if (!s.fid) continue;
            snaps.push_back({ s.fid, s.targetFid, s.actorName, s.targetName, s.content.summary, s.content.spec.kind, s.step == Step::Present });
            status += (status.empty() ? "Showing now: " : "; ") + s.actorName + " -> " + s.targetName + " (" + s.content.summary + ")";
        }
        if (status.empty()) status = "Nobody is showing their phone right now.";

        std::vector<std::pair<RE::FormID, std::string>> nearPeople;
        std::map<RE::FormID, json> catalogs;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (player && player->Is3DLoaded()) {
            nearPeople.emplace_back(0x14, Util::PlayerName());
            if (lists) {
                for (auto& h : lists->highActorHandles) {
                    auto a = h.get();
                    if (!a || Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->IsChild()) continue;
                    if (a->GetPosition().GetDistance(player->GetPosition()) > 1600.0f) continue;
                    const auto name = NameOf(a.get());
                    if (name.empty()) continue;
                    nearPeople.emplace_back(a->GetFormID(), name);

                    // Concise showable items for this NPC's SkyrimNet prompt (up to 3 items)
                    json items = json::array();
                    const auto pics = Eyes::Of(name);
                    for (std::size_t i = 0; i < pics.size() && items.size() < 2; ++i) {
                        const bool isSelfie = Util::Lower(pics[i].id).find("selfie") != std::string::npos;
                        items.push_back((isSelfie ? std::string("your selfie") : std::string("your photo")) +
                                        (pics[i].description.empty() ? std::string{} : (": " + Util::Utf8Prefix(pics[i].description, 75))));
                    }
                    if (!items.empty()) catalogs[a->GetFormID()] = std::move(items);
                }
            }
        }

        std::scoped_lock lock(g_mx);
        g_snaps = std::move(snaps);
        g_nearPeople = std::move(nearPeople);
        g_catalogs = std::move(catalogs);
        g_status = std::move(status);
    }

    // ---- NPC-to-NPC AskToShowPhone LLM decision (modeled on Sandbox.cpp's Decide) -----------------------------------
    void DecidedAsk(int a_serial, bool a_agrees, const std::string& a_why)
    {
        PendingAsk pa;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_pendingAsks.begin(), g_pendingAsks.end(), [&](const PendingAsk& p) { return p.serial == a_serial; });
            if (it == g_pendingAsks.end()) return;
            pa = *it;
            g_pendingAsks.erase(it);
        }
        auto* asked = RE::TESForm::LookupByID<RE::Actor>(pa.askedFid);
        auto* asker = RE::TESForm::LookupByID<RE::Actor>(pa.askerFid);
        if (!asked || !asker) return;
        logger::info("ShowPhone: {} {} to show {} to {}{}", pa.askedName, a_agrees ? "agrees" : "refuses",
            pa.content.empty() ? "their screen" : pa.content, pa.askerName, a_why.empty() ? "" : (" (" + a_why + ")"));
        if (!a_agrees) {
            if (pa.reply.empty() && PublicRegisterEvent && SkyNet::Available()) {
                const auto text = std::format("{} asked {} to show them {} on their resonator. {} refuses{}",
                    pa.askerName, pa.askedName, pa.content.empty() ? "their screen" : pa.content, pa.askedName, a_why.empty() ? "." : (": " + a_why + "."));
                PublicRegisterEvent("direct_narration", text.c_str(), pa.askedFid, pa.askerFid, nullptr, 0);
            }
            return;
        }
        // If they haven't spoken yet, have them verbally agree before holding out the phone
        const bool needSpeech = pa.reply.empty();
        ShowPhone::Start(asked, asker, pa.content, pa.kind, needSpeech);
    }

    void TendPendingAsks()
    {
        const auto now = Clock::now();
        std::vector<PendingAsk> due;
        {
            std::scoped_lock lock(g_mx);
            std::erase_if(g_pendingAsks, [&](const PendingAsk& p) { return now - p.at > 45s; });
            for (auto& p : g_pendingAsks) {
                if (p.sent) continue;
                // If the asked NPC already started showing on their own via ShowPhone action, clear pending ask
                if (std::any_of(g_sessions.begin(), g_sessions.end(), [&](const Session& s) { return s.fid == p.askedFid; })) {
                    p.sent = true;
                    continue;
                }
                if (p.reply.empty() ? (now - p.at > 7s) : (now - p.replied > 2500ms)) {
                    p.sent = true;
                    due.push_back(p);
                }
            }
        }
        for (const auto& pa : due) {
            if (std::any_of(g_sessions.begin(), g_sessions.end(), [&](const Session& s) { return s.fid == pa.askedFid; })) continue;
            auto* asked = RE::TESForm::LookupByID<RE::Actor>(pa.askedFid);
            if (!asked || !SkyNet::Available() || !PublicSendCustomPromptToLLM) {
                DecidedAsk(pa.serial, true, {});
                continue;
            }
            const auto tie = Familiarity::Get(pa.askedName, pa.askerName);
            auto* loc = asked->GetCurrentLocation();
            const json ctx = {
                { "npc_name", pa.askedName },
                { "npc_uuid", PublicFormIDToUUID ? PublicFormIDToUUID(pa.askedFid) : 0 },
                { "asker", pa.askerName },
                { "asker_uuid", PublicFormIDToUUID ? PublicFormIDToUUID(pa.askerFid) : 0 },
                { "tie", tie.how },
                { "content", pa.content },
                { "said", pa.said },
                { "reply", pa.reply },
                { "place", loc && loc->GetName() ? Util::GameText(loc->GetName()) : std::string{} },
                { "time", Eyes::When() },
            };
            const int serial = pa.serial;
            const bool queued = PublicSendCustomPromptToLLM("oculory_show_agree", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
                [serial](const char* a_resp, int a_ok) {
                    bool agrees = true;
                    std::string why;
                    if (a_ok && a_resp) {
                        const std::string text = a_resp;
                        const auto open = text.find('{'), close = text.rfind('}');
                        if (open != std::string::npos && close != std::string::npos && close > open) {
                            try {
                                const auto j = json::parse(text.substr(open, close - open + 1));
                                if (auto it = j.find("agrees"); it != j.end() && it->is_boolean()) agrees = it->get<bool>();
                                why = Util::Trim(Util::JStr(j, "why")).substr(0, 200);
                            } catch (...) {}
                        }
                    }
                    Util::RunOnGameThread([serial, agrees, why]() { Util::Safely("ShowPhone: agree decision", [&] { DecidedAsk(serial, agrees, why); }); });
                });
            if (!queued) DecidedAsk(serial, true, {});
        }
    }

    // Any thread: match a nearby person by name (exact or substring), 0 if none.
    RE::FormID MatchNear(const std::string& a_name, RE::FormID a_not)
    {
        const auto key = Util::Lower(Util::Trim(a_name));
        if (key.empty()) return 0;
        if (key == "player" || key == "the player" || key == "you" || key == Util::Lower(Util::PlayerName())) return 0x14;
        std::scoped_lock lock(g_mx);
        for (const auto& [fid, n] : g_nearPeople) {
            if (fid != a_not && Util::Lower(n) == key) return fid;
        }
        for (const auto& [fid, n] : g_nearPeople) {
            if (fid != a_not && Util::Lower(n).find(key) != std::string::npos) return fid;
        }
        return 0;
    }

    RE::FormID NearestViewer(RE::Actor* a_actor)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !player) return 0x14;
        RE::FormID best = 0x14;
        float bestD = a_actor->GetPosition().GetDistance(player->GetPosition());
        // If another NPC is much closer and they're facing them, prefer them; otherwise default to player
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& h : lists->highActorHandles) {
                auto a = h.get();
                if (!a || a.get() == a_actor || a->IsPlayerRef() || a->IsDead() || !a->Is3DLoaded() || a->IsChild()) continue;
                const float d = a_actor->GetPosition().GetDistance(a->GetPosition());
                if (d < bestD * 0.65f && d < 280.0f) {
                    bestD = d;
                    best = a->GetFormID();
                }
            }
        }
        return best;
    }
}

namespace ShowPhone
{
    std::string Start(RE::Actor* a_actor, RE::Actor* a_target, const std::string& a_content, const std::string& a_kind, bool a_spontaneous)
    {
        if (!Flag("wcShowPhone", true)) return "Showing the phone is switched off.";
        if (!Flag("wcSlate", true)) return "The device is switched off.";
        if (const auto v = Config::Get("wcArmHold"); v.is_string() && Util::Lower(v.get<std::string>()) == "off") return "On the move arm hold is off.";
        if (!a_actor || !a_target || a_actor == a_target) return "No valid actor or target.";
        if (!Humanoid(a_actor)) return "Actor cannot hold a phone.";
        if (IsSeated(a_actor)) return "Actor is seated.";
        if (const char* why = BusyReason(a_actor)) return std::string("Actor is busy: ") + why;
        if (!a_target->Is3DLoaded() || a_target->IsDead()) return "Target is unavailable.";
        if (a_actor->GetParentCell() != a_target->GetParentCell()) return "Target is in another cell.";
        if (std::abs(a_actor->GetPosition().z - a_target->GetPosition().z) > 70.0f) return "Target is on another floor/elevation.";
        if (a_actor->GetPosition().GetDistance(a_target->GetPosition()) > kAbortDist) return "Target is too far away.";

        // 2.8.8: Suppress duplicate self-restarts when already actively showing to the exact same target within 10s
        const auto nowStart = Clock::now();
        for (const auto& s : g_sessions) {
            if (s.fid == a_actor->GetFormID() && s.targetFid == a_target->GetFormID() && nowStart - s.started < 10s) {
                return {};
            }
        }
        // Replace any existing ShowPhone session for this actor cleanly
        for (auto& s : g_sessions) {
            if (s.fid == a_actor->GetFormID()) FinishSession(s, "showing something else");
        }
        std::erase_if(g_sessions, [](const Session& s) { return s.fid == 0; });

        const auto actorName = NameOf(a_actor);
        const auto targetName = NameOf(a_target);
        if (actorName.empty() || targetName.empty()) return "Missing name.";

        // Pick hand: prefer the hand on the target's side (defaults to right hand)
        const auto d = a_target->GetPosition() - a_actor->GetPosition();
        const float hYaw = a_actor->GetHeading(false);
        const RE::NiPoint3 fwd{ std::sin(hYaw), std::cos(hYaw), 0.0f };
        const RE::NiPoint3 rightV{ fwd.y, -fwd.x, 0.0f };
        const char hand = (d.x * rightV.x + d.y * rightV.y) < -18.0f ? 'l' : 'r';

        const float dist2D = Dist2D(a_actor->GetPosition(), a_target->GetPosition());
        const bool needSeek = dist2D > kMaxApproach;

        Session s;
        s.fid = a_actor->GetFormID();
        s.targetFid = a_target->GetFormID();
        s.actorName = actorName;
        s.targetName = targetName;
        s.hand = hand;
        s.spontaneous = a_spontaneous;
        const auto* recentForTarget = a_spontaneous ? &g_shown[s.targetFid] : nullptr;
        s.content = ResolveContent(actorName, targetName, a_content, a_kind, recentForTarget);
        s.holdSeconds = RollHoldSeconds();
        s.started = s.stepAt = Clock::now();
        s.lastTargetPos = a_target->GetPosition();

        if (needSeek) {
            // 2.10.0: Seek-First phase — walk/run to the target FIRST before taking out the phone,
            // speaking verbally, or starting the presentation timer!
            s.phoneDrawn = false;
            s.step = Step::Seek;
            const auto dest = IdealSpot(a_actor, a_target);
            PathTo(a_actor, s.marker, dest, 1.0f);
            s.stepping = true;
            s.closing = true;
            s.lastDest = dest;
            s.nextMove = s.started + 1100ms;
            SetLook(a_actor, a_target);
            logger::info("ShowPhone: {} seeks {} first ({:.0f}u away; will show {} on arrival)",
                s.actorName, s.targetName, dist2D, s.content.summary);
        } else {
            if (!Slate::ShowPhoneStart(a_actor, hand)) return "Could not take out the phone right now.";
            s.phoneDrawn = true;
            s.step = Step::Prepare;
            auto& rec = g_shown[s.targetFid];
            rec.insert(s.content.key);
            if (rec.size() > 24) rec.erase(rec.begin());
            ApplyScreen(s, a_actor);
            SetLook(a_actor, a_target);
            Ledger::Count(a_actor->IsPlayerRef() ? std::string{} : actorName, "show_phone");
            logger::info("ShowPhone: {} starts {} to {} (content: {}, hold {:.0f}s)",
                s.actorName, a_spontaneous ? "autonomously showing" : "showing", s.targetName, s.content.summary, s.holdSeconds);
            Activity::Note(s.actorName, std::format("brings up {} to show {}", s.content.summary, s.targetName));
        }
        g_sessions.push_back(std::move(s));
        return {};
    }

    void Frame()
    {
        // Drain queued starts from SkyrimNet action worker threads on the game thread
        std::vector<QueuedStart> starts;
        {
            std::scoped_lock lock(g_mx);
            if (!g_queued.empty()) starts.swap(g_queued);
        }
        for (const auto& q : starts) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(q.actorFid);
            auto* target = RE::TESForm::LookupByID<RE::Actor>(q.targetFid ? q.targetFid : NearestViewer(actor));
            if (actor && target) {
                const auto err = Start(actor, target, q.content, q.kind, q.spontaneous);
                if (!err.empty()) logger::debug("ShowPhone: queued start skipped ({})", err);
            }
        }

        const auto now = Clock::now();
        if (now >= g_nextSnap) {
            g_nextSnap = now + 250ms;
            PublishSnapshots();
            TendPendingAsks();
        }
        if (g_sessions.empty() || Util::GameHalted()) return;

        for (auto& s : g_sessions) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid);
            auto* target = RE::TESForm::LookupByID<RE::Actor>(s.targetFid);
            if (!actor || !target || !actor->Is3DLoaded() || !target->Is3DLoaded() || actor->IsDead() || target->IsDead()) {
                FinishSession(s, "gone");
                continue;
            }
            if (const char* why = BusyReason(actor)) {
                FinishSession(s, why);
                continue;
            }
            if (s.phoneDrawn && !Slate::Showing(actor)) {
                FinishSession(s, "device put away");
                continue;
            }
            if (actor->GetParentCell() != target->GetParentCell()) {
                FinishSession(s, "left the cell");
                continue;
            }
            const auto aPos = actor->GetPosition();
            const auto tPos = target->GetPosition();
            const float dist2D = Dist2D(aPos, tPos);
            if (dist2D > kAbortDist) {
                FinishSession(s, "target went too far away");
                continue;
            }

            const auto targetFace = ViewerFace(target);
            const bool seated = IsSeated(actor);
            if (seated) {
                FinishSession(s, "presenter sat down");
                continue;
            }

            switch (s.step) {
            case Step::Seek:
                {
                    // 2.10.0: Silent Seek-First arrival gate — no phone out, no verbal callout, no hold timer ticking yet!
                    const float dz = std::abs(aPos.z - tPos.z);
                    if (dz > 95.0f) {
                        FinishSession(s, "target changed floor");
                        break;
                    }
                    bool unusedLos = false;
                    const bool los = actor->HasLineOfSight(target, unusedLos);
                    if (dist2D <= kIdealDist + 26.0f && dz <= 70.0f && los) {
                        if (s.stepping) {
                            actor->StopMoving(0.0f);
                            s.stepping = false;
                        }
                        s.closing = false;
                        if (!Slate::ShowPhoneStart(actor, s.hand)) {
                            FinishSession(s, "could not take out phone on arrival");
                            break;
                        }
                        s.phoneDrawn = true;
                        auto& rec = g_shown[s.targetFid];
                        rec.insert(s.content.key);
                        if (rec.size() > 24) rec.erase(rec.begin());
                        ApplyScreen(s, actor);
                        Ledger::Count(actor->IsPlayerRef() ? std::string{} : s.actorName, "show_phone");
                        logger::info("ShowPhone: {} arrived at {} — starting show (content: {}, hold {:.0f}s)",
                            s.actorName, s.targetName, s.content.summary, s.holdSeconds);
                        Activity::Note(s.actorName, std::format("arrives at {} and brings up {}", s.targetName, s.content.summary));
                        s.step = s.spontaneous ? Step::Notify : Step::Present;
                        s.stepAt = now;
                        if (s.step == Step::Present) {
                            s.presentEnd = now + Secs(s.holdSeconds);
                            Slate::ShowPhonePresent(actor, true);
                            Poses::SetArmShowTarget(actor, targetFace);
                        }
                        break;
                    }
                    if (now - s.stepAt > 18s) {
                        FinishSession(s, "seek timed out before arrival");
                        break;
                    }
                    const bool targetMovedFar = Dist2D(tPos, s.lastTargetPos) > 45.0f;
                    const bool stalled = !actor->IsMoving() && now >= s.nextMove;
                    if (targetMovedFar || stalled) {
                        const auto dest = IdealSpot(actor, target);
                        PathTo(actor, s.marker, dest, 1.0f);
                        s.stepping = true;
                        s.closing = true;
                        s.lastTargetPos = tPos;
                        s.lastDest = dest;
                        s.nextMove = now + 1200ms;
                    }
                    break;
                }
            case Step::Prepare:
                {
                    // 2.9.2: Close distance immediately at running speed (1.0f) — never restart locomotion every 500ms!
                    if (!seated && dist2D > kMaxApproach) {
                        const auto dest = IdealSpot(actor, target);
                        PathTo(actor, s.marker, dest, 1.0f);
                        s.stepping = true;
                        s.closing = true;
                        s.lastTargetPos = tPos;
                        s.lastDest = dest;
                        s.nextMove = now + 1100ms;
                        s.step = Step::Approach;
                        s.stepAt = now;
                        break;
                    }
                    if (now - s.stepAt >= 550ms) {
                        s.step = s.spontaneous ? Step::Notify : Step::Present;
                        s.stepAt = now;
                        if (s.step == Step::Present) {
                            s.presentEnd = now + Secs(s.holdSeconds);
                            Slate::ShowPhonePresent(actor, true);
                            Poses::SetArmShowTarget(actor, targetFace);
                        }
                    }
                    break;
                }
            case Step::Approach:
                {
                    // Run smoothly to viewing range without aborting/restarting PathToReference mid-stride
                    bool unusedLos = false;
                    const bool los = actor->HasLineOfSight(target, unusedLos);
                    if (dist2D <= kIdealDist + 16.0f && los) {
                        if (s.stepping) {
                            actor->StopMoving(0.0f);
                            s.stepping = false;
                        }
                        s.closing = false;
                        s.step = s.spontaneous ? Step::Notify : Step::Present;
                        s.stepAt = now;
                        if (s.step == Step::Present) {
                            s.presentEnd = now + Secs(s.holdSeconds);
                            Slate::ShowPhonePresent(actor, true);
                            Poses::SetArmShowTarget(actor, targetFace);
                        }
                        break;
                    }
                    if (now - s.stepAt > 16s) {
                        if (dist2D <= 240.0f) {
                            s.closing = false;
                            s.step = s.spontaneous ? Step::Notify : Step::Present;
                            s.stepAt = now;
                            if (s.step == Step::Present) {
                                s.presentEnd = now + Secs(s.holdSeconds);
                                Slate::ShowPhonePresent(actor, true);
                                Poses::SetArmShowTarget(actor, targetFace);
                            }
                        } else {
                            FinishSession(s, "could not reach target");
                        }
                        break;
                    }
                    const bool targetMovedFar = Dist2D(tPos, s.lastTargetPos) > 45.0f;
                    const bool stalled = !actor->IsMoving() && now >= s.nextMove;
                    if (targetMovedFar || stalled) {
                        const auto dest = IdealSpot(actor, target);
                        PathTo(actor, s.marker, dest, 1.0f);
                        s.stepping = true;
                        s.closing = true;
                        s.lastTargetPos = tPos;
                        s.lastDest = dest;
                        s.nextMove = now + 1200ms;
                    }
                    break;
                }
            case Step::Notify:
                {
                    // Scenario 2: verbally notify the target NPC or player before/as lifting the phone
                    if (!s.notified) {
                        s.notified = true;
                        if (PublicRegisterEvent && SkyNet::Available()) {
                            const auto text = std::format("{} runs over to {} holding their resonator open and wants to show them {} — they speak up to get {}'s attention to look at the screen.",
                                s.actorName, s.targetName, s.content.summary, s.targetName);
                            PublicRegisterEvent("direct_narration", text.c_str(), s.fid, s.targetFid, nullptr, 0);
                        }
                        Activity::Note(s.actorName, std::format("verbally gets {}'s attention to show {}", s.targetName, s.content.summary));
                    }
                    Poses::GazeAt(actor, targetFace, 0.18f);
                    if (now - s.stepAt >= 400ms) {
                        s.step = Step::Present;
                        s.stepAt = now;
                        s.presentEnd = now + Secs(s.holdSeconds);
                        Slate::ShowPhonePresent(actor, true);
                        Poses::SetArmShowTarget(actor, targetFace);
                    }
                    break;
                }
            case Step::Present:
                {
                    if (!s.ocNoted) {
                        s.ocNoted = true;
                        OcEvents::Note(s.fid, "showed",
                            std::format("{} holds their resonator out to show {} {}", s.actorName, s.targetName, s.content.summary), s.targetFid);
                        if (!target->IsPlayerRef() && !BusyReason(target)) {
                            SetLook(target, actor);
                            s.targetLookSet = true;
                        }
                    }

                    // Track target's face height & position every frame
                    Poses::SetArmShowTarget(actor, targetFace);
                    Poses::GazeAt(actor, targetFace, 0.18f);
                    auto faceTrack = targetFace;
                    if (auto* proc = actor->GetActorRuntimeData().currentProcess) proc->SetHeadtrackTarget(actor, faceTrack);

                    // Recipient NPC walks over to line up in front of the held-out screen, holds position, and watches it!
                    if (!target->IsPlayerRef()) {
                        const bool targetBusy = BusyReason(target) != nullptr;
                        if (targetBusy) {
                            if (s.targetHeldStill) Slate::Still(target, false), s.targetHeldStill = false;
                            if (s.targetStepping) target->StopMoving(0.0f), s.targetStepping = false;
                        } else {
                            if (const auto phonePos = Slate::Where(actor)) {
                                Poses::GazeAt(target, *phonePos, 0.12f);
                                auto phoneTrack = *phonePos;
                                if (auto* tProc = target->GetActorRuntimeData().currentProcess) tProc->SetHeadtrackTarget(target, phoneTrack);
                            }
                            const bool targetSeated = IsSeated(target);
                            if (!targetSeated) {
                                const auto viewSpot = ViewerLineupSpot(actor, target);
                                const float offSpot = Dist2D(tPos, viewSpot);
                                const bool needLineup = dist2D > 112.0f || (seated && offSpot > 48.0f);
                                if (needLineup) {
                                    if (s.targetHeldStill) Slate::Still(target, false), s.targetHeldStill = false;
                                    if (now >= s.targetNextMove) {
                                        const float tSpd = dist2D > 200.0f ? 0.68f : 0.45f;
                                        PathTo(target, s.targetMarker, viewSpot, tSpd);
                                        s.targetStepping = true;
                                        s.targetNextMove = now + 850ms;
                                    }
                                } else {
                                    if (s.targetStepping) target->StopMoving(0.0f), s.targetStepping = false;
                                    if (!s.targetHeldStill) {
                                        Slate::Still(target, true);
                                        s.targetHeldStill = true;
                                    }
                                }
                            }
                        }
                    }

                    // Compute signed bearing from NPC's chest forward to viewer
                    float relYaw = 0.0f;
                    if (const auto ry = Poses::ArmShowRelYaw(actor)) {
                        relYaw = *ry;
                    } else {
                        const float toT = std::atan2(tPos.x - aPos.x, tPos.y - aPos.y);
                        relYaw = std::remainder(toT - actor->GetHeading(false), 6.2831853f);
                    }

                    // 2.8.8: Seated presenter guard — don't try to path while seated; if target walks >200 u away or
                    // stays behind them for >3.5 s, end the show cleanly instead of holding a phone at empty air!
                    if (seated) {
                        const bool abandoned = dist2D > 200.0f || std::abs(relYaw) > 1.75f;
                        if (abandoned) {
                            if (s.behindOrFarSince == Clock::time_point{}) s.behindOrFarSince = now;
                            else if (now - s.behindOrFarSince > 3500ms) {
                                FinishSession(s, "target walked away");
                                break;
                            }
                        } else {
                            s.behindOrFarSince = {};
                        }
                    } else {
                        const bool right = s.hand != 'l';
                        const bool turnLeft = relYaw < (right ? -0.52f : -0.88f);
                        const bool turnRight = relYaw > (right ? 0.88f : 0.52f);
                        const bool needTurn = turnLeft || turnRight;

                        // 2.9.2: Hysteresis with 0.5 m (35 u) deadzone around kIdealDist (92 u):
                        //  - Too close (< 57 u): back up smoothly facing target via KeepOffsetFromActor (never spin 180 deg!)
                        //  - Too far (> 127 u): run smoothly to IdealSpot without 500ms locomotion restarts!
                        //  - Inside [57 u .. 127 u]: stand still cleanly with zero inching.
                        if (!s.backingUp && dist2D < kTooCloseDist) {
                            s.backingUp = true;
                            s.closing = false;
                            s.backStart = now;
                            if (s.stepping) {
                                actor->StopMoving(0.0f);
                                s.stepping = false;
                            }
                            KeepOffset(actor, target, kIdealDist + 6.0f);
                            s.keepOffsetOn = true;
                            s.turnBlockedSince = {};
                        } else if (!s.backingUp && !s.closing && dist2D > kFollowDist) {
                            s.closing = true;
                            const auto dest = IdealSpot(actor, target);
                            PathTo(actor, s.marker, dest, 1.0f);
                            s.stepping = true;
                            s.lastTargetPos = tPos;
                            s.lastDest = dest;
                            s.nextMove = now + 1200ms;
                        }

                        if (s.backingUp) {
                            // Hold backward offset until comfortably back at viewing range (or backed against a wall > 3.2s)
                            if (dist2D >= kIdealDist - 4.0f || now - s.backStart > 3200ms) {
                                s.backingUp = false;
                                if (s.keepOffsetOn) {
                                    ClearKeepOffset(actor);
                                    s.keepOffsetOn = false;
                                }
                                actor->StopMoving(0.0f);
                                s.stepping = false;
                                s.lastTargetPos = tPos;
                                s.nextMove = now + 900ms;
                            }
                            s.turnBlockedSince = {};
                        } else if (s.closing) {
                            if (dist2D <= kIdealDist + 14.0f) {
                                s.closing = false;
                                if (s.stepping) {
                                    actor->StopMoving(0.0f);
                                    s.stepping = false;
                                }
                                s.lastTargetPos = tPos;
                                s.nextMove = now + 900ms;
                            } else {
                                // Only re-issue PathToReference if target moved substantially (> 45 u) or actor stalled
                                const bool targetMovedFar = Dist2D(tPos, s.lastTargetPos) > 45.0f && now >= s.nextMove;
                                const bool stalled = !actor->IsMoving() && now >= s.nextMove;
                                if (targetMovedFar || stalled) {
                                    const auto dest = IdealSpot(actor, target);
                                    PathTo(actor, s.marker, dest, 1.0f);
                                    s.stepping = true;
                                    s.lastTargetPos = tPos;
                                    s.lastDest = dest;
                                    s.nextMove = now + 1200ms;
                                }
                            }
                            s.turnBlockedSince = {};
                        } else if (needTurn) {
                            // Body needs to turn using natural leg footsteps (never swiveling around Z axis)
                            if (now >= s.nextMove && !actor->IsMoving()) {
                                if (s.turnBlockedSince == Clock::time_point{}) s.turnBlockedSince = now;
                                else if (now - s.turnBlockedSince > 2200ms) s.turnFlip *= -1, s.turnBlockedSince = now;
                                const auto pivot = PivotSpot(actor, target, turnRight, s.turnFlip);
                                PathTo(actor, s.marker, pivot, 0.55f);
                                s.stepping = true;
                                s.lastTargetPos = tPos;
                                s.nextMove = now + 1700ms;
                            }
                        } else {
                            s.turnBlockedSince = {};
                            if (s.stepping && std::abs(relYaw) < 0.48f) {
                                actor->StopMoving(0.0f);
                                s.stepping = false;
                            }
                        }
                    }

                    if (now >= s.presentEnd) {
                        FinishSession(s, "done showing");
                    }
                    break;
                }
            }
        }
        std::erase_if(g_sessions, [](const Session& s) { return s.fid == 0; });
    }

    // Autonomous NPC initiative (Scenario 2): once a second, check if a free World-chat NPC wants to show fresh content.
    void Tick(const std::unordered_set<std::string>& a_wanted)
    {
        if (!Flag("wcShowPhone", true) || !Flag("wcShowAuto", true) || !Flag("wcSlate", true) || Util::GameHalted()) return;
        if (const auto v = Config::Get("wcArmHold"); v.is_string() && Util::Lower(v.get<std::string>()) == "off") return;
        if (!g_sessions.empty()) return;   // keep autonomous shows uncluttered (one at a time)
        const auto now = Clock::now();
        if (g_nextAuto == Clock::time_point{}) {
            g_nextAuto = now + Secs(60.0f);   // gentle grace after load
            return;
        }
        if (now < g_nextAuto) return;

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || !player->Is3DLoaded() || player->IsInCombat() || player->IsSneaking()) return;
        if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->speaker) return;   // don't interrupt active dialogue menu

        // Collect free standing candidate NPCs near the player + all potential viewers (player & NPCs equally!)
        std::vector<RE::Actor*> candidates;
        std::vector<RE::Actor*> viewers;
        if (!player->IsSprinting()) viewers.push_back(player);
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (!a || Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->IsChild()) continue;
            if (a->GetParentCell() != player->GetParentCell()) continue;
            if (a->GetPosition().GetDistance(player->GetPosition()) > 840.0f) continue;   // within ~12 m
            if (!BusyReason(a.get())) viewers.push_back(a.get());
            if (!Humanoid(a.get()) || IsSeated(a.get()) || BusyReason(a.get()) || Slate::Taken(a.get()) || Sandbox::InTalk(a.get())) continue;
            const auto name = NameOf(a.get());
            if (name.empty() || !a_wanted.contains(Util::Lower(name))) continue;
            if (auto it = g_npcCool.find(a->GetFormID()); it != g_npcCool.end() && now < it->second) continue;
            candidates.push_back(a.get());
        }
        if (candidates.empty()) return;

        // 2.10.0: Recent Oculory chat interactions lookup for history-driven target weighting (zero player bias!)
        const auto recentPosts = WorldChat::Recent(40);
        std::shuffle(candidates.begin(), candidates.end(), g_rng);
        for (auto* npc : candidates) {
            const auto npcName = NameOf(npc);
            const auto npcLow = Util::Lower(npcName);
            const bool hasOwnPic = !Eyes::Of(npcName).empty();
            const bool hasRecentPost = !recentPosts.empty();
            if (!hasOwnPic && !hasRecentPost) continue;

            // 2.10.0: Same-elevation (|dz| <= 70 u, ~1 m max) unified viewer pool weighted strictly by Oculory
            // interaction history (Friends, Familiarity, recent chat exchanges, shared Party/Faction, proximity) —
            // treating the player identically to every other citizen!
            std::vector<RE::Actor*> pool;
            std::vector<double> weights;
            for (auto* v : viewers) {
                if (!v || v == npc) continue;
                const float dz = std::abs(npc->GetPosition().z - v->GetPosition().z);
                if (dz > 70.0f) continue;
                const float dist = Dist2D(npc->GetPosition(), v->GetPosition());
                if (dist > 640.0f) continue;
                const auto vName = NameOf(v);
                if (vName.empty()) continue;
                const auto vLow = Util::Lower(vName);
                double w = 10.0;
                const auto tie = Familiarity::Get(npcName, vName);
                if (tie.friends) w += 48.0;
                if (tie.level > 0) w += static_cast<double>(tie.level) * 14.0;
                if (!tie.notes.empty()) w += std::min(36.0, static_cast<double>(tie.notes.size()) * 6.0);
                // Recent World/Faction/Party chat exchanges or mentions between these two
                for (const auto& fp : recentPosts) {
                    const auto fw = Util::Lower(fp.who), ft = Util::Lower(fp.text);
                    if ((fw == npcLow && ft.find(vLow) != std::string::npos) || (fw == vLow && ft.find(npcLow) != std::string::npos)) {
                        w += 22.0;
                        break;
                    }
                }
                const auto pTagN = Party::PublicTagOf(npcName);
                const auto pTagV = Party::PublicTagOf(vName);
                if (!pTagN.empty() && pTagN == pTagV) w += 26.0;
                // Gentle proximity factor (closer people slightly easier to walk up to)
                w *= std::clamp(1.15 - static_cast<double>(dist) / 1100.0, 0.55, 1.15);
                pool.push_back(v);
                weights.push_back(w);
            }
            if (pool.empty()) continue;
            std::discrete_distribution<std::size_t> pick(weights.begin(), weights.end());
            RE::Actor* target = pool[pick(g_rng)];

            const auto err = Start(npc, target, {}, "auto", true);
            if (err.empty()) {
                const float mins = Flt("wcShowAutoMinutes", 4.0f, 1.0f, 30.0f);
                const float jitter = std::uniform_real_distribution<float>(0.75f, 1.35f)(g_rng);
                g_nextAuto = now + Secs(mins * 60.0f * jitter);
                g_npcCool[npc->GetFormID()] = now + Secs(std::max(180.0f, mins * 120.0f));
                return;
            }
        }
        g_nextAuto = now + 20s;
    }

    void Spoke(RE::FormID a_speaker, RE::FormID a_listener, const std::string& a_text)
    {
        if (!a_speaker || a_text.empty()) return;
        const auto now = Clock::now();
        std::scoped_lock lock(g_mx);
        for (auto& p : g_pendingAsks) {
            if (p.sent) continue;
            if (p.askerFid == a_speaker && (!a_listener || a_listener == p.askedFid) && p.said.empty()) {
                p.said = a_text;
            } else if (p.askedFid == a_speaker && (!a_listener || a_listener == p.askerFid) && p.reply.empty() && now - p.at > 400ms) {
                p.reply = a_text;
                p.replied = now;
            }
        }
    }

    void Clear()
    {
        for (auto& s : g_sessions) {
            DropMarker(s.marker);
            DropMarker(s.targetMarker);
            if (s.targetHeldStill) {
                if (auto* target = RE::TESForm::LookupByID<RE::Actor>(s.targetFid); target && !target->IsPlayerRef()) Slate::Still(target, false);
            }
        }
        g_sessions.clear();
        g_shown.clear();
        g_npcCool.clear();
        g_nextAuto = {};
        std::scoped_lock lock(g_mx);
        g_snaps.clear();
        g_pendingAsks.clear();
        g_queued.clear();
        g_nearPeople.clear();
        g_catalogs.clear();
        g_status.clear();
    }

    bool Active(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock lock(g_mx);
        return std::any_of(g_snaps.begin(), g_snaps.end(), [&](const ShowSnap& s) { return s.fid == fid; });
    }

    json ShowingTo(RE::FormID a_viewerFid)
    {
        if (!a_viewerFid) return nullptr;
        std::scoped_lock lock(g_mx);
        for (const auto& s : g_snaps) {
            if (s.targetFid == a_viewerFid && s.presenting) {
                return json{ { "by", s.actorName }, { "summary", s.summary }, { "kind", s.kind } };
            }
        }
        return nullptr;
    }

    json CatalogFor(RE::FormID a_actorFid)
    {
        if (!a_actorFid) return json::array();
        std::scoped_lock lock(g_mx);
        if (const auto it = g_catalogs.find(a_actorFid); it != g_catalogs.end()) return it->second;
        return json::array();
    }

    void RegisterActions()
    {
        if (!PublicRegisterDecoratorArgs || !PublicUUIDToFormID) return;
        const auto fidOf = [](const char* a_args) -> RE::FormID {
            const auto args = json::parse(a_args ? a_args : "[]");
            return args.empty() || !args[0].is_number() ? 0 : PublicUUIDToFormID(args[0].get<std::uint64_t>());
        };
        const bool targetsDec = PublicRegisterDecoratorArgs("oculory_show_targets",
            "Oculory: nearby people this character can show their resonator screen to (or ask to show theirs)",
            [fidOf](const char* a_args) -> std::string {
                json out = json::array();
                try {
                    const auto self = fidOf(a_args);
                    std::scoped_lock lock(g_mx);
                    for (const auto& [fid, name] : g_nearPeople) {
                        if (fid != self) out.push_back({ { "value", name }, { "label", name } });
                    }
                } catch (...) {}
                return Util::Dump(out);
            });

        bool showOk = false, askOk = false;
        if (PublicRegisterNativeActionHandler && PublicGetVersion && PublicGetVersion() >= 22) {
            const auto may = [](std::uint64_t a_uuid) {
                const auto fid = PublicUUIDToFormID(a_uuid);
                if (!fid || fid == 0x14 || !Flag("wcShowPhone", true) || !Flag("wcSlate", true)) return false;
                if (const auto v = Config::Get("wcArmHold"); v.is_string() && Util::Lower(v.get<std::string>()) == "off") return false;
                std::scoped_lock lock(g_mx);
                return std::any_of(g_nearPeople.begin(), g_nearPeople.end(), [&](const auto& p) { return p.first == fid; });
            };
            const auto word = [](const json& a_p, const char* a_k) {
                return a_p.is_object() && a_p.contains(a_k) && a_p[a_k].is_string() ? Util::Trim(a_p[a_k].get<std::string>()) : std::string{};
            };

            showOk = PublicRegisterNativeActionHandler("Oculory.ShowPhone", may,
                [word](std::uint64_t a_uuid, const char* a_params) {
                    const auto fid = PublicUUIDToFormID(a_uuid);
                    if (!fid || fid == 0x14 || !Flag("wcShowPhone", true)) return false;
                    json p;
                    try { p = json::parse(a_params ? a_params : "{}"); } catch (...) { return false; }
                    const auto targetName = word(p, "target");
                    const auto content = word(p, "content");
                    const auto kind = word(p, "kind");
                    const auto targetFid = MatchNear(targetName, fid);
                    std::scoped_lock lock(g_mx);
                    g_queued.push_back({ fid, targetFid, content, kind.empty() ? "auto" : kind, false });
                    return true;
                });

            askOk = PublicRegisterNativeActionHandler("Oculory.AskToShowPhone",
                [may](std::uint64_t a_uuid) {
                    if (!may(a_uuid)) return false;
                    const auto fid = PublicUUIDToFormID(a_uuid);
                    std::scoped_lock lock(g_mx);
                    // Need at least one other nearby NPC to ask
                    return std::any_of(g_nearPeople.begin(), g_nearPeople.end(), [&](const auto& p) { return p.first != fid && p.first != 0x14; });
                },
                [word](std::uint64_t a_uuid, const char* a_params) {
                    const auto askerFid = PublicUUIDToFormID(a_uuid);
                    if (!askerFid || askerFid == 0x14 || !Flag("wcShowPhone", true)) return false;
                    json p;
                    try { p = json::parse(a_params ? a_params : "{}"); } catch (...) { return false; }
                    const auto who = word(p, "who");
                    const auto content = word(p, "content");
                    const auto kind = word(p, "kind");
                    const auto askedFid = MatchNear(who, askerFid);
                    if (!askedFid || askedFid == 0x14) return false;
                    std::string askerName, askedName;
                    {
                        std::scoped_lock lock(g_mx);
                        for (const auto& [f, n] : g_nearPeople) {
                            if (f == askerFid) askerName = n;
                            if (f == askedFid) askedName = n;
                        }
                        if (askerName.empty() || askedName.empty()) return false;
                        std::erase_if(g_pendingAsks, [&](const PendingAsk& x) { return x.askedFid == askedFid; });
                        PendingAsk pa;
                        pa.serial = g_askSerial++;
                        pa.askerFid = askerFid;
                        pa.askedFid = askedFid;
                        pa.askerName = askerName;
                        pa.askedName = askedName;
                        pa.content = content;
                        pa.kind = kind.empty() ? "auto" : kind;
                        pa.at = Clock::now();
                        g_pendingAsks.push_back(std::move(pa));
                    }
                    logger::info("ShowPhone: {} asks {} to show {} on their resonator", askerName, askedName, content.empty() ? "their screen" : content);
                    Activity::Note(askerName, "asked " + askedName + " to show " + (content.empty() ? "their screen" : content));
                    return true;
                });
        }
        logger::info("ShowPhone: SkyrimNet actions: ShowPhone {}, AskToShowPhone {}, targets decorator {}",
            showOk ? "handled" : "not handled", askOk ? "handled" : "not handled", targetsDec ? "ready" : "refused");
    }

    std::string TestNearest()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || !player->Is3DLoaded()) return "Load a game first.";
        RE::Actor* best = nullptr;
        float bestD = 1200.0f;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (!a || !Humanoid(a.get()) || BusyReason(a.get())) continue;
            if (a->GetParentCell() != player->GetParentCell()) continue;
            const float d = a->GetPosition().GetDistance(player->GetPosition());
            if (d < bestD) bestD = d, best = a.get();
        }
        if (!best) return "No free NPC close enough to show you their phone.";
        const auto err = Start(best, player, {}, "auto", true);
        if (!err.empty()) return err;
        return NameOf(best) + " will bring something up and show you their phone now (close this menu).";
    }

    std::string Status()
    {
        if (!Flag("wcShowPhone", true)) return "Off.";
        std::scoped_lock lock(g_mx);
        return g_status.empty() ? std::string("Ready.") : g_status;
    }
}
