#include "Oculory.h"
#include "DragonArt.h"

// The dragons' portraits (2.7.2). They were the drawn emblem of a dragon, all alike: Phantasm draws only somebody who stands in
// the world, and a copy of Alduin or Paarthurnax placed there may start, or move on, the quests that wait for them. So nothing
// is placed, loaded or drawn by the game at all: Oculory reads the very files the game would (the dragon's model by its race's
// skin, and the pictures it wears, out of the archives or a mod's folder, whichever wins), and paints the head from them on a
// thread of its own (DragonArt.h). The game itself takes no part in it, so no quest, script, shout or word can.
//  - One after the other, once the world has been up for a while, for every dragon of the channel without a portrait; about a
//    second each on one core, at a low priority. They are kept like all the others (avatars/<name>.png).
//  - Whoever can't be painted (no such file, another kind of model, no head to be found in it) keeps the emblem; the log says why.
//  - A picture of your own stays (Pictures::Face); "Take it again" paints them anew, say after another mod changed their looks.

namespace
{
    using Clock = std::chrono::steady_clock;
    struct Worn   // one part of their skin
    {
        std::string model;
        std::map<std::string, std::vector<std::string>> instead;   // a shape's name (small) -> the pictures it wears instead
    };
    struct Job
    {
        std::string name;
        std::string theme;
        std::vector<Worn> worn;
        bool asked = false;   // you want it: told if it can't be
    };
    std::mutex g_mx;
    std::set<std::string> g_given;      // small letters: tried this session and not to be painted
    std::set<std::string> g_wanted;     // asked for again
    std::atomic<bool> g_busy{ false };
    Clock::time_point g_next{};         // game thread

    bool IsNonDragonPropOrAnimal(const std::string& a_low)
    {
        if (a_low.empty()) return false;
        static constexpr const char* kBad[] = {
            "cow", "horse", "dog", "hound", "cat", "goat", "chicken", "hen", "rooster", "deer", "elk", "fox", "rabbit", "hare",
            "pig", "boar", "sheep", "wolf", "bear", "troll", "spider", "skeever", "horker", "mammoth", "mudcrab", "slaughterfish",
            "sabrecat", "chaurus", "spriggan", "wisp", "athenaeum", "dummy", "marker", "sitting ", "standing ", "laying ", "sleeping ",
            "statue", "mannequin", "dragonpriest", "dragon priest", "cockatrice", "glow eel", "daedroth", "midwife"
        };
        for (const char* w : kBad) if (a_low.find(w) != std::string::npos) return true;
        return false;
    }

    bool DirectDragonRace(const RE::TESRace* a_race)
    {
        if (!a_race) return false;
        const char* id = a_race->GetFormEditorID();
        const auto low = Util::Lower(id ? id : "");
        if (IsNonDragonPropOrAnimal(low)) return false;
        if (a_race->HasKeywordString("ActorTypeDragon")) return true;
        // Require race skeleton/behavior or classic DragonRace/AlduinRace editor ID (never match "DragonBridgeCowRace")
        if (low == "dragonrace" || low == "alduinrace" || low == "undeadragonrace" || low == "undeaddragonrace" || low == "dlc1undeaddragonrace") return true;
        const auto skel = Util::Lower(a_race->skeletonModels[RE::SEXES::kMale].model.c_str() ? a_race->skeletonModels[RE::SEXES::kMale].model.c_str() : "");
        return skel.find("actors\\dragon\\") != std::string::npos || skel.find("actors/dragon/") != std::string::npos;
    }

    bool DirectDragon(const RE::TESNPC* a_npc)
    {
        if (!a_npc) return false;
        const auto nm = Util::Lower(a_npc->GetName() ? a_npc->GetName() : "");
        const auto eid = Util::Lower(a_npc->GetFormEditorID() ? a_npc->GetFormEditorID() : "");
        if (IsNonDragonPropOrAnimal(nm) || IsNonDragonPropOrAnimal(eid)) return false;
        if (a_npc->HasKeywordString("ActorTypeDragon")) return DirectDragonRace(a_npc->race) || !a_npc->race || Util::Lower(a_npc->race->GetFormEditorID() ? a_npc->race->GetFormEditorID() : "") == "foxrace";
        return DirectDragonRace(a_npc->race);
    }

    bool HasSkinnedDragonModel(const RE::TESNPC* a_npc)
    {
        if (!a_npc || !DirectDragonRace(a_npc->race)) return false;
        const auto* skin = a_npc->skin ? a_npc->skin : a_npc->race->skin;
        if (!skin) return false;
        for (const auto* part : skin->armorAddons) {
            if (!part || !part->IsValidRace(a_npc->race)) continue;
            const char* p = part->bipedModels[RE::SEXES::kMale].GetModel();
            if (p && *p) return true;
        }
        return false;
    }

    // 2.8.2: resolve TESNPC / TESLevCharacter template chains (TPLT). Named lesser dragons like Mirmulnir (0001CA05) and
    // Sahloknir (00032D9B) inherit race/skin/keywords from a template and keep Creation Kit's FoxRace placeholder on their
    // own TESNPC record. Walk baseTemplateForm (including leveled lists) to find the real concrete dragon template.
    void CollectTemplateDragons(const RE::TESForm* a_form, std::vector<const RE::TESNPC*>& a_out, std::set<RE::FormID>& a_seen, int a_depth)
    {
        if (!a_form || a_depth > 8 || !a_seen.insert(a_form->GetFormID()).second) return;
        if (const auto* npc = a_form->As<RE::TESNPC>()) {
            if (HasSkinnedDragonModel(npc)) a_out.push_back(npc);
            if (npc->baseTemplateForm) CollectTemplateDragons(npc->baseTemplateForm, a_out, a_seen, a_depth + 1);
            return;
        }
        if (const auto* lev = a_form->As<RE::TESLevCharacter>()) {
            for (std::uint8_t i = 0; i < lev->numEntries; ++i) {
                if (const auto* f = lev->entries[i].form) CollectTemplateDragons(f, a_out, a_seen, a_depth + 1);
            }
        }
    }

    const RE::TESNPC* ResolveDragon(const RE::TESNPC* a_npc, std::uint32_t a_seed = 7)
    {
        if (!a_npc) return nullptr;
        if (HasSkinnedDragonModel(a_npc)) return a_npc;
        std::vector<const RE::TESNPC*> found;
        std::set<RE::FormID> seen{ a_npc->GetFormID() };
        if (a_npc->baseTemplateForm) CollectTemplateDragons(a_npc->baseTemplateForm, found, seen, 0);
        if (found.empty()) return nullptr;
        // Prefer non-skeletal living dragons over skeletal variants when multiple exist
        std::vector<const RE::TESNPC*> living;
        for (const auto* cand : found) {
            const auto eid = Util::Lower(cand->GetFormEditorID() ? cand->GetFormEditorID() : "");
            const auto sk = cand->skin && cand->skin->GetFormEditorID() ? Util::Lower(cand->skin->GetFormEditorID()) : std::string{};
            if (eid.find("skel") == std::string::npos && sk.find("skel") == std::string::npos) living.push_back(cand);
        }
        const auto& pool = living.empty() ? found : living;
        return pool[a_seed % pool.size()];
    }

    bool Dragon(const RE::TESNPC* a_npc)
    {
        if (!a_npc) return false;
        const auto nm = Util::Lower(a_npc->GetName() ? a_npc->GetName() : "");
        const auto eid = Util::Lower(a_npc->GetFormEditorID() ? a_npc->GetFormEditorID() : "");
        if (IsNonDragonPropOrAnimal(nm) || IsNonDragonPropOrAnimal(eid)) return false;
        if (DirectDragon(a_npc)) return true;
        return ResolveDragon(a_npc) != nullptr;
    }

    // 2.10.2: strict physical dragon-race check. Unlike DirectDragonRace (which also accepts ActorTypeDragon for
    // portrait rendering), this requires an actual dragon skeleton or canonical dragon race ID so humanoid/creature
    // bosses from mods that add ActorTypeDragon for stagger/killmove immunity are never mistaken for true dragons.
    bool StrictDragonRace(const RE::TESRace* a_race)
    {
        if (!a_race) return false;
        const char* id = a_race->GetFormEditorID();
        const auto low = Util::Lower(id ? id : "");
        if (IsNonDragonPropOrAnimal(low)) return false;
        const auto skelM = Util::Lower(a_race->skeletonModels[RE::SEXES::kMale].model.c_str() ? a_race->skeletonModels[RE::SEXES::kMale].model.c_str() : "");
        const auto skelF = Util::Lower(a_race->skeletonModels[RE::SEXES::kFemale].model.c_str() ? a_race->skeletonModels[RE::SEXES::kFemale].model.c_str() : "");
        const auto hasDragonSkel = [](const std::string& s) {
            return s.find("actors\\dragon\\") != std::string::npos || s.find("actors/dragon/") != std::string::npos;
        };
        if (hasDragonSkel(skelM) || hasDragonSkel(skelF)) return true;
        if (!skelM.empty() || !skelF.empty()) return false;   // explicit non-dragon skeleton (humanoid, eel, daedroth, bird, etc.)
        return low == "dragonrace" || low == "alduinrace" || low == "undeadragonrace" || low == "undeaddragonrace" ||
               low == "dlc1undeaddragonrace" || low == "dlc2dragonrace";
    }

    bool TrueDragon(const RE::TESNPC* a_npc)
    {
        if (!a_npc) return false;
        const auto nm = Util::Lower(a_npc->GetName() ? a_npc->GetName() : "");
        const auto eid = Util::Lower(a_npc->GetFormEditorID() ? a_npc->GetFormEditorID() : "");
        if (IsNonDragonPropOrAnimal(nm) || IsNonDragonPropOrAnimal(eid)) return false;
        if (StrictDragonRace(a_npc->race)) return true;
        if (const auto* resolved = ResolveDragon(a_npc); resolved && StrictDragonRace(resolved->race)) return true;
        return false;
    }

    std::string ThemeOf(const RE::TESNPC* a_npc, const RE::TESNPC* a_src, const RE::TESObjectARMO* a_skin)
    {
        std::string all;
        const auto add = [&](const char* s) { if (s && *s) { all += ' '; all += Util::Lower(s); } };
        if (a_npc) { add(a_npc->GetFormEditorID()); add(a_npc->GetName()); if (a_npc->race) add(a_npc->race->GetFormEditorID()); }
        if (a_src && a_src != a_npc) { add(a_src->GetFormEditorID()); if (a_src->race) add(a_src->race->GetFormEditorID()); }
        if (a_skin) add(a_skin->GetFormEditorID());
        if (all.find("undead") != std::string::npos || all.find("skel") != std::string::npos || all.find("bone") != std::string::npos) return "undead";
        if (all.find("frost") != std::string::npos || all.find("snow") != std::string::npos || all.find("ice") != std::string::npos) return "frost";
        if (all.find("serpent") != std::string::npos) return "serpentine";
        if (all.find("blood") != std::string::npos || all.find("forest") != std::string::npos || all.find("swamp") != std::string::npos) return "blood";
        if (all.find("elder") != std::string::npos) return "elder";
        if (all.find("ancient") != std::string::npos) return "ancient";
        if (all.find("revered") != std::string::npos) return "revered";
        if (all.find("legend") != std::string::npos) return "legendary";
        if (all.find("fire") != std::string::npos || all.find("flame") != std::string::npos || all.find("tundra") != std::string::npos) return "fire";
        return {};
    }

    // Game thread: which files they are made of. Forms are read, nothing else.
    Job Look(const std::string& a_name, const RE::TESNPC* a_npc)
    {
        Job job{ a_name, {}, {} };
        std::uint32_t seed = 2166136261u;
        for (const char c : Util::Lower(a_name)) seed = (seed ^ static_cast<unsigned char>(c)) * 16777619u;
        const auto* src = ResolveDragon(a_npc, seed);
        if (!src) src = a_npc;
        auto* race = src && DirectDragonRace(src->race) ? src->race : a_npc->race;
        const auto* skin = (a_npc->skin && DirectDragonRace(a_npc->race)) ? a_npc->skin
            : (src && src->skin) ? src->skin
            : (a_npc->skin ? a_npc->skin : (race ? race->skin : nullptr));
        job.theme = ThemeOf(a_npc, src, skin);
        if (!skin || !race) return job;
        const auto sex = src->GetSex() == RE::SEX::kFemale ? RE::SEXES::kFemale : RE::SEXES::kMale;
        for (const auto* part : skin->armorAddons) {
            if (!part || !part->IsValidRace(race)) continue;
            const auto* m = &part->bipedModels[sex];
            if (!m->GetModel() || !*m->GetModel()) m = &part->bipedModels[RE::SEXES::kMale];
            const char* path = m->GetModel();
            if (!path || !*path) continue;
            Worn w{ path, {} };
            for (std::uint32_t i = 0; m->alternateTextures && i < m->numAlternateTextures; ++i) {
                const auto& t = m->alternateTextures[i];
                if (!t.textureSet || t.name3D.empty()) continue;
                std::vector<std::string> files;
                for (const auto& x : t.textureSet->textures) files.push_back(x.textureName.empty() ? std::string{} : NifCore::PicturePath(x.textureName.c_str()));
                w.instead[Util::Lower(t.name3D.c_str())] = std::move(files);
            }
            job.worn.push_back(std::move(w));
        }
        return job;
    }

    // A file of the game's, from the archives or loose, as the game itself would find it. Any thread.
    std::vector<std::uint8_t> File(const std::string& a_path)
    {
        std::vector<std::uint8_t> out;
        RE::BSResourceNiBinaryStream in(a_path);
        if (!in.good() || !in.stream) return out;
        constexpr std::uint32_t kPiece = 1u << 20;
        while (out.size() < (300u << 20)) {   // to its end, whatever size a packed one gives: how far it came says what was read
            const auto had = out.size();
            const auto from = in.tell();
            out.resize(had + kPiece);
            in.read(out.data() + had, kPiece);
            const auto to = in.tell();
            const auto got = to > from ? std::min(to - from, kPiece) : 0u;
            out.resize(had + got);
            if (got < kPiece) return out;
        }
        out.clear();
        return out;
    }

    void Paint(const Job& a_job)   // a worker
    {
        const auto t0 = Clock::now();
        const auto fail = [&](const std::string& a_why) {
            logger::info("Dragons: no portrait of {}: {}. The one they have stays", a_job.name, a_why);
            if (a_job.asked) Util::RunOnGameThread([text = a_job.name + " can't be painted: " + a_why + "."] { Chat::System(text); });
            std::scoped_lock lock(g_mx);
            g_given.insert(Util::Lower(a_job.name));
        };
        if (a_job.worn.empty()) return fail("their race has no skin");
        NifCore::Model all;
        std::string why = "their model was not found";
        for (const auto& w : a_job.worn) {
            auto path = Util::Lower(w.model);
            std::replace(path.begin(), path.end(), '/', '\\');
            if (!path.starts_with("meshes\\")) path = "meshes\\" + path;
            const auto bytes = File(path);
            if (bytes.empty()) continue;
            auto m = NifCore::Read(bytes.data(), bytes.size());
            if (!m.why.empty()) { why = "their model: " + m.why; continue; }
            for (auto& s : m.shapes) {
                if (s.pictures.empty()) continue;   // light and smoke about them, not hide
                if (const auto it = w.instead.find(Util::Lower(s.name)); it != w.instead.end()) {
                    s.pictures.resize(std::max(s.pictures.size(), it->second.size()));
                    for (std::size_t k = 0; k < it->second.size(); ++k) if (!it->second[k].empty()) s.pictures[k] = it->second[k];
                }
                all.shapes.push_back(std::move(s));
            }
        }
        if (all.shapes.empty()) return fail(why);
        std::map<std::string, DdsCore::Picture> pictures;
        int read = 0, lost = 0;
        const auto image = DragonArt::Paint(all, DragonArt::For(Util::Lower(a_job.name), a_job.theme), [&](const std::string& a_path) -> const DdsCore::Picture* {
            const auto it = pictures.find(a_path);
            if (it != pictures.end()) return &it->second;
            const auto bytes = File(a_path);
            auto p = bytes.empty() ? DdsCore::Picture{} : DdsCore::Read(bytes.data(), bytes.size(), 1024);
            ++(p.w ? read : lost);
            return &(pictures[a_path] = std::move(p));
        });
        if (!image.why.empty()) return fail(image.why);
        if (!read) return fail("none of the pictures they wear could be read");
        if (!Pictures::Painted(a_job.name, image.px, image.side)) return fail("the picture could not be kept");
        logger::info("Dragons: {} is painted from their own model ({} shape(s), {} picture(s), {} not found, eyes {}, {} ms). Nothing was placed in the world", a_job.name, all.shapes.size(), read, lost,
            image.eyes ? "lit" : "not found", std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count());
    }
}

namespace Dragons
{
    bool On()
    {
        const auto v = Config::Get("wcDragonFaces");
        return !v.is_boolean() || v.get<bool>();
    }
    bool IsNpc(const RE::TESNPC* a_npc) { return Dragon(a_npc); }
    bool IsTrueDragon(const RE::TESNPC* a_npc) { return TrueDragon(a_npc); }
    bool Is(const std::string& a_name)   // one of the channel's; any thread (forms are read)
    {
        const auto low = Util::Lower(a_name);
        for (const auto& p : WorldChat::Network()) {
            if (Util::Lower(p.name) == low) return p.base && Dragon(RE::TESForm::LookupByID<RE::TESNPC>(p.base));
        }
        return false;
    }
    void Again(const std::string& a_name)   // any thread
    {
        std::scoped_lock lock(g_mx);
        g_given.erase(Util::Lower(a_name));
        g_wanted.insert(Util::Lower(a_name));
    }
    void Tick()   // game thread, once a second while the world is up
    {
        const auto now = Clock::now();
        if (g_next == Clock::time_point{}) g_next = now + 25s;
        if (now < g_next || g_busy.load() || !On() || !Pictures::AvatarsWanted()) return;
        g_next = now + 20s;
        std::set<std::string> given, wanted;
        {
            std::scoped_lock lock(g_mx);
            given = g_given, wanted = g_wanted;
        }
        for (const auto& p : WorldChat::Network()) {
            const auto low = Util::Lower(p.name);
            const bool again = wanted.contains(low);
            if (!p.base || given.contains(low) || (!again && Pictures::HasOwnAvatar(p.name))) continue;
            const auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(p.base);
            if (!Dragon(npc)) continue;
            {
                std::scoped_lock lock(g_mx);
                g_wanted.erase(low);
            }
            auto job = Look(p.name, npc);
            job.asked = again;
            g_busy = true, g_next = now + 3s;
            Util::Spawn("Dragons: a portrait", [job = std::move(job)] {
                ::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                Util::Safely("Dragons: a portrait", [&] { Paint(job); });
                g_busy = false;
            });
            return;
        }
    }
    void Clear() { g_next = {}; }   // a game is loaded: not in its first moments
}
