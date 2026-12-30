#include "Oculory.h"
#include "DragonArt.h"

#include <stb_image_write.h>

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
        std::vector<Worn> worn;
        bool asked = false;   // you want it: told if it can't be
    };
    std::mutex g_mx;
    std::set<std::string> g_given;      // small letters: tried this session and not to be painted
    std::set<std::string> g_wanted;     // asked for again
    std::atomic<bool> g_busy{ false };
    Clock::time_point g_next{};         // game thread

    bool Dragon(const RE::TESNPC* a_npc)
    {
        const auto* race = a_npc ? a_npc->race : nullptr;
        if (!race) return false;
        if (a_npc->HasKeywordString("ActorTypeDragon") || race->HasKeywordString("ActorTypeDragon")) return true;
        const char* id = race->GetFormEditorID();
        const auto low = Util::Lower(id ? id : "");
        return low.find("dragon") != std::string::npos && low.find("dragonpriest") == std::string::npos;
    }

    // Game thread: which files they are made of. Forms are read, nothing else.
    Job Look(const std::string& a_name, const RE::TESNPC* a_npc)
    {
        Job job{ a_name, {} };
        auto* race = a_npc->race;
        const auto* skin = a_npc->skin ? a_npc->skin : race ? race->skin : nullptr;
        if (!skin) return job;
        const auto sex = a_npc->GetSex() == RE::SEX::kFemale ? RE::SEXES::kFemale : RE::SEXES::kMale;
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
        const auto image = DragonArt::Paint(all, DragonArt::For(Util::Lower(a_job.name)), [&](const std::string& a_path) -> const DdsCore::Picture* {
            const auto it = pictures.find(a_path);
            if (it != pictures.end()) return &it->second;
            const auto bytes = File(a_path);
            auto p = bytes.empty() ? DdsCore::Picture{} : DdsCore::Read(bytes.data(), bytes.size(), 1024);
            ++(p.w ? read : lost);
            return &(pictures[a_path] = std::move(p));
        });
        if (!image.why.empty()) return fail(image.why);
        if (!read) return fail("none of the pictures they wear could be read");
        std::vector<std::uint8_t> png;
        const auto put = [](void* ctx, void* data, int size) {
            auto* v = static_cast<std::vector<std::uint8_t>*>(ctx);
            v->insert(v->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
        };
        if (!stbi_write_png_to_func(put, &png, image.side, image.side, 3, image.px.data(), image.side * 3) || !Pictures::Painted(a_job.name, png)) return fail("the picture could not be kept");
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
