// Oculory - meme pictures of NPCs, taken with Phantasm (the shared actor renderer, MIT, by Severause) while they
// are near the player, kept on disk with a description each, and posted in World chat from anywhere afterwards.
//
// Each NPC of the channel gets up to wcPictureCount pictures picked at random from the catalog
// (SKSE/Plugins/Oculory/memes.json): a pose (one of the NPC's own idles, found by words in their names), an
// expression, a light and a framing. One view of the NPC is opened in Phantasm, its idles are asked for, then for each
// picture the hints are set and a Figure still of what the view shows is taken, saved as a JPEG under the page's
// folder (Magelight/Oculory/pictures) and listed in pictures/index.json. One NPC at a time, one picture at a
// time; the view is closed after the last one. Without Phantasm nothing happens.

#include "Oculory.h"
#include "Framing.h"

#include "FaceCore.h"
#include "Phantasm_API.h"

#include <fstream>
#include <map>
#include <random>
#include <set>
#include <unordered_set>

#pragma warning(push, 0)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#include "stb_image.h"   // 2.6.0: a portrait read back (its implementation is PhotoMode.cpp's)
#pragma warning(pop)

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    const PHANTASM_API::Interface1* g_api = nullptr;
    PHANTASM_API::ClientId g_client = 0;
    std::atomic<bool> g_worldReady{ false };
    std::recursive_mutex g_mx;   // Phantasm may answer from inside a call made under it (on the game thread)

    struct Meme
    {
        std::string id, framing, expression, lighting, say, use;
        std::vector<std::string> idle;
        int turn = 0;   // degrees the camera swings around them (a three-quarter or a profile shot)
        int zoom = 0;   // steps closer (3: the face fills the frame); below 0, steps out (2.1.1: pose pictures)
        std::string face;        // Phantasm's face hint (not in any build yet, 1.4.0 included): morph weights on top of the expression
        bool needsFace = false;  // the picture is its face morphs (an eye roll): not taken without the face hint
    };
    std::vector<Meme> g_catalog;

    struct Entry
    {
        std::string id, file, description;
    };
    struct Person
    {
        std::string name;
        std::vector<Entry> pictures;
    };
    std::map<std::string, Person> g_index;   // lower-case name -> pictures
    std::unordered_map<std::string, Clock::time_point> g_retryAt;

    enum class Step
    {
        Idle,
        Opening,    // the view is opened; waiting for its first frame
        Querying,   // asked for the NPC's idles
        Shooting,   // hints set; a still is asked for once the pose has had time to start
        Closing,    // hints taken back; the view closes on the next turn
    };
    struct Job
    {
        Meme meme;
        std::string idle;    // "" = standing (the idle cycle)
        bool strip = false;  // NSFW (1.13.0): taken with one or two worn pieces off; saved as "<id>_nsfw"
        bool skip = false;   // could not be taken now (they were in sight): the next one
        std::optional<AngleCore::Angle> angle;   // Selfie Studio angle profile applied to this meme shot
    };
    struct Session
    {
        Step step = Step::Idle;
        std::string name, key;
        RE::FormID fid = 0;
        PHANTASM_API::ViewId view = 0;
        std::vector<Job> jobs;
        std::size_t next = 0;
        Clock::time_point due{}, deadline{};
        bool requested = false;
        std::uint32_t request = 0;
        int saved = 0;
        int queries = 0;
        json bestIdles;                 // the longest idle list answered so far
        Clock::time_point requery{};    // when to ask for the idles again (they fill in as Phantasm reads them)
        float turned = 0.0f, pitched = 0.0f;
        int zoomed = 0;                 // the camera moves of the current picture, taken back before the next
        int timeoutsInRow = 0;          // two pictures in a row that time out end the session (1.13.0)
        // Undressed pictures (1.13.0): 1 the view frozen before the pieces come off, 2 off, 3 the view frozen before
        // they go back on. The view is frozen around each change, as Phantasm wants for outfit changes.
        int stripPhase = 0;
        Clock::time_point stripAt{};
        bool stripVoid = false;         // put back on before the picture came: it is not kept
        std::string missing;            // "Vampire Armor and Boots", for the description
    };
    Session g_s;
    Clock::time_point g_nextLook{};
    std::atomic<unsigned> g_held{ 0 };   // the player is taking a picture (1), an NPC's eye picture is taken (2): wait
    std::atomic<int> g_writing{ 0 };

    std::filesystem::path GameFolder()
    {
        wchar_t buf[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path();
    }
    std::filesystem::path Folder() { return Hosts::Root() / L"pictures"; }   // 2.0.5: beside the page, Magelight's or PrismaUI's
    // The menu's previews: a small PNG of each picture (the menu's texture loader is sure of PNG).
    std::filesystem::path SmallPath(const std::string& a_file) { return Folder() / L"small" / std::filesystem::path(a_file); }
    std::filesystem::path ThumbOf(const std::string& a_file)
    {
        auto name = std::filesystem::path(a_file).stem().string() + ".png";
        return Folder() / L"thumbs" / std::filesystem::path(name);
    }
    std::filesystem::path IndexPath() { return Folder() / L"index.json"; }

    float Num(const char* a_key, float a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_number() ? v.get<float>() : a_default;
    }
    bool On()
    {
        const auto v = Config::Get("wcPictures");
        return (!v.is_boolean() || v.get<bool>()) && Config::Get("worldChat") != json(false);
    }
    int Wanted() { return std::clamp(static_cast<int>(Num("wcPictureCount", 12.0f)), 1, 24); }

    // a-z, 0-9 and '_' only: the file name goes into a URL on the page.
    std::string Slug(const std::string& a_text)
    {
        std::string out;
        for (const char c : Util::Lower(a_text)) {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            if (ok) out += c;
            else if (!out.empty() && out.back() != '_') out += '_';
        }
        while (!out.empty() && out.back() == '_') out.pop_back();
        return out.empty() ? std::string("npc") : out;
    }

    void LoadCatalog()
    {
        g_catalog.clear();
        const auto path = GameFolder() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"memes.json";
        try {
            std::ifstream in(path);
            if (!in) {
                logger::info("Pictures: no meme catalog at Data/SKSE/Plugins/Oculory/memes.json");
                return;
            }
            const auto j = json::parse(in);
            for (const auto& m : j.value("memes", json::array())) {
                if (!m.is_object()) continue;
                Meme meme{ Slug(m.value("id", std::string{})), Util::Lower(m.value("framing", std::string("figure"))),
                    Util::Lower(m.value("expression", std::string{})), Util::Lower(m.value("lighting", std::string("hearth"))),
                    m.value("say", std::string{}), m.value("use", std::string{}) };
                for (const auto& w : m.value("idle", json::array())) {
                    if (w.is_string() && !w.get<std::string>().empty()) meme.idle.push_back(w.get<std::string>());
                }
                if (const auto t = m.find("turn"); t != m.end() && t->is_number()) meme.turn = std::clamp(t->get<int>(), -180, 180);
                if (const auto z = m.find("zoom"); z != m.end() && z->is_number()) meme.zoom = std::clamp(z->get<int>(), 0, 3);
                meme.face = m.value("face", std::string{});
                meme.needsFace = m.value("needsFace", false) && !meme.face.empty();
                if (meme.id != "npc" && !meme.say.empty()) g_catalog.push_back(std::move(meme));
            }
            logger::info("Pictures: {} meme(s) in the catalog", g_catalog.size());
        } catch (const std::exception& e) {
            logger::warn("Pictures: the meme catalog could not be read: {}", e.what());
        }
    }

    void SaveIndex();
    void LoadIndex()
    {
        std::scoped_lock lock(g_mx);
        g_index.clear();
        try {
            json j;
            {
                std::ifstream in(IndexPath());
                if (!in) return;
                j = json::parse(in);
            }   // closed before SaveIndex below (1.12.0 saved over the open file: "rename: Access is denied")
            const bool sweep = !j.value("cameraFixed", false);
            for (const auto all = j.value("npcs", json::object()); const auto& [key, p] : all.items()) {
                Person person{ p.value("name", key), {} };
                for (const auto& e : p.value("pictures", json::array())) {
                    auto file = e.value("file", std::string{});
                    if (!Util::IsLeafName(file)) continue;   // only files in the pictures folder
                    person.pictures.push_back({ e.value("id", std::string{}), std::move(file), e.value("description", std::string{}) });
                }
                g_index[key] = std::move(person);
            }
            {   // pictures whose file is gone (deleted by hand, or an index that was not saved after a sweep) are dropped
                int missing = 0;
                for (auto& [key, person] : g_index) {
                    missing += static_cast<int>(std::erase_if(person.pictures, [](const Entry& e) {
                        std::error_code ec;
                        return e.file.empty() || !std::filesystem::exists(Folder() / std::filesystem::path(e.file), ec);
                    }));
                }
                for (auto& [key, person] : g_index) {   // 2.2.1: no one asleep any more
                    if (std::erase_if(person.pictures, [](const Entry& e) { return e.id == "sleep" || e.id == "sleep_nsfw"; })) ++missing;
                }
                if (missing > 0) {
                    logger::info("Pictures: {} picture(s) in the index have no file; dropped, they are taken again", missing);
                    if (!sweep) SaveIndex();
                }
            }
            if (sweep) {   // once, coming from 1.11.0: its whole-figure pictures with a zoom could miss the NPC; taken again
                // (1.12.0 deleted every picture under 20 KB instead, and good whole-figure ones are often that small.)
                std::set<std::string> zoomed;
                for (const auto& m : g_catalog) {
                    if (m.zoom > 0 && m.framing != "face") zoomed.insert(m.id);
                }
                int gone = 0;
                for (auto& [key, person] : g_index) {
                    std::erase_if(person.pictures, [&](const Entry& e) {
                        if (!zoomed.contains(e.id)) return false;
                        std::error_code ec;
                        std::filesystem::remove(Folder() / std::filesystem::path(e.file), ec);
                        std::filesystem::remove(ThumbOf(e.file), ec);
                        ++gone;
                        return true;
                    });
                }
                SaveIndex();
                logger::info("Pictures: {} zoomed whole-figure picture(s) from 1.11.0 deleted (some missed their NPC); they are taken again", gone);
            }
            if (!j.value("posesFramed", false)) {   // once, coming from 2.1.0: pose pictures framed from the heading (many
                // from behind, low and small in the picture) are taken again, aimed at the face and cut to the figure
                int gone = 0;
                for (auto& [key, person] : g_index) {
                    gone += static_cast<int>(std::erase_if(person.pictures, [&](const Entry& e) {
                        if (!e.id.starts_with("pose_")) return false;
                        std::error_code ec;
                        std::filesystem::remove(Folder() / std::filesystem::path(e.file), ec);
                        std::filesystem::remove(ThumbOf(e.file), ec);
                        return true;
                    }));
                }
                SaveIndex();
                if (gone) logger::info("Pictures: {} pose picture(s) from before 2.1.1 deleted (framed from behind or too wide); they are taken again", gone);
            }
        } catch (const std::exception& e) {
            logger::warn("Pictures: pictures/index.json could not be read: {}", e.what());
        }
    }

    // g_mx held.
    void SaveIndex()
    {
        json npcs = json::object();
        for (const auto& [key, p] : g_index) {
            json pics = json::array();
            for (const auto& e : p.pictures) pics.push_back({ { "id", e.id }, { "file", e.file }, { "description", e.description } });
            npcs[key] = { { "name", p.name }, { "pictures", pics } };
        }
        try {
            std::filesystem::create_directories(Folder());
            const auto tmp = std::filesystem::path(IndexPath().wstring() + L".tmp");
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                out << json{ { "version", 1 }, { "cameraFixed", true }, { "posesFramed", true }, { "npcs", npcs } }.dump(1);
            }
            // Mod Organizer's virtual folders can refuse a rename over the file now and then ("Access is denied"): try
            // again, then write the file in place.
            std::error_code ec;
            for (int attempt = 0; attempt < 3; ++attempt) {
                std::filesystem::rename(tmp, IndexPath(), ec);
                if (!ec) {
                    if (attempt > 0) logger::info("Pictures: pictures/index.json written on try {}", attempt + 1);
                    return;
                }
                std::this_thread::sleep_for(60ms);
            }
            logger::warn("Pictures: pictures/index.json could not replace the old one ({}, code {}); writing it in place", ec.message(), ec.value());
            {
                std::ofstream out(IndexPath(), std::ios::binary | std::ios::trunc);
                out << json{ { "version", 1 }, { "cameraFixed", true }, { "posesFramed", true }, { "npcs", npcs } }.dump(1);
                if (!out) throw std::runtime_error("writing it in place failed too");
            }
            std::filesystem::remove(tmp, ec);
        } catch (const std::exception& e) {
            logger::warn("Pictures: pictures/index.json could not be written: {}", e.what());
        }
    }

    std::string Describe(const Meme& a_meme, const std::string& a_name)
    {
        auto text = a_meme.say;
        for (auto at = text.find("{name}"); at != std::string::npos; at = text.find("{name}", at + a_name.size())) text.replace(at, 6, a_name);
        if (!a_meme.use.empty()) text += " (" + a_meme.use + ")";
        return text;
    }

    // g_mx held: the camera back where the view put it (the last picture's turn and zoom undone). A zoom step is one
    // wheel notch (deltaY -120 closer), always at the middle of the picture: with the figure aim Phantasm pans the
    // camera toward the point zoomed at, and that pan is not undone by zooming back. 1.11.0 zoomed at the upper middle,
    // and a close-up whose zoom ran before its face aim took effect left the camera panned off the NPC for the rest of
    // the session (whole-figure pictures of a hand, or of nothing).
    constexpr float kZoomStep = 120.0f;
    // 2.1.1: a pose picture's zoom: five steps out from the face (x2.46 of the head-and-shoulders distance, the
    // views' limit is x2.6, so ResetCamera's five steps back land on x1 again)
    constexpr int kPoseZoomOut = -5;
    void ResetCamera()
    {
        if (!g_s.view) return;
        if (std::abs(g_s.turned) > 0.01f || std::abs(g_s.pitched) > 0.01f) g_api->Orbit(g_s.view, -g_s.turned, -g_s.pitched);
        if (g_s.zoomed) g_api->Zoom(g_s.view, kZoomStep * static_cast<float>(g_s.zoomed), 0.5f, 0.5f);
        g_s.turned = 0.0f;
        g_s.pitched = 0.0f;
        g_s.zoomed = 0;
    }

    // g_mx held: this picture's hints on the view.
    // ---- Undressed pictures (NSFW, 1.13.0) -----------------------------------------------------------------------
    // With the NSFW switch and wcNsfwPictures on, some of an adult NPC's pictures are taken with one or two worn pieces
    // off (the body piece mostly, sometimes with what is under it, or the hands, feet or head). Phantasm draws the real
    // actor, and armour meshes usually carry the body under them, so the pieces are really taken off: only while the NPC
    // is out of the player's sight (in sight again, they go back on at once and the picture is dropped), for a few
    // seconds, and put back with the same enchantment and tempering. The equip events of that NPC in that window are
    // stopped by a sink placed first, so SkyrimNet writes no "unequipped" event into anyone's history and outfit mods do
    // not react; a journal (Data/SKSE/Plugins/Oculory/redress.json) puts them back after a crash or a load.
    struct Worn
    {
        RE::TESObjectARMO* armor = nullptr;
        RE::EnchantmentItem* enchantment = nullptr;
        float health = 1.0f;
        std::string name;
    };
    std::vector<Worn> g_off;   // g_mx held: what is off now, and on whom (g_offActor)
    RE::FormID g_offActor = 0;
    std::atomic<RE::FormID> g_swallowActor{ 0 };
    std::atomic<std::int64_t> g_swallowUntil{ 0 };

    class EquipSwallow final : public RE::BSTEventSink<RE::TESEquipEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
        {
            if (a_event && a_event->actor && a_event->actor->GetFormID() == g_swallowActor.load() &&
                Clock::now().time_since_epoch().count() < g_swallowUntil.load()) {
                return RE::BSEventNotifyControl::kStop;
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    void Swallow(RE::FormID a_actor, std::chrono::seconds a_for)
    {
        static EquipSwallow s_sink;
        static bool s_added = false;
        if (!s_added) {
            if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
                holder->PrependEventSink<RE::TESEquipEvent>(&s_sink);
                s_added = true;
            }
        }
        g_swallowActor = a_actor;
        g_swallowUntil = (Clock::now() + a_for).time_since_epoch().count();
    }
    std::filesystem::path JournalPath() { return GameFolder() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"redress.json"; }

    constexpr int kNsfwPictures = 3;   // undressed pictures per NPC, beyond wcPictureCount
    bool NsfwPictures()
    {
        const auto n = Config::Get("wcNsfw"), p = Config::Get("wcNsfwPictures");
        return n.is_boolean() && n.get<bool>() && (!p.is_boolean() || p.get<bool>());
    }
    bool Adult(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsChild()) return false;
        auto* race = a_actor->GetRace();
        return race && !race->IsChildRace();
    }
    // In the player's sight: the head or the middle of the body inside the camera's view, and nothing in between.
    bool InSight(RE::Actor* a_actor)
    {
        auto* cam = RE::Main::WorldRootCamera();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!cam || !player || !a_actor) return true;
        auto head = Eyes::Head(a_actor);
        auto mid = a_actor->GetPosition();
        mid.z += 60.0f;
        if (!cam->PointInFrustum(head, 40.0f) && !cam->PointInFrustum(mid, 60.0f)) return false;
        bool unused = false;
        return player->HasLineOfSight(a_actor, unused);
    }

    // g_mx held, game thread: one or two worn pieces off a_actor; false if nothing suits.
    bool TakeOff(RE::Actor* a_actor)
    {
        constexpr std::uint32_t kHead = 1u << 0, kHair = 1u << 1, kBody = 1u << 2, kHands = 1u << 3, kFeet = 1u << 7, kCirclet = 1u << 12;
        constexpr std::uint32_t kUnder = (1u << 19) | (1u << 22) | (1u << 24) | (1u << 26);   // slots 49, 52, 54, 56
        struct Piece
        {
            RE::TESObjectARMO* armor;
            RE::ExtraDataList* list;
            std::uint32_t mask;
        };
        std::vector<Piece> worn;
        auto inv = a_actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
        for (auto& [obj, data] : inv) {
            auto& entry = data.second;
            if (!entry || !entry->IsWorn()) continue;
            auto* armor = obj ? obj->As<RE::TESObjectARMO>() : nullptr;
            if (!armor) continue;
            RE::ExtraDataList* list = nullptr;
            if (entry->extraLists) {
                for (auto* x : *entry->extraLists) {
                    if (x && (x->HasType<RE::ExtraWorn>() || x->HasType<RE::ExtraWornLeft>())) { list = x; break; }
                }
            }
            worn.push_back({ armor, list, armor->GetSlotMask().underlying() });
        }
        const auto find = [&](std::uint32_t a_mask) -> std::vector<Piece> {
            std::vector<Piece> out;
            for (const auto& p : worn) {
                if (p.mask & a_mask) out.push_back(p);
            }
            return out;
        };
        static std::mt19937 rng{ std::random_device{}() };
        const auto roll = std::uniform_int_distribution<int>(0, 99)(rng);
        std::vector<Piece> off;
        const auto body = find(kBody);
        if (!body.empty() && roll < 70) {
            off.push_back(body.front());
            if (roll < 30) {
                for (const auto& p : find(kUnder)) {
                    if (!(p.mask & kBody)) off.push_back(p);
                }
            } else if (roll < 45) {
                for (const auto& p : find(kFeet | kHands)) {
                    if (!(p.mask & kBody) && off.size() < 3) off.push_back(p);
                }
            }
        } else {
            auto others = find(kFeet | kHands | kHead | kCirclet | kHair);
            std::erase_if(others, [&](const Piece& p) { return (p.mask & kBody) || (p.mask == kHair); });   // a wig is no piece of clothing
            std::shuffle(others.begin(), others.end(), rng);
            for (std::size_t i = 0; i < others.size() && i < 2; ++i) off.push_back(others[i]);
            if (off.empty() && !body.empty()) off.push_back(body.front());
        }
        if (off.empty()) return false;
        Swallow(a_actor->GetFormID(), 30s);
        auto* mgr = RE::ActorEquipManager::GetSingleton();
        json journal = { { "actor", a_actor->GetFormID() }, { "armors", json::array() } };
        g_off.clear();
        for (const auto& p : off) {
            Worn w{ p.armor, nullptr, 1.0f, p.armor->GetName() ? Util::GameText(p.armor->GetName()) : std::string("clothes") };
            if (p.list) {
                if (const auto* e = p.list->GetByType<RE::ExtraEnchantment>()) w.enchantment = e->enchantment;
                if (const auto* h = p.list->GetByType<RE::ExtraHealth>()) w.health = h->health;
            }
            if (!mgr->UnequipObject(a_actor, p.armor, p.list, 1, nullptr, false, true, false, true)) continue;
            journal["armors"].push_back(p.armor->GetFormID());
            g_off.push_back(std::move(w));
        }
        if (g_off.empty()) return false;
        g_offActor = a_actor->GetFormID();
        try {
            std::ofstream out(JournalPath(), std::ios::binary | std::ios::trunc);
            out << journal.dump();
        } catch (...) {}
        return true;
    }
    // g_mx held, game thread: what TakeOff took off goes back on (the same enchanted or tempered copy where there is one).
    // a_keepJournal: before a load (the save being loaded may hold them off; the journal puts them back after it).
    void PutBack(bool a_keepJournal = false)
    {
        if (g_off.empty()) return;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_offActor);
        if (actor) {
            Swallow(g_offActor, 3s);
            auto* mgr = RE::ActorEquipManager::GetSingleton();
            auto inv = actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
            for (const auto& w : g_off) {
                RE::ExtraDataList* list = nullptr;
                if (const auto it = inv.find(w.armor); it != inv.end() && it->second.second && it->second.second->extraLists) {
                    for (auto* x : *it->second.second->extraLists) {
                        if (!x) continue;
                        const auto* e = x->GetByType<RE::ExtraEnchantment>();
                        const auto* h = x->GetByType<RE::ExtraHealth>();
                        if ((e ? e->enchantment : nullptr) == w.enchantment && std::abs((h ? h->health : 1.0f) - w.health) < 0.001f) { list = x; break; }
                    }
                }
                mgr->EquipObject(actor, w.armor, list, 1, nullptr, false, true, false, true);
            }
        }
        g_off.clear();
        g_offActor = 0;
        std::error_code ec;
        if (!a_keepJournal) std::filesystem::remove(JournalPath(), ec);
    }
    // Game thread: a journal left by a crash or a load in the middle: the pieces it names go back on.
    void PutBackFromJournal()
    {
        std::error_code ec;
        if (!std::filesystem::exists(JournalPath(), ec)) return;
        try {
            std::ifstream in(JournalPath(), std::ios::binary);
            const auto j = json::parse(in);
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(j.value("actor", 0u));
            if (actor) {
                auto* mgr = RE::ActorEquipManager::GetSingleton();
                for (const auto& f : j.value("armors", json::array())) {
                    auto* armor = f.is_number() ? RE::TESForm::LookupByID<RE::TESObjectARMO>(f.get<RE::FormID>()) : nullptr;
                    if (armor && actor->GetInventoryCounts()[armor] > 0 && !actor->GetWornArmor(armor->GetFormID())) {
                        mgr->EquipObject(actor, armor, nullptr, 1, nullptr, false, true, false, true);
                    }
                }
                logger::info("Pictures: {}'s pieces put back on from the journal (a load or crash came while they were off)", actor->GetName());
            }
        } catch (...) {}
        std::filesystem::remove(JournalPath(), ec);
    }
    // g_mx held: an undressed picture's pieces back on at once (they came into sight, the session ends).
    void PutBackNow(const char* a_why)
    {
        if (g_s.stripPhase == 0 && g_off.empty()) return;
        if (!g_off.empty()) logger::info("Pictures: {}'s pieces back on ({})", g_s.name, a_why);
        PutBack();
        if (g_s.view) {
            g_api->SetHint(g_s.view, "freeze", "off");
            g_api->Refresh(g_s.view);
        }
        if (g_s.stripPhase == 2 || g_s.stripPhase == 1) {
            g_s.stripVoid = true;
            if (!g_s.requested && g_s.next < g_s.jobs.size()) g_s.jobs[g_s.next].skip = true;   // no picture of them dressed under its name
        }
        g_s.stripPhase = 0;
    }

    void ApplyJob()
    {
        const auto& job = g_s.jobs[g_s.next];
        ResetCamera();
        float turnDeg = static_cast<float>(job.meme.turn);
        float pitchPx = 0.0f;
        int zoomSteps = job.meme.zoom;
        std::string aimMode = job.meme.framing == "face" ? "face" : "figure";
        if (job.angle) {
            const auto& a = *job.angle;
            // Convert Selfie Studio [right, ahead, up] into Phantasm Orbit (positive turn = toward actor's left)
            turnDeg = -std::atan2(a.at[0], a.at[1]) * 57.2957795f;
            float tgtY = 4.0f, tgtZ = 3.0f;
            if (a.target == "bust") tgtY = 10.0f, tgtZ = -21.0f;
            else if (a.target == "groin") tgtY = 6.0f, tgtZ = -52.0f;
            else if (a.target == "butt") tgtY = -10.0f, tgtZ = -52.0f;
            const float dx = a.at[0], dy = a.at[1] - tgtY, dz = a.at[2] - tgtZ;
            const float horiz = std::max(6.0f, std::hypot(dx, dy));
            const float elevDeg = std::atan2(dz, horiz) * 57.2957795f;
            pitchPx = std::clamp(elevDeg * 2.2f, -120.0f, 120.0f);
            if (a.target == "face") {
                aimMode = "face";
                const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (job.meme.zoom >= 0) zoomSteps = dist < 26.0f ? 2 : dist < 36.0f ? 1 : dist > 52.0f ? -1 : 0;
            } else {
                // Full-figure render at the exact azimuth & elevation; Save() crops to bust/groin/butt cleanly with zero pan drift
                aimMode = "figure";
                zoomSteps = 0;
            }
        }
        if ((std::abs(turnDeg) > 0.1f || std::abs(pitchPx) > 0.1f) && g_api->Orbit(g_s.view, turnDeg, pitchPx) == PHANTASM_API::Result::Ok) {
            g_s.turned = turnDeg;
            g_s.pitched = pitchPx;
        }
        if (zoomSteps && g_api->Zoom(g_s.view, -kZoomStep * static_cast<float>(zoomSteps), 0.5f, 0.5f) == PHANTASM_API::Result::Ok) g_s.zoomed = zoomSteps;
        g_api->SetHint(g_s.view, "idle", job.idle.c_str());   // "" = the idle cycle
        if (!job.meme.expression.empty()) Poses::RestFace(g_s.fid, 25.0f);   // 2.2.0: the eyes (Poses::FaceFrames)
        g_api->SetHint(g_s.view, "expression", job.meme.expression.c_str());
        g_api->SetHint(g_s.view, "face", job.meme.face.c_str());   // "" = none; ignored by every Phantasm so far
        g_api->SetHint(g_s.view, "lighting", job.meme.lighting.c_str());
        g_api->SetHint(g_s.view, "aim", aimMode.c_str());
        g_s.due = Clock::now() + (job.idle.empty() ? 2s : 4s);   // the pose and the face settle first
        g_s.deadline = g_s.due + 20s;
        g_s.requested = false;
        g_s.stripVoid = false;
        if (job.strip) {   // the view is frozen first; the pieces come off a moment later (Tick)
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
            if (!NsfwPictures() || !Adult(actor) || InSight(actor) || actor->IsInCombat()) {
                g_s.jobs[g_s.next].skip = true;
                g_s.due = Clock::now();
                return;
            }
            g_api->SetHint(g_s.view, "freeze", "on");
            g_s.stripPhase = 1;
            g_s.stripAt = Clock::now() + 600ms;
            g_s.due = Clock::now() + 4s;
            g_s.deadline = g_s.due + 20s;
        }
    }

    // g_mx held: the expression and the idle are kept per actor for the session, so they are taken back before the
    // view closes (another mod's view of the same NPC would show them otherwise).
    void Wind(const char* a_why)
    {
        PutBackNow(a_why);
        logger::info("Pictures: {} for {}: {} new picture(s)", a_why, g_s.name.empty() ? std::string("?") : g_s.name, g_s.saved);
        Poses::RestFace(g_s.fid, 0.0f);   // their face is their own again
        if (g_s.view) {
            ResetCamera();
            g_api->SetHint(g_s.view, "expression", "");
            g_api->SetHint(g_s.view, "face", "");
            g_api->SetHint(g_s.view, "idle", "");
            g_api->SetHint(g_s.view, "aim", "");
            g_s.step = Step::Closing;
            g_s.due = Clock::now() + 1500ms;
            g_s.deadline = g_s.due + 5s;
        } else {
            g_s = Session{};
        }
    }

    void Abort(const char* a_why)
    {
        if (!g_s.key.empty()) g_retryAt[g_s.key] = Clock::now() + 10min;
        Wind(a_why);
    }

    // Worker thread: one picture to a JPEG file, then into the index.
    void Save(std::vector<std::uint8_t> a_rgba, int a_w, int a_h, std::string a_key, std::string a_name, std::string a_id,
        std::string a_description, std::optional<AngleCore::Angle> a_angle = std::nullopt)
    {
        ++g_writing;
        Util::Spawn("Pictures.cpp:557 worker", [rgba = std::move(a_rgba), w0 = a_w, h0 = a_h, key = std::move(a_key), name = std::move(a_name), id = std::move(a_id),
                        description = std::move(a_description), angle = std::move(a_angle)]() {
            std::vector<std::uint8_t> jpg;
            const auto put = [](void* ctx, void* data, int size) {
                auto* out = static_cast<std::vector<std::uint8_t>*>(ctx);
                out->insert(out->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
            };
            // 2.0.8: meme pictures through DLSS NR when it is on (Phantasm takes Figure stills before its own NR), and
            // at 92 (88 before)
            std::vector<std::uint8_t> px(rgba);   // the lambda's own copy is const
            int a_w = w0, a_h = h0;
            if (angle && angle->target != "face") {
                if (const auto cut = Framing::CutTarget(Framing::FindFigure(px.data(), a_w, a_h), a_w, a_h, angle->target, angle->yaw, angle->pitch); cut.cut) {
                    px = Framing::Crop(px, a_w, cut);
                    a_w = a_h = cut.side;
                    if (a_w < 512) {
                        px = Framing::ScaleSquare(px, a_w, 512);
                        a_w = a_h = 512;
                    }
                    logger::debug("Pictures: {} '{}' framed on {} ({}): {} px", name, id, angle->target, angle->title, a_w);
                }
            } else if (const auto cut = Framing::CutAround(Framing::FindFigure(px.data(), a_w, a_h), a_w, a_h); cut.cut) {
                // 2.1.1: cut down to the figure (Framing): a Figure still frames a standing figure with room to spare, and
                // a pose on the ground filled a third of the picture
                px = Framing::Crop(px, a_w, cut);
                logger::debug("Pictures: {} '{}' cut to the figure: {} px of {}", name, id, cut.side, a_w);
                a_w = a_h = cut.side;
            }
            if (angle && std::abs(angle->roll) >= 0.5f && a_w == a_h) {
                px = Framing::RotateZoom(px, a_w, angle->roll);
            }
            const bool nrLater = Neural::Deferred();   // 2.1.1: NR in a quiet moment (after the file is written)
            if (!nrLater) Neural::Process(px, a_w, a_h, "a meme picture");
            const bool encoded = stbi_write_jpg_to_func(put, &jpg, a_w, a_h, 4, px.data(), 92) != 0;
            const auto file = Slug(name) + "_" + id + ".jpg";
            bool written = false;
            if (encoded) {
                try {
                    std::filesystem::create_directories(Folder());
                    std::ofstream out(Folder() / std::filesystem::path(file), std::ios::binary | std::ios::trunc);
                    out.write(reinterpret_cast<const char*>(jpg.data()), static_cast<std::streamsize>(jpg.size()));
                    written = static_cast<bool>(out);
                } catch (...) {}
            }
            if (written && nrLater) Neural::Later(Folder() / std::filesystem::path(file), 92, "a meme picture");
            if (written) {   // and its preview for the menu: about 320 px, each pixel the mean of a block (160 before 1.11.0)
                const int f = std::max(1, std::min(a_w, a_h) / 320), tw = a_w / f, th = a_h / f;
                std::vector<std::uint8_t> thumbPx(static_cast<std::size_t>(tw) * th * 4);
                for (int y = 0; y < th; ++y) {
                    for (int x = 0; x < tw; ++x) {
                        for (int c = 0; c < 4; ++c) {
                            unsigned sum = 0;
                            for (int dy = 0; dy < f; ++dy) {
                                for (int dx = 0; dx < f; ++dx) sum += px[(static_cast<std::size_t>(y * f + dy) * a_w + (x * f + dx)) * 4 + c];
                            }
                            thumbPx[(static_cast<std::size_t>(y) * tw + x) * 4 + c] = static_cast<std::uint8_t>(sum / (f * f));
                        }
                    }
                }
                std::vector<std::uint8_t> png;
                if (stbi_write_png_to_func(put, &png, tw, th, 4, thumbPx.data(), tw * 4)) {
                    try {
                        std::filesystem::create_directories(ThumbOf(file).parent_path());
                        std::ofstream out(ThumbOf(file), std::ios::binary | std::ios::trunc);
                        out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
                    } catch (...) {}
                }
            }
            if (written) {
                std::scoped_lock lock(g_mx);
                auto& p = g_index[key];
                p.name = name;
                std::erase_if(p.pictures, [&](const Entry& e) { return e.id == id; });
                p.pictures.push_back({ id, file, description });
                SaveIndex();
                logger::info("Pictures: {} '{}' saved ({} KB)", name, id, jpg.size() / 1024);
            } else {
                logger::warn("Pictures: {} '{}' could not be saved", name, id);
            }
            --g_writing;
        });
    }

    void OnStill(const PHANTASM_API::Still* a_still, void*)
    {
        if (!a_still) return;
        std::scoped_lock lock(g_mx);
        if (g_s.step != Step::Shooting || !g_s.requested || a_still->requestId != g_s.request) return;
        g_s.requested = false;
        const auto& job = g_s.jobs[g_s.next];
        const std::string reason = a_still->reason ? a_still->reason : "";
        const bool undressed = job.strip && g_s.stripPhase == 2;
        if (job.strip && g_s.stripPhase != 0) {   // the view frozen again; the pieces go back on a moment later (Tick)
            g_api->SetHint(g_s.view, "freeze", "on");
            g_s.stripPhase = 3;
            g_s.stripAt = Clock::now() + 600ms;
        }
        if (job.strip && (!undressed || g_s.stripVoid)) {
            logger::info("Pictures: {} '{}' undressed: not kept (they came into sight)", g_s.name, job.meme.id);
        } else if (a_still->ok && a_still->rgba && a_still->width && a_still->height) {
            const std::size_t bytes = static_cast<std::size_t>(a_still->width) * a_still->height * 4;
            std::vector<std::uint8_t> rgba(a_still->rgba, a_still->rgba + bytes);
            auto description = Describe(job.meme, g_s.name);
            if (job.angle && !job.angle->title.empty()) {
                if (job.angle->target == "bust") description += ", framed on the bust/torso (" + job.angle->title + ")";
                else if (job.angle->target == "groin") description += ", framed on the groin (" + job.angle->title + ")";
                else if (job.angle->target == "butt") description += ", rear angle framed on the butt (" + job.angle->title + ")";
                else description += " (" + job.angle->title + " angle)";
            }
            if (undressed) description += "; " + g_s.name + " has " + g_s.missing + " off";
            Save(std::move(rgba), static_cast<int>(a_still->width), static_cast<int>(a_still->height), g_s.key, g_s.name,
                undressed ? job.meme.id + "_nsfw" : job.meme.id, description, job.angle);
            ++g_s.saved;
            g_s.timeoutsInRow = 0;
        } else {
            logger::info("Pictures: no picture of {} '{}' ({})", g_s.name, job.meme.id, reason);
            if (reason == "not-drawing" || reason == "view-ended") {
                Abort("the view stopped");
                return;
            }
            // Drifa's twelve pictures each timed out in 1.12.0: two minutes of Phantasm work for one picture.
            if (reason == "timed-out" && ++g_s.timeoutsInRow >= 2) {
                Abort("two pictures in a row timed out");
                return;
            }
        }
        if (g_s.stripPhase == 3) {   // the next picture waits until the pieces are back on (Tick)
            ++g_s.next;
            return;
        }
        if (++g_s.next < g_s.jobs.size()) ApplyJob();
        else Wind("done");
    }

    // 1.17.0: the installed pose packs' poses as pictures too: Phantasm plays a pose's animation file on its view of the
    // NPC (the idle hint "file:..."), found through the packs' FNIS lists (Poses.cpp). A few of each kind, picked once a
    // session, so NPCs' pictures are not only their own idles and faces. Off with wcPhantasmPoses.
    void AddPoseMemes()   // g_mx held, once
    {
        static bool added = false;
        if (added) return;
        added = true;
        const auto flag = Config::Get("wcPhantasmPoses");
        if (flag.is_boolean() && !flag.get<bool>()) return;
        struct Kind
        {
            const char* word;
            const char* expression;
            const char* lighting;
            const char* say;
            const char* use;
        };
        static const Kind kinds[] = {
            { "vsign", "happy", "daylight", "{name} flashing a V sign", "cheerful, posing, a win, showing off" },
            { "heart", "happy", "studio", "{name} making a heart with their hands", "love, thanks, affection, flirting" },
            { "posestand", "", "studio", "{name} striking a pose", "confident, showing off an outfit, ready for anything" },
            { "kneel", "", "hearth", "{name} kneeling, posing for the picture", "humble, pleading, dramatic, devoted" },
            { "posesit", "", "hearth", "{name} sitting on the ground, posing", "relaxing, waiting, bored, at ease" },
            { "dance", "happy", "studio", "{name} mid-dance", "celebrating, partying, good news" },
            { "ballet", "", "studio", "{name} in a graceful ballet pose", "elegance, grace, showing off" },
        };
        int added_n = 0;
        for (const auto& k : kinds) {
            int i = 0;
            for (const auto& pose : Poses::PosingSample(k.word, 3)) {
                // 2.1.1: aimed at the face, zoomed out (zoom < 0): a pose's animation turns and moves the body away
                // from where the NPC faces, so a camera from their heading showed many from behind, low in the
                // picture; aimed at the face it is in front of them wherever the pose puts them
                Meme meme{ std::format("pose_{}_{}", k.word, ++i), "face", k.expression, k.lighting, k.say, k.use };
                meme.zoom = kPoseZoomOut;
                meme.idle.push_back("file:" + pose.file);
                g_catalog.push_back(std::move(meme));
                ++added_n;
            }
        }
        if (added_n) logger::info("Pictures: {} pose-pack poses added to the pictures", added_n);
    }

    // 2.2.1: on their own two feet: not in bed, on a chair, knocked down or bleeding out, nor lying some other way (a
    // mod's furniture or idle). A picture without a pose of its own shows them as they are in the world, and someone
    // asleep in bed came out as a "hero pose" curled up in mid-air, seen from the feet.
    bool Upright(RE::Actor* a_actor)
    {
        const auto* st = a_actor ? a_actor->AsActorState() : nullptr;
        if (!st || st->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || st->IsBleedingOut() || st->IsSwimming() || st->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal ||
            a_actor->IsOnMount()) return false;
        auto* root = a_actor->Get3D(false);
        const auto* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
        const auto* hips = root ? root->GetObjectByName("NPC Pelvis [Pelv]") : nullptr;
        if (!head || !hips) return true;   // (another skeleton: the game's word for it)
        const auto up = head->world.translate - hips->world.translate;
        return up.z > 0.6f * std::sqrt(up.x * up.x + up.y * up.y + up.z * up.z);
    }
    // An idle of theirs that has them lying down, by its name (in lower case).
    bool LyingIdle(const std::string& a_text)
    {
        for (const char* w : { "sleep", "laydown", "lay_down", "lay down", "layingdown", "idlelay", "bedroll", "inbed", "bedidle", "prone", "bleedout", "unconscious", "knockout", "coffin", "corpse", "death", "dead" }) {
            if (a_text.find(w) != std::string::npos) return true;
        }
        const auto at = a_text.find("lying");
        return at != std::string::npos && (at == 0 || a_text[at - 1] != 'f');   // (not flying)
    }

    // g_mx held: the NPC's idles are known; pick the pictures they can play.
    void Plan(const json& a_reply)
    {
        AddPoseMemes();
        std::vector<std::pair<std::string, std::string>> idles;   // id, its id and label in lower case
        for (const auto& i : a_reply.value("idles", json::array())) {
            const auto id = i.value("id", std::string{});
            const auto text = Util::Lower(id + " " + i.value("label", std::string{}));
            if (!id.empty() && !LyingIdle(text)) idles.emplace_back(id, text);
        }
        std::set<std::string> have;
        if (const auto it = g_index.find(g_s.key); it != g_index.end()) {
            for (const auto& e : it->second.pictures) have.insert(e.id);
        }
        std::vector<Job> all;   // every picture they can take (its idle found)
        // The face hint (morphs on top of the mood) was expected in Phantasm 1.4.0, but 1.4.0 came without it (2.1.3: its
        // hint list has none), and a picture that is its face morphs (an eye roll) taken without them shows nothing of
        // the kind. Off until a Phantasm build has the hint: set its version here then.
        constexpr std::uint32_t kFaceHintSince = 0;   // 0: no Phantasm build has it yet
        const bool faceHint = kFaceHintSince != 0 && g_api->pluginVersion >= kFaceHintSince;
        for (const auto& meme : g_catalog) {
            if (meme.needsFace && !faceHint) continue;
            if (meme.idle.empty()) {
                all.push_back({ meme, "" });
                continue;
            }
            if (Util::Lower(meme.idle.front()).starts_with("file:")) {
                all.push_back({ meme, meme.idle.front() });
                continue;
            }
            std::string found;
            for (const auto& word : meme.idle) {
                const auto w = Util::Lower(word);
                for (const auto& [id, text] : idles) {
                    if (text.find(w) != std::string::npos) { found = id; break; }
                }
                if (!found.empty()) break;
            }
            if (!found.empty()) all.push_back({ meme, found });
        }
        std::vector<Job> can, canStrip;
        for (const auto& j : all) {
            if (!have.contains(j.meme.id)) can.push_back(j);
            // An undressed one shows the whole figure: no face close-ups, no zoom.
            if (!have.contains(j.meme.id + "_nsfw") && j.meme.framing != "face" && j.meme.zoom == 0) canStrip.push_back(j);
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::shuffle(can.begin(), can.end(), rng);
        std::shuffle(canStrip.begin(), canStrip.end(), rng);
        const int haveNsfw = static_cast<int>(std::count_if(have.begin(), have.end(), [](const std::string& id) { return id.ends_with("_nsfw"); }));
        int room = Wanted() - (static_cast<int>(have.size()) - haveNsfw);   // the undressed ones have room of their own
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
        // 1.16.0: no undressed meme pictures any more. They took pieces off at random, out of the player's sight and
        // hidden from SkyrimNet, and followers seemed to strip for no reason. Undressing is the NPC's own choice now,
        // for selfies (Undress.cpp). The old ones stay in the index; none are taken.
        const int stripRoom = 0;
        (void)haveNsfw;
        const bool strip = stripRoom > 0 && !canStrip.empty();
        if (room <= 0 || can.empty()) {   // only undressed ones are left to take
            if (strip) {
                room = 0;
                can.clear();
            }
        }
        if ((room <= 0 || can.empty()) && !strip) {
            g_retryAt[g_s.key] = Clock::now() + 30min;
            Wind(can.empty() ? "nothing left to take" : "full");
            return;
        }
        // Poses first where there are any: a mix of what they do and faces they pull.
        std::stable_partition(can.begin(), can.end(), [](const Job& j) { return !j.idle.empty(); });
        std::vector<Job> pick;
        const auto poses = static_cast<int>(std::count_if(can.begin(), can.end(), [](const Job& j) { return !j.idle.empty(); }));
        const int fromPoses = std::min(poses, (room + 1) / 2);
        for (int i = 0; i < fromPoses; ++i) pick.push_back(can[static_cast<std::size_t>(i)]);
        for (std::size_t i = static_cast<std::size_t>(poses); i < can.size() && static_cast<int>(pick.size()) < room; ++i) pick.push_back(can[i]);
        for (std::size_t i = static_cast<std::size_t>(fromPoses); i < static_cast<std::size_t>(poses) && static_cast<int>(pick.size()) < room; ++i) pick.push_back(can[i]);
        if (strip) {   // NSFW: up to kNsfwPictures undressed ones per NPC, in among the others
            for (int i = 0; i < stripRoom && i < static_cast<int>(canStrip.size()); ++i) {
                Job j = canStrip[static_cast<std::size_t>(i)];
                j.strip = true;
                const auto at = std::uniform_int_distribution<std::size_t>(0, pick.size())(rng);
                pick.insert(pick.begin() + static_cast<std::ptrdiff_t>(at), j);
            }
        }
        // Unrestricted Selfie Studio angle profiles apply to meme pictures as well (face, bust, groin, butt, custom).
        if (SelfieStudio::EnabledCount() > 0) {
            for (auto& j : pick) {
                if (const auto chosen = SelfieStudio::PickAngle(g_s.fid)) {
                    j.angle = chosen->angle;
                    SelfieStudio::NoteUsed(g_s.fid, chosen->angle.title);
                }
            }
        }
        g_s.jobs = std::move(pick);
        g_s.next = 0;
        g_s.step = Step::Shooting;
        logger::info("Pictures: taking {} picture(s) of {} ({} idle(s) to pose with)", g_s.jobs.size(), g_s.name, idles.size());
        ApplyJob();
    }

    void OnEvent(const PHANTASM_API::Event* a_event, void*)
    {
        if (!a_event) return;
        std::scoped_lock lock(g_mx);
        if (!g_s.view || a_event->view != g_s.view) return;
        using K = PHANTASM_API::EventKind;
        switch (a_event->kind) {
        case K::Shown:
            if (a_event->lastSeen) {   // a kept look: no pose would play on it
                Abort("they went out of sight");
                return;
            }
            if (g_s.step == Step::Opening) {
                g_s.step = Step::Querying;
                g_s.deadline = Clock::now() + 14s;
                g_s.requery = Clock::now() + 1500ms;   // the view's first frames read the NPC's animations
            }
            break;
        case K::Reply:
            if (g_s.step == Step::Querying && a_event->key && std::string_view(a_event->key) == "idles") {
                json reply;
                try { reply = json::parse(a_event->json ? a_event->json : "{}"); } catch (...) {}
                if (!reply.value("available", true) && ++g_s.queries < 30) {   // asked a moment early: ask again
                    g_api->QueryHint(g_s.view, "idles");
                    return;
                }
                // The list fills in as Phantasm reads the NPC's animations: ask again a few times, a second apart,
                // while it is short, and plan with the longest one.
                const auto count = reply.value("idles", json::array()).size();
                if (!g_s.bestIdles.is_object() || count > g_s.bestIdles.value("idles", json::array()).size()) g_s.bestIdles = reply;
                if (count < 8 && ++g_s.queries < 6) {
                    g_s.requery = Clock::now() + 1s;
                    return;
                }
                Plan(g_s.bestIdles);
            }
            break;
        case K::Ended:
            g_s.view = 0;
            if (g_s.step == Step::Closing) g_s = Session{};
            else Abort(a_event->reason && *a_event->reason ? a_event->reason : "ended");
            break;
        default:
            break;
        }
    }

    // ---- Avatars ---------------------------------------------------------------------------------------------------
    // One portrait of each person, the player and the channel's people near them: Phantasm draws their head and
    // shoulders on their own on a transparent ground (Portrait); it is saved as avatars/<slug>.png beside the page,
    // for the box's avatars (the player's panel, the cards on names).
    std::filesystem::path AvatarFolder() { return Hosts::Root() / L"avatars"; }
    std::set<std::string> g_avatars;   // slugs with a file
    std::set<std::string> g_sigils;    // the shipped drawings: divine_<god>, emblem_<kind> (2.0.0); never deleted
    std::set<std::string> g_studio;    // slugs taken in the studio (a copy of the NPC in their default outfit): retaken
                                       // from the real NPC once they are near (avatars/studio.json)
    std::set<std::string> g_realTried; // studio slugs the nearby capture already tried again this session
    std::map<std::string, Clock::time_point> g_avatarRetry;
    // 2.7.2: one person's portrait again, a picture of your own instead of one, and none without a head. All under g_mx.
    std::set<std::string> g_ownFaces;             // slugs with a picture of your own (avatars/own.json): nothing takes those again
    std::map<std::string, std::string> g_again;   // slug -> name: wanted again; the old one stays until the new one is there
    std::map<std::string, std::string> g_shown;   // slug -> the file the pages show since it changed (avatars/again: they keep a picture they have drawn)
    std::map<std::string, int> g_headless;        // how often in a row somebody came without a head
    bool g_yoursSeen = false;                     // your own was looked at this session
    std::uint32_t g_avatarRequest = 0;
    bool g_avatarPending = false;
    std::string g_avatarName;
    Clock::time_point g_avatarAsked{}, g_nextAvatar{};

    bool AvatarsOn()
    {
        const auto v = Config::Get("wcAvatars");
        return (!v.is_boolean() || v.get<bool>()) && Config::Get("worldChat") != json(false);
    }
    void SaveStudioList()   // g_mx held
    {
        try {
            std::filesystem::create_directories(AvatarFolder());
            std::ofstream(AvatarFolder() / L"studio.json", std::ios::trunc) << json(g_studio).dump();
        } catch (...) {}
    }
    // 2.6.0: a portrait with nobody in it: no figure at all, no ground left clear about them, or all of it burnt out to
    // white. A few came like that and were kept, so those people showed a white disc and were never scanned again.
    const char* BlankPortrait(const std::uint8_t* a_px, int a_w, int a_h)
    {
        std::size_t n = 0, there = 0, white = 0;
        for (int y = 0; y < a_h; y += 3) {
            for (int x = 0; x < a_w; x += 3) {
                const auto* p = a_px + (static_cast<std::size_t>(y) * a_w + x) * 4;
                ++n;
                if (p[3] < 128) continue;
                ++there;
                if (p[0] >= 249 && p[1] >= 249 && p[2] >= 249) ++white;
            }
        }
        if (!n || there * 100 < n * 3) return "nobody in it";
        if (white * 100 > there * 55) return "burnt out to white";
        return there * 1000 > n * 995 ? "no clear ground around them" : nullptr;
    }
    // 2.7.2: the drawn avatar of a god, whatever body they are in ("Sam Guevenne", "Avatar of Boethiah": FaceCore::GodOf), ""
    // for everyone else. Nobody takes a portrait of those: what Phantasm would draw is the body they borrowed. g_mx held.
    const std::string& DrawnGod(const std::string& a_name)
    {
        static std::unordered_map<std::string, std::string> s_known;
        static std::size_t s_of = 0;
        if (s_of != g_sigils.size()) s_known.clear(), s_of = g_sigils.size();
        const auto low = Util::Lower(a_name);
        if (const auto it = s_known.find(low); it != s_known.end()) return it->second;
        static std::vector<std::string> s_gods;
        if (s_known.empty()) {
            s_gods.clear();
            for (const auto& g : g_sigils) {
                if (!g.starts_with("divine_")) continue;
                auto n = g.substr(7);
                std::replace(n.begin(), n.end(), '_', ' ');
                s_gods.push_back(n);
            }
        }
        auto god = FaceCore::GodOf(low, s_gods);
        if (god.empty()) {
            // 2.8.2: match names with hyphens/apostrophes (e.g. "Auri-El" -> "auriel", "Y'ffre" -> "yffre")
            std::string stripped;
            for (const char c : low) if (c != '-' && c != '\'') stripped += c;
            if (stripped != low) god = FaceCore::GodOf(stripped, s_gods);
        }
        if (!god.empty()) {
            std::replace(god.begin(), god.end(), ' ', '_');
            if (low != "" && Slug(a_name) != god) logger::info("Pictures: {} is {}: the drawn avatar, no portrait", a_name, god);
            god = "divine_" + god;
        }
        return s_known[low] = god;
    }
    void SaveOwnFaces()   // g_mx held
    {
        try {
            std::filesystem::create_directories(AvatarFolder());
            std::ofstream(AvatarFolder() / L"own.json", std::ios::trunc) << json(g_ownFaces).dump();
        } catch (...) {}
    }
    // A portrait that is there already was written anew: the pages are given it under another name.
    void Changed(const std::string& a_slug)
    {
        static std::atomic<int> s_n{ 0 };
        const auto name = std::format("{}_{}.png", a_slug, ++s_n);
        std::error_code ec;
        std::filesystem::create_directories(AvatarFolder() / L"again", ec);
        std::filesystem::copy_file(AvatarFolder() / std::filesystem::path(a_slug + ".png"), AvatarFolder() / L"again" / std::filesystem::path(name), std::filesystem::copy_options::overwrite_existing, ec);
        std::scoped_lock lock(g_mx);
        std::string old;
        if (ec) g_shown.erase(a_slug);
        else old = std::exchange(g_shown[a_slug], "again/" + name);
        if (!old.empty()) std::filesystem::remove(AvatarFolder() / std::filesystem::path(old), ec);
    }
    void SetAside(const std::string& a_slug)   // the one there is, for "Put the old one back"
    {
        std::error_code ec;
        std::filesystem::create_directories(AvatarFolder() / L"before", ec);
        std::filesystem::copy_file(AvatarFolder() / std::filesystem::path(a_slug + ".png"), AvatarFolder() / L"before" / std::filesystem::path(a_slug + ".png"), std::filesystem::copy_options::overwrite_existing, ec);
    }
    void SayFace(const std::string& a_text)
    {
        Util::RunOnGameThread([a_text] {
            Chat::System(a_text);
            if (auto* host = Hosts::Get()) host->CallBrowser("obNote", Util::Dump(json(a_text)));
        });
    }
    // Once a session: yours without a head (Phantasm before 1.4.0 left it out in first person) is put aside and taken again.
    void LookAtYours()   // a worker
    {
        const auto slug = Slug(Util::PlayerName());
        {
            std::scoped_lock lock(g_mx);
            if (!g_avatars.contains(slug) || g_ownFaces.contains(slug)) return;
        }
        std::ifstream in(AvatarFolder() / std::filesystem::path(slug + ".png"), std::ios::binary);
        const std::vector<std::uint8_t> bytes{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        in.close();
        int w = 0, h = 0, c = 0;
        auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &c, 4);
        const bool head = !px || c != 4 || FaceCore::Head(px, w, h);
        if (px) stbi_image_free(px);
        if (head) return;
        std::error_code ec;
        std::filesystem::create_directories(AvatarFolder() / L"blank", ec);
        std::filesystem::rename(AvatarFolder() / std::filesystem::path(slug + ".png"), AvatarFolder() / L"blank" / std::filesystem::path(slug + ".png"), ec);
        if (ec) return;
        logger::info("Pictures: your portrait has no head: put aside (avatars/blank), to be taken again");
        {
            std::scoped_lock lock(g_mx);
            g_avatars.erase(slug), g_studio.erase(slug), g_avatarRetry.erase(Util::Lower(Util::PlayerName()));
        }
        WorldChat::PushPage();
    }
    // Once for each file (avatars/looked.json keeps their sizes): the blank ones go to avatars/blank and may be taken again.
    void LookAtAvatars()   // a worker
    {
        std::map<std::string, std::uintmax_t> looked;
        try {
            std::ifstream in(AvatarFolder() / L"looked.json");
            if (in) looked = json::parse(in).get<std::map<std::string, std::uintmax_t>>();
        } catch (...) {}
        std::set<std::string> all;
        {
            std::scoped_lock lock(g_mx);
            all = g_avatars;
        }
        int seen = 0, blank = 0;
        for (const auto& slug : all) {
            std::error_code ec;
            const auto path = AvatarFolder() / std::filesystem::path(slug + ".png");
            const auto size = std::filesystem::file_size(path, ec);
            if (ec || (looked.contains(slug) && looked[slug] == size)) continue;
            int w = 0, h = 0, c = 0;
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
            std::ifstream(path, std::ios::binary).read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &c, 4);
            const char* why = px ? c == 4 ? BlankPortrait(px, w, h) : nullptr : "not a picture";   // (one of your own without a clear ground stays)
            if (px) stbi_image_free(px);
            ++seen;
            if (!why) {
                looked[slug] = size;
                continue;
            }
            std::filesystem::create_directories(AvatarFolder() / L"blank", ec);
            std::filesystem::rename(path, AvatarFolder() / L"blank" / std::filesystem::path(slug + ".png"), ec);
            if (ec) continue;
            ++blank;
            logger::info("Pictures: the portrait '{}' has {}: put aside (avatars/blank), to be taken again", slug, why);
            std::scoped_lock lock(g_mx);
            g_avatars.erase(slug);
            if (g_studio.erase(slug)) SaveStudioList();
        }
        if (seen) {
            std::ofstream(AvatarFolder() / L"looked.json", std::ios::trunc) << json(looked).dump();
            logger::info("Pictures: {} portrait(s) looked at, {} blank", seen, blank);
        }
        if (blank) WorldChat::PushPage();
    }
    void LoadAvatars()
    {
        std::error_code ec;
        std::filesystem::remove_all(AvatarFolder() / L"again", ec);   // 2.7.2: last session's
        for (const auto& e : std::filesystem::directory_iterator(AvatarFolder(), ec)) {
            if (e.path().extension() != L".png") continue;
            const auto stem = e.path().stem().string();
            if (stem.starts_with("divine_") || stem.starts_with("emblem_")) g_sigils.insert(stem);
            else g_avatars.insert(stem);
        }
        try {
            std::ifstream in(AvatarFolder() / L"studio.json");
            if (in) {
                for (const auto& s : json::parse(in)) {
                    if (s.is_string() && g_avatars.contains(s.get<std::string>())) g_studio.insert(s.get<std::string>());
                }
            }
        } catch (...) {}
        try {
            std::ifstream in(AvatarFolder() / L"own.json");
            if (in) {
                for (const auto& s : json::parse(in)) {
                    if (s.is_string() && g_avatars.contains(s.get<std::string>())) g_ownFaces.insert(s.get<std::string>());
                }
            }
        } catch (...) {}
        logger::info("Pictures: {} avatar(s) ({} from the studio), {} drawn sigil(s) and emblem(s)", g_avatars.size(), g_studio.size(), g_sigils.size());
        Util::Spawn("Pictures: blank portraits", [] { LookAtAvatars(); });   // 2.6.0
    }
    float ToLinear(std::uint8_t a_c)
    {
        const float c = a_c / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
    std::uint8_t ToSrgb(float a_lin)
    {
        a_lin = std::clamp(a_lin, 0.0f, 1.0f);
        const float c = a_lin <= 0.0031308f ? a_lin * 12.92f : 1.055f * std::pow(a_lin, 1.0f / 2.4f) - 0.055f;
        return static_cast<std::uint8_t>(std::lround(c * 255.0f));
    }
    std::size_t WriteAvatar(const std::string& name, const std::vector<std::uint8_t>& rgba, int w, int h, bool studio);
    // A creature's drawn emblem by its role ("a dragon", "Clavicus Vile's talking dog"), for when no picture of it exists.
    // 2.0.0: who is a creature, by race (SetCreatures, from World chat's roster and traders). Before, the role's words
    // decided, and the innkeeper of Dragon Bridge, the Naked Dragon's owner and Legacy of the Dragonborn's staff showed
    // a dragon. Without a known race, only a role that is a dragon (the whole word, not a place) counts.
    std::unordered_map<std::string, std::string> g_creature;   // lower-case name -> "dragon", "hound", "" (g_mx)
    std::string EmblemFor(const std::string& a_name, const std::string& a_role)
    {
        if (const auto it = g_creature.find(Util::Lower(a_name)); it != g_creature.end())
            return it->second.empty() ? std::string{} : "emblem_" + it->second;
        auto r = " " + Util::Lower(a_role) + " ";
        for (const char* place : { "dragon bridge", "naked dragon", "dragonsreach", "dragon's", "dragonborn" }) {
            for (auto p = r.find(place); p != std::string::npos; p = r.find(place)) r.erase(p, std::strlen(place));
        }
        for (auto p = r.find("dragon"); p != std::string::npos; p = r.find("dragon", p + 1)) {
            const char before = r[p - 1], after = r[p + 6];
            if (!std::isalpha(static_cast<unsigned char>(before)) && (!std::isalpha(static_cast<unsigned char>(after)) || after == 's')) return "emblem_dragon";
        }
        return {};
    }
    void OnAvatarStill(const PHANTASM_API::Still* a_still, void*)
    {
        if (!a_still) return;
        std::string name;
        std::vector<std::uint8_t> rgba;
        int w = 0, h = 0;
        {
            std::scoped_lock lock(g_mx);
            if (!g_avatarPending || a_still->requestId != g_avatarRequest) return;
            g_avatarPending = false;
            name = g_avatarName;
            if (!a_still->ok || !a_still->rgba || !a_still->width || !a_still->height) {
                g_avatarRetry[Util::Lower(name)] = Clock::now() + 30min;
                logger::info("Pictures: no avatar of {} ({})", name, a_still->reason ? a_still->reason : "");
                return;
            }
            // Drawn in the classic pose (skins not yet bound to the skeleton): asked again in a while, as Phantasm advises.
            if (a_still->size >= offsetof(PHANTASM_API::Still, classicPose) + sizeof(bool) && a_still->classicPose) {
                g_avatarRetry[Util::Lower(name)] = Clock::now() + 2min;
                logger::info("Pictures: {}'s avatar came in the classic pose; taken again later", name);
                return;
            }
            w = static_cast<int>(a_still->width);
            h = static_cast<int>(a_still->height);
            rgba.assign(a_still->rgba, a_still->rgba + static_cast<std::size_t>(w) * h * 4);
        }
        Util::Spawn("Pictures.cpp:848 worker", [rgba = std::move(rgba), w, h, name]() {
            if (WriteAvatar(name, rgba, w, h, false)) WorldChat::PushPage();
        });
    }
    // Worker thread: a Portrait still (premultiplied, linear-averaged as it comes) saved as avatars/<slug>.png; studio
    // marks it as taken from a copy. The size in bytes, 0 if it could not be saved.
    std::size_t WriteAvatar(const std::string& name, const std::vector<std::uint8_t>& rgba, int w, int h, bool studio)
    {
        {
            // Half the size, averaged in linear light (premultiplied, as it comes), then straight alpha in sRGB.
            const int ow = w / 2, oh = h / 2;
            std::vector<std::uint8_t> out(static_cast<std::size_t>(ow) * oh * 4);
            for (int y = 0; y < oh; ++y) {
                for (int x = 0; x < ow; ++x) {
                    float c[3] = { 0, 0, 0 }, a = 0;
                    for (int dy = 0; dy < 2; ++dy) {
                        for (int dx = 0; dx < 2; ++dx) {
                            const auto* p = &rgba[(static_cast<std::size_t>(y * 2 + dy) * w + (x * 2 + dx)) * 4];
                            for (int k = 0; k < 3; ++k) c[k] += ToLinear(p[k]);
                            a += p[3] / 255.0f;
                        }
                    }
                    auto* o = &out[(static_cast<std::size_t>(y) * ow + x) * 4];
                    a /= 4.0f;
                    for (int k = 0; k < 3; ++k) o[k] = a > 0.001f ? ToSrgb(c[k] / 4.0f / a) : 0;
                    o[3] = static_cast<std::uint8_t>(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
                }
            }
            if (const char* blank = BlankPortrait(out.data(), ow, oh)) {   // 2.6.0
                logger::info("Pictures: the portrait of {} has {}: not kept", name, blank);
                return 0;
            }
            const bool you = Util::Lower(name) == Util::Lower(Util::PlayerName());
            if (!studio && !FaceCore::Head(out.data(), ow, oh)) {   // 2.7.2: yours never without a head; others (it may be how they are) not at first
                std::scoped_lock lock(g_mx);
                const int n = ++g_headless[Slug(name)];
                if (you || n <= 2) {
                    g_avatarRetry[Util::Lower(name)] = Clock::now() + (n == 1 ? 20s : n == 2 ? 90s : 600s);
                    logger::info("Pictures: the portrait of {} has no head: not kept, taken again later ({})", name, n);
                    return 0;
                }
            }
            std::vector<std::uint8_t> png;
            const auto put = [](void* ctx, void* data, int size) {
                auto* v = static_cast<std::vector<std::uint8_t>*>(ctx);
                v->insert(v->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
            };
            const auto slug = Slug(name);
            bool written = false, there = false, asked = false;
            {
                std::scoped_lock lock(g_mx);
                there = g_avatars.contains(slug), asked = g_again.contains(slug);
            }
            if (there && asked) SetAside(slug);   // 2.7.2
            if (stbi_write_png_to_func(put, &png, ow, oh, 4, out.data(), ow * 4)) {
                try {
                    std::filesystem::create_directories(AvatarFolder());
                    std::ofstream file(AvatarFolder() / std::filesystem::path(slug + ".png"), std::ios::binary | std::ios::trunc);
                    file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
                    written = file.good();
                } catch (...) {}
            }
            if (written) {
                {
                    std::scoped_lock lock(g_mx);
                    g_avatars.insert(slug);
                    g_again.erase(slug), g_headless.erase(slug);
                    if (g_ownFaces.erase(slug)) SaveOwnFaces();
                    if (studio ? g_studio.insert(slug).second : g_studio.erase(slug) > 0) SaveStudioList();
                }
                logger::info("Pictures: avatar of {} saved ({} KB{})", name, png.size() / 1024, studio ? ", from the studio" : "");
                if (there) Changed(slug);
                if (asked) SayFace(you ? "Your new portrait is there. Not good? Right-click your avatar: again, or the old one back." : name + "'s new portrait is there.");
                return png.size();
            }
            logger::warn("Pictures: the avatar of {} could not be saved", name);
            return 0;
        }
    }

    // ---- The studio's shots (2.0.0): a Portrait of a copy of the NPC, by request id, each with its own answer ----------
    struct StudioJob
    {
        std::string name;
        std::function<void(bool, std::string)> done;
        Clock::time_point asked;
    };
    std::map<std::uint32_t, StudioJob> g_studioJobs;   // g_mx
    void OnStudioStill(const PHANTASM_API::Still* a_still, void*)
    {
        if (!a_still) return;
        StudioJob job;
        std::vector<std::uint8_t> rgba;
        int w = 0, h = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_studioJobs.find(a_still->requestId);
            if (it == g_studioJobs.end()) return;
            job = std::move(it->second);
            g_studioJobs.erase(it);
            if (!a_still->ok || !a_still->rgba || !a_still->width || !a_still->height) {
                const std::string why = a_still->reason && *a_still->reason ? a_still->reason : "no picture";
                Util::Spawn("Pictures studio answer", [job, why]() { job.done(false, why); });
                return;
            }
            if (a_still->size >= offsetof(PHANTASM_API::Still, classicPose) + sizeof(bool) && a_still->classicPose) {
                Util::Spawn("Pictures studio answer", [job]() { job.done(false, "classic-pose"); });
                return;
            }
            w = static_cast<int>(a_still->width);
            h = static_cast<int>(a_still->height);
            rgba.assign(a_still->rgba, a_still->rgba + static_cast<std::size_t>(w) * h * 4);
        }
        Util::Spawn("Pictures studio worker", [job = std::move(job), rgba = std::move(rgba), w, h]() {
            const auto bytes = WriteAvatar(job.name, rgba, w, h, true);
            job.done(bytes > 0, bytes > 0 ? std::string{} : std::string("save-failed"));
        });
    }
    // g_mx held, game thread: one portrait at a time, the player's first, then the nearest of the channel's people.
    void AvatarTick(const std::unordered_set<std::string>& a_wanted)
    {
        const auto now = Clock::now();
        if (!AvatarsOn() || now < g_nextAvatar) return;
        if (g_avatarPending && now - g_avatarAsked < 30s) return;
        g_avatarPending = false;
        g_nextAvatar = now + 1500ms;   // 2.0.4: one every second and a half while anyone near lacks one (12 s before)
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || player->IsInCombat()) return;
        if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) return;
        const auto ok = [&](const std::string& a_name) {
            const auto it = g_avatarRetry.find(Util::Lower(a_name));
            const auto slug = Slug(a_name);
            if (!DrawnGod(a_name).empty()) return false;   // 2.7.2
            const bool want = g_again.contains(slug) || !g_avatars.contains(slug) || (g_studio.contains(slug) && !g_realTried.contains(slug));   // a studio portrait: once more, in person
            return want && (it == g_avatarRetry.end() || now >= it->second);
        };
        if (player->Is3DLoaded() && !std::exchange(g_yoursSeen, true)) {   // 2.7.2
            Util::Spawn("Pictures: your portrait", [] { LookAtYours(); });
            return;
        }
        RE::Actor* pick = nullptr;
        std::string name = Util::PlayerName();
        if (player->Is3DLoaded() && ok(name)) pick = player;
        if (!pick) {
            const auto here = player->GetPosition();
            float best = 4000.0f;
            for (auto& handle : lists->highActorHandles) {
                auto actor = handle.get();
                if (Util::Gone(actor.get()) || actor->IsDead() || actor->IsInCombat() || !actor->Is3DLoaded()) continue;
                const char* raw = actor->GetName();
                if (!raw || !*raw) continue;
                const auto n = Util::GameText(raw);
                if (!a_wanted.contains(Util::Lower(n)) || !ok(n)) continue;
                const float d = here.GetDistance(actor->GetPosition());
                if (d < best) {
                    best = d;
                    pick = actor.get();
                    name = n;
                }
            }
        }
        if (!pick) return;
        Poses::RestFace(pick->GetFormID(), 6.0f);   // 2.2.0
        const auto r = g_api->RequestStillHinted(g_client, pick->GetFormID(), 384, 384, PHANTASM_API::Framing::Portrait,
            "aim=face;zoom=1.25;lighting=studio", &OnAvatarStill, nullptr, &g_avatarRequest);
        if (r == PHANTASM_API::Result::Ok) {
            g_avatarPending = true;
            g_avatarName = name;
            g_avatarAsked = now;
            if (g_studio.contains(Slug(name))) g_realTried.insert(Slug(name));
            logger::info("Pictures: taking {}'s avatar{}", name, g_studio.contains(Slug(name)) ? " in person (their studio portrait is replaced)" : "");
        } else {
            g_avatarRetry[Util::Lower(name)] = now + 10min;
        }
    }

    // Game thread: the nearest NPC of the channel, in sight, with room for pictures (your followers first).
    std::optional<std::pair<RE::Actor*, std::string>> Candidate(const std::unordered_set<std::string>& a_wanted)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || player->IsInCombat()) return std::nullopt;
        const auto here = player->GetPosition();
        const auto now = Clock::now();
        RE::Actor* best = nullptr;
        std::string bestName;
        float bestScore = 1e30f;
        for (auto& handle : lists->highActorHandles) {
            auto actor = handle.get();
            if (Util::Gone(actor.get()) || actor->IsDead() || actor->IsInCombat() || !actor->Is3DLoaded()) continue;
            const char* raw = actor->GetName();
            if (!raw || !*raw) continue;
            const auto name = Util::GameText(raw);
            const auto key = Util::Lower(name);
            if (!a_wanted.contains(key)) continue;
            if (const auto it = g_retryAt.find(key); it != g_retryAt.end() && now < it->second) continue;
            if (const auto it = g_index.find(key); it != g_index.end()) {
                const int nsfw = static_cast<int>(std::count_if(it->second.pictures.begin(), it->second.pictures.end(),
                    [](const Entry& e) { return e.id.ends_with("_nsfw"); }));
                const bool full = static_cast<int>(it->second.pictures.size()) - nsfw >= Wanted();
                (void)nsfw;
                if (full) continue;
            }
            const float d = here.GetDistance(actor->GetPosition());
            if (d > 3500.0f || !Upright(actor.get())) continue;   // 2.2.1
            const float score = d - (actor->IsPlayerTeammate() ? 100000.0f : 0.0f);
            if (score < bestScore) {
                bestScore = score;
                best = actor.get();
                bestName = name;
            }
        }
        if (!best) return std::nullopt;
        return std::make_pair(best, bestName);
    }
}

namespace Pictures
{
    void Init()
    {
        {
            std::error_code ec;   // 2.2.1: the last session's
            std::filesystem::remove_all(Folder() / L"fresh", ec);
            for (const auto& e : std::filesystem::directory_iterator(Folder() / L"small", ec)) {   // 2.8.0: their small ones ("3_selfie_...")
                const auto name = e.path().filename().wstring();
                std::error_code e2;
                if (!name.empty() && name[0] >= L'0' && name[0] <= L'9') std::filesystem::remove(e.path(), e2);
            }
        }
        LoadCatalog();
        LoadIndex();
        LoadAvatars();
        auto* module = ::GetModuleHandleW(L"Phantasm.dll");
        auto* get = module ? reinterpret_cast<PHANTASM_API::RequestPluginAPIFn>(::GetProcAddress(module, "RequestPluginAPI")) : nullptr;
        const auto* api = get ? static_cast<const PHANTASM_API::Interface1*>(get(PHANTASM_API::kInterface1)) : nullptr;
        if (!api) {
            logger::info("Pictures: Phantasm not found; NPCs keep the pictures they have (none are taken)");
            return;
        }
        if (api->size < offsetof(PHANTASM_API::Interface1, RequestStillHinted) + sizeof(void*) || api->pluginVersion < 10000) {
            logger::info("Pictures: Phantasm {} is too old (1.0.0 or later is needed)", api->pluginVersion);
            return;
        }
        if (api->RegisterClient("oculory", &OnEvent, nullptr, &g_client) != PHANTASM_API::Result::Ok) {
            logger::warn("Pictures: Phantasm refused Oculory as a client");
            return;
        }
        g_api = api;
        logger::info("Pictures: Phantasm {}.{}.{} found", api->pluginVersion / 10000, api->pluginVersion / 100 % 100, api->pluginVersion % 100);
    }

    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        std::scoped_lock lock(g_mx);
        if (!a_ready) PutBack(true);   // a load coming: whatever is off goes back on first (the journal stays for the save being loaded)
        else PutBackFromJournal();
        g_s = Session{};   // a load ends every view ("game-load")
        g_nextLook = Clock::now() + 60s;
    }

    void Tick(const std::unordered_set<std::string>& a_wanted)
    {
        if (!g_api || !g_worldReady.load()) return;
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        if (g_s.step != Step::Idle && !On()) {
            Abort("switched off");
            return;
        }
        if (g_s.step == Step::Shooting && (g_s.stripPhase == 1 || g_s.stripPhase == 2)) {   // in sight again, a fight, NSFW off: back on at once
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
            if (!actor || !NsfwPictures() || actor->IsInCombat() || InSight(actor)) {
                PutBackNow("they came into sight");
                g_s.due = std::max(g_s.due, now + 2s);
            }
        }
        if (g_held.load() != 0) {   // the player's picture or an eye picture: nothing new starts, the next still waits
            if (g_s.step == Step::Shooting && !g_s.requested) g_s.due = std::max(g_s.due, now + 1s);
            if (g_s.step != Step::Idle) g_s.deadline = std::max(g_s.deadline, now + 20s);
            if (g_s.step == Step::Idle || g_s.step == Step::Shooting) return;
        }
        if (g_s.step == Step::Querying && g_s.requery != Clock::time_point{} && now >= g_s.requery) {
            g_s.requery = {};
            g_api->QueryHint(g_s.view, "idles");
        }
        switch (g_s.step) {
        case Step::Idle:
            AvatarTick(a_wanted);
            if (!On() || g_catalog.empty() || now < g_nextLook || g_writing.load() > 2) return;
            g_nextLook = now + 20s;
            if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) return;
            if (const auto pick = Candidate(a_wanted)) {
                g_s = Session{};
                g_s.fid = pick->first->GetFormID();
                g_s.name = pick->second;
                g_s.key = Util::Lower(pick->second);
                // 2.0.8: 1280 px (640 before)
                if (g_api->OpenView(g_client, "meme", g_s.fid, 1280, 1280, PHANTASM_API::Framing::Figure, &g_s.view) != PHANTASM_API::Result::Ok) {
                    g_retryAt[g_s.key] = now + 10min;
                    g_s = Session{};
                    return;
                }
                g_api->SetHint(g_s.view, "hostless", "on");   // drawn whether or not a page shows it
                g_api->SetHint(g_s.view, "pose", "captured");
                g_api->SetHint(g_s.view, "motion", "on");
                g_api->SetHint(g_s.view, "weapons", "off");
                g_api->SetHint(g_s.view, "floor", "on");
                g_s.step = Step::Opening;
                g_s.deadline = now + 20s;
                logger::info("Pictures: looking at {} for pictures", g_s.name);
            }
            return;
        case Step::Shooting:
            if (g_s.next < g_s.jobs.size() && g_s.jobs[g_s.next].idle.empty() && !Upright(RE::TESForm::LookupByID<RE::Actor>(g_s.fid))) {   // 2.2.1
                Abort("they sat or lay down");
                return;
            }
            if (g_s.stripPhase == 1 && now >= g_s.stripAt) {
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
                if (actor && TakeOff(actor)) {
                    g_s.missing.clear();
                    for (std::size_t i = 0; i < g_off.size(); ++i) g_s.missing += (i == 0 ? "" : i + 1 == g_off.size() ? " and " : ", ") + g_off[i].name;
                    g_s.stripPhase = 2;
                    g_s.due = std::max(g_s.due, now + 3s);   // the new look is collected, the pose settles
                    logger::info("Pictures: {} undressed for a picture ({} off)", g_s.name, g_s.missing);
                } else {
                    g_s.stripPhase = 0;
                    g_s.jobs[g_s.next].skip = true;
                }
                g_api->SetHint(g_s.view, "freeze", "off");
                g_api->Refresh(g_s.view);
            }
            if (g_s.stripPhase == 3) {
                if (now >= g_s.stripAt) {
                    PutBack();
                    g_api->SetHint(g_s.view, "freeze", "off");
                    g_api->Refresh(g_s.view);
                    g_s.stripPhase = 0;
                    if (g_s.next < g_s.jobs.size()) {
                        ApplyJob();
                        g_s.due = std::max(g_s.due, now + 3s);   // dressed again before the next picture
                    } else {
                        Wind("done");
                        return;
                    }
                }
                break;
            }
            if (!g_s.requested && now >= g_s.due && g_s.next < g_s.jobs.size() && g_s.jobs[g_s.next].skip) {
                if (++g_s.next < g_s.jobs.size()) ApplyJob();
                else Wind("done");
                return;
            }
            if (!g_s.requested && now >= g_s.due && g_s.stripPhase != 1) {
                if (g_api->RequestStill(g_client, g_s.fid, 1280, 1280, PHANTASM_API::Framing::Figure, &OnStill, nullptr, &g_s.request) ==
                    PHANTASM_API::Result::Ok) {
                    g_s.requested = true;
                    g_s.deadline = now + 20s;
                } else {
                    Abort("Phantasm took no picture");
                    return;
                }
            }
            break;
        case Step::Closing:
            if (now >= g_s.due) {
                if (g_s.view) g_api->CloseView(g_s.view);
                const auto saved = g_s.saved;
                g_s = Session{};
                g_nextLook = now + (saved ? 15s : 30s);
            }
            return;
        default:
            break;
        }
        if (g_s.step == Step::Querying && now > g_s.deadline && g_s.bestIdles.is_object()) {
            Plan(g_s.bestIdles);   // as many idles as were found
            return;
        }
        if (g_s.step != Step::Idle && g_s.step != Step::Closing && now > g_s.deadline) Abort("timed out");
    }

    bool Available() { return g_api != nullptr; }
    void Hold(unsigned a_who, bool a_held)
    {
        if (a_held) g_held.fetch_or(a_who);
        else g_held.fetch_and(~a_who);
    }

    // Undress.cpp (1.16.0): the NPC as they are now, the whole figure on its own, on a plain grey ground (opaque sRGB),
    // for the vision row to say how they look. The callback runs on a worker thread.
    void RenderLook(RE::FormID a_actor, std::function<void(std::vector<std::uint8_t>, int, int)> a_done)
    {
        if (!g_api || !a_actor) return;
        using Done = std::function<void(std::vector<std::uint8_t>, int, int)>;
        auto* box = new Done(std::move(a_done));
        std::uint32_t request = 0;
        const auto onStill = [](const PHANTASM_API::Still* a_still, void* a_user) {
            std::unique_ptr<Done> done(static_cast<Done*>(a_user));
            if (!a_still || !a_still->ok || !a_still->rgba || !a_still->width || !a_still->height) {
                logger::info("Pictures: no look picture ({})", a_still && a_still->reason ? a_still->reason : "?");
                return;
            }
            const int w = static_cast<int>(a_still->width), h = static_cast<int>(a_still->height);
            std::vector<std::uint8_t> rgba(a_still->rgba, a_still->rgba + static_cast<std::size_t>(w) * h * 4);
            Util::Spawn("Pictures.cpp look worker", [rgba = std::move(rgba), w, h, done = std::shared_ptr<Done>(done.release())]() mutable {
                constexpr float kGround = 0.16f;   // linear grey
                for (std::size_t i = 0; i < rgba.size(); i += 4) {
                    const float a = rgba[i + 3] / 255.0f;
                    for (int k = 0; k < 3; ++k) rgba[i + k] = ToSrgb(ToLinear(rgba[i + k]) + (1.0f - a) * kGround);
                    rgba[i + 3] = 255;
                }
                (*done)(std::move(rgba), w, h);
            });
        };
        const auto r = g_api->RequestStillHinted(g_client, a_actor, 512, 768, PHANTASM_API::Framing::Cutout, "turn=20;pitch=5;lighting=studio;weapons=off",
            onStill, box, &request);
        if (r != PHANTASM_API::Result::Ok) {
            delete box;
            logger::info("Pictures: Phantasm took no look picture");
        }
    }

    bool AdultNpc(RE::Actor* a_actor) { return Adult(a_actor); }
    bool InSightOfPlayer(RE::Actor* a_actor) { return InSight(a_actor); }

    std::vector<Pic> Of(const std::string& a_name)
    {
        std::vector<Pic> out;
        {
            std::scoped_lock lock(g_mx);
            const auto nsfw = Config::Get("wcNsfw");
            const bool adult = nsfw.is_boolean() && nsfw.get<bool>();   // the undressed ones only while NSFW is on
            if (const auto it = g_index.find(Util::Lower(a_name)); it != g_index.end()) {
                for (const auto& e : it->second.pictures) {
                    if (adult || !e.id.ends_with("_nsfw")) out.push_back({ e.id, e.file, e.description });
                }
            }
        }
        for (auto& p : Eyes::Of(a_name)) out.push_back(std::move(p));   // and what they saw (1.13.0)
        return out;
    }

    std::string Describe(const std::string& a_file)
    {
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [key, p] : g_index) {
                for (const auto& e : p.pictures) {
                    if (e.file == a_file) return e.description;
                }
            }
        }
        return Eyes::Describe(a_file);   // what an NPC saw (1.13.0)
    }

    void SendMemes()
    {
        Util::Spawn("Memes for the page", [] {
            json out = json::array();
            for (const auto& [who, pics] : All()) {
                for (const auto& p : pics) out.push_back({ { "f", p.file }, { "d", p.description }, { "w", who }, { "i", p.id } });
            }
            static std::mt19937 rng{ std::random_device{}() };
            std::shuffle(out.begin(), out.end(), rng);   // not the same dozen on top every time
            Util::RunOnGameThread([text = Util::Dump(out)] {
                if (auto* host = Hosts::Get()) host->Call("cbMemes", text);
            });
        });
    }

    bool HasMeme(const std::string& a_file)
    {
        std::scoped_lock lock(g_mx);
        return std::any_of(g_index.begin(), g_index.end(), [&](const auto& p) {
            return std::any_of(p.second.pictures.begin(), p.second.pictures.end(), [&](const Entry& e) { return e.file == a_file; });
        });
    }

    std::vector<std::pair<std::string, std::vector<Pic>>> All()
    {
        std::vector<std::pair<std::string, std::vector<Pic>>> out;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [key, p] : g_index) {
                if (p.pictures.empty()) continue;
                std::vector<Pic> pics;
                for (const auto& e : p.pictures) pics.push_back({ e.id, e.file, e.description });
                out.emplace_back(p.name, std::move(pics));
            }
        }
        // (1.13.0 and 1.14.0 added their eye pictures and selfies here; since 1.15.0 the menu has its own section for
        // those, where they can be deleted too.)
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        return out;
    }

    // A picture's preview for the menu, as the game folder sees it ("Data\\Magelight\\...\\thumbs\\x.png"), or the
    // picture itself for those taken before previews were made; "" when neither is on disk.
    std::string PathOf(const std::string& a_file)
    {
        std::error_code ec;
        const auto thumb = ThumbOf(a_file), full = Folder() / std::filesystem::path(a_file);
        const auto small_ = SmallPath(a_file);   // 2.8.0: not a whole screen for a few hundred pixels of the menu
        auto use = std::filesystem::exists(thumb, ec) ? thumb : std::filesystem::exists(small_, ec) ? small_ : full;
        if (!std::filesystem::exists(use, ec)) return {};
        auto rel = std::filesystem::relative(use, GameFolder(), ec);
        return (ec ? use : rel).make_preferred().string();
    }
    std::string FullOf(const std::string& a_file)
    {
        std::error_code ec;
        auto full = Folder() / std::filesystem::path(a_file);
        if (!std::filesystem::exists(full, ec)) return {};
        auto rel = std::filesystem::relative(full, GameFolder(), ec);
        return (ec ? full : rel).make_preferred().string();
    }
    // ---- 2.1.3: posted memes, a library of their own -----------------------------------------------------------------
    // Each meme picture an NPC posts in World chat is copied to pictures/posted/ ("<post>_<file>"), its preview beside the
    // others in pictures/thumbs/, and listed in pictures/posted/posted.json with who posted it, the post and its words.
    // The copy stays when the NPC's own picture is deleted or taken again. The player checks them in the menu.
    std::mutex g_postedMx;
    std::vector<Posted> g_posted;   // newest first
    bool g_postedLoaded = false;
    std::filesystem::path PostedIndex() { return Folder() / L"posted" / L"posted.json"; }

    void LoadPosted()   // g_postedMx held
    {
        if (g_postedLoaded) return;
        g_postedLoaded = true;
        try {
            std::ifstream in(PostedIndex());
            if (!in) return;
            const auto j = json::parse(in);
            for (const auto& e : j.value("posted", json::array())) {
                Posted p;
                p.file = e.value("file", std::string{});
                if (!p.file.starts_with("posted/") || !Util::IsLeafName(p.file.substr(7))) continue;
                p.who = e.value("who", std::string{});
                p.id = e.value("id", std::string{});
                p.source = e.value("source", std::string{});
                p.text = e.value("text", std::string{});
                p.cap = e.value("cap", std::string{});
                p.post = e.value("post", 0u);
                p.day = e.value("day", 0);
                p.ms = e.value("ms", std::int64_t{ 0 });
                p.checked = e.value("checked", false);
                std::error_code ec;
                if (std::filesystem::exists(Folder() / std::filesystem::path(p.file), ec)) g_posted.push_back(std::move(p));
            }
        } catch (const std::exception& e) {
            logger::warn("Pictures: pictures/posted/posted.json could not be read: {}", e.what());
        }
    }

    void SavePosted()   // g_postedMx held
    {
        json list = json::array();
        for (const auto& p : g_posted) {
            list.push_back({ { "file", p.file }, { "who", p.who }, { "id", p.id }, { "source", p.source }, { "text", p.text }, { "cap", p.cap },
                { "post", p.post }, { "day", p.day }, { "ms", p.ms }, { "checked", p.checked } });
        }
        try {
            std::filesystem::create_directories(PostedIndex().parent_path());
            std::ofstream out(PostedIndex(), std::ios::binary | std::ios::trunc);
            out << json{ { "version", 1 }, { "posted", list } }.dump(1);
        } catch (const std::exception& e) {
            logger::warn("Pictures: pictures/posted/posted.json could not be written: {}", e.what());
        }
    }

    void NotePosted(const std::string& a_who, const std::string& a_file, std::uint32_t a_post, int a_day, const std::string& a_text, const std::string& a_cap)
    {
        if (a_who.empty() || a_file.empty() || !a_post || !Util::IsLeafName(a_file)) return;
        std::string id;
        {
            std::scoped_lock lock(g_mx);
            if (const auto it = g_index.find(Util::Lower(a_who)); it != g_index.end()) {
                for (const auto& e : it->second.pictures) {
                    if (e.file == a_file) id = e.id;
                }
            }
        }
        if (id.empty()) return;   // not one of their meme pictures (a selfie, an eye picture, a short's still)
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        std::thread([a_who, a_file, a_post, a_day, a_text, a_cap, id, ms]() {
            const auto name = std::format("{}_{}", a_post, a_file);
            std::error_code ec;
            std::filesystem::create_directories(Folder() / L"posted", ec);
            std::filesystem::copy_file(Folder() / std::filesystem::path(a_file), Folder() / L"posted" / std::filesystem::path(name),
                std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) {
                logger::warn("Pictures: {}'s posted '{}' could not be copied to pictures/posted ({})", a_who, id, ec.message());
                return;
            }
            std::error_code ec2;   // its preview too, under the copy's own name
            std::filesystem::copy_file(ThumbOf(a_file), ThumbOf(name), std::filesystem::copy_options::overwrite_existing, ec2);
            std::scoped_lock lock(g_postedMx);
            LoadPosted();
            Posted p;
            p.file = "posted/" + name;
            p.who = a_who, p.id = id, p.source = a_file, p.text = a_text, p.cap = a_cap, p.post = a_post, p.day = a_day, p.ms = ms;
            std::erase_if(g_posted, [&](const Posted& q) { return q.file == p.file; });
            g_posted.insert(g_posted.begin(), std::move(p));
            SavePosted();
            logger::info("Pictures: {}'s '{}' (post {}) kept in pictures/posted", a_who, id, a_post);
        }).detach();
    }

    // 2.2.1: NR writes a picture over in a quiet moment, often after it was posted. The pages had loaded it by then and
    // keep what they loaded, so the chat went on showing the picture without NR while the menu read the new file. A page
    // only fetches a name it has not seen: the new picture goes beside the others under a name of its own for this
    // session (pictures/fresh, emptied at the start), and the pages are told to show that one. The library's copies of
    // posted memes are made again too.
    // ---- 2.8.0: how large a picture is kept, and its small copy ---------------------------------------------------------
    int LongSide()   // of a picture taken: the screen's own pixels unless you want them smaller
    {
        const auto v = Config::Get("wcPictureSize");
        const auto s = v.is_string() ? v.get<std::string>() : std::string("screen");
        return s == "2560" ? 2560 : s == "1920" ? 1920 : 16384;
    }
    std::pair<int, int> CutOf(int a_w, int a_h, bool a_selfie, bool a_own)   // the part from the middle that is kept
    {
        const auto v = Config::Get("wcPictureShape");
        const auto s = v.is_string() ? v.get<std::string>() : std::string("screen");
        if (a_own && (s == "screen" || (s == "upright" && !a_selfie))) return { a_w, a_h };
        if (a_selfie) return a_w * 5 > a_h * 4 ? std::pair{ a_h * 4 / 5, a_h } : std::pair{ a_w, a_w * 5 / 4 };
        return a_w * 9 > a_h * 16 ? std::pair{ a_h * 16 / 9, a_h } : std::pair{ a_w, a_w * 9 / 16 };
    }
    void KeepSmall(const std::string& a_file, const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h)   // any worker
    {
        int w = 0, h = 0;
        const auto small_ = Screen::Fit(a_rgba, a_w, 0, 0, a_w, a_h, 900, w, h);
        if (w < 8 || h < 8) return;
        std::error_code ec;
        std::filesystem::create_directories(SmallPath(a_file).parent_path(), ec);
        if (!Screen::Write(SmallPath(a_file), Jpeg(small_.data(), w, h, 86))) logger::debug("Pictures: no small copy of a picture could be written");
    }
    std::filesystem::path SmallOrFull(const std::string& a_file)   // for a picture shown small
    {
        std::error_code ec;
        auto small_ = SmallPath(a_file);
        return std::filesystem::exists(small_, ec) ? small_ : Folder() / std::filesystem::path(a_file);
    }
    void Remove(const std::string& a_file)   // a picture and its small copy
    {
        if (a_file.empty()) return;
        std::error_code ec;
        std::filesystem::remove(Folder() / std::filesystem::path(a_file), ec);
        std::filesystem::remove(SmallPath(a_file), ec);
    }
    std::string DiskUse()   // what all of them take, looked up now and then on a worker: "1.4 GB in 812 pictures", "" not yet
    {
        static std::mutex s_mx;
        static std::string s_said;
        static std::chrono::steady_clock::time_point s_next{};
        static std::atomic<bool> s_busy{ false };
        std::scoped_lock lock(s_mx);
        if (std::chrono::steady_clock::now() >= s_next && !s_busy.exchange(true)) {
            s_next = std::chrono::steady_clock::now() + std::chrono::seconds(60);
            Util::Spawn("Pictures: how much there is", [] {
                std::uintmax_t bytes = 0;
                std::size_t n = 0;
                std::error_code ec;
                for (auto it = std::filesystem::recursive_directory_iterator(Folder(), std::filesystem::directory_options::skip_permission_denied, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                    std::error_code e2;
                    if (it->is_regular_file(e2)) bytes += it->file_size(e2), ++n;
                }
                std::scoped_lock lock2(s_mx);
                s_said = bytes >= (1ull << 30) ? std::format("{:.1f} GB in {} files", static_cast<double>(bytes) / (1ull << 30), n) : std::format("{} MB in {} files", bytes >> 20, n);
                s_busy = false;
            });
        }
        return s_said;
    }

    std::map<std::string, std::string> g_fresh;   // g_postedMx: the picture's file -> its new name in pictures/fresh
    void Rewritten(const std::string& a_file)
    {
        if (!Util::IsPictureFile(a_file)) return;
        std::error_code ec;
        {
            std::scoped_lock lock(g_postedMx);
            static int n = 0;
            const auto name = std::format("{}_{}", ++n, a_file.starts_with("nsfw/") ? a_file.substr(5) : a_file);
            std::filesystem::create_directories(Folder() / L"fresh", ec);
            std::filesystem::copy_file(Folder() / std::filesystem::path(a_file), Folder() / L"fresh" / std::filesystem::path(name), std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) return;
            if (std::filesystem::exists(SmallPath(a_file), ec)) std::filesystem::copy_file(SmallPath(a_file), SmallPath(name), std::filesystem::copy_options::overwrite_existing, ec);   // 2.8.0
            if (const auto it = g_fresh.find(a_file); it != g_fresh.end()) std::filesystem::remove(Folder() / L"fresh" / std::filesystem::path(it->second), ec), std::filesystem::remove(SmallPath(it->second), ec);
            g_fresh[a_file] = name;
            LoadPosted();
            for (const auto& p : g_posted) {
                if (p.source == a_file) std::filesystem::copy_file(Folder() / std::filesystem::path(a_file), Folder() / std::filesystem::path(p.file), std::filesystem::copy_options::overwrite_existing, ec);
            }
        }
        Util::RunOnGameThread([] { PushRewritten(); });
    }
    void PushRewritten()
    {
        json all = json::object();
        {
            std::scoped_lock lock(g_postedMx);
            for (const auto& [file, name] : g_fresh) all[file] = name;
        }
        if (all.empty()) return;
        if (auto* host = Hosts::Get()) host->Call("cbPicNew", Util::Dump(all));   // (every view, the browser too)
    }

    std::vector<Posted> PostedList()
    {
        std::scoped_lock lock(g_postedMx);
        LoadPosted();
        auto out = g_posted;
        std::scoped_lock lock2(g_mx);
        for (auto& p : out) {   // whether the NPC still has the picture it came from
            p.sourceKept = false;
            if (const auto it = g_index.find(Util::Lower(p.who)); it != g_index.end()) {
                for (const auto& e : it->second.pictures) {
                    if (e.file == p.source) p.sourceKept = true;
                }
            }
        }
        return out;
    }

    void PostedCheck(const std::string& a_file, bool a_checked)
    {
        std::scoped_lock lock(g_postedMx);
        LoadPosted();
        bool changed = false;
        for (auto& p : g_posted) {
            if ((a_file.empty() || p.file == a_file) && p.checked != a_checked) p.checked = a_checked, changed = true;
        }
        if (changed) SavePosted();
    }

    // 2.9.9: Lock-free immutable snapshot into pictures/evidence/<leaf> so Resolution Center cases never lose evidence
    // when an image is taken down by moderators, deleted from chat/SkyBook, or pruned from the gallery.
    std::string ArchiveEvidence(const std::string& a_file)
    {
        if (a_file.empty()) return {};
        if (a_file.starts_with("evidence/")) return a_file;
        const auto root = Folder();
        std::string leaf = a_file;
        std::replace(leaf.begin(), leaf.end(), '\\', '_');
        std::replace(leaf.begin(), leaf.end(), '/', '_');
        if (leaf.empty() || leaf.find("..") != std::string::npos) return a_file;
        const auto evDir = root / L"evidence";
        const auto dst = evDir / std::filesystem::path(leaf);
        std::error_code ec;
        if (std::filesystem::exists(dst, ec) && !ec) return "evidence/" + leaf;
        std::filesystem::path src = root / std::filesystem::path(a_file);
        if (!std::filesystem::exists(src, ec) || ec) src = SmallPath(a_file);
        if (!std::filesystem::exists(src, ec) || ec) return a_file;
        std::filesystem::create_directories(evDir, ec);
        std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) return a_file;
        logger::info("Pictures: preserved '{}' as sealed case evidence 'evidence/{}'", a_file, leaf);
        return "evidence/" + leaf;
    }

    void PostedRemove(const std::string& a_file)
    {
        Moderators::PreserveEvidence(a_file);   // 2.9.9: outside g_postedMx (lock-safe)
        std::scoped_lock lock(g_postedMx);
        LoadPosted();
        const auto it = std::find_if(g_posted.begin(), g_posted.end(), [&](const Posted& p) { return p.file == a_file; });
        if (it == g_posted.end()) return;
        std::error_code ec;
        std::filesystem::remove(Folder() / std::filesystem::path(it->file), ec);
        std::filesystem::remove(ThumbOf(it->file), ec);
        logger::info("Pictures: posted '{}' of {} (post {}) taken out of the library", it->id, it->who, it->post);
        g_posted.erase(it);
        SavePosted();
    }

    std::string FolderPath() { return Folder().string(); }
    std::filesystem::path FolderFs() { return Folder(); }

    std::vector<std::uint8_t> Jpeg(const std::uint8_t* a_rgba, int a_w, int a_h, int a_quality)
    {
        std::vector<std::uint8_t> jpg;
        const auto put = [](void* ctx, void* data, int size) {
            auto* out = static_cast<std::vector<std::uint8_t>*>(ctx);
            out->insert(out->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
        };
        if (!a_rgba || a_w <= 0 || a_h <= 0 || !stbi_write_jpg_to_func(put, &jpg, a_w, a_h, 4, a_rgba, a_quality)) jpg.clear();
        return jpg;
    }
    std::vector<std::uint8_t> Png(const std::uint8_t* a_rgba, int a_w, int a_h)
    {
        std::vector<std::uint8_t> png;
        const auto put = [](void* ctx, void* data, int size) {
            auto* out = static_cast<std::vector<std::uint8_t>*>(ctx);
            out->insert(out->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
        };
        if (!a_rgba || a_w <= 0 || a_h <= 0 || !stbi_write_png_to_func(put, &png, a_w, a_h, 4, a_rgba, a_w * 4)) png.clear();
        return png;
    }

    void ForgetPerson(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto key = Util::Lower(a_name);
        g_index.erase(key);
        g_retryAt.erase(key);
        SaveIndex();
        logger::info("Pictures: {}'s pictures are forgotten; they are taken again", a_name);
    }

    void Remove(const std::string& a_name, const std::string& a_id)
    {
        std::vector<std::string> files;
        {
            std::scoped_lock lock(g_mx);
            const auto key = Util::Lower(a_name);
            if (auto it = g_index.find(key); it != g_index.end()) {
                for (const auto& e : it->second.pictures) {
                    if (e.id == a_id) files.push_back(e.file);
                }
            }
        }
        for (const auto& f : files) Moderators::PreserveEvidence(f);   // 2.9.9: preserve before unlinking (outside g_mx)
        std::scoped_lock lock(g_mx);
        const auto key = Util::Lower(a_name);
        if (auto it = g_index.find(key); it != g_index.end()) {
            for (const auto& e : it->second.pictures) {
                if (e.id != a_id) continue;
                std::error_code ec;
                std::filesystem::remove(Folder() / std::filesystem::path(e.file), ec);
                std::filesystem::remove(ThumbOf(e.file), ec);
                logger::info("Pictures: {}'s '{}' deleted", a_name, a_id);
            }
            std::erase_if(it->second.pictures, [&](const Entry& e) { return e.id == a_id; });
            g_retryAt[key] = Clock::now() + std::chrono::hours(1);   // not straight back
            SaveIndex();
        }
    }

    // A person's portrait beside the page: a god's drawn sigil first (they have no body to take), then their own
    // picture (taken near them or in the studio), then, for a creature, a drawn emblem.
    void SetCreatures(std::unordered_map<std::string, std::string> a_kinds)
    {
        std::size_t n = 0;
        for (const auto& [k, v] : a_kinds) n += v.empty() ? 0 : 1;
        std::scoped_lock lock(g_mx);
        g_creature = std::move(a_kinds);
        logger::info("Pictures: {} of the channel's people are creatures (a drawn emblem until a portrait)", n);
    }
    // 2.0.2: "dragon", "hound" or "" (the studio copies no creature that has an emblem).
    std::string CreatureKind(const std::string& a_name, const std::string& a_role)
    {
        std::scoped_lock lock(g_mx);
        const auto e = EmblemFor(a_name, a_role);
        return e.size() > 7 ? e.substr(7) : std::string{};
    }

    std::string AvatarOf(const std::string& a_name, const std::string& a_role)
    {
        std::scoped_lock lock(g_mx);
        const auto slug = Slug(a_name);
        if (!g_ownFaces.contains(slug)) if (const auto& god = DrawnGod(a_name); !god.empty()) return "avatars/" + god + ".png";   // 2.7.2: in any body
        if (const auto it = g_shown.find(slug); it != g_shown.end() && g_avatars.contains(slug)) return "avatars/" + it->second;   // 2.7.2
        if (g_avatars.contains(slug)) return "avatars/" + slug + ".png";
        if (const auto emblem = EmblemFor(a_name, a_role); !emblem.empty() && g_sigils.contains(emblem)) return "avatars/" + emblem + ".png";
        return {};
    }
    // ---- one portrait (2.7.2) ----------------------------------------------------------------------------------------
    // {act, name ("" you)}: again (a new one; the old one stays until it is there), back (the one before), pick and paste
    // (a picture of your own instead). Any thread.
    void Face(const std::string& a_act, const std::string& a_name)
    {
        const auto me = Util::PlayerName();
        const bool you = a_name.empty() || Util::Lower(a_name) == Util::Lower(me);
        const auto name = you ? me : a_name, slug = Slug(name);
        if (a_act == "pick" || a_act == "paste") return Share::Face(a_act == "paste", name);
        if (a_act == "back") {
            std::error_code ec;
            const auto old = AvatarFolder() / L"before" / std::filesystem::path(slug + ".png"), now = AvatarFolder() / std::filesystem::path(slug + ".png");
            if (!std::filesystem::exists(old, ec)) return SayFace(you ? "There is no older portrait of you." : "There is no older portrait of " + name + ".");
            const auto swap = AvatarFolder() / L"before" / L"swap.tmp";
            const bool had = std::filesystem::exists(now, ec);
            if (had) std::filesystem::rename(now, swap, ec);
            std::filesystem::rename(old, now, ec);
            if (ec) return SayFace("The older portrait can't be put back (the folder can't be written to).");
            if (had) std::filesystem::rename(swap, old, ec);
            {
                std::scoped_lock lock(g_mx);
                g_avatars.insert(slug), g_ownFaces.insert(slug), g_again.erase(slug);   // it is what you want: left alone
                if (g_studio.erase(slug)) SaveStudioList();
                SaveOwnFaces();
            }
            Changed(slug);
            WorldChat::PushPage();
            return SayFace(you ? "Your older portrait is back." : name + "'s older portrait is back.");
        }
        if (a_act != "again") return;
        if (Dragons::On() && Dragons::Is(name)) {   // 2.7.2
            {
                std::scoped_lock lock(g_mx);
                if (g_ownFaces.contains(slug)) g_again[slug] = name;
            }
            Dragons::Again(name);
            return SayFace(name + " is painted anew in a moment, from their own model.");
        }
        if (!g_api) return SayFace("Portraits need Phantasm, which is not installed. A picture of your own works without it.");
        if (HasSigil(name)) return SayFace(name + " is drawn by hand, as befits a god.");
        Util::RunOnGameThread([you, name, slug] {
            auto* player = RE::PlayerCharacter::GetSingleton();
            bool near_ = you;
            if (auto* lists = RE::ProcessLists::GetSingleton(); lists && player && !you) {
                for (auto& h : lists->highActorHandles) {
                    auto a = h.get();
                    if (Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || !a->GetName()) continue;
                    if (Util::Lower(Util::GameText(a->GetName())) == Util::Lower(name) && a->GetPosition().GetDistance(player->GetPosition()) < 4000.0f) near_ = true;
                }
            }
            {
                std::scoped_lock lock(g_mx);
                g_again[slug] = name;
                g_headless.erase(slug);
                g_avatarRetry.erase(Util::Lower(name));
                g_nextAvatar = {};
            }
            SayFace(you ? "A new portrait of you is taken in a moment (not in a fight or a menu). The old one stays until then." :
                    near_ ? "A new portrait of " + name + " is taken in a moment. The old one stays until then." :
                            name + " is not near you: a new portrait is taken when you meet them, or by the scanner (SKSE Menu Framework: Oculory > Pictures > Portraits).");
        });
    }
    // The picture chosen (RGBA, colours times alpha).
    void OwnFace(const std::string& a_name, const std::vector<std::uint8_t>& a_px, int a_w, int a_h)
    {
        const auto pic = FaceCore::Square(a_px, a_w, a_h);
        const auto png = pic.px.empty() ? std::vector<std::uint8_t>{} : Png(pic.px.data(), pic.w, pic.h);
        const auto slug = Slug(a_name);
        bool there = false;
        {
            std::scoped_lock lock(g_mx);
            there = g_avatars.contains(slug);
        }
        if (there) SetAside(slug);
        std::error_code ec;
        std::filesystem::create_directories(AvatarFolder(), ec);
        if (png.empty() || !Screen::Write(AvatarFolder() / std::filesystem::path(slug + ".png"), png)) return SayFace("That picture couldn't be kept.");
        {
            std::scoped_lock lock(g_mx);
            g_avatars.insert(slug), g_ownFaces.insert(slug), g_again.erase(slug);
            if (g_studio.erase(slug)) SaveStudioList();
            SaveOwnFaces();
        }
        Changed(slug);
        logger::info("Pictures: a picture of your own is the avatar of {} ({}x{})", a_name, pic.w, pic.h);
        WorldChat::PushPage();
        SayFace(Util::Lower(a_name) == Util::Lower(Util::PlayerName()) ? "That is your portrait now." : "That is " + a_name + "'s portrait now.");
    }
    // 2.7.2: a portrait painted elsewhere (Dragons.cpp), with its own background: RGB, a square. Any thread.
    bool Painted(const std::string& a_name, const std::vector<std::uint8_t>& a_rgb, int a_side)
    {
        std::vector<std::uint8_t> png;
        const auto put = [](void* ctx, void* data, int size) {
            auto* v = static_cast<std::vector<std::uint8_t>*>(ctx);
            v->insert(v->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
        };
        if (a_side <= 0 || a_rgb.size() < static_cast<std::size_t>(a_side) * a_side * 3 || !stbi_write_png_to_func(put, &png, a_side, a_side, 3, a_rgb.data(), a_side * 3)) return false;
        const auto slug = Slug(a_name);
        bool there = false;
        {
            std::scoped_lock lock(g_mx);
            if (g_ownFaces.contains(slug) && !g_again.contains(slug)) return true;   // yours meanwhile
            there = g_avatars.contains(slug);
        }
        if (there) SetAside(slug);
        std::error_code ec;
        std::filesystem::create_directories(AvatarFolder(), ec);
        if (!Screen::Write(AvatarFolder() / std::filesystem::path(slug + ".png"), png)) return false;
        {
            std::scoped_lock lock(g_mx);
            g_avatars.insert(slug), g_again.erase(slug);
            if (g_studio.erase(slug)) SaveStudioList();
            if (g_ownFaces.erase(slug)) SaveOwnFaces();
        }
        if (there) Changed(slug);
        WorldChat::PushPage();
        return true;
    }
    bool AvatarsWanted() { return AvatarsOn(); }
    std::string FaceStatus()   // yours, for the menu
    {
        std::scoped_lock lock(g_mx);
        const auto slug = Slug(Util::PlayerName());
        if (const auto it = g_headless.find(slug); it != g_headless.end()) return std::format("Phantasm drew you without a head {} time(s); it is tried again. A picture of your own works too.", it->second);
        if (g_again.contains(slug)) return "A new one is on its way.";
        return g_ownFaces.contains(slug) ? "A picture of your own (or an older one, put back)." : g_avatars.contains(slug) ? "Taken by Phantasm." : "None yet: taken once the game runs and nobody fights.";
    }
    std::string AvatarSource(const std::string& a_name, const std::string& a_role)
    {
        std::scoped_lock lock(g_mx);
        const auto slug = Slug(a_name);
        if (!g_ownFaces.contains(slug) && !DrawnGod(a_name).empty()) return "sigil";
        if (g_avatars.contains(slug)) return g_studio.contains(slug) ? "studio" : "real";
        if (const auto emblem = EmblemFor(a_name, a_role); !emblem.empty() && g_sigils.contains(emblem)) return "emblem";
        return "none";
    }
    bool HasOwnAvatar(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        return !DrawnGod(a_name).empty() || (g_avatars.contains(Slug(a_name)) && !g_again.contains(Slug(a_name)));   // (wanted again: the scanner may take it)
    }
    bool HasSigil(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        return !DrawnGod(a_name).empty();
    }
    bool Portrait(RE::FormID a_actor, int a_w, int a_h, const std::string& a_hints, std::function<void(std::vector<std::uint8_t>, int, int)> a_done)
    {
        if (!g_api || !a_done) return false;
        using Done = std::function<void(std::vector<std::uint8_t>, int, int)>;
        Poses::RestFace(a_actor, 6.0f);
        auto* keep = new Done(std::move(a_done));   // the answer's (none comes once the client is released: the game is closing)
        std::uint32_t id = 0;
        const auto r = g_api->RequestStillHinted(g_client, a_actor, static_cast<std::uint32_t>(a_w), static_cast<std::uint32_t>(a_h), PHANTASM_API::Framing::Portrait, a_hints.c_str(),
            [](const PHANTASM_API::Still* a_still, void* a_user) {
                const std::unique_ptr<Done> done(static_cast<Done*>(a_user));
                Util::Safely("Pictures: a portrait", [&] {
                    std::vector<std::uint8_t> rgba;
                    const bool ok = a_still && a_still->ok && a_still->rgba && a_still->width && a_still->height;
                    if (ok) rgba.assign(a_still->rgba, a_still->rgba + static_cast<std::size_t>(a_still->width) * a_still->height * 4);
                    else logger::info("Pictures: Phantasm drew no portrait ({})", a_still && a_still->reason ? a_still->reason : "no reason given");
                    (*done)(std::move(rgba), ok ? static_cast<int>(a_still->width) : 0, ok ? static_cast<int>(a_still->height) : 0);
                });
            }, keep, &id);
        if (r == PHANTASM_API::Result::Ok) return true;
        delete keep;
        return false;
    }
    bool Cutout(RE::FormID a_actor, int a_w, int a_h, const std::string& a_hints, std::function<void(std::vector<std::uint8_t>, int, int)> a_done)
    {
        if (!g_api || !a_done) return false;
        using Done = std::function<void(std::vector<std::uint8_t>, int, int)>;
        Poses::RestFace(a_actor, 6.0f);
        auto* keep = new Done(std::move(a_done));
        std::uint32_t id = 0;
        const auto r = g_api->RequestStillHinted(g_client, a_actor, static_cast<std::uint32_t>(a_w), static_cast<std::uint32_t>(a_h), PHANTASM_API::Framing::Cutout, a_hints.c_str(),
            [](const PHANTASM_API::Still* a_still, void* a_user) {
                const std::unique_ptr<Done> done(static_cast<Done*>(a_user));
                Util::Safely("Pictures: a cutout", [&] {
                    std::vector<std::uint8_t> rgba;
                    const bool ok = a_still && a_still->ok && a_still->rgba && a_still->width && a_still->height;
                    if (ok) rgba.assign(a_still->rgba, a_still->rgba + static_cast<std::size_t>(a_still->width) * a_still->height * 4);
                    else logger::info("Pictures: Phantasm drew no cutout ({})", a_still && a_still->reason ? a_still->reason : "no reason given");
                    (*done)(std::move(rgba), ok ? static_cast<int>(a_still->width) : 0, ok ? static_cast<int>(a_still->height) : 0);
                });
            }, keep, &id);
        if (r == PHANTASM_API::Result::Ok) return true;
        delete keep;
        return false;
    }
    bool StudioReady() { return g_api != nullptr; }
    std::uint32_t PhantasmVersion() { return g_api ? g_api->pluginVersion : 0; }
    bool StudioShot(RE::FormID a_actor, const std::string& a_name, std::function<void(bool, std::string)> a_done)
    {
        if (!g_api) return false;
        Poses::RestFace(a_actor, 6.0f);   // 2.2.0
        std::scoped_lock lock(g_mx);
        std::uint32_t id = 0;
        const auto r = g_api->RequestStillHinted(g_client, a_actor, 384, 384, PHANTASM_API::Framing::Portrait, "aim=face;zoom=1.25;lighting=studio",
            &OnStudioStill, nullptr, &id);
        if (r != PHANTASM_API::Result::Ok) return false;
        g_studioJobs[id] = { a_name, std::move(a_done), Clock::now() };
        return true;
    }
    void StudioCancel(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        for (auto it = g_studioJobs.begin(); it != g_studioJobs.end();) {
            if (it->second.name == a_name) {
                if (g_api && g_api->size >= offsetof(PHANTASM_API::Interface1, CancelStill) + sizeof(void*)) g_api->CancelStill(g_client, it->first);
                it = g_studioJobs.erase(it);
            } else ++it;
        }
    }

    void ForgetAvatars()
    {
        std::scoped_lock lock(g_mx);
        std::error_code ec;
        for (const auto& slug : g_avatars) {
            if (!g_ownFaces.contains(slug)) std::filesystem::remove(AvatarFolder() / std::filesystem::path(slug + ".png"), ec);   // never the shipped sigils, nor what you chose yourself
        }
        std::erase_if(g_avatars, [](const auto& s) { return !g_ownFaces.contains(s); });
        std::erase_if(g_shown, [](const auto& s) { return !g_ownFaces.contains(s.first); });
        g_again.clear(), g_headless.clear();
        g_studio.clear();
        g_realTried.clear();
        std::filesystem::remove(AvatarFolder() / L"studio.json", ec);
        g_avatarRetry.clear();
        logger::info("Pictures: every avatar is deleted");
    }

    // 2.0.5: the studio's portraits go (for the scanner to take again); those taken in person stay.
    void ForgetStudioAvatars()
    {
        std::scoped_lock lock(g_mx);
        std::error_code ec;
        const auto n = g_studio.size();
        for (const auto& slug : g_studio) {
            std::filesystem::remove(AvatarFolder() / std::filesystem::path(slug + ".png"), ec);
            g_avatars.erase(slug);
        }
        g_studio.clear();
        g_realTried.clear();
        SaveStudioList();
        logger::info("Pictures: {} studio portrait(s) deleted; those taken in person are kept", n);
    }

    std::size_t AvatarCount()
    {
        std::scoped_lock lock(g_mx);
        return g_avatars.size();
    }

    std::size_t StudioAvatarCount()
    {
        std::scoped_lock lock(g_mx);
        return g_studio.size();
    }

    void Forget()
    {
        std::scoped_lock lock(g_mx);
        g_index.clear();
        g_retryAt.clear();
        SaveIndex();
        logger::info("Pictures: every NPC's pictures are forgotten; they are taken again");
    }

    std::string Status()
    {
        std::scoped_lock lock(g_mx);
        std::size_t people = 0, pictures = 0;
        for (const auto& [key, p] : g_index) {
            if (!p.pictures.empty()) ++people;
            pictures += p.pictures.size();
        }
        std::string out = g_api ? std::format("Phantasm {}.{}.{} found.", g_api->pluginVersion / 10000, g_api->pluginVersion / 100 % 100,
                                               g_api->pluginVersion % 100)
                                : std::string("Phantasm not found: no new pictures are taken.");
        out += std::format(" {} people have {} pictures ({} memes in the catalog).", people, pictures, g_catalog.size());
        if (g_s.step != Step::Idle && !g_s.name.empty()) {
            out += g_s.jobs.empty() ? std::format(" Now: {}.", g_s.name)
                                    : std::format(" Now: {} ({} of {}).", g_s.name, std::min(g_s.next + 1, g_s.jobs.size()), g_s.jobs.size());
        }
        return out;
    }
    // ---- items on their own, for SkyBook's shops (2.0.0) -------------------------------------------------------------
    namespace
    {
        struct ItemJob
        {
            RE::FormID id = 0;
            std::vector<std::function<void()>> done;
        };
        std::deque<ItemJob> g_itemQueue;   // game thread
        bool g_itemBusy = false;
        std::string ItemFile(RE::FormID a_id) { return std::format("shop_{:08X}.png", a_id); }
        void NextItem();
        void ItemDone(RE::FormID a_id)
        {
            std::vector<std::function<void()>> calls;
            for (auto it = g_itemQueue.begin(); it != g_itemQueue.end(); ++it) {
                if (it->id == a_id) {
                    calls = std::move(it->done);
                    g_itemQueue.erase(it);
                    break;
                }
            }
            g_itemBusy = false;
            for (auto& c : calls) Util::Safely("A shop picture's answer", c);
            NextItem();
        }
        void OnItemStill(const PHANTASM_API::Still* a_still, void* a_user)
        {
            const auto id = static_cast<RE::FormID>(reinterpret_cast<std::uintptr_t>(a_user));
            if (!a_still || !a_still->ok || !a_still->rgba || !a_still->width || !a_still->height) {
                logger::info("Pictures: no picture of item {:08X} ({})", id, a_still && a_still->reason ? a_still->reason : "");
                ItemDone(id);
                return;
            }
            const int w = static_cast<int>(a_still->width), h = static_cast<int>(a_still->height);
            std::vector<std::uint8_t> px(a_still->rgba, a_still->rgba + static_cast<std::size_t>(w) * h * 4);
            Util::Spawn("Pictures.cpp item worker", [px = std::move(px), w, h, id]() mutable {
                for (std::size_t p = 0; p < px.size(); p += 4) {   // premultiplied in linear light -> straight sRGB
                    const float a = px[p + 3] / 255.0f;
                    for (int k = 0; k < 3; ++k) px[p + k] = a > 0.001f ? ToSrgb(std::min(1.0f, ToLinear(px[p + k]) / a)) : 0;
                }
                std::vector<std::uint8_t> png;
                const auto put = [](void* ctx, void* data, int size) {
                    auto* v = static_cast<std::vector<std::uint8_t>*>(ctx);
                    v->insert(v->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
                };
                if (stbi_write_png_to_func(put, &png, w, h, 4, px.data(), w * 4)) {
                    try {
                        std::filesystem::create_directories(Folder());
                        std::ofstream file(Folder() / std::filesystem::path(ItemFile(id)), std::ios::binary | std::ios::trunc);
                        file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
                    } catch (...) {}
                }
                Util::RunOnGameThread([id]() { ItemDone(id); });
            });
        }
        void NextItem()
        {
            while (!g_itemBusy && !g_itemQueue.empty()) {
                const auto id = g_itemQueue.front().id;
                std::uint32_t request = 0;
                if (g_api && g_api->RequestItemStill(g_client, id, 256, 256, "", &OnItemStill, reinterpret_cast<void*>(static_cast<std::uintptr_t>(id)), &request) ==
                                 PHANTASM_API::Result::Ok) {
                    g_itemBusy = true;
                    return;
                }
                ItemDone(id);   // refused: its callers hear at once, the next one is asked
                return;
            }
        }
    }

    std::string ItemPicture(RE::FormID a_item)
    {
        std::error_code ec;
        const auto file = ItemFile(a_item);
        return std::filesystem::exists(Folder() / std::filesystem::path(file), ec) ? file : std::string{};
    }

    void Item(RE::FormID a_item, std::function<void()> a_done)
    {
        if (!a_item || !ItemPicture(a_item).empty() || !g_api) {
            if (a_done) a_done();
            return;
        }
        for (auto& j : g_itemQueue) {
            if (j.id == a_item) {
                if (a_done) j.done.push_back(std::move(a_done));
                return;
            }
        }
        if (g_itemQueue.size() >= 48) {   // far behind: not now
            if (a_done) a_done();
            return;
        }
        ItemJob job{ a_item, {} };
        if (a_done) job.done.push_back(std::move(a_done));
        g_itemQueue.push_back(std::move(job));
        NextItem();
    }

}
