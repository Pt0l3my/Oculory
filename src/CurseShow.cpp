#include "Oculory.h"

#include <map>
#include <random>

#undef GetObject   // Windows' name for a drawing call is in the way of BSScript::Variable's

// The curses in the world (2.4.0): what is seen, heard and happens to somebody cursed (Curses.cpp has who and what).
//  - Seen: the game's own things (a wheel of cheese, a dagger, a book, a nest), or a glow, some smoke or a plain shape of ours
//    (meshes/Oculory/curses, tools/curses), hung on a bone or the actor's root, moved here each frame. The head or the body under one is only switched off for drawing. They hang on the loaded 3D alone: gone with
//    it, never in a save, put on again when it loads. A model that is missing is logged once and that curse shows nothing.
//  - Heard: Sound/FX/Oculory/curses, from where they stand.
//  - Happens: a fall (the engine's own knock, without damage or anybody to blame), a stagger, an idle of the game's found
//    by its name. Only when Calm says so: no scene, talk, fight, furniture, horse, water, weapon, picture or drop.
//  - The chicken: a hen of the game's own kind, a ghost (nothing can hurt it, so nobody can be blamed for it), nameless to
//    SkyrimNet, following by offset. Those of an earlier session are taken away after a load (their ids are kept).
// Game thread, but for QuestRole's callers (game thread too) and OnPost, Save.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    enum class At { Head, Spine, Root, Above };
    struct Prop { const char* id; const char* file; At at; };
    constexpr std::array<Prop, 17> kProps{ {   // cheese, daggers, book, nest, eggs and note are the game's (GameProp), the others are ours
        { "night-light", "aura_purple", At::Root }, { "backstabbed", "daggers", At::Spine }, { "overdue", "book", At::Above }, { "smouldering", "smoke", At::Above }, { "web-admirer", "eggs", At::Head }, { "spotlight", "beam", At::Root },
        { "flies", "flies", At::Above }, { "off-colour", "aura_green", At::Root }, { "cheese-head", "cheese", At::Head }, { "too-radiant", "aura_pink", At::Root }, { "dunce-cap", "dunce", At::Head }, { "own-weather", "cloud", At::Above },
        { "nesting-season", "nest", At::Head }, { "warm-feeling", "heart", At::Above }, { "crooked-halo", "halo", At::Head }, { "price-tag", "note", At::Head }, { "half-departed", "", At::Root },
    } };
    constexpr std::array<const char*, 6> kGames{ "cheese", "daggers", "book", "nest", "eggs", "note" };
    const Prop* PropOf(const std::string& a_id)
    {
        for (const auto& p : kProps) {
            if (a_id == p.id) return &p;
        }
        return nullptr;
    }

    struct One
    {
        Curses::State s;
        RE::FormID fid = 0;
        // seen
        RE::NiPointer<RE::NiAVObject> root;     // the 3D it was put on
        RE::NiPointer<RE::NiNode> parent;
        RE::NiPointer<RE::NiAVObject> model;
        std::map<std::string, RE::NiPointer<RE::NiAVObject>> parts;
        std::map<std::string, RE::NiTransform> rest;
        std::vector<RE::NiPointer<RE::NiAVObject>> hidden;
        bool alpha = false;
        // heard and happening
        Clock::time_point nextSound{}, nextAct{}, idleEnd{}, stirAt{}, runSince{}, boltEnd{};
        bool sat = false, held = false;
        std::string idle;
    };
    std::map<std::string, One> g_people;         // small letters; "" you
    std::atomic<bool> g_ready{ false };
    Clock::time_point g_nextLook{};
    std::mutex g_postMx;
    std::vector<std::string> g_posted;           // who has just posted (small letters, "" you)
    std::mt19937 g_rng{ std::random_device{}() };
    float Rand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }
    Clock::duration Secs(float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); }
    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    float Num(const char* a_key, float a_default, float a_lo, float a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? v.get<float>() : a_default, a_lo, a_hi);
    }
    RE::Actor* ActorOf(const One& a_p) { return a_p.fid ? RE::TESForm::LookupByID<RE::Actor>(a_p.fid) : nullptr; }
    std::string KeyOf(const std::string& a_name) { const auto k = Util::Lower(a_name); return k == Util::Lower(Util::PlayerName()) ? std::string{} : k; }

    // ---- sounds ---------------------------------------------------------------------------------------------------------
    std::deque<RE::BSSoundHandle> g_handles;
    void Sound(RE::Actor* a_actor, const std::string& a_file, float a_volume = 0.7f)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !player || !Flag("mdSounds", true)) return;
        auto* root = a_actor->Get3D(false);
        const float d = a_actor->GetPosition().GetDistance(player->GetPosition());
        if (!root || d > 2200.0f) return;
        RE::BSSoundHandle h;
        if (!Util::SoundFromFile(h, "Sound\\FX\\Oculory\\curses\\" + a_file + ".wav")) return;
        if (a_actor != player) Util::Spatial(h, root);
        h.SetVolume(std::clamp(a_volume * Num("mdVolume", 70, 0, 100) / 70.0f * (1.0f - d / 2600.0f), 0.0f, 1.0f));
        h.Play();
        g_handles.push_back(h);
        while (g_handles.size() > 24) g_handles.pop_front();
    }
    std::string Of(const char* a_stem, int a_n) { return a_stem + std::to_string(1 + static_cast<int>(g_rng() % static_cast<unsigned>(a_n))); }

    // ---- models ---------------------------------------------------------------------------------------------------------
    RE::NiNode* Model(const std::string& a_file)
    {
        static std::map<std::string, RE::NiPointer<RE::NiNode>> s_models;
        if (const auto it = s_models.find(a_file); it != s_models.end()) return it->second.get();
        RE::NiPointer<RE::NiNode> model;
        RE::BSModelDB::DBTraits::ArgsType args{};
        RE::BSModelDB::Demand(("Oculory\\curses\\" + a_file + ".nif").c_str(), model, args);
        if (!model) RE::BSModelDB::Demand(("Meshes\\Oculory\\curses\\" + a_file + ".nif").c_str(), model, args);
        if (!model) logger::warn("Curses: the model '{}' could not be loaded: that curse is not seen", a_file);
        return (s_models[a_file] = model).get();
    }
    float Dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    // The game's own things: found among the loaded forms by their model's file (so any language, and with whatever meshes and
    // textures are installed), measured by the box the form itself carries, which tells how the thing lies.
    struct Thing { RE::NiPointer<RE::NiNode> model; std::array<float, 3> lo{}, hi{}; };
    const Thing* GameThing(const std::string& a_what)
    {
        static std::map<std::string, Thing> s_things;
        if (const auto it = s_things.find(a_what); it != s_things.end()) return it->second.model ? &it->second : nullptr;
        auto& out = s_things[a_what];
        static const std::map<std::string, std::vector<std::string>> kWords{ { "cheese", { "goatcheesewheel", "cheesewheel" } }, { "daggers", { "irondagger", "steeldagger", "dagger" } }, { "book", { "\\books\\book0", "clutter\\books\\", "book" } },
            { "nest", { "thrushnest", "birdsnest", "birdnest", "nest0", "nest" } }, { "eggs", { "spideregg", "eggsac" } }, { "note", { "\\note0", "\\note" } } };
        const auto known = kWords.find(a_what);
        const auto words = known == kWords.end() ? std::vector<std::string>{} : known->second;
        std::vector<std::pair<std::size_t, const RE::TESBoundObject*>> found;
        const auto look = [&](auto* a_form) {
            const char* m = a_form ? a_form->GetModel() : nullptr;
            if (!m || !*m) return;
            const auto low = Util::Lower(m);
            if (low.find("1stperson") != std::string::npos || low.find("cut") != std::string::npos || low.find("slice") != std::string::npos || low.find("open") != std::string::npos) return;
            for (std::size_t i = 0; i < words.size(); ++i) {
                if (low.find(words[i]) != std::string::npos) return found.emplace_back(i, a_form), void();
            }
        };
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data || words.empty()) return nullptr;
        if (a_what == "daggers") for (auto* f : data->GetFormArray<RE::TESObjectWEAP>()) look(f);
        else if (a_what == "book" || a_what == "note") for (auto* f : data->GetFormArray<RE::TESObjectBOOK>()) look(f);
        else {
            for (auto* f : data->GetFormArray<RE::AlchemyItem>()) look(f);
            for (auto* f : data->GetFormArray<RE::IngredientItem>()) look(f);
            for (auto* f : data->GetFormArray<RE::TESObjectMISC>()) look(f);
            for (auto* f : data->GetFormArray<RE::TESFlora>()) look(f);
            for (auto* f : data->GetFormArray<RE::TESObjectACTI>()) look(f);
            for (auto* f : data->GetFormArray<RE::TESObjectSTAT>()) look(f);
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->GetFormID() < b.second->GetFormID(); });
        int refused = 0;
        for (const auto& [rank, form] : found) {
            const auto& b = form->boundData;
            const std::array<float, 3> lo{ static_cast<float>(b.boundMin.x), static_cast<float>(b.boundMin.y), static_cast<float>(b.boundMin.z) }, hi{ static_cast<float>(b.boundMax.x), static_cast<float>(b.boundMax.y), static_cast<float>(b.boundMax.z) };
            std::array<float, 3> size{ hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] }, s = size;
            std::sort(s.begin(), s.end());
            if (s[1] < 2.0f || s[2] > 200.0f || (s[0] < 1.0f && a_what != "note")) continue;
            // the shape it must have: a flat round wheel, something long and thin, a flat slab, a low bowl, a sheet
            const bool ok = a_what == "cheese" ? s[1] > s[2] * 0.8f && s[0] < s[2] * 0.75f : a_what == "daggers" ? s[2] > s[1] * 2.2f : a_what == "book" ? s[0] < s[1] * 0.6f : a_what == "note" ? s[0] < s[1] * 0.3f : a_what == "eggs" ? s[2] < 90.0f : size[2] < std::max(size[0], size[1]);
            const auto* model = form->As<RE::TESModel>();
            const auto* path = model ? model->GetModel() : nullptr;
            if (!ok || !path) {
                if (refused++ < 6) logger::debug("Curses: for '{}' not {} ({:08X}): {:.0f} x {:.0f} x {:.0f}", a_what, path ? path : "?", form->GetFormID(), size[0], size[1], size[2]);
                continue;
            }
            RE::BSModelDB::DBTraits::ArgsType args{};
            RE::BSModelDB::Demand(path, out.model, args);
            if (!out.model) continue;
            out.lo = lo, out.hi = hi;
            logger::info("Curses: '{}' is the game's own {} ({:08X})", a_what, path, form->GetFormID());
            return &out;
        }
        logger::warn("Curses: no fitting model for '{}' among the game's forms: that curse is not seen", a_what);
        return nullptr;
    }
    void NoCollision(RE::NiAVObject* a_o)   // a picture of the thing: nothing to bump into
    {
        if (!a_o) return;
        a_o->collisionObject.reset();
        if (auto* n = a_o->AsNode()) {
            for (const auto& c : n->GetChildren()) NoCollision(c.get());
        }
    }
    // One of it, its axes a_long and a_thin laid along a_to and a_flat, its point a_at (0 to 1 along the long axis from the end
    // nearer its origin, 0.5 its middle) at the origin. a_turns false: its own up stays up, whichever end its origin is at.
    RE::NiPointer<RE::NiNode> Laid(const Thing& a_t, int a_long, int a_thin, const RE::NiPoint3& a_to, const RE::NiPoint3& a_flat, float a_scale, float a_at, bool a_turns = true)
    {
        auto* cloned = a_t.model->Clone();
        RE::NiPointer<RE::NiAVObject> thing(cloned ? cloned->AsNode() : nullptr);
        RE::NiPointer<RE::NiNode> hold(RE::NiNode::Create(1));
        if (!thing || !hold || a_long == a_thin) return nullptr;
        NoCollision(thing.get());
        const int third = 3 - a_long - a_thin;
        std::array<RE::NiPoint3, 3> to{};
        const bool turned = a_turns && std::fabs(a_t.lo[static_cast<std::size_t>(a_long)]) > std::fabs(a_t.hi[static_cast<std::size_t>(a_long)]);   // its origin is nearer the far end
        const auto l = turned ? a_to * -1.0f : a_to;
        to[static_cast<std::size_t>(a_long)] = l, to[static_cast<std::size_t>(a_thin)] = a_flat;
        const bool even = (a_thin - a_long + 3) % 3 == 1;
        to[static_cast<std::size_t>(third)] = even ? Cross(l, a_flat) : Cross(a_flat, l);
        RE::NiTransform t;
        for (std::size_t c = 0; c < 3; ++c) t.rotate.entry[0][c] = to[c].x, t.rotate.entry[1][c] = to[c].y, t.rotate.entry[2][c] = to[c].z;
        t.scale = a_scale;
        std::array<float, 3> p{};
        for (std::size_t c = 0; c < 3; ++c) p[c] = (a_t.lo[c] + a_t.hi[c]) * 0.5f;
        const auto L = static_cast<std::size_t>(a_long);
        p[L] = turned ? a_t.hi[L] + (a_t.lo[L] - a_t.hi[L]) * a_at : a_t.lo[L] + (a_t.hi[L] - a_t.lo[L]) * a_at;
        t.translate = (to[0] * p[0] + to[1] * p[1] + to[2] * p[2]) * -a_scale;
        thing->local = t;
        hold->AttachChild(thing.get(), true);
        return hold;
    }
    constexpr float kWheel = 21.0f, kWheelFoot = -9.0f;   // the cheese for a head: how wide, and its foot from the head's bone (which sits well above the neck's end)
    int Axis(const Thing& a_t, bool a_longest)
    {
        int best = 0;
        for (int c = 1; c < 3; ++c) {
            const auto i = static_cast<std::size_t>(c), b = static_cast<std::size_t>(best);
            const float x = a_t.hi[i] - a_t.lo[i], y = a_t.hi[b] - a_t.lo[b];
            if (a_longest ? x > y : x < y) best = c;
        }
        return best;
    }
    RE::NiPointer<RE::NiAVObject> GameProp(const std::string& a_file)   // its parts named, as Move knows them
    {
        const auto* t = GameThing(a_file);
        if (!t) return nullptr;
        RE::NiPointer<RE::NiNode> all(RE::NiNode::Create(10));
        if (!all) return nullptr;
        const int longest = Axis(*t, true), thinnest = Axis(*t, false);
        const float length = t->hi[static_cast<std::size_t>(longest)] - t->lo[static_cast<std::size_t>(longest)];
        const auto put = [&](const char* a_name, RE::NiPointer<RE::NiNode> a_n, const RE::NiPoint3& a_at) {
            if (!a_n) return;
            a_n->name = a_name;
            a_n->local.translate = a_at;
            all->AttachChild(a_n.get(), true);
        };
        const RE::NiPoint3 ahead{ 0, 1, 0 }, up{ 0, 0, 1 };
        if (a_file == "cheese") {
            put("Wheel", Laid(*t, longest, thinnest, up, ahead, kWheel / length, 0.5f), { 0, 0.5f, kWheelFoot + kWheel * 0.5f });   // 2.6.0: standing on the neck (it hung six units over it)
        } else if (a_file == "book") {
            put("Book", Laid(*t, longest, thinnest, up, ahead, 15.0f / length, 0.5f), {});
        } else if (a_file == "note") {   // from the ear, by the end its origin is nearer to
            put("Tag", Laid(*t, longest, thinnest, up * -1.0f, { 1, 0, 0 }, 9.0f / length, 0.0f), { 7.8f, 0.2f, 1.0f });
        } else if (a_file == "eggs") {
            put("Eggs", Laid(*t, 0, 1, { 1, 0, 0 }, ahead, 13.0f / length, 0.5f, false), { 0, 0.5f, 13.5f });
        } else if (a_file == "nest") {   // as it lies in a tree: its Z stays up
            put("Nest", Laid(*t, 0, 1, { 1, 0, 0 }, ahead, 16.0f / std::max(t->hi[0] - t->lo[0], t->hi[1] - t->lo[1]), 0.5f, false), { 0, 0.5f, 13.0f });
        } else {
            // the blade in the back to beyond the guard, the grip out: a grip is where a weapon is held, so its origin's end
            constexpr std::array<std::array<float, 5>, 10> kAt{ { { 2.0f, -7.0f, 4.0f, 10, 25 }, { -5.0f, -7.0f, 0.0f, -18, 5 }, { 6.5f, -6.5f, -3.0f, 25, -5 }, { -1.5f, -7.0f, -7.0f, -5, -15 }, { -7.5f, -6.0f, 7.0f, -30, 30 }, { 7.0f, -6.0f, 8.0f, 32, 35 }, { 0.5f, -7.5f, 10.0f, 0, 45 }, { 4.0f, -7.0f, -12.0f, 14, -25 }, { -5.5f, -6.8f, -13.0f, -16, -20 }, { -9.0f, -5.0f, 2.0f, -48, 10 } } };
            for (std::size_t k = 0; k < kAt.size(); ++k) {
                const float yaw = kAt[k][3] * 0.0174533f, pitch = kAt[k][4] * 0.0174533f;
                const RE::NiPoint3 out{ std::sin(yaw) * std::cos(pitch), -std::cos(yaw) * std::cos(pitch), std::sin(pitch) };
                auto flat = Cross(out, up);
                const float n = std::sqrt(Dot(flat, flat));
                flat = n > 0.01f ? flat * (1.0f / n) : RE::NiPoint3{ 1, 0, 0 };
                put(("Dagger" + std::to_string(k)).c_str(), Laid(*t, longest, thinnest, out * -1.0f, flat, 25.0f / length, 0.42f), { kAt[k][0], kAt[k][1], kAt[k][2] });
            }
        }
        return all->GetChildren().empty() ? nullptr : RE::NiPointer<RE::NiAVObject>(all.get());
    }
    RE::NiPoint3 Column(const RE::NiMatrix3& m, int c) { return { m.entry[0][c], m.entry[1][c], m.entry[2][c] }; }
    RE::NiMatrix3 Turn(int a_axis, float a)   // about X, Y or Z
    {
        RE::NiMatrix3 m;
        const float c = std::cos(a), s = std::sin(a);
        const int i = (a_axis + 1) % 3, j = (a_axis + 2) % 3;
        for (int r = 0; r < 3; ++r) {
            for (int k = 0; k < 3; ++k) m.entry[r][k] = r == k ? 1.0f : 0.0f;
        }
        m.entry[i][i] = c, m.entry[i][j] = -s, m.entry[j][i] = s, m.entry[j][j] = c;
        return m;
    }
    // How a model (Y ahead, Z up) lies in a bone's own axes: each of the two directions is the bone's nearest axis, measured on
    // somebody who stands straight, so a turned head or another skeleton's axes make no difference.
    bool Snap(RE::NiAVObject* a_bone, RE::Actor* a_actor, RE::NiMatrix3& a_out)
    {
        const auto& w = a_bone->world.rotate;
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f }, up{ 0.0f, 0.0f, 1.0f };
        const auto best = [&](const RE::NiPoint3& d, int a_not) {
            int c = -1;
            float dot = 0;
            for (int k = 0; k < 3; ++k) {
                const float x = Dot(Column(w, k), d);
                if (k != a_not && std::fabs(x) > std::fabs(dot)) c = k, dot = x;
            }
            return std::pair{ c, dot };
        };
        const auto [cu, du] = best(up, -1);
        const auto [cf, df] = best(ahead, cu);
        if (cu < 0 || cf < 0 || std::fabs(du) < 0.72f || std::fabs(df) < 0.6f) return false;
        RE::NiPoint3 y{}, z{};
        (cf == 0 ? y.x : cf == 1 ? y.y : y.z) = df > 0 ? 1.0f : -1.0f;
        (cu == 0 ? z.x : cu == 1 ? z.y : z.z) = du > 0 ? 1.0f : -1.0f;
        const auto x = Cross(y, z);
        for (int r = 0; r < 3; ++r) {
            a_out.entry[r][0] = r == 0 ? x.x : r == 1 ? x.y : x.z;
            a_out.entry[r][1] = r == 0 ? y.x : r == 1 ? y.y : y.z;
            a_out.entry[r][2] = r == 0 ? z.x : r == 1 ? z.y : z.z;
        }
        return true;
    }
    void Alpha(RE::Actor* a_actor, float a_alpha)   // Actor.SetAlpha: how the loaded 3D is drawn, forgotten with it
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm || !a_actor) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);
        auto object = self.IsObject() ? self.GetObject() : nullptr;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        if (object) vm->DispatchMethodCall(object, "SetAlpha", RE::MakeFunctionArguments(static_cast<float>(a_alpha), static_cast<bool>(true)), none);
    }

    void TakeOff(One& a_p)   // everything seen comes off
    {
        for (auto& h : a_p.hidden) {
            if (h) h->SetAppCulled(false);
        }
        a_p.hidden.clear();
        if (a_p.model && a_p.model->parent) a_p.model->parent->DetachChild(a_p.model.get());
        a_p.model.reset(), a_p.parent.reset(), a_p.root.reset();
        a_p.parts.clear(), a_p.rest.clear();
        if (a_p.alpha) Alpha(ActorOf(a_p), 1.0f), a_p.alpha = false;
    }
    void Dress(One& a_p, RE::Actor* a_actor, RE::NiAVObject* a_root, const Prop& a_prop)
    {
        if (!*a_prop.file) {
            Alpha(a_actor, 0.35f);
            a_p.alpha = true, a_p.root.reset(a_root);
            return;
        }
        auto* bone = a_prop.at == At::Head ? a_root->GetObjectByName("NPC Head [Head]") : a_prop.at == At::Spine ? a_root->GetObjectByName("NPC Spine2 [Spn2]") : a_root;
        auto* node = bone ? bone->AsNode() : nullptr;
        if (!node) return;
        RE::NiTransform t;
        if (a_prop.at == At::Head || a_prop.at == At::Spine) {
            const auto* st = a_actor->AsActorState();
            if (!st || st->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || st->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal || !Snap(bone, a_actor, t.rotate)) return;   // looked at again when they stand
        }
        RE::NiPointer<RE::NiAVObject> made;
        if (std::any_of(kGames.begin(), kGames.end(), [&](const char* g) { return std::string_view(g) == a_prop.file; })) {
            made = GameProp(a_prop.file);
        } else {
            auto* model = Model(a_prop.file);
            auto* cloned = model ? model->Clone() : nullptr;
            made.reset(cloned ? cloned->AsNode() : nullptr);
        }
        if (!made) {
            a_p.root.reset(a_root);   // not to be tried every frame
            return;
        }
        made->name = "OculoryCurse";
        made->local = t;
        node->AttachChild(made.get(), true);
        a_p.model = made, a_p.parent.reset(node), a_p.root.reset(a_root);
        for (const auto& c : made->AsNode()->GetChildren()) {
            if (!c) continue;
            a_p.parts[c->name.c_str()] = c;
            a_p.rest[c->name.c_str()] = c->local;
        }
        if (auto* bolt = made->GetObjectByName("Bolt")) bolt->SetAppCulled(true);
        logger::debug("Curses: {} wears '{}'", a_p.s.name, a_prop.file);
    }
    RE::NiAVObject* Part(One& a_p, const std::string& a_name)
    {
        const auto it = a_p.parts.find(a_name);
        return it == a_p.parts.end() ? nullptr : it->second.get();
    }
    void Hide(One& a_p, RE::NiAVObject* a_what)
    {
        if (!a_what || a_what->GetAppCulled()) return;
        a_what->SetAppCulled(true);
        a_p.hidden.emplace_back(a_what);
    }

    // The frame of everything that moves. a_t: seconds, the same for all, so nothing jumps after a pause.
    void Move(One& a_p, RE::Actor* a_actor, const Prop& a_prop, float a_t)
    {
        auto* node = a_p.model.get();
        const std::string& id = a_p.s.id;
        if (a_prop.at == At::Above) {   // upright over (or behind) the head, whatever the head does
            const auto* head = a_p.root->GetObjectByName("NPC Head [Head]");
            const float scale = std::max(0.05f, a_p.root->world.scale);
            node->local.translate = { 0.0f, 0.0f, head ? (head->world.translate.z - a_p.root->world.translate.z) / scale : 112.0f };
        }
        const auto part = [&](const std::string& a_n) { return Part(a_p, a_n); };
        const auto rest = [&](const std::string& a_n) -> const RE::NiTransform& { return a_p.rest[a_n]; };
        const float hour = a_p.s.hours;
        if (id == "backstabbed") {
            const int n = a_p.s.worse ? std::min(10, 2 + static_cast<int>(hour)) : 1;
            for (int k = 0; k < 10; ++k) {
                if (auto* d = part("Dagger" + std::to_string(k))) d->SetAppCulled(k >= n);
            }
        } else if (id == "overdue") {
            if (auto* b = part("Book")) b->local.translate = { 14.0f * std::sin(a_t * 0.5f), -34.0f, 2.0f + 2.5f * std::sin(a_t * 1.3f) }, b->local.rotate = Turn(2, 3.14159f + 0.25f * std::sin(a_t * 0.5f));
        } else if (id == "smouldering") {
            const int n = std::min(8, 3 + a_p.s.posts);
            for (int k = 0; k < 8; ++k) {
                auto* p = part("Puff" + std::to_string(k));
                if (!p) continue;
                p->SetAppCulled(k >= n);
                const float u = std::fmod(a_t * 0.16f + static_cast<float>(k) / 8.0f, 1.0f);
                p->local.translate = { 5.0f * std::sin(a_t * 0.7f + k * 2.1f) * u, 5.0f * std::cos(a_t * 0.6f + k * 1.3f) * u, 6.0f + 52.0f * u };
                p->local.scale = 0.35f + 1.5f * u * (u > 0.8f ? (1.0f - u) / 0.2f + 0.05f : 1.0f);
            }
        } else if (id == "web-admirer") {   // they stir, now and then
            if (auto* e = part("Eggs")) {
                const float for_ = a_p.stirAt == Clock::time_point{} ? 9.0f : std::chrono::duration<float>(Clock::now() - a_p.stirAt).count();
                const float much = for_ < 3.0f ? 0.16f * (1.0f - for_ / 3.0f) : 0.0f;
                e->local.rotate = Turn(1, much * std::sin(a_t * 41.0f)), e->local.translate.z = rest("Eggs").translate.z + 4.0f * much * std::fabs(std::sin(a_t * 23.0f));
            }
        } else if (id == "flies") {
            for (int k = 0; k < 12; ++k) {
                auto* f = part("Fly" + std::to_string(k));
                if (!f) continue;
                const float a = a_t * (2.2f + 0.31f * k) + k * 1.9f, r = 11.0f + 5.0f * std::sin(a_t * 1.1f + k);
                f->local.translate = { r * std::cos(a), r * std::sin(a), 3.0f + 9.0f * std::sin(a_t * (1.3f + 0.11f * k) + k * 2.3f) };
                f->local.rotate = Turn(2, a);
            }
        } else if (id == "cheese-head") {
            if (auto* w = part("Wheel")) {   // eaten away; it stays on the neck
                w->local.scale = a_p.s.worse ? std::max(0.45f, 1.0f - 0.05f * hour) : 1.0f;
                w->local.translate.z = kWheelFoot + kWheel * 0.5f * w->local.scale;
            }
            Hide(a_p, a_actor->GetFaceNodeSkinned());
        } else if (id == "own-weather") {
            if (auto* c = part("Cloud")) c->local.translate = rest("Cloud").translate + RE::NiPoint3{ 1.5f * std::sin(a_t * 0.4f), 0.0f, 0.8f * std::sin(a_t * 0.9f) };
            for (int k = 0; k < 24; ++k) {
                auto* d = part("Drop" + std::to_string(k));
                if (!d) continue;
                d->local.translate = rest("Drop" + std::to_string(k)).translate;
                d->local.translate.z = 34.0f - 60.0f * std::fmod(a_t * 1.5f + static_cast<float>((k * 37) % 24) / 24.0f, 1.0f);
            }
            if (auto* b = part("Bolt")) b->SetAppCulled(Clock::now() >= a_p.boltEnd || static_cast<int>(a_t * 22.0f) % 3 == 0);
        } else if (id == "warm-feeling") {
            if (auto* h = part("Heart")) {
                const float beat = std::pow(std::max(0.0f, std::sin(a_t * 4.2f)), 6.0f);
                h->local.scale = std::min(2.0f, 0.8f + 0.09f * static_cast<float>(a_p.s.posts)) * (1.0f + 0.13f * beat);
                h->local.rotate = Turn(2, a_t * 0.9f);
                h->local.translate.z = rest("Heart").translate.z + 1.2f * std::sin(a_t * 1.6f);
            }
        } else if (id == "crooked-halo") {
            if (auto* h = part("Halo")) h->local.rotate = Turn(1, std::min(1.1f, 0.1f + 0.09f * static_cast<float>(a_p.s.posts)) + 0.03f * std::sin(a_t * 1.2f));
        } else if (id == "price-tag") {
            if (auto* g = part("Tag")) g->local.rotate = Turn(1, 0.12f * std::sin(a_t * 2.3f));
        } else if (id == "too-radiant") {
            for (int k = 0; k < 12; ++k) {
                auto* p = part("Petal" + std::to_string(k));
                if (!p) continue;
                const float u = std::fmod(a_t * 0.11f + static_cast<float>(k) / 12.0f, 1.0f), a = k * 2.1f + a_t * 0.5f;
                p->local.translate = { 32.0f * std::sin(a), 32.0f * std::cos(a), 128.0f * (1.0f - u) };
                p->local.rotate = Turn(0, a_t * 1.7f + k);
            }
        } else if (id == "night-light") {
            auto* cal = RE::Calendar::GetSingleton();
            const float h = cal ? cal->GetHour() : 12.0f;
            node->SetAppCulled(h > 6.0f && h < 18.5f);
        }
        RE::NiUpdateData ud{};
        node->Update(ud);
    }

    // ---- what happens to them -------------------------------------------------------------------------------------------
    bool Level(RE::Actor* a_actor)   // outdoors: no drop, steep slope, bridge or roof; indoors a fall stays where it is
    {
        auto* tes = RE::TES::GetSingleton();
        const auto* cell = a_actor->GetParentCell();
        if (!tes || !cell || cell->IsInteriorCell()) return cell != nullptr;
        const auto p = a_actor->GetPosition();
        float here = 0;
        if (!tes->GetLandHeight(p, here) || std::fabs(p.z - here) > 45.0f) return false;
        for (const auto& [x, y] : { std::pair{ 130.0f, 0.0f }, { -130.0f, 0.0f }, { 0.0f, 130.0f }, { 0.0f, -130.0f } }) {
            float h = 0;
            if (!tes->GetLandHeight({ p.x + x, p.y + y, p.z }, h) || std::fabs(h - here) > 85.0f) return false;
        }
        return true;
    }
    bool Calm(RE::Actor* a_actor)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* ui = RE::UI::GetSingleton();
        if (!a_actor || !player || !ui || !a_actor->Is3DLoaded() || a_actor->IsDead() || a_actor->IsDisabled() || a_actor->IsChild()) return false;
        if (ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || player->IsInCombat() || a_actor->IsInCombat()) return false;
        const auto* st = a_actor->AsActorState();
        if (!st || st->IsSwimming() || st->IsBleedingOut() || st->IsWeaponDrawn() || st->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || st->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal) return false;
        if (a_actor->IsOnMount() || a_actor->GetCurrentScene() || a_actor->GetOccupiedFurniture().get() || Scenes::In(a_actor)) return false;
        if (a_actor != player) {
            if (Slate::Blocked(a_actor) || Slate::Holds(a_actor) || Eyes::Busy(a_actor) || CurseShow::QuestRole(a_actor)) return false;
            if (a_actor->GetPosition().GetDistance(player->GetPosition()) > 3500.0f) return false;
        } else if (!RE::PlayerControls::GetSingleton() || UIState::IsOpen()) {
            return false;
        }
        bool driven = false;
        return !(a_actor->GetGraphVariableBool("bAnimationDriven", driven) && driven);
    }
    void Stagger(RE::Actor* a_actor, float a_how = 0.4f)
    {
        a_actor->SetGraphVariableFloat("staggerDirection", Rand(0.0f, 1.0f));
        a_actor->SetGraphVariableFloat("staggerMagnitude", a_how);
        a_actor->NotifyAnimationGraph("staggerStart");
    }
    bool Fall(RE::Actor* a_actor)   // where they stand, as if their feet went from under them; no damage, no attack
    {
        auto* process = a_actor->GetActorRuntimeData().currentProcess;
        if (!process || !Level(a_actor)) {
            Stagger(a_actor, 0.6f);
            return false;
        }
        const float yaw = a_actor->GetAngleZ();
        auto from = a_actor->GetPosition();
        from.x -= std::sin(yaw) * 40.0f, from.y -= std::cos(yaw) * 40.0f, from.z += 20.0f;
        process->KnockExplosion(a_actor, from, 0.8f);
        return true;
    }
    // One of the game's idles with these words in its name that their body takes; a_first are tried before. Played until Settle.
    bool Idle(One& a_p, RE::Actor* a_actor, std::initializer_list<const char*> a_first, const std::vector<std::string>& a_words, float a_seconds)
    {
        std::vector<std::string> tries(a_first.begin(), a_first.end());
        auto more = Poses::IdlesLike(a_words);
        std::erase_if(more, [](const std::string& n) {
            const auto low = Util::Lower(n);
            for (const char* no : { "exit", "stop", "end", "paired", "enter", "out", "player", "horse", "dragon", "pa_", "death", "root", "loop0" }) {
                if (low.find(no) != std::string::npos) return true;
            }
            return false;
        });
        std::shuffle(more.begin(), more.end(), g_rng);
        for (std::size_t i = 0; i < more.size() && i < 5; ++i) tries.push_back(more[i]);
        for (const auto& t : tries) {
            if (!Poses::PlayIdle(a_actor, t)) continue;
            a_p.idle = t, a_p.idleEnd = Clock::now() + Secs(a_seconds);
            logger::debug("Curses: {} plays {} ({})", a_p.s.name, t, a_p.s.id);
            return true;
        }
        return false;
    }
    void Settle(One& a_p, RE::Actor* a_actor)
    {
        if (a_p.idle.empty()) return;
        if (a_actor && a_actor->Is3DLoaded()) Poses::Stop(a_actor);
        a_p.idle.clear();
    }
    float Every() { return Num("mdEvery", 3.0f, 0.5f, 30.0f) * 60.0f * Rand(0.6f, 1.5f); }

    // ---- the chicken ----------------------------------------------------------------------------------------------------
    struct Hen { std::string whose; RE::ActorHandle ref; RE::FormID id = 0; Clock::time_point nextPeck{}, back{}; int side = 0; bool coming = false; };
    std::vector<Hen> g_hens;
    std::vector<std::pair<RE::ObjectRefHandle, Clock::time_point>> g_graves;
    std::vector<RE::FormID> g_old;               // from the save: to be taken away
    std::map<std::string, std::deque<std::pair<Clock::time_point, RE::NiPoint3>>> g_trail;   // where they walked: always ground
    RE::TESNPC* HenBase()
    {
        static RE::TESNPC* s_base = nullptr;
        static bool s_tried = false;
        if (s_tried) return s_base;
        s_tried = true;
        for (auto* npc : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESNPC>()) {
            const char* race = npc && npc->race ? npc->race->GetFormEditorID() : nullptr;
            if (!race || _stricmp(race, "ChickenRace") != 0 || npc->IsUnique()) continue;
            if (!s_base || npc->GetFormID() < s_base->GetFormID()) s_base = npc;
        }
        logger::info("Curses: {}", s_base ? std::format("the hen is {:08X}", s_base->GetFormID()) : std::string("the game has no hen: The Hunted only staggers"));
        return s_base;
    }
    void Call(RE::Actor* a_self, const char* a_fn, auto&&... a_args)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm || !a_self) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_self);
        auto object = self.IsObject() ? self.GetObject() : nullptr;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        if (object) vm->DispatchMethodCall(object, a_fn, RE::MakeFunctionArguments(std::forward<decltype(a_args)>(a_args)...), none);
    }
    void Bury(Hen& a_h)
    {
        if (auto a = a_h.ref.get()) {
            a->Disable();
            g_graves.emplace_back(a->GetHandle(), Clock::now());
        }
        a_h.ref = {};
    }
    void Follow(Hen& a_h, RE::Actor* a_target, bool a_close)
    {
        if (auto a = a_h.ref.get()) {
            const float x = a_close ? 0.0f : static_cast<float>(a_h.side) * 90.0f, y = a_close ? -25.0f : -230.0f;
            Call(a.get(), "KeepOffsetFromActor", static_cast<RE::Actor*>(a_target), static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f, 0.0f, 0.0f, a_close ? 400.0f : 260.0f, a_close ? 20.0f : 90.0f);
        }
        a_h.coming = a_close;
    }
    void Hens()   // about four times a second
    {
        const auto now = Clock::now();
        std::erase_if(g_graves, [&](auto& g) {
            if (now - g.second < 3s) return false;
            if (auto r = g.first.get(); r && !r->IsDeleted()) r->SetDelete(true);
            return true;
        });
        for (const auto id : g_old) {
            auto* a = RE::TESForm::LookupByID<RE::Actor>(id);
            const char* race = a && a->GetRace() ? a->GetRace()->GetFormEditorID() : nullptr;
            if (!race || _stricmp(race, "ChickenRace") != 0) continue;   // another thing has that id now
            a->Disable();
            g_graves.emplace_back(a->GetHandle(), now);
            logger::info("Curses: a hen left in the save is taken away");
        }
        g_old.clear();
        for (auto& [k, p] : g_people) {   // where they have walked, for a hen that has to catch up
            auto* a = ActorOf(p);
            if (!a || !a->Is3DLoaded()) continue;
            auto& t = g_trail[k];
            if (!t.empty() && now - t.back().first < 900ms) continue;
            t.emplace_back(now, a->GetPosition());
            while (t.size() > 7) t.pop_front();
        }
        const auto wanted = [&](const std::string& a_k) {
            const auto it = g_people.find(a_k);
            if (it == g_people.end()) return 0;
            const auto& s = it->second.s;
            auto* a = ActorOf(it->second);
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!a || !player || !a->Is3DLoaded() || a->IsDead() || a->GetPosition().GetDistance(player->GetPosition()) > 5000.0f) return 0;
            return s.id == "the-hunted" ? s.worse ? 3 : 1 : s.id == "cheese-head" && s.worse && !CurseShow::QuestRole(a) ? 2 : 0;
        };
        std::map<std::string, int> have;
        for (auto it = g_hens.begin(); it != g_hens.end();) {
            auto ref = it->ref.get();
            if (!ref || ref->IsDeleted() || ++have[it->whose] > wanted(it->whose)) {
                Bury(*it);
                it = g_hens.erase(it);
                continue;
            }
            ++it;
        }
        for (auto& [k, p] : g_people) {
            auto* target = ActorOf(p);
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* base = target && have[k] < wanted(k) ? HenBase() : nullptr;
            if (!base || g_trail[k].size() < 3 || g_hens.size() >= 12) continue;
            auto ref = target->PlaceObjectAtMe(base, false);
            auto* hen = ref ? ref->As<RE::Actor>() : nullptr;
            if (!hen) continue;
            Hen h{ k, hen->GetHandle(), hen->GetFormID() };
            h.side = have[k] == 0 ? 0 : have[k] == 1 ? 1 : -1;
            h.nextPeck = now + Secs(Rand(25.0f, 80.0f));
            hen->SetPosition(g_trail[k].front().second, true);
            hen->SetDisplayName(p.s.id == "cheese-head" ? "A Hungry Chicken" : "A Staring Chicken", true);
            Call(hen, "SetGhost", static_cast<bool>(true));
            static RE::TESFaction* const s_blacklist = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(0x12DB, "SkyrimNet.esp");
            if (s_blacklist) hen->AddToFaction(s_blacklist, 0);
            Follow(h, target, false);
            g_hens.push_back(h);
            logger::info("Curses: a chicken has found {}", p.s.name);
            (void)player;
        }
        for (auto& h : g_hens) {
            auto hen = h.ref.get();
            const auto it = g_people.find(h.whose);
            auto* target = it == g_people.end() ? nullptr : ActorOf(it->second);
            if (!hen || !target) continue;
            const float d = hen->GetPosition().GetDistance(target->GetPosition());
            if (d > 2200.0f || hen->GetParentCell() != target->GetParentCell()) {
                if (h.back == Clock::time_point{}) h.back = now;
                if (now - h.back > 4s && !g_trail[h.whose].empty() && Calm(target)) {   // left behind at a door: it turns up again behind them
                    hen->MoveTo(target);
                    hen->SetPosition(g_trail[h.whose].front().second, true);
                    Follow(h, target, false);
                    h.back = {};
                }
                continue;
            }
            h.back = {};
            if (!h.coming && now >= h.nextPeck) {
                if (Calm(target)) Follow(h, target, true), Sound(hen.get(), Of("hen_", 2), 0.8f), h.nextPeck = now + 9s;
                else h.nextPeck = now + 5s;
            } else if (h.coming && (d < 75.0f || now >= h.nextPeck)) {
                if (d < 130.0f && Calm(target)) {
                    Sound(hen.get(), "hen_3");
                    const bool down = Rand(0, 1) < 0.2f && Fall(target);
                    if (!down) Stagger(target, 0.35f);
                    OcEvents::Note(target->GetFormID(), "curse", it->second.s.name + (down ? " was pecked by the chicken that follows them and went flat on the floor." : " was pecked by the chicken that follows them, and staggered."));
                }
                Follow(h, target, false);
                h.nextPeck = now + Secs(Every());
            }
        }
    }

    // ---- each one's moments ---------------------------------------------------------------------------------------------
    void Live(One& a_p, RE::Actor* a_actor)   // about four times a second, while they are loaded
    {
        const auto now = Clock::now();
        const std::string& id = a_p.s.id;
        const auto* st = a_actor->AsActorState();
        const bool worse = a_p.s.worse;
        if (!a_p.idle.empty() && (now >= a_p.idleEnd || !a_actor->Is3DLoaded() || a_actor->IsInCombat())) Settle(a_p, a_actor);
        const bool moving = a_actor->IsMoving();
        if (id == "bad-dog" && now >= a_p.nextSound) {
            auto* cal = RE::Calendar::GetSingleton();
            const float h = cal ? cal->GetHour() : 12.0f;
            Sound(a_actor, (h > 21 || h < 5) && Rand(0, 1) < 0.4f ? "howl" : Of("bark_", 3), 0.6f);
            a_p.nextSound = now + Secs(moving ? Rand(9.0f, 24.0f) : Rand(30.0f, 75.0f));
        } else if (id == "clank" && moving && now >= a_p.nextSound) {
            Sound(a_actor, Of("chain_", 4), 0.45f);
            a_p.nextSound = now + Secs(st && st->IsRunning() ? 0.38f : 0.62f);
        }
        if (id == "heavy-sitter" && st) {
            const auto s = st->GetSitSleepState();
            const bool sits = s == RE::SIT_SLEEP_STATE::kIsSitting;
            if (sits && !a_p.sat) {
                Sound(a_actor, "rumble", 0.9f);
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (player && a_actor->GetPosition().GetDistance(player->GetPosition()) < 900.0f) RE::ShakeCamera(0.35f, a_actor->GetPosition(), 0.7f);
                if (worse && a_actor != player && !a_actor->GetCurrentScene() && !a_actor->IsInCombat() && !CurseShow::QuestRole(a_actor)) a_actor->StopInteractingQuick(true), a_p.nextAct = now + 2500ms;
            }
            a_p.sat = sits;
            if (worse && a_p.nextAct != Clock::time_point{} && now >= a_p.nextAct && !sits) {
                if (Calm(a_actor)) Fall(a_actor);
                a_p.nextAct = {};
            }
            return;
        }
        if (id == "loud-beacon") {
            const bool holds = Slate::Holds(a_actor);
            if (holds && !a_p.held) Sound(a_actor, "chime", 0.7f);
            a_p.held = holds;
        }
        if (id == "slow-time" && st && a_actor != RE::PlayerCharacter::GetSingleton() && moving && !a_actor->IsInCombat() && !a_actor->GetCurrentScene()) {   // they walk, whatever the hurry
            a_actor->AsActorState()->actorState1.running = 0, a_actor->AsActorState()->actorState1.sprinting = 0, a_actor->AsActorState()->actorState1.walking = 1;
        }
        if (id == "clank" && worse) {
            const bool runs = moving && st && st->IsRunning();
            if (!runs) a_p.runSince = {};
            else if (a_p.runSince == Clock::time_point{}) a_p.runSince = now + Secs(Rand(4.0f, 14.0f));
            else if (now >= a_p.runSince && Calm(a_actor)) Fall(a_actor), a_p.runSince = {};
        }
        if (id == "grovel" && a_p.idle.empty() && now >= a_p.nextAct && Calm(a_actor)) {
            const int mine = Flare::Renown(a_p.s.you ? std::string{} : a_p.s.name);
            for (const auto& w : WorldChat::Walkers()) {
                auto* other = w.ref ? RE::TESForm::LookupByID<RE::Actor>(w.ref) : nullptr;
                if (!other) {
                    auto* npc = w.base ? RE::TESForm::LookupByID<RE::TESNPC>(w.base) : nullptr;
                    other = npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
                }
                if (!other || other == a_actor || !other->Is3DLoaded() || other->GetPosition().GetDistance(a_actor->GetPosition()) > 320.0f || Flare::Renown(w.name) <= mine) continue;
                const auto d = other->GetPosition() - a_actor->GetPosition();
                if (!a_p.s.you) a_actor->SetHeading(std::atan2(d.x, d.y));
                if (Idle(a_p, a_actor, { "IdleKneeling" }, { "kneel", "pray" }, 5.0f)) OcEvents::Note(a_actor->GetFormID(), "curse", a_p.s.name + " knelt to " + w.name + ", for having more renown on the network.", other->GetFormID());
                break;
            }
            a_p.nextAct = now + (a_p.idle.empty() ? 4s : Secs(Every()));
            return;
        }
        static const std::set<std::string> kTimed{ "inspection", "butterfeet", "last-dance", "honest-work", "web-admirer", "own-weather", "nodding-off" };
        if (!kTimed.contains(id) || ((id == "web-admirer" || id == "own-weather" || id == "nodding-off") && !worse)) return;
        if (a_p.nextAct == Clock::time_point{}) a_p.nextAct = now + Secs(Every() * 0.5f);
        if (now < a_p.nextAct || !a_p.idle.empty()) return;
        if (!Calm(a_actor)) {
            a_p.nextAct = now + Secs(Rand(4.0f, 10.0f));
            return;
        }
        a_p.nextAct = now + Secs(Every());
        const auto note = [&](const std::string& a_what) { OcEvents::Note(a_actor->GetFormID(), "curse", a_p.s.name + " " + a_what); };
        if (id == "butterfeet") {
            if (Fall(a_actor)) note("fell over nothing at all.");
            if (worse && a_p.s.you) {
                auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
                if (coin && a_actor->GetGoldAmount() > 0) a_actor->RemoveItem(coin, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }
        } else if (id == "nodding-off") {
            if (Fall(a_actor)) note("dropped where they stood, slept for a few seconds and got up as if nothing had happened.");
        } else if (id == "inspection") {
            if (!Idle(a_p, a_actor, { "IdleSalute" }, { "attention", "salute" }, 9.0f)) Stagger(a_actor, 0.2f);
        } else if (id == "honest-work") {
            if (worse && Rand(0, 1) < 0.4f) Fall(a_actor);
            else if (Idle(a_p, a_actor, { "IdleBroomSweeping", "IdleSweeping" }, { "sweep", "broom" }, 24.0f)) note("began to sweep the floor and could not stop.");
        } else if (id == "last-dance") {
            if (Idle(a_p, a_actor, { "IdleCiceroDance1", "IdleCiceroDance2", "IdleCiceroDance3" }, { "dance" }, 14.0f)) note("suddenly had to dance.");
            if (worse) {   // two of those who stand near
                int n = 0;
                if (auto* lists = RE::ProcessLists::GetSingleton()) {
                    for (auto& handle : lists->highActorHandles) {
                        auto o = handle.get();
                        if (n >= 2 || !o || o.get() == a_actor || !o->HasKeywordString("ActorTypeNPC") || o->GetPosition().GetDistance(a_actor->GetPosition()) > 350.0f || !Calm(o.get())) continue;
                        if (Poses::PlayIdle(o.get(), "IdleCiceroDance2")) ++n, CurseShow::StopLater(o->GetFormID(), 12.0f);
                    }
                }
            }
        } else if (id == "web-admirer") {
            a_p.stirAt = now;
            Stagger(a_actor, 0.5f);
        } else if (id == "own-weather") {
            a_p.boltEnd = now + 450ms;
            Sound(a_actor, "zap", 0.8f);
            Stagger(a_actor, 0.3f);
        }
    }

    std::vector<std::pair<RE::FormID, Clock::time_point>> g_stops;

    // Who of the cursed is loaded, and where, for the talks near them (Around, on SkyrimNet's threads).
    struct Here
    {
        RE::FormID fid = 0;
        std::string name;   // "" you
        RE::NiPoint3 at;
    };
    std::mutex g_hereMx;
    std::vector<Here> g_here;
}

namespace CurseShow
{
    // A part in a quest that is going on (the journal's kind, not the many that only hold people): the body is left alone.
    bool QuestRole(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return false;
        const auto* aliases = a_actor->extraList.GetByType<RE::ExtraAliasInstanceArray>();
        if (!aliases) return false;
        const RE::BSReadLockGuard guard(aliases->lock);
        for (const auto* a : aliases->aliases) {
            if (a && a->quest && a->quest->GetType() != RE::QUEST_DATA::Type::kNone && a->quest->IsRunning() && !a->quest->IsCompleted()) return true;
        }
        return false;
    }
    void StopLater(RE::FormID a_actor, float a_seconds) { g_stops.emplace_back(a_actor, Clock::now() + Secs(a_seconds)); }

    void OnPost(const std::string& a_name, const std::string&)   // any thread: they have just posted
    {
        if (Curses::Id(a_name).empty()) return;
        std::scoped_lock lock(g_postMx);
        if (g_posted.size() < 32) g_posted.push_back(KeyOf(a_name));
    }

    json Around(RE::FormID a_actor, const std::string& a_name)
    {
        const auto seen = [](const json& a_m) { const auto k = a_m.value("kind", std::string{}); return k == "Looks" || k == "Sound" || k == "Body" || k == "Animal" || a_m.value("worse", false); };   // the worse forms of those on words are of the body
        json me = { { "what", "" }, { "god", "" }, { "unaware", false }, { "unseen", false } }, others = json::array();
        if (const auto m = Curses::Mark(a_name); m.is_object()) {
            me["what"] = m.value("what", std::string{}), me["god"] = m.value("god", std::string{});
            me["unaware"] = m.value("id", std::string{}) == "backstabbed", me["unseen"] = !seen(m);
        }
        std::vector<Here> close;
        if (auto* actor = a_actor ? RE::TESForm::LookupByID<RE::Actor>(a_actor) : nullptr) {
            const auto at = actor->GetPosition();
            std::scoped_lock lock(g_hereMx);
            for (const auto& h : g_here) if (h.fid != a_actor && h.at.GetDistance(at) < 1400.0f) close.push_back(h);   // some twenty metres
            std::sort(close.begin(), close.end(), [&](const Here& a, const Here& b) { return a.at.GetDistance(at) < b.at.GetDistance(at); });
        }
        for (const auto& h : close) {
            const auto m = Curses::Mark(h.name);
            if (!m.is_object() || !seen(m)) continue;
            others.push_back({ { "name", h.name.empty() ? Util::PlayerName() : h.name }, { "what", m.value("what", std::string{}) }, { "god", m.value("god", std::string{}) } });
            if (others.size() == 3) break;
        }
        if (me["what"].get<std::string>().empty() && others.empty()) return nullptr;
        return { { "me", std::move(me) }, { "others", std::move(others) } };
    }

    void Frame()   // every drawn frame
    {
        if (!g_ready.load()) return;
        const auto now = Clock::now();
        auto* ui = RE::UI::GetSingleton();
        static float s_t = 0;
        static Clock::time_point s_last = now;
        const float dt = std::clamp(std::chrono::duration<float>(now - s_last).count(), 0.0f, 0.1f);
        s_last = now;
        if (ui && ui->GameIsPaused()) return;
        s_t = std::fmod(s_t + dt, 7200.0f);
        if (now >= g_nextLook) {   // who is cursed, and who of them is here
            g_nextLook = now + 2s;
            const auto all = Curses::All();
            std::map<std::string, const Curses::State*> has;
            for (const auto& s : all) has[s.you ? std::string{} : Util::Lower(s.name)] = &s;
            for (auto it = g_people.begin(); it != g_people.end();) {
                const auto h = has.find(it->first);
                if (h == has.end() || h->second->id != it->second.s.id || h->second->worse != it->second.s.worse) {
                    TakeOff(it->second);
                    Settle(it->second, ActorOf(it->second));
                    it = g_people.erase(it);
                } else {
                    it->second.s = *h->second;
                    ++it;
                }
            }
            if (std::any_of(all.begin(), all.end(), [](const Curses::State& s) { return !g_people.contains(s.you ? std::string{} : Util::Lower(s.name)); }) || std::any_of(g_people.begin(), g_people.end(), [](const auto& p) { return !p.second.fid; })) {
                const auto walkers = WorldChat::Walkers();
                for (const auto& s : all) {
                    const auto k = s.you ? std::string{} : Util::Lower(s.name);
                    auto& p = g_people[k];
                    p.s = s;
                    if (s.you) p.fid = 0x14;
                    if (p.fid) continue;
                    for (const auto& w : walkers) {
                        if (Util::Lower(w.name) != k) continue;
                        auto* npc = w.base ? RE::TESForm::LookupByID<RE::TESNPC>(w.base) : nullptr;
                        auto* actor = w.ref ? RE::TESForm::LookupByID<RE::Actor>(w.ref) : npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
                        if (actor) p.fid = actor->GetFormID();
                        break;
                    }
                }
            }
        }
        std::erase_if(g_stops, [&](const auto& s) {
            if (now < s.second) return false;
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(s.first); a && a->Is3DLoaded()) Poses::Stop(a);
            return true;
        });
        static Clock::time_point s_slow{};
        const bool slow = now >= s_slow;
        if (slow) s_slow = now + 250ms;
        for (auto& [k, p] : g_people) {
            auto* actor = ActorOf(p);
            auto* root = actor && actor->Is3DLoaded() && !actor->IsDisabled() ? actor->Get3D(false) : nullptr;
            if (p.root && p.root.get() != root) TakeOff(p);   // the 3D it hung on is gone
            if (!root) continue;
            if (const auto* prop = PropOf(p.s.id)) {
                if (!p.root) Dress(p, actor, root, *prop);
                if (p.model) Move(p, actor, *prop, s_t);
            }
            if (slow) Live(p, actor);
        }
        if (!slow) return;
        {
            std::vector<Here> here;
            for (const auto& [k, p] : g_people) {
                auto* actor = ActorOf(p);
                if (actor && actor->Is3DLoaded() && !actor->IsDisabled() && !actor->IsDead()) here.push_back({ p.fid, k.empty() ? std::string{} : p.s.name, actor->GetPosition() });
            }
            std::scoped_lock lock(g_hereMx);
            g_here.swap(here);
        }
        std::vector<std::string> posted;
        {
            std::scoped_lock lock(g_postMx);
            posted.swap(g_posted);
        }
        for (const auto& k : posted) {
            const auto it = g_people.find(k);
            auto* actor = it == g_people.end() ? nullptr : ActorOf(it->second);
            if (!actor || !actor->Is3DLoaded()) continue;
            const auto& s = it->second.s;
            if (s.id == "it-tolls") Sound(actor, "bell", 0.8f);
            else if (s.id == "achoo" && s.worse && Calm(actor)) Sound(actor, "sneeze", 0.8f), Stagger(actor, 0.35f);
            else if ((s.id == "achoo" || s.id == "catching")) Sound(actor, "sneeze", 0.6f);
            else if (s.id == "big-voice" && Calm(actor)) {
                Sound(actor, "rumble", 0.8f);
                if (s.worse) {
                    if (auto* lists = RE::ProcessLists::GetSingleton()) {
                        for (auto& handle : lists->highActorHandles) {
                            auto o = handle.get();
                            if (o && o.get() != actor && o->HasKeywordString("ActorTypeNPC") && o->GetPosition().GetDistance(actor->GetPosition()) < 400.0f && Calm(o.get())) Stagger(o.get(), 0.4f);
                        }
                    }
                }
                Fall(actor);
            }
        }
        Hens();
    }

    json Save()   // any thread
    {
        json ids = json::array();
        for (const auto& h : g_hens) {
            if (h.id) ids.push_back(h.id);
        }
        for (const auto id : g_old) ids.push_back(id);
        return ids;
    }
    void Load(const json& a_j)
    {
        g_old.clear();
        if (!a_j.is_array()) return;
        for (const auto& i : a_j) {
            if (i.is_number_unsigned()) g_old.push_back(i.get<RE::FormID>());
        }
    }
    void SetWorldReady(bool a_ready)   // off before a load: the 3D and the hens go with the world
    {
        g_ready = a_ready;
        if (a_ready) return;
        for (auto& [k, p] : g_people) TakeOff(p);
        {
            std::scoped_lock lock(g_hereMx);
            g_here.clear();
        }
        g_people.clear(), g_hens.clear(), g_graves.clear(), g_trail.clear(), g_stops.clear(), g_handles.clear();
    }
}
