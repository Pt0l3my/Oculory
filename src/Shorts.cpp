#include "Oculory.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

#include "PublicAPI.h"
#include "Phantasm_API.h"
#include "stb_image.h"   // its implementation is PhotoMode.cpp's

// SNC:PHANTASM-VIEWS SNC:SN-WORLD-CUE SNC:SN-WORLD-API SkyTube shorts (2.1.0): an NPC near the player films a short on their resonator, selfie style, says something into
// it out loud, and posts it to SkyTube (Oculory's browser), with a word about it in World chat.
//  - The plan: the model plans it from who they are and where (oculory_short.prompt): a title, what they say, words on
//    screen, a filter, effects, the face they pull, hashtags.
//  - Filming: the device comes up by the arm alone, toward a lens before their face. The background is one frame from
//    that lens with them hidden (Eyes::Plate), softened a little (wcShortsSoft). They are filmed moving with a
//    Phantasm live view of them (their live bones, the place's own light, aimed at the face): its pictures, about 15 a
//    second, come with their own outline (Phantasm 1.4.0; before it, cut out of the plain backdrop by its colour) and
//    are laid over the background. A frame that came wrong is left out, and the light on them is kept from flickering.
//  - The sound: they say their piece out loud, in ordinary SkyrimNet speech (an event of type oculory_short_cue, which
//    makes them speak at once; 0171_oculory_short_cue.prompt), which you hear in the world. Meanwhile Skyrim's own sound
//    is recorded (Media.cpp: Windows 11's per-process capture), so the voice, the place's sound and the timing are
//    those of the moment, as on a real phone. On Windows 10 the capture is refused and the short has captions only.
//  - The short: frames at 15 a second (the filter and the effects drawn into them), cut to the line they said and a
//    moment either side, 5 to 30 seconds; the words on screen and word-by-word captions drawn by the page over them.
//    Each short has a folder beside the page's pictures (shorts/<id>/: short.mp4, H.264 and AAC with the words drawn in,
//    for watching outside the game, and in frames/ the page's pictures, thumb.jpg and short.json) and its sound for the game to
//    play while SkyTube shows it (Data/Sound/FX/Oculory/shorts/<id>.wav).
//  - Walking (wcShortsWalking): the plan may have them film it walking (a walk-and-talk), when they are near the player
//    (wcShortsWalkRange): they walk 10 to 14 m on (Actor.PathToReference to a marker, as selfie sessions walk), the
//    device held up by the arm alone, the lens kept before their face. The background is then a new frame from the lens
//    every wcShortsBgEvery seconds (each a camera hop, the view held still for three frames), crossfaded, each drifting
//    back as they walk away from it. Standing, one frame that drifts a little.
//  - Who: the people of World chat in the groups and factions ticked in the menu (wcShortsGroups, wcShortsFactions);
//    guards never unless ticked. When: the Oculory Sandbox's "film a short" step (Sandbox.cpp), and the menu's button.
//    Needs Phantasm and SkyrimNet. One at a time.
//  - Kept: at most wcShortsPerNpc (5) a person and wcShortsKept (60) on SkyTube; a new one at a limit takes the place of
//    the lowest rated (its World post's likes, dislikes and boosts, and your own vote on SkyTube), else the oldest.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    constexpr int kW = 720, kH = 1280;      // the short (9:16, both sides multiples of 16 for the encoder); 2.2.0: 576 x 1024 before
    constexpr int kPW = 360, kPH = 640;     // its still (2.2.0: the page's frames are the short's own size; they were this)
    constexpr int Px(int a_at576) { return a_at576 * kW / 576; }   // places and sizes laid out at 576 wide
    constexpr int kFps = 15;
    constexpr auto kCueEvent = "oculory_short_cue";

    // ---- What a short can look like ---------------------------------------------------------------------------------
    struct Filter
    {
        const char* id;
        const char* look;
        float sat, contrast, bright;
        float r, g, b;          // gains
        float lr, lg, lb;       // lift (added to the shadows)
        float vignette, grain;
        bool mono;
        float hue;              // degrees
    };
    constexpr Filter kFilters[] = {
        { "plain", "as it is", 1.0f, 1.0f, 1.0f, 1, 1, 1, 0, 0, 0, 0.12f, 0.0f, false, 0 },
        { "oldscroll", "warm, faded sepia with grain, like an old scroll", 0.35f, 0.92f, 1.03f, 1.08f, 0.98f, 0.80f, 0.06f, 0.04f, 0.0f, 0.45f, 0.07f, false, 0 },
        { "frostfall", "cold and bright, icy blue", 0.80f, 1.05f, 1.06f, 0.90f, 1.0f, 1.15f, 0.0f, 0.01f, 0.04f, 0.25f, 0.0f, false, 0 },
        { "dwemer", "brass and teal, punchy contrast", 1.15f, 1.18f, 1.0f, 1.10f, 0.98f, 0.85f, 0.0f, 0.02f, 0.04f, 0.35f, 0.02f, false, 0 },
        { "moonlit", "dark, desaturated night blue", 0.55f, 1.08f, 0.85f, 0.85f, 0.95f, 1.18f, 0.0f, 0.01f, 0.05f, 0.45f, 0.03f, false, 0 },
        { "sanguine", "deep reds, wine and candlelight", 1.10f, 1.12f, 0.95f, 1.18f, 0.88f, 0.90f, 0.04f, 0.0f, 0.01f, 0.40f, 0.02f, false, 0 },
        { "skooma", "oversaturated, the colours shifted, a skooma haze", 1.60f, 1.10f, 1.05f, 1, 1, 1, 0.03f, 0.0f, 0.05f, 0.30f, 0.03f, false, 40 },
        { "ethereal", "soft, bright and dreamy", 0.75f, 0.88f, 1.12f, 1.02f, 1.02f, 1.08f, 0.06f, 0.06f, 0.08f, 0.20f, 0.0f, false, 0 },
        { "noir", "black and white, hard contrast", 0.0f, 1.35f, 1.0f, 1, 1, 1, 0, 0, 0, 0.50f, 0.05f, true, 0 },
        { "sovngarde", "golden and glorious", 1.15f, 1.08f, 1.08f, 1.12f, 1.04f, 0.82f, 0.04f, 0.03f, 0.0f, 0.30f, 0.0f, false, 0 },
        { "daedric", "crushed blacks, a red-black menace", 0.90f, 1.30f, 0.90f, 1.15f, 0.85f, 0.85f, 0, 0, 0, 0.55f, 0.03f, false, 0 },
        { "apocrypha", "sickly green and black ink", 0.80f, 1.20f, 0.92f, 0.85f, 1.12f, 0.90f, 0.0f, 0.03f, 0.01f, 0.50f, 0.03f, false, 0 },
    };
    struct Named
    {
        const char* id;
        const char* look;
    };
    constexpr Named kEffects[] = {
        { "handheld", "a shaky handheld feel" },
        { "pushin", "a slow zoom in on them" },
        { "punch", "a sudden zoom in on the punchline" },
        { "flash", "one soft flash of light as the line begins" },
        { "letterbox", "black bars top and bottom, cinematic" },
        { "glitch", "resonance static, a glitch at the start" },
        { "sparkles", "sparkles drifting over the picture" },
        { "snow", "snow falling over the picture" },
        { "embers", "embers rising over the picture" },
    };
    constexpr Named kStyles[] = {
        { "pov", "a line across the top, as in \"POV: you ...\"" },
        { "bold", "big words in the middle" },
        { "caption", "a dark box low on the screen" },
        { "neon", "glowing coloured words" },
        { "subtle", "small words near the bottom" },
    };
    const Filter& FilterOf(const std::string& a_id)
    {
        for (const auto& f : kFilters) {
            if (a_id == f.id) return f;
        }
        return kFilters[0];
    }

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
    std::string NameOf(RE::Actor* a_actor)
    {
        const char* n = a_actor ? a_actor->GetDisplayFullName() : nullptr;
        return n && *n ? Util::GameText(n) : std::string{};
    }
    std::string Slug(const std::string& a_text)
    {
        std::string out;
        for (const char c : Util::Lower(a_text)) {
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
            else if (!out.empty() && out.back() != '_') out += '_';
        }
        while (!out.empty() && out.back() == '_') out.pop_back();
        return out.empty() ? std::string("npc") : out.substr(0, 40);
    }
    RE::NiPoint3 Unit(const RE::NiPoint3& a)
    {
        const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
        return l > 1e-5f ? a / l : RE::NiPoint3{ 0, 0, 1 };
    }
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    std::filesystem::path Data()
    {
        wchar_t buf[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path() / L"Data";
    }
    std::filesystem::path ShortsRoot() { return Hosts::Root() / L"shorts"; }
    std::filesystem::path FolderOf(const std::string& a_id) { return ShortsRoot() / std::filesystem::path(a_id); }
    std::filesystem::path FramesOf(const std::string& a_id) { return FolderOf(a_id) / L"frames"; }   // 2.6.0: beside the film, not around it
    std::filesystem::path SoundOf(const std::string& a_id) { return Data() / L"Sound" / L"FX" / L"Oculory" / L"shorts" / std::filesystem::path(a_id + ".wav"); }
    std::string SoundGamePath(const std::string& a_id) { return "Sound\\FX\\Oculory\\shorts\\" + a_id + ".wav"; }

    // ---- The shorts kept (index.json beside them) ------------------------------------------------------------------
    struct CommentRec
    {
        std::string who, text;
        std::int64_t at = 0;
    };
    struct ShortRec
    {
        std::string id, who, title, say, place, when, filter, line;
        json text = json::array(), caps = json::array();
        std::vector<std::string> tags, effects;
        int frames = 0, fps = kFps;
        float secs = 0.0f;
        bool audio = false, mp4 = false;
        std::int64_t made = 0;   // unix seconds
        int baseViews = 0, views = 0;
        bool walk = false;
        int vote = 0;                            // your own on SkyTube: 1, -1 or 0
        int likes = 0, dislikes = 0, boosts = 0; // its World post's, as last seen
        std::string post;                        // 2.6.3: yours: the picture it was posted with ("" short_<id>.jpg)
        bool loose = false;                      // 2.6.0: made before its pictures had a folder of their own, and not moved yet
        std::vector<CommentRec> comments;        // 2.8.2: comments/posts directly on the SkyTube short
        std::map<std::string, int> reacts;       // 2.8.2: emoji -> count
        std::set<std::string> myReacts;          // 2.8.2: emojis toggled by the player
        std::map<std::string, float> starRatings; // 2.10.0: 1.0-5.0 partial-decimal star ratings (player + NPCs)
    };
    std::pair<float, int> ShortStars(const ShortRec& r)
    {
        if (r.starRatings.empty()) {
            const int tot = r.likes + r.dislikes + (r.vote != 0 ? 1 : 0);
            if (tot <= 0) return { 0.0f, 0 };
            const float ratio = static_cast<float>(r.likes + (r.vote > 0 ? 1 : 0)) / static_cast<float>(tot);
            const float est = std::clamp(1.6f + ratio * 3.2f, 1.0f, 5.0f);
            return { static_cast<float>(std::round(est * 10.0f) / 10.0f), tot };
        }
        double sum = 0.0;
        for (const auto& [k, v] : r.starRatings) sum += v;
        return { static_cast<float>(std::round((sum / static_cast<double>(r.starRatings.size())) * 10.0) / 10.0), static_cast<int>(r.starRatings.size()) };
    }
    int ViewsOf(const ShortRec& r, double a_minutes) { return r.baseViews + r.views + static_cast<int>(std::sqrt(a_minutes) * (2.0 + r.baseViews * 0.15)); }
    int Rating(const ShortRec& r) { return r.likes - r.dislikes + 2 * r.boosts + 3 * r.vote; }
    std::mutex g_idxMx;
    std::vector<ShortRec> g_shorts;   // newest last
    bool g_idxLoaded = false;

    json ToJson(const ShortRec& r)
    {
        json cmts = json::array();
        for (const auto& c : r.comments) cmts.push_back({ { "who", c.who }, { "text", c.text }, { "at", c.at } });
        json rx = json::object();
        for (const auto& [k, v] : r.reacts) if (v > 0) rx[k] = v;
        json myRx = json::array();
        for (const auto& k : r.myReacts) myRx.push_back(k);
        json sr = json::object();
        for (const auto& [k, v] : r.starRatings) sr[k] = v;
        return { { "id", r.id }, { "who", r.who }, { "title", r.title }, { "say", r.say }, { "place", r.place }, { "when", r.when }, { "filter", r.filter },
            { "line", r.line }, { "text", r.text }, { "caps", r.caps }, { "tags", r.tags }, { "effects", r.effects }, { "frames", r.frames }, { "fps", r.fps },
            { "secs", r.secs }, { "audio", r.audio }, { "mp4", r.mp4 }, { "made", r.made }, { "baseViews", r.baseViews }, { "views", r.views },
            { "walk", r.walk }, { "vote", r.vote }, { "likes", r.likes }, { "dislikes", r.dislikes }, { "boosts", r.boosts }, { "post", r.post },
            { "comments", cmts }, { "reacts", rx }, { "myReacts", myRx }, { "starRatings", sr } };
    }
    ShortRec FromJson(const json& j)
    {
        ShortRec r;
        const auto s = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string{}; };
        r.id = s("id"), r.who = s("who"), r.title = s("title"), r.say = s("say"), r.place = s("place"), r.when = s("when"), r.filter = s("filter"), r.line = s("line"), r.post = s("post");
        if (j.contains("text") && j["text"].is_array()) r.text = j["text"];
        if (j.contains("caps") && j["caps"].is_array()) r.caps = j["caps"];
        for (const char* k : { "tags", "effects" }) {
            if (!j.contains(k) || !j[k].is_array()) continue;
            for (const auto& t : j[k]) {
                if (t.is_string()) (std::string(k) == "tags" ? r.tags : r.effects).push_back(t.get<std::string>());
            }
        }
        r.frames = j.value("frames", 0), r.fps = j.value("fps", kFps), r.secs = j.value("secs", 0.0f);
        r.audio = j.value("audio", false), r.mp4 = j.value("mp4", false), r.made = j.value("made", std::int64_t{ 0 });
        r.baseViews = j.value("baseViews", 0), r.views = j.value("views", 0);
        r.walk = j.value("walk", false), r.vote = std::clamp(j.value("vote", 0), -1, 1);
        r.likes = j.value("likes", 0), r.dislikes = j.value("dislikes", 0), r.boosts = j.value("boosts", 0);
        if (j.contains("comments") && j["comments"].is_array()) {
            for (const auto& c : j["comments"]) {
                if (!c.is_object()) continue;
                CommentRec cr{ Util::JStr(c, "who"), Util::JStr(c, "text"), c.value("at", std::int64_t{ 0 }) };
                if (!cr.text.empty()) r.comments.push_back(std::move(cr));
            }
        }
        if (j.contains("reacts") && j["reacts"].is_object()) {
            for (auto it = j["reacts"].begin(); it != j["reacts"].end(); ++it) {
                if (it.value().is_number_integer() && it.value().get<int>() > 0) r.reacts[it.key()] = it.value().get<int>();
            }
        }
        if (j.contains("myReacts") && j["myReacts"].is_array()) {
            for (const auto& e : j["myReacts"]) if (e.is_string() && !e.get<std::string>().empty()) r.myReacts.insert(e.get<std::string>());
        }
        if (j.contains("starRatings") && j["starRatings"].is_object()) {
            for (const auto& [k, v] : j["starRatings"].items()) {
                if (v.is_number()) r.starRatings[k] = std::clamp(static_cast<float>(std::round(v.get<double>() * 10.0) / 10.0), 1.0f, 5.0f);
            }
        }
        return r;
    }
    void LoadIndex()   // g_idxMx held
    {
        if (g_idxLoaded) return;
        g_idxLoaded = true;
        try {
            std::ifstream in(ShortsRoot() / L"index.json", std::ios::binary);
            if (!in) return;
            const auto j = json::parse(in, nullptr, false);
            if (!j.is_array()) return;
            for (const auto& e : j) {
                auto r = FromJson(e);
                if (r.id.empty() || !Util::IsLeafName(r.id) || r.frames <= 0) continue;
                std::error_code ec;
                r.loose = std::filesystem::exists(FolderOf(r.id) / L"f0000.jpg", ec);
                g_shorts.push_back(std::move(r));
            }
        } catch (...) {}
    }
    void SaveIndex()   // g_idxMx held
    {
        json j = json::array();
        for (const auto& r : g_shorts) j.push_back(ToJson(r));
        std::error_code ec;
        std::filesystem::create_directories(ShortsRoot(), ec);
        const auto path = ShortsRoot() / L"index.json", tmp = ShortsRoot() / L"index.json.tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return;
            out << Util::Dump(j);
        }
        std::filesystem::rename(tmp, path, ec);
    }
    // Each short's World post, as it stands now (kept with the short: the post leaves the log in time). g_idxMx held.
    void Rescore()
    {
        for (auto& r : g_shorts) {
            if (const auto sc = WorldChat::PictureScore(r.post.empty() ? "short_" + r.id + ".jpg" : r.post)) r.likes = sc->likes, r.dislikes = sc->dislikes, r.boosts = sc->boosts;
        }
    }
    // 2.6.0: the pictures of the shorts made before go in frames/ too. All of one short's or none, so the page finds them
    // in one place; what could not be moved (a file open elsewhere) is tried again the next time. On a worker, once.
    void Tidy()
    {
        std::vector<std::string> ids;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            for (const auto& r : g_shorts) {
                if (r.loose) ids.push_back(r.id);
            }
        }
        int done = 0;
        for (const auto& id : ids) {
            const auto from = FolderOf(id), to = FramesOf(id);
            std::error_code ec;
            std::filesystem::create_directories(to, ec);
            std::vector<std::filesystem::path> names;
            for (const auto& e : std::filesystem::directory_iterator(from, ec)) {
                const auto name = e.path().filename();
                if (name.extension() == L".jpg" || name == L"short.json") names.push_back(name);
            }
            // the first frame last: as long as it is there, the short counts as not moved
            std::sort(names.begin(), names.end(), std::greater<>());
            std::stable_partition(names.begin(), names.end(), [](const auto& n) { return n != L"f0000.jpg"; });
            std::vector<std::filesystem::path> moved;
            bool ok = !names.empty();
            for (const auto& n : names) {
                std::filesystem::rename(from / n, to / n, ec);
                if (ec) {
                    logger::warn("Shorts: {} of {} could not be moved into its frames folder: {}", n.string(), id, ec.message());
                    ok = false;
                    break;
                }
                moved.push_back(n);
            }
            if (!ok) {
                for (const auto& n : moved) std::filesystem::rename(to / n, from / n, ec);
                continue;
            }
            ++done;
            std::scoped_lock lock(g_idxMx);
            for (auto& r : g_shorts) {
                if (r.id == id) r.loose = false;
            }
        }
        if (!ids.empty()) logger::info("Shorts: the pictures of {} of {} short(s) are in a frames folder of their own now", done, ids.size());
    }
    void RemoveFiles(const std::string& a_id)
    {
        if (!Util::IsLeafName(a_id)) return;
        std::error_code ec;
        std::filesystem::remove_all(FolderOf(a_id), ec);
        std::filesystem::remove(SoundOf(a_id), ec);
        std::filesystem::remove(Pictures::FolderFs() / std::filesystem::path("short_" + a_id + ".jpg"), ec);
    }

    // ---- Phantasm ---------------------------------------------------------------------------------------------------
    const PHANTASM_API::Interface1* g_api = nullptr;
    PHANTASM_API::ClientId g_client = 0;

    // ---- The one being filmed (game thread, unless noted) ----------------------------------------------------------
    enum class Step { Idle, Planning, Raising, Plate, Opening, Recording, Posting };
    struct Captured
    {
        float t = 0.0f;   // seconds from the recording's start
        std::vector<std::uint8_t> jpg;   // kept as a JPEG (a raw frame is 3.7 MB; thirty seconds of them, over a gigabyte)
        std::vector<std::uint8_t> cut;   // 2.2.0: its alpha, as runs (value, length): the figure's own outline; empty: none came
        float cover = 0.0f, light = 0.0f;   // how much of the frame the figure fills, how bright it is (0 to 1)
    };
    // The frames as they come, made JPEGs on a worker (Phantasm hands them on the game thread).
    std::mutex g_framesMx;
    std::condition_variable g_framesCv;
    struct RawFrame
    {
        std::uint32_t serial = 0;
        float t = 0.0f;
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba;
        std::function<std::vector<std::uint8_t>()> make;   // 2.6.3: yours: made RGBA on the worker
    };
    std::vector<std::uint8_t> Smaller(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h);   // to the short's size, filled
    std::deque<RawFrame> g_raw;               // waiting to be made JPEGs
    std::map<std::uint32_t, std::vector<Captured>> g_kept;   // made, by the short's serial (2.5.0: several at once)
    int g_encoders = 0, g_making = 0;         // g_framesMx: 2.6.3: up to three workers (yours come larger, and all fifteen a second)
    std::atomic<bool> g_cutOut{ false };      // 2.2.0: Phantasm draws them on a transparent ground (1.4.0 and later)
    void EncoderLoop()
    {
        for (;;) {
            RawFrame f;
            {
                std::unique_lock lock(g_framesMx);
                g_framesCv.wait_for(lock, std::chrono::seconds(30), [] { return !g_raw.empty(); });
                if (g_raw.empty()) {
                    --g_encoders;
                    return;
                }
                f = std::move(g_raw.front());
                g_raw.pop_front();
                ++g_making;
            }
            struct Made
            {
                ~Made()
                {
                    std::scoped_lock lock(g_framesMx);
                    --g_making;
                }
            } made;
            std::vector<std::uint8_t> rgba = std::move(f.rgba);
            if (f.make) {
                rgba = f.make();
                f.make = nullptr;
                if (rgba.size() < static_cast<std::size_t>(f.w) * f.h * 4 || f.w < 16 || f.h < 16) continue;
                rgba = Smaller(rgba, f.w, f.h);
                f.w = kW, f.h = kH;
            }
            if (f.w != kW || f.h != kH) {   // fitted to the short's size first
                std::vector<std::uint8_t> fit(static_cast<std::size_t>(kW) * kH * 4);
                const float s = std::min(static_cast<float>(kW) / f.w, static_cast<float>(kH) / f.h);
                for (int y = 0; y < kH; ++y) {
                    for (int x = 0; x < kW; ++x) {
                        const int sx = std::clamp(static_cast<int>((x - kW * 0.5f) / s + f.w * 0.5f), 0, f.w - 1), sy = std::clamp(static_cast<int>((y - kH * 0.5f) / s + f.h * 0.5f), 0, f.h - 1);
                        std::memcpy(&fit[(static_cast<std::size_t>(y) * kW + x) * 4], &rgba[(static_cast<std::size_t>(sy) * f.w + sx) * 4], 4);
                    }
                }
                rgba = std::move(fit);
            }
            Captured c;
            c.t = f.t;
            {   // the outline, and what tells a frame that came wrong from its neighbours
                std::size_t clear = 0, on = 0;
                double light = 0.0;
                std::vector<std::uint8_t> runs;
                std::uint8_t last = 0, n = 0;
                for (std::size_t i = 0; i < rgba.size(); i += 4) {
                    const auto a = rgba[i + 3];
                    if (n == 255 || (n && a != last)) runs.push_back(last), runs.push_back(n), n = 0;
                    last = a, ++n;
                    if (a < 128) ++clear;
                    else light += rgba[i] * 0.299 + rgba[i + 1] * 0.587 + rgba[i + 2] * 0.114, ++on;
                }
                if (n) runs.push_back(last), runs.push_back(n);
                const auto all = static_cast<double>(rgba.size() / 4);
                if (g_cutOut.load()) c.cut = std::move(runs), c.cover = static_cast<float>(on / all);
                c.light = on ? static_cast<float>(light / on / 255.0) : 0.0f;
            }
            c.jpg = Pictures::Jpeg(rgba.data(), kW, kH, 94);
            if (c.jpg.empty()) continue;
            std::unique_lock lock(g_framesMx);
            if (const auto it = g_kept.find(f.serial); it != g_kept.end() && it->second.size() < 600) it->second.push_back(std::move(c));
        }
    }
    void PushFrame(RawFrame a_f)
    {
        bool more = false;
        {
            std::scoped_lock lock(g_framesMx);
            if (std::count_if(g_raw.begin(), g_raw.end(), [&](const RawFrame& f) { return f.serial == a_f.serial; }) > (a_f.make ? 12 : 24)) return;   // the worker is behind: this one is dropped (the short repeats the one before)
            g_raw.push_back(std::move(a_f));
            if (g_encoders == 0 || (g_encoders < 3 && g_raw.size() > 2)) more = true, ++g_encoders;
        }
        if (more) Util::Spawn("Shorts: frames", [] { EncoderLoop(); });
        g_framesCv.notify_one();
    }
    // The frames made for a_serial, once every one handed in is made (a moment after the recording).
    std::vector<Captured> TakeFrames(std::uint32_t a_serial)
    {
        for (int i = 0; i < 100; ++i) {
            {
                std::scoped_lock lock(g_framesMx);
                const bool waiting = std::any_of(g_raw.begin(), g_raw.end(), [&](const RawFrame& f) { return f.serial == a_serial; });
                if (!waiting && g_making == 0) break;
            }
            std::this_thread::sleep_for(50ms);
        }
        std::this_thread::sleep_for(60ms);   // the last one being made
        std::scoped_lock lock(g_framesMx);
        std::vector<Captured> out;
        if (const auto it = g_kept.find(a_serial); it != g_kept.end()) out = std::move(it->second), g_kept.erase(it);
        std::sort(out.begin(), out.end(), [](const Captured& a, const Captured& b) { return a.t < b.t; });
        return out;
    }
    struct Plan
    {
        std::string title, say, filter = "plain", mood = "happy";
        json text = json::array();
        std::vector<std::string> effects, tags;
        bool walk = false;   // filmed walking (a walk-and-talk)
        bool ok = false;
        std::string skip;
    };
    // The background: frames from the lens, when each was taken (seconds of the recording; -1 before it)
    struct PlateShot
    {
        float t = -1.0f;
        std::vector<std::uint8_t> rgba;
        int w = 0, h = 0;
    };
    struct Session
    {
        Step step = Step::Idle;
        std::uint32_t serial = 0;
        RE::FormID fid = 0;
        std::string name, place, when;
        char hand = 'r';
        Clock::time_point stepAt{}, recStart{};
        std::int64_t recQpc = 0;
        Plan plan;
        PHANTASM_API::ViewId view = 0;
        bool shown = false;
        int captured = 0;
        int outstanding = 0;
        Clock::time_point nextStill{};
        bool cued = false;
        RE::NiPoint3 lens, fwd;
        Clock::time_point postUntil{};
        bool platePending = false;
        bool held = false;               // held where they stand (Slate::Still)
        bool walking = false;            // filming on the move
        bool walked = false;             // they did, for some of it (the background moves)
        RE::ObjectRefHandle marker;      // where they walk to
        Clock::time_point nextPlate{};   // the next background frame while walking
        bool platesBusy = false;         // one being taken
    };
    // 2.5.0: with the hidden camera several can be filmed at once (hcShorts): each has a Reel, and whatever runs works on
    // the one it was turned to (On). What other threads touch is under g_mx; they go by the pointer they were given.
    struct Reel
    {
        Session s;
        bool filming = false;                   // recording
        // under g_mx
        std::optional<Plan> planAnswer;
        std::uint32_t planSerial = 0;
        std::vector<PlateShot> plates;          // the background frames
        std::uint32_t plateSerial = 0;
        bool plateIn = false;                   // the first one came (or failed)
        bool plateBusy = false;                 // one picture on its way
        RE::FormID listen = 0;                  // whose words are the short's (Heard)
        std::string heard;
        float heardAt = -1.0f;                  // seconds from the recording's start
        Clock::time_point recStart{};           // the recording's start, for Heard
        int audioState = 0;                     // 0 starting, 1 recording, -1 refused
    };
    std::array<Reel, 5> g_films;
    Reel* g_f = &g_films[0];
    struct Turn
    {
        Reel* was = g_f;
        explicit Turn(Reel& a_f) { g_f = &a_f; }
        ~Turn() { g_f = was; }
        Turn(const Turn&) = delete;
        Turn& operator=(const Turn&) = delete;
    };
#define g_s (g_f->s)
    std::uint32_t g_serial = 0;
    std::atomic<bool> g_cueType{ false };
    std::atomic<bool> g_worldReady{ false };
    std::atomic<int> g_processing{ 0 };
    Clock::time_point g_nextShort{};            // the next one may start (wcShortsMinutes)

    std::mutex g_mx;
    std::string g_audioWhy;
    std::string g_lastStatus = "No short filmed this session.";

    RE::BSSoundHandle g_play;                   // SkyTube playing a short's sound (game thread)

    void Note(const std::string& a_who, const std::string& a_what) { Activity::Note(a_who, a_what + " (SkyTube short)"); }

    // The sound stopped and thrown away, once its start has been answered (it may still be starting).
    void DropSound(Reel* a_f)
    {
        Util::Spawn("Shorts: the sound stops", [a_f, serial = a_f->s.serial]() {
            for (int i = 0; i < 60; ++i) {
                {
                    std::scoped_lock lock(g_mx);
                    if (a_f->audioState != 0) break;
                }
                std::this_thread::sleep_for(100ms);
            }
            {
                std::scoped_lock lock(g_mx);
                if (a_f->audioState != 1) return;   // it never began
                a_f->audioState = -1;
            }
            std::int64_t q = 0;
            if (Media::Recording()) Media::RecordStop(q);
        });
    }
    int Filmed() { return static_cast<int>(std::count_if(g_films.begin(), g_films.end(), [](const Reel& a_f) { return a_f.s.step != Step::Idle; })); }
    int AtOnce() { return Eyes::Hidden() ? Num("hcShorts", 1, 1, 5) : 1; }
    Reel* FreeFilm()   // one more may be filmed now (those being made count)
    {
        if (Filmed() + g_processing.load() >= AtOnce()) return nullptr;
        for (auto& f : g_films) {
            std::scoped_lock lock(g_mx);
            if (f.s.step == Step::Idle && !f.plateBusy) return &f;
        }
        return nullptr;
    }

    void SetStatus(std::string a_s)
    {
        std::scoped_lock lock(g_mx);
        g_lastStatus = std::move(a_s);
    }

    // Who of World chat may film shorts: their group ticked (wcShortsGroups), their faction badge not unticked
    // (wcShortsFactions), and no guard unless guards are ticked.
    bool Ticked(const char* a_obj, const std::string& a_key, bool a_default)
    {
        const auto v = Config::Get(a_obj);
        return v.is_object() && v.contains(a_key) && v[a_key].is_boolean() ? v[a_key].get<bool>() : a_default;
    }
    bool GroupDefault(const std::string& a_group)
    {
        return a_group == "court" || a_group == "faction" || a_group == "legend" || a_group == "notable" || a_group == "follower" ||
               a_group == "added" || a_group == "questgiver" || a_group == "trader";
    }
    bool MayFilmIn(RE::Actor* a_actor)
    {
        const auto name = Util::Lower(a_actor ? std::string(a_actor->GetDisplayFullName() ? Util::GameText(a_actor->GetDisplayFullName()) : "") : "");
        if (name.empty()) return false;
        if ((a_actor->IsGuard() || name.find("guard") != std::string::npos) && !Ticked("wcShortsGroups", "guards", false)) return false;
        for (const auto& r : WorldChat::Roster()) {
            if (Util::Lower(r.name) != name) continue;
            if (r.group == "divine" || !Ticked("wcShortsGroups", r.group, GroupDefault(r.group))) return false;
            return r.badgeId.empty() || Ticked("wcShortsFactions", r.badgeId, true);
        }
        return false;
    }

    // The words people around would hear (who is near, for the plan).
    std::vector<std::string> PeopleNear(RE::Actor* a_actor)
    {
        std::vector<std::string> out;
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists || !a_actor) return out;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || a.get() == a_actor || !a->Is3DLoaded() || a->IsDead()) continue;
            if (a->GetPosition().GetDistance(a_actor->GetPosition()) > 1500.0f) continue;
            const auto n = NameOf(a.get());
            if (!n.empty() && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
            if (out.size() >= 6) break;
        }
        if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->GetPosition().GetDistance(a_actor->GetPosition()) < 1500.0f) out.insert(out.begin(), Util::PlayerName());
        return out;
    }

    // ---- Ending -----------------------------------------------------------------------------------------------------
    void CloseView()
    {
        if (g_s.view && g_api) g_api->CloseView(g_s.view);
        g_s.view = 0;
        g_s.shown = false;
    }
    void DropMarker()
    {
        if (auto m = g_s.marker.get()) {
            m->Disable();
            m->SetDelete(true);
        }
        g_s.marker.reset();
    }
    void LetGo(RE::Actor* a_actor)
    {
        if (g_s.walking && a_actor) a_actor->StopMoving(0.0f);
        g_s.walking = false;
        DropMarker();
        if (!a_actor) return;
        Poses::SetMood(a_actor, {});
        Slate::Release(a_actor);   // the arm eases out
        if (g_s.held) Slate::Still(a_actor, false);
        g_s.held = false;
    }
    void Abort(const char* a_why)
    {
        if (g_s.step == Step::Idle) return;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
        logger::info("Shorts: {}'s short is given up ({})", g_s.name, a_why);
        Note(g_s.name, std::string("gave up filming a short: ") + a_why);
        SetStatus(std::format("{}'s short was given up: {}.", g_s.name, a_why));
        CloseView();
        if (std::exchange(g_f->filming, false)) DropSound(g_f);
        {
            std::scoped_lock lock(g_mx);
            g_f->listen = 0;
        }
        {
            std::scoped_lock lock(g_framesMx);
            g_kept.erase(g_s.serial);
            std::erase_if(g_raw, [](const RawFrame& f) { return f.serial == g_s.serial; });
        }
        LetGo(actor);
        g_s = Session{};
        g_nextShort = Clock::now() + 2min;
    }

    // ---- Picture work (a worker) ------------------------------------------------------------------------------------
    using Image = std::vector<std::uint8_t>;   // RGBA8

    // Rows of a picture on a few cores (never more than a quarter of them: the game goes on meanwhile).
    template <class F>
    void Rows(int a_h, F&& a_fn)
    {
        const int n = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 4, 1, 4);
        std::vector<std::thread> on;
        for (int i = 1; i < n; ++i) on.emplace_back([&, i] { a_fn(a_h * i / n, a_h * (i + 1) / n); });
        a_fn(0, a_h / n);
        for (auto& t : on) t.join();
    }

    Image Resize(const std::uint8_t* a_src, int a_sw, int a_sh, int a_x, int a_y, int a_cw, int a_ch, int a_dw, int a_dh)
    {   // the crop (a_x, a_y, a_cw, a_ch) of a_src scaled to a_dw x a_dh, bilinear (box-averaged when shrinking a lot)
        Image out(static_cast<std::size_t>(a_dw) * a_dh * 4);
        const float sx = static_cast<float>(a_cw) / a_dw, sy = static_cast<float>(a_ch) / a_dh;
        const int taps = std::clamp(static_cast<int>(std::max(sx, sy) / 1.5f), 1, 4);
        for (int y = 0; y < a_dh; ++y) {
            for (int x = 0; x < a_dw; ++x) {
                float acc[4]{};
                for (int ty = 0; ty < taps; ++ty) {
                    for (int tx = 0; tx < taps; ++tx) {
                        const float fx = std::clamp(a_x + (x + (tx + 0.5f) / taps) * sx - 0.5f, 0.0f, static_cast<float>(a_sw - 1));
                        const float fy = std::clamp(a_y + (y + (ty + 0.5f) / taps) * sy - 0.5f, 0.0f, static_cast<float>(a_sh - 1));
                        const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
                        const int x1 = std::min(x0 + 1, a_sw - 1), y1 = std::min(y0 + 1, a_sh - 1);
                        const float ax = fx - x0, ay = fy - y0;
                        for (int c = 0; c < 4; ++c) {
                            const float p00 = a_src[(static_cast<std::size_t>(y0) * a_sw + x0) * 4 + c], p10 = a_src[(static_cast<std::size_t>(y0) * a_sw + x1) * 4 + c];
                            const float p01 = a_src[(static_cast<std::size_t>(y1) * a_sw + x0) * 4 + c], p11 = a_src[(static_cast<std::size_t>(y1) * a_sw + x1) * 4 + c];
                            acc[c] += (p00 * (1 - ax) + p10 * ax) * (1 - ay) + (p01 * (1 - ax) + p11 * ax) * ay;
                        }
                    }
                }
                for (int c = 0; c < 4; ++c) out[(static_cast<std::size_t>(y) * a_dw + x) * 4 + c] = static_cast<std::uint8_t>(std::clamp(acc[c] / (taps * taps) + 0.5f, 0.0f, 255.0f));
            }
        }
        return out;
    }
    // a_src (any size) to fill w x h, centred and cropped
    Image Cover(const std::uint8_t* a_src, int a_sw, int a_sh, int a_w, int a_h)
    {
        const float want = static_cast<float>(a_w) / a_h, have = static_cast<float>(a_sw) / a_sh;
        int cw = a_sw, ch = a_sh, cx = 0, cy = 0;
        if (have > want) {
            cw = std::max(1, static_cast<int>(a_sh * want));
            cx = (a_sw - cw) / 2;
        } else {
            ch = std::max(1, static_cast<int>(a_sw / want));
            cy = (a_sh - ch) / 2;
        }
        return Resize(a_src, a_sw, a_sh, cx, cy, cw, ch, a_w, a_h);
    }
    std::vector<std::uint8_t> Smaller(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h) { return Cover(a_rgba.data(), a_w, a_h, kW, kH); }
    void BoxBlur(Image& a_img, int a_w, int a_h, int a_r)
    {
        Image tmp(a_img.size());
        for (int pass = 0; pass < 2; ++pass) {
            const bool horiz = pass == 0;
            const int n = horiz ? a_w : a_h, lines = horiz ? a_h : a_w;
            for (int l = 0; l < lines; ++l) {
                for (int c = 0; c < 3; ++c) {
                    int sum = 0;
                    const auto at = [&](int i) -> std::size_t {
                        i = std::clamp(i, 0, n - 1);
                        return (horiz ? (static_cast<std::size_t>(l) * a_w + i) : (static_cast<std::size_t>(i) * a_w + l)) * 4 + c;
                    };
                    for (int i = -a_r; i <= a_r; ++i) sum += a_img[at(i)];
                    for (int i = 0; i < n; ++i) {
                        tmp[at(i)] = static_cast<std::uint8_t>(sum / (2 * a_r + 1));
                        sum += a_img[at(i + a_r + 1)] - a_img[at(i - a_r)];
                    }
                }
            }
            for (std::size_t i = 0; i < a_img.size(); i += 4) {
                a_img[i] = tmp[i], a_img[i + 1] = tmp[i + 1], a_img[i + 2] = tmp[i + 2];
            }
        }
    }
    // The background: the frame from their lens, cropped to 9:16 and softened (a phone's portrait mode); none: a dusk
    // gradient.
    Image PrepareBackground(const Image& a_plate, int a_w, int a_h)
    {
        if (a_plate.empty() || a_w <= 0 || a_h <= 0) {
            Image g(static_cast<std::size_t>(kW) * kH * 4);
            for (int y = 0; y < kH; ++y) {
                const float t = static_cast<float>(y) / kH;
                for (int x = 0; x < kW; ++x) {
                    auto* p = &g[(static_cast<std::size_t>(y) * kW + x) * 4];
                    p[0] = static_cast<std::uint8_t>(40 + 30 * t), p[1] = static_cast<std::uint8_t>(44 + 20 * t), p[2] = static_cast<std::uint8_t>(58 - 10 * t), p[3] = 255;
                }
            }
            return g;
        }
        // 2.2.0: at its full size, softened by wcShortsSoft (it was a quarter of the size, blurred twice: all of the
        // picture but the figure was a smear)
        auto whole = Cover(a_plate.data(), a_w, a_h, kW, kH);
        if (const int soft = Num("wcShortsSoft", 2, 0, 12); soft > 0) {
            BoxBlur(whole, kW, kH, soft);
            BoxBlur(whole, kW, kH, soft);
        }
        return whole;
    }

    // The background at a_t (seconds of the short's own recording): the lens frame taken last, drifting back (a_walk: as
    // they walk away from it; standing, a little), the next one crossfading in over half a second before its time.
    struct Backdrop
    {
        float t = -1.0f;   // when it was taken
        Image img;         // kW x kH, softened
    };
    void Scaled(const Image& a_src, float a_zoom, float a_dx, Image& a_out)
    {
        a_out.resize(a_src.size());
        const float cx = kW * 0.5f, cy = kH * 0.5f;
        Rows(kH, [&](int a_from, int a_to) { for (int y = a_from; y < a_to; ++y) {
            const float sy = std::clamp((y - cy) / a_zoom + cy, 0.0f, kH - 1.0f);
            const int y0 = static_cast<int>(sy), y1 = std::min(y0 + 1, kH - 1);
            const float ay = sy - y0;
            for (int x = 0; x < kW; ++x) {
                const float sx = std::clamp((x - cx) / a_zoom + cx + a_dx, 0.0f, kW - 1.0f);
                const int x0 = static_cast<int>(sx), x1 = std::min(x0 + 1, kW - 1);
                const float ax = sx - x0;
                auto* d = &a_out[(static_cast<std::size_t>(y) * kW + x) * 4];
                for (int c = 0; c < 4; ++c) {
                    const float p00 = a_src[(static_cast<std::size_t>(y0) * kW + x0) * 4 + c], p10 = a_src[(static_cast<std::size_t>(y0) * kW + x1) * 4 + c];
                    const float p01 = a_src[(static_cast<std::size_t>(y1) * kW + x0) * 4 + c], p11 = a_src[(static_cast<std::size_t>(y1) * kW + x1) * 4 + c];
                    d[c] = static_cast<std::uint8_t>((p00 * (1 - ax) + p10 * ax) * (1 - ay) + (p01 * (1 - ax) + p11 * ax) * ay);
                }
            }
        } });
    }
    void BackdropAt(const std::vector<Backdrop>& a_bds, float a_t, bool a_walk, Image& a_out, Image& a_tmp)
    {
        if (a_bds.empty()) return;
        std::size_t i = 0;
        for (std::size_t k = 0; k < a_bds.size(); ++k) {
            if (a_bds[k].t <= a_t) i = k;
        }
        const float start = std::max(0.0f, a_bds[i].t);
        const float age = std::max(0.0f, a_t - start);
        // walking away from where it was taken, the place behind them falls back (a zoom out); standing, a slow drift
        const float zoomOf = a_walk ? 1.12f : 1.04f, rate = a_walk ? 0.045f : 0.004f;
        const auto zoom = [&](float a) { return std::max(1.0f, zoomOf - rate * a); };
        Scaled(a_bds[i].img, zoom(age), a_walk ? std::sin(a_t * 1.9f) * 2.5f : 0.0f, a_out);
        if (i + 1 < a_bds.size()) {
            const float until = a_bds[i + 1].t - a_t;
            if (until < 0.5f) {   // the next comes in
                Scaled(a_bds[i + 1].img, zoomOf, a_walk ? std::sin(a_t * 1.9f) * 2.5f : 0.0f, a_tmp);
                const float k = std::clamp(1.0f - until / 0.5f, 0.0f, 1.0f);
                for (std::size_t p = 0; p < a_out.size(); ++p) a_out[p] = static_cast<std::uint8_t>(a_out[p] * (1.0f - k) + a_tmp[p] * k);
            }
        }
    }

    // Cuts the figure out of the view's plain backdrop (its colour, reached from the edges only, so dark
    // parts inside the figure stay) and lays it over the background. a_fg is kW x kH.
    // 2.2.0: the figure with its own outline (premultiplied in linear light, as Phantasm hands it) over the background.
    void Lay(const Image& a_fg, const Image& a_alpha, float a_gain, const Image& a_bg, Image& a_out)
    {
        static const auto toLight = [] {
            std::array<float, 256> t{};
            for (int i = 0; i < 256; ++i) t[i] = i <= 10 ? i / 255.0f / 12.92f : std::pow((i / 255.0f + 0.055f) / 1.055f, 2.4f);
            return t;
        }();
        static const auto toByte = [] {
            std::array<std::uint8_t, 4097> t{};
            for (int i = 0; i <= 4096; ++i) {
                const float l = i / 4096.0f;
                t[i] = static_cast<std::uint8_t>(std::clamp((l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f, 0.0f, 255.0f));
            }
            return t;
        }();
        a_out.resize(a_bg.size());
        const float gain = std::pow(a_gain, 2.2f);
        Rows(kH, [&](int a_from, int a_to) {
            for (std::size_t p = static_cast<std::size_t>(a_from) * kW; p < static_cast<std::size_t>(a_to) * kW; ++p) {
                const auto i = p * 4;
                const int a = a_alpha[p];
                if (a == 0) {
                    a_out[i] = a_bg[i], a_out[i + 1] = a_bg[i + 1], a_out[i + 2] = a_bg[i + 2];
                } else {
                    const float rest = 1.0f - a / 255.0f;
                    for (int c = 0; c < 3; ++c) {
                        const float l = std::min(toLight[a_fg[i + c]] * gain, a / 255.0f) + (rest > 0.0f ? toLight[a_bg[i + c]] * rest : 0.0f);
                        a_out[i + c] = toByte[static_cast<std::size_t>(std::clamp(l, 0.0f, 1.0f) * 4096.0f + 0.5f)];
                    }
                }
                a_out[i + 3] = 255;
            }
        });
    }
    // The backdrop's colour in a frame: the median of its top edge (the lower corners are often the figure's).
    std::array<int, 3> KeyOf(const Image& a_fg)
    {
        std::array<int, 3> key{};
        for (int c = 0; c < 3; ++c) {
            std::array<int, kW> v{};
            for (int x = 0; x < kW; ++x) v[x] = a_fg[static_cast<std::size_t>(x) * 4 + c];
            std::nth_element(v.begin(), v.begin() + kW / 2, v.end());
            key[c] = v[kW / 2];
        }
        return key;
    }
    // Before Phantasm 1.4.0: the backdrop taken out by its colour.
    void Composite(const Image& a_fg, const std::array<int, 3>& key, const Image& a_bg, Image& a_out)
    {
        a_out.resize(a_bg.size());
        const int w = kW, h = kH;
        const auto dist = [&](std::size_t i) {
            const int dr = a_fg[i * 4] - key[0], dg = a_fg[i * 4 + 1] - key[1], db = a_fg[i * 4 + 2] - key[2];
            return std::max({ std::abs(dr), std::abs(dg), std::abs(db) });
        };
        constexpr int kNear = 7, kFar = 34;
        std::vector<std::uint8_t> bg(static_cast<std::size_t>(w) * h, 0);   // 1: backdrop reached from an edge
        std::vector<int> queue;
        queue.reserve(static_cast<std::size_t>(w) * h / 3);
        const auto seed = [&](int x, int y) {
            const auto i = static_cast<std::size_t>(y) * w + x;
            if (!bg[i] && dist(i) <= kNear) {
                bg[i] = 1;
                queue.push_back(static_cast<int>(i));
            }
        };
        for (int x = 0; x < w; ++x) seed(x, 0), seed(x, h - 1);
        for (int y = 0; y < h; ++y) seed(0, y), seed(w - 1, y);
        for (std::size_t q = 0; q < queue.size(); ++q) {
            const int i = queue[q], x = i % w, y = i / w;
            if (x > 0) seed(x - 1, y);
            if (x + 1 < w) seed(x + 1, y);
            if (y > 0) seed(x, y - 1);
            if (y + 1 < h) seed(x, y + 1);
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const auto i = static_cast<std::size_t>(y) * w + x;
                float a = 1.0f;
                if (bg[i]) {
                    a = 0.0f;
                } else {   // the edge: soft where it borders the backdrop and is near its colour
                    const bool edge = (x > 0 && bg[i - 1]) || (x + 1 < w && bg[i + 1]) || (y > 0 && bg[i - w]) || (y + 1 < h && bg[i + w]);
                    if (edge) a = std::clamp(static_cast<float>(dist(i) - kNear) / (kFar - kNear), 0.25f, 1.0f);
                }
                for (int c = 0; c < 3; ++c) {
                    float f = a_fg[i * 4 + c];
                    if (a > 0.0f && a < 1.0f) f = std::clamp((f - key[c] * (1.0f - a)) / a, 0.0f, 255.0f);   // the backdrop taken out of the edge
                    a_out[i * 4 + c] = static_cast<std::uint8_t>(f * a + a_bg[i * 4 + c] * (1.0f - a) + 0.5f);
                }
                a_out[i * 4 + 3] = 255;
            }
        }
    }

    struct Fx
    {
        std::vector<std::string> effects;
        const Filter* filter = &kFilters[0];
        float beat = 0.0f;    // the line's start in the short (the punch, the flashes)
        float length = 10.0f;
    };
    bool Has(const Fx& a_fx, const char* a_id) { return std::find(a_fx.effects.begin(), a_fx.effects.end(), a_id) != a_fx.effects.end(); }
    float Hash(float a) { const float s = std::sin(a * 12.9898f) * 43758.5453f; return s - std::floor(s); }

    // One frame of the short at time a_t: the composite moved (handheld, zooms), the effects and the filter.
    void Finish(const Image& a_comp, float a_t, const Fx& a_fx, Image& a_out)
    {
        const int w = kW, h = kH;
        float zoom = 1.0f, ox = 0.0f, oy = 0.0f;
        if (Has(a_fx, "pushin")) zoom *= 1.0f + 0.12f * std::clamp(a_t / std::max(1.0f, a_fx.length), 0.0f, 1.0f);
        if (Has(a_fx, "punch") && a_t >= a_fx.beat) zoom *= 1.0f + 0.22f * std::clamp((a_t - a_fx.beat) / 0.15f, 0.0f, 1.0f);
        if (Has(a_fx, "handheld")) {
            zoom *= 1.05f;
            ox = (std::sin(a_t * 1.7f) * 0.6f + std::sin(a_t * 4.3f) * 0.25f) * Px(9);
            oy = (std::sin(a_t * 1.3f + 1.0f) * 0.6f + std::sin(a_t * 3.7f) * 0.25f) * Px(9);
        }
        const bool glitch = Has(a_fx, "glitch") && a_t < 0.7f;
        const int shift = glitch ? static_cast<int>(4 + 8 * Hash(std::floor(a_t * 20.0f))) : 0;
        a_out.resize(a_comp.size());
        const float cx = w * 0.5f, cy = h * 0.42f;   // zoom toward the face
        Rows(h, [&](int a_from, int a_to) { for (int y = a_from; y < a_to; ++y) {
            const int jitter = glitch && Hash(y * 0.37f + std::floor(a_t * 20.0f)) > 0.93f ? static_cast<int>((Hash(y * 1.7f) - 0.5f) * 40) : 0;
            for (int x = 0; x < w; ++x) {
                const float sx = std::clamp((x - cx) / zoom + cx + ox + jitter, 0.0f, w - 1.0f), sy = std::clamp((y - cy) / zoom + cy + oy, 0.0f, h - 1.0f);
                const int x0 = static_cast<int>(sx), y0 = static_cast<int>(sy), x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
                const float ax = sx - x0, ay = sy - y0;
                auto* d = &a_out[(static_cast<std::size_t>(y) * w + x) * 4];
                for (int c = 0; c < 3; ++c) {
                    const int xs = std::clamp(x0 + (c == 0 ? shift : c == 2 ? -shift : 0), 0, w - 1), xs1 = std::min(xs + 1, w - 1);
                    const float p00 = a_comp[(static_cast<std::size_t>(y0) * w + xs) * 4 + c], p10 = a_comp[(static_cast<std::size_t>(y0) * w + xs1) * 4 + c];
                    const float p01 = a_comp[(static_cast<std::size_t>(y1) * w + xs) * 4 + c], p11 = a_comp[(static_cast<std::size_t>(y1) * w + xs1) * 4 + c];
                    d[c] = static_cast<std::uint8_t>((p00 * (1 - ax) + p10 * ax) * (1 - ay) + (p01 * (1 - ax) + p11 * ax) * ay);
                }
                (void)x1;
                d[3] = 255;
            }
        } });
        // particles
        const auto particles = [&](int n, int kind) {
            for (int i = 0; i < n; ++i) {
                const float sx = Hash(i * 3.1f + kind), sy = Hash(i * 7.3f + kind), sp = 0.4f + Hash(i * 1.9f + kind);
                float px, py;
                int r;
                std::uint8_t col[3];
                if (kind == 1) {   // snow
                    px = std::fmod(sx * w + std::sin(a_t + i) * 12.0f + a_t * 8.0f * sp, static_cast<float>(w));
                    py = std::fmod(sy * h + a_t * 70.0f * sp, static_cast<float>(h));
                    r = Px(2 + static_cast<int>(Hash(i * 5.0f) * 2));
                    col[0] = col[1] = col[2] = 245;
                } else if (kind == 2) {   // embers
                    px = std::fmod(sx * w + std::sin(a_t * 2 + i) * 20.0f, static_cast<float>(w));
                    py = h - std::fmod(sy * h + a_t * 90.0f * sp, static_cast<float>(h));
                    r = Px(2);
                    col[0] = 255, col[1] = static_cast<std::uint8_t>(140 + Hash(i * 2.0f) * 80), col[2] = 40;
                } else {   // sparkles
                    px = sx * w;
                    py = std::fmod(sy * h - a_t * 25.0f * sp + h, static_cast<float>(h));
                    if (std::sin(a_t * 3.0f + i * 1.7f) < 0.3f) continue;
                    r = Px(2);
                    col[0] = 255, col[1] = 240, col[2] = 190;
                }
                for (int dy = -r; dy <= r; ++dy) {
                    for (int dx = -r; dx <= r; ++dx) {
                        if (dx * dx + dy * dy > r * r) continue;
                        const int X = static_cast<int>(px) + dx, Y = static_cast<int>(py) + dy;
                        if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
                        auto* d = &a_out[(static_cast<std::size_t>(Y) * w + X) * 4];
                        for (int c = 0; c < 3; ++c) d[c] = static_cast<std::uint8_t>((d[c] + col[c] * 2) / 3);
                    }
                }
            }
        };
        if (Has(a_fx, "snow")) particles(90, 1);
        if (Has(a_fx, "embers")) particles(60, 2);
        if (Has(a_fx, "sparkles")) particles(50, 3);
        // the filter, the flash, the vignette, the grain, the bars
        const auto& f = *a_fx.filter;
        float flash = 0.0f;
        if (Has(a_fx, "flash")) {
            // 2.2.0: once, softly. Until 2.1.9 a white flash came twice a second to the end: a stroboscope
            const float p = a_t - a_fx.beat;
            if (p >= 0.0f) flash = p < 0.3f ? 0.22f * p / 0.3f : std::max(0.0f, 0.22f - (p - 0.3f) * 0.35f);
        }
        const float hc = std::cos(f.hue * 0.0174533f), hs = std::sin(f.hue * 0.0174533f);
        const int bar = Has(a_fx, "letterbox") ? h * 9 / 100 : 0;
        const float grainSeed = std::floor(a_t * kFps);
        Rows(h, [&](int a_from, int a_to) { for (int y = a_from; y < a_to; ++y) {
            const float vy = (y - h * 0.5f) / (h * 0.5f);
            for (int x = 0; x < w; ++x) {
                auto* d = &a_out[(static_cast<std::size_t>(y) * w + x) * 4];
                if (y < bar || y >= h - bar) {
                    d[0] = d[1] = d[2] = 0;
                    continue;
                }
                float r = d[0] / 255.0f, g = d[1] / 255.0f, b = d[2] / 255.0f;
                if (f.hue != 0.0f) {   // a hue turn about the grey axis
                    const float k = (1.0f - hc) / 3.0f, s3 = hs * 0.57735f;
                    const float nr = r * (hc + k) + g * (k - s3) + b * (k + s3);
                    const float ng = r * (k + s3) + g * (hc + k) + b * (k - s3);
                    const float nb = r * (k - s3) + g * (k + s3) + b * (hc + k);
                    r = nr, g = ng, b = nb;
                }
                const float l = r * 0.299f + g * 0.587f + b * 0.114f;
                if (f.mono) r = g = b = l;
                else r = l + (r - l) * f.sat, g = l + (g - l) * f.sat, b = l + (b - l) * f.sat;
                r = (r - 0.5f) * f.contrast + 0.5f, g = (g - 0.5f) * f.contrast + 0.5f, b = (b - 0.5f) * f.contrast + 0.5f;
                r = r * f.bright * f.r + f.lr * (1.0f - r), g = g * f.bright * f.g + f.lg * (1.0f - g), b = b * f.bright * f.b + f.lb * (1.0f - b);
                const float vx = (x - w * 0.5f) / (w * 0.5f);
                const float v = 1.0f - f.vignette * std::clamp((vx * vx + vy * vy - 0.35f) * 0.8f, 0.0f, 1.0f);
                r *= v, g *= v, b *= v;
                if (f.grain > 0.0f) {
                    const float n = (Hash(x * 0.131f + y * 0.977f + grainSeed * 1.37f) - 0.5f) * f.grain * 2.0f;
                    r += n, g += n, b += n;
                }
                r += flash, g += flash, b += flash;
                d[0] = static_cast<std::uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255.0f + 0.5f);
                d[1] = static_cast<std::uint8_t>(std::clamp(g, 0.0f, 1.0f) * 255.0f + 0.5f);
                d[2] = static_cast<std::uint8_t>(std::clamp(b, 0.0f, 1.0f) * 255.0f + 0.5f);
            }
        } });
    }

    // ---- The words on screen, drawn into the MP4's frames (GDI) ----------------------------------------------------
    std::wstring Wide(const std::string& a_s)
    {
        if (a_s.empty()) return {};
        const int n = ::MultiByteToWideChar(CP_UTF8, 0, a_s.data(), static_cast<int>(a_s.size()), nullptr, 0);
        std::wstring w(static_cast<std::size_t>(std::max(0, n)), L'\0');
        if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, a_s.data(), static_cast<int>(a_s.size()), w.data(), n);
        return w;
    }
    class Words
    {
    public:
        Words()
        {
            _dc = ::CreateCompatibleDC(nullptr);
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = kW;
            bi.bmiHeader.biHeight = -kH;   // top-down
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            _bmp = _dc ? ::CreateDIBSection(_dc, &bi, DIB_RGB_COLORS, &_bits, nullptr, 0) : nullptr;
            if (_bmp) _old = ::SelectObject(_dc, _bmp);
            const auto font = [](int a_size, int a_weight) {
                return ::CreateFontW(-a_size, 0, 0, 0, a_weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                    DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            };
            _big = font(Px(52), FW_HEAVY), _mid = font(Px(36), FW_BOLD), _little = font(Px(26), FW_SEMIBOLD), _cap = font(Px(40), FW_HEAVY);
            if (_dc) ::SetBkMode(_dc, TRANSPARENT);
        }
        ~Words()
        {
            for (HFONT f : { _big, _mid, _little, _cap }) {
                if (f) ::DeleteObject(f);
            }
            if (_dc && _old) ::SelectObject(_dc, _old);
            if (_bmp) ::DeleteObject(_bmp);
            if (_dc) ::DeleteDC(_dc);
        }
        bool Ok() const { return _dc && _bmp && _bits; }
        // a_bgra in and out; a_items: [{text, style}] showing now; a_caption: the spoken words now ("" none)
        void Draw(std::vector<std::uint8_t>& a_bgra, const std::vector<std::pair<std::string, std::string>>& a_items, const std::string& a_caption)
        {
            if (!Ok() || (a_items.empty() && a_caption.empty())) return;
            std::memcpy(_bits, a_bgra.data(), a_bgra.size());
            for (const auto& [text, style] : a_items) {
                const auto w = Wide(text);
                if (style == "pov") Text(w, _mid, { Px(28), Px(70), kW - Px(28), Px(230) }, DT_LEFT, RGB(255, 255, 255), false);
                else if (style == "caption") Text(w, _mid, { Px(36), Px(680), kW - Px(36), Px(820) }, DT_CENTER, RGB(255, 255, 255), true);
                else if (style == "neon") Text(w, _big, { Px(30), Px(230), kW - Px(30), Px(450) }, DT_CENTER, RGB(90, 255, 235), false);
                else if (style == "subtle") Text(w, _little, { Px(40), Px(900), kW - Px(40), Px(990) }, DT_CENTER, RGB(235, 235, 235), false);
                else Text(w, _big, { Px(30), Px(330), kW - Px(30), Px(600) }, DT_CENTER, RGB(255, 255, 255), false);
            }
            if (!a_caption.empty()) Text(Wide(a_caption), _cap, { Px(30), Px(760), kW - Px(30), Px(900) }, DT_CENTER, RGB(255, 236, 120), false);
            ::GdiFlush();
            std::memcpy(a_bgra.data(), _bits, a_bgra.size());
            for (std::size_t i = 3; i < a_bgra.size(); i += 4) a_bgra[i] = 255;
        }

    private:
        void Text(const std::wstring& a_text, HFONT a_font, RECT a_r, UINT a_align, COLORREF a_color, bool a_box)
        {
            if (a_text.empty()) return;
            ::SelectObject(_dc, a_font);
            const UINT flags = a_align | DT_WORDBREAK | DT_NOPREFIX;
            RECT measure = a_r;
            ::DrawTextW(_dc, a_text.c_str(), -1, &measure, flags | DT_CALCRECT);
            const int hgt = measure.bottom - measure.top;
            RECT r = a_r;
            r.top = a_r.top + std::max<LONG>(0, ((a_r.bottom - a_r.top) - hgt) / 2);
            r.bottom = r.top + hgt;
            if (a_box) {
                RECT box{ a_r.left - 12, r.top - 10, a_r.right + 12, r.bottom + 10 };
                HBRUSH brush = ::CreateSolidBrush(RGB(18, 18, 22));
                ::FillRect(_dc, &box, brush);
                ::DeleteObject(brush);
            } else {   // the outline: black at eight offsets
                ::SetTextColor(_dc, RGB(0, 0, 0));
                for (int dy = -3; dy <= 3; dy += 3) {
                    for (int dx = -3; dx <= 3; dx += 3) {
                        if (!dx && !dy) continue;
                        RECT o{ r.left + dx, r.top + dy, r.right + dx, r.bottom + dy };
                        ::DrawTextW(_dc, a_text.c_str(), -1, &o, flags);
                    }
                }
            }
            ::SetTextColor(_dc, a_color);
            ::DrawTextW(_dc, a_text.c_str(), -1, &r, flags);
        }
        HDC _dc = nullptr;
        HBITMAP _bmp = nullptr;
        HGDIOBJ _old = nullptr;
        void* _bits = nullptr;
        HFONT _big = nullptr, _mid = nullptr, _little = nullptr, _cap = nullptr;
    };

    // The spoken line in chunks of a few words over its time (the captions), as [{w, from, to}] in the short's seconds.
    json Captions(const std::string& a_line, float a_start, float a_secs)
    {
        json out = json::array();
        std::vector<std::string> words;
        std::string cur;
        for (const char c : a_line) {
            if (c == ' ' || c == '\n' || c == '\t') {
                if (!cur.empty()) words.push_back(std::move(cur)), cur.clear();
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) words.push_back(std::move(cur));
        if (words.empty() || a_secs <= 0.2f) return out;
        const float per = a_secs / static_cast<float>(words.size());
        for (std::size_t i = 0; i < words.size();) {
            std::string chunk;
            std::size_t n = 0;
            while (i < words.size() && n < 4) {
                chunk += (chunk.empty() ? "" : " ") + words[i];
                ++i, ++n;
                if (chunk.back() == '.' || chunk.back() == '!' || chunk.back() == '?' || chunk.back() == ',') break;
            }
            const float from = a_start + per * static_cast<float>(i - n), to = a_start + per * static_cast<float>(i);
            out.push_back({ { "w", chunk }, { "from", std::round(from * 100.0f) / 100.0f }, { "to", std::round(to * 100.0f) / 100.0f } });
        }
        return out;
    }

    // Where the voice starts after a_after (seconds), from the sound's loudness: the first 20 ms window well above what
    // came just before. -1: not found.
    float VoiceStart(const Media::Pcm& a_pcm, float a_offset, float a_after)
    {
        if (a_pcm.samples.empty()) return -1.0f;
        const int win = a_pcm.rate / 50;
        const auto frames = a_pcm.samples.size() / static_cast<std::size_t>(a_pcm.channels);
        const auto rms = [&](std::size_t f0) {
            double s = 0;
            int n = 0;
            for (std::size_t f = f0; f < f0 + static_cast<std::size_t>(win) && f < frames; ++f) {
                for (int c = 0; c < a_pcm.channels; ++c) {
                    const double v = a_pcm.samples[f * a_pcm.channels + c];
                    s += v * v;
                    ++n;
                }
            }
            return n ? std::sqrt(s / n) : 0.0;
        };
        const auto frameAt = [&](float t) { return static_cast<std::size_t>(std::max(0.0f, (t - a_offset)) * a_pcm.rate); };
        double base = 0;
        int nb = 0;
        for (float t = std::max(0.0f, a_after - 1.0f); t < a_after; t += 0.02f, ++nb) base += rms(frameAt(t));
        base = nb ? base / nb : 0;
        for (float t = a_after; t < a_after + 6.0f; t += 0.02f) {
            const auto f = frameAt(t);
            if (f >= frames) break;
            if (rms(f) > std::max(base * 2.2, 500.0)) return t;
        }
        return -1.0f;
    }

    struct Work
    {
        std::string id, who, place, when;
        Plan plan;
        std::uint32_t serial = 0;
        std::vector<Captured> frames;
        std::vector<PlateShot> plates;
        bool walk = false;
        std::string heard;
        float heardAt = -1.0f;
        std::int64_t recQpc = 0;
        float recLen = 0.0f;
        bool sound = false;
        bool yours = false;   // 2.6.3: the whole of it, as filmed: nobody laid over a background
    };

    void Publish(ShortRec a_rec);
    void YoursDone(const std::string& a_id, Image a_still, int a_frames = 0, float a_secs = 0.0f, const std::string& a_title = {}, bool a_audio = false);   // game thread; "" id: nothing came of it

    void Process(Work a_w)
    {
        ++g_processing;
        struct Done
        {
            ~Done() { --g_processing; }
        } done;
        a_w.frames = TakeFrames(a_w.serial);
        // the sound, its place on the recording's clock
        Media::Pcm pcm;
        float soundOffset = 0.0f;   // seconds of the recording at the sound's first sample
        if (a_w.sound) {
            std::int64_t startQpc = 0;
            pcm = Media::RecordStop(startQpc);
            soundOffset = static_cast<float>(static_cast<double>(startQpc - a_w.recQpc) / 1e7);
        }
        // the part to keep: the line and a moment either side; else the first ten seconds
        const float words = static_cast<float>(std::count(a_w.heard.begin(), a_w.heard.end(), ' ') + (a_w.heard.empty() ? 0 : 1));
        const float spoken = std::clamp(words / 2.6f, 1.5f, 22.0f);
        float voice = -1.0f;
        if (a_w.heardAt >= 0.0f) {
            voice = VoiceStart(pcm, soundOffset, std::max(0.0f, a_w.heardAt - 0.3f));
            if (voice < 0.0f) voice = a_w.heardAt + (pcm.samples.empty() ? 0.0f : 0.6f);
        }
        const float maxLen = a_w.yours ? 60.0f : static_cast<float>(Num("wcShortsMaxSeconds", 25, 5, 30));
        float t0 = 0.5f, t1 = std::min(a_w.recLen, 10.0f);
        if (voice >= 0.0f) {
            t0 = std::max(0.3f, voice - 1.2f);
            t1 = std::min(a_w.recLen, voice + spoken + 1.2f);
        }
        if (a_w.yours) t0 = 0.0f, t1 = a_w.recLen;
        if (t1 - t0 < 5.0f && !a_w.yours) t0 = std::max(0.0f, t1 - 5.0f);
        if (t1 - t0 < 5.0f && !a_w.yours) t1 = std::min(a_w.recLen, t0 + 5.0f);
        if (t1 - t0 > maxLen) t1 = t0 + maxLen;
        const int count = std::max(1, static_cast<int>((t1 - t0) * kFps));
        if (a_w.frames.empty() || t1 <= t0) {
            logger::info("Shorts: {}'s short had no frames to keep", a_w.who);
            SetStatus(a_w.who + "'s short had no frames to keep.");
            if (a_w.yours) Util::RunOnGameThread([] { YoursDone({}, {}); });
            return;
        }
        const auto dir = FolderOf(a_w.id);
        std::error_code ec;
        const auto pictures = FramesOf(a_w.id);   // 2.6.0: the film alone in its folder, everything the page needs in frames/
        std::filesystem::create_directories(pictures, ec);
        // the sound for the game to play, cut to the same span, faded in and out
        bool hasSound = false;
        Media::Pcm cut;
        if (!pcm.samples.empty()) {
            cut.rate = pcm.rate, cut.channels = pcm.channels;
            const auto frames = pcm.samples.size() / static_cast<std::size_t>(pcm.channels);
            const auto at = [&](float t) { return static_cast<std::size_t>(std::clamp((t - soundOffset) * pcm.rate, 0.0f, static_cast<float>(frames))); };
            const std::size_t a = at(t0), b = at(t0 + static_cast<float>(count) / kFps);
            const std::size_t want = static_cast<std::size_t>(static_cast<float>(count) / kFps * pcm.rate);
            cut.samples.assign(want * pcm.channels, 0);
            for (std::size_t f = a; f < b && f - a < want; ++f) {
                for (int c = 0; c < pcm.channels; ++c) cut.samples[(f - a) * pcm.channels + c] = pcm.samples[f * pcm.channels + c];
            }
            const std::size_t fade = static_cast<std::size_t>(pcm.rate * 0.15f);
            for (std::size_t f = 0; f < fade && f < want; ++f) {
                const float k = static_cast<float>(f) / fade;
                for (int c = 0; c < pcm.channels; ++c) {
                    auto& s1 = cut.samples[f * pcm.channels + c];
                    auto& s2 = cut.samples[(want - 1 - f) * pcm.channels + c];
                    s1 = static_cast<std::int16_t>(s1 * k);
                    s2 = static_cast<std::int16_t>(s2 * k);
                }
            }
            hasSound = Media::WriteWav(SoundOf(a_w.id), cut);
        }
        // the background: each lens frame softened once (a gradient when none came)
        std::vector<Backdrop> backdrops;
        for (const auto& p : a_w.plates) {
            if (p.rgba.empty()) continue;
            backdrops.push_back({ p.t, PrepareBackground(p.rgba, p.w, p.h) });
        }
        if (backdrops.empty()) backdrops.push_back({ -1.0f, PrepareBackground({}, 0, 0) });
        std::sort(backdrops.begin(), backdrops.end(), [](const Backdrop& a, const Backdrop& b) { return a.t < b.t; });
        Image bg, bgTmp;
        Fx fx;
        fx.effects = a_w.plan.effects;
        fx.filter = &FilterOf(a_w.plan.filter);
        fx.beat = voice >= 0.0f ? voice - t0 : 1.0f;
        fx.length = static_cast<float>(count) / kFps;
        const float capStart = voice >= 0.0f ? voice - t0 : -1.0f;
        const json caps = Flag("wcShortsCaptions", true) && capStart >= 0.0f ? Captions(a_w.heard, capStart, spoken) : json::array();
        // 2.2.0: which frames to show, and how bright. A frame the figure suddenly fills much less or more of than those
        // round it (half drawn, or drawn while they were hidden for a background) is left out, the one before it stays;
        // and the light on them, which flickers with every torch from frame to frame, follows its own middle.
        std::vector<int> good;
        std::vector<float> gains(a_w.frames.size(), 1.0f);
        {
            const auto middle = [&](std::size_t a_i, float Captured::* a_what) {
                std::vector<float> v;
                for (std::size_t k = a_i > 7 ? a_i - 7 : 0; k <= a_i + 7 && k < a_w.frames.size(); ++k) v.push_back(a_w.frames[k].*a_what);
                std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
                return v[v.size() / 2];
            };
            for (std::size_t i = 0; i < a_w.frames.size(); ++i) {
                const auto& f = a_w.frames[i];
                if (a_w.yours) {   // the game's own picture: all of it is right
                    good.push_back(static_cast<int>(i));
                    continue;
                }
                const float cover = middle(i, &Captured::cover), light = middle(i, &Captured::light);
                if (!f.cut.empty() && (f.cover < cover * 0.75f || f.cover > cover * 1.33f + 0.01f)) continue;
                if (f.light < light * 0.55f || f.light > light * 1.8f + 0.02f) continue;
                gains[i] = f.light > 0.01f ? std::clamp(light / f.light, 0.75f, 1.33f) : 1.0f;
                good.push_back(static_cast<int>(i));
            }
            if (good.empty()) {
                for (std::size_t i = 0; i < a_w.frames.size(); ++i) good.push_back(static_cast<int>(i));
            }
            logger::info("Shorts: {}'s short has {} frame(s) of {} to show ({} came wrong and are left out), {}", a_w.who, good.size(), a_w.frames.size(), a_w.frames.size() - good.size(),
                a_w.frames.front().cut.empty() ? "cut out by the backdrop's colour" : "with their own outline");
        }
        int lastSrc = -1;
        Image src, comp, out, alpha;
        std::array<int, 3> key{};
        bool keyed = false;
        const auto frameAt = [&](int k, Image& a_out) {
            const float t = t0 + static_cast<float>(k) / kFps;
            if (!a_w.yours) BackdropAt(backdrops, t, a_w.walk, bg, bgTmp);
            // the newest frame drawn by then
            int pick = good.front();
            for (const int i : good) {
                if (a_w.frames[static_cast<std::size_t>(i)].t <= t) pick = i;
                else break;
            }
            if (pick != lastSrc) {   // decoded once; laid over this moment's background each frame (it moves)
                const auto& f = a_w.frames[static_cast<std::size_t>(pick)];
                int w = 0, h = 0, n = 0;
                if (auto* px = stbi_load_from_memory(f.jpg.data(), static_cast<int>(f.jpg.size()), &w, &h, &n, 4)) {
                    src.assign(px, px + static_cast<std::size_t>(w) * h * 4);
                    stbi_image_free(px);
                    if (w != kW || h != kH) src = Cover(src.data(), w, h, kW, kH);
                }
                alpha.clear();
                if (!f.cut.empty()) {
                    alpha.reserve(static_cast<std::size_t>(kW) * kH);
                    for (std::size_t i = 0; i + 1 < f.cut.size(); i += 2) alpha.insert(alpha.end(), f.cut[i + 1], f.cut[i]);
                    alpha.resize(static_cast<std::size_t>(kW) * kH, 0);
                } else if (!src.empty() && !keyed) {   // one colour for the whole short: a guess a frame came out different now and then
                    key = KeyOf(src);
                    keyed = true;
                }
                lastSrc = pick;
            }
            if (a_w.yours) comp = src.empty() ? Image(static_cast<std::size_t>(kW) * kH * 4, 0) : src;
            else if (src.empty()) comp = bg;
            else if (!alpha.empty()) Lay(src, alpha, gains[static_cast<std::size_t>(pick)], bg, comp);
            else Composite(src, key, bg, comp);
            Finish(comp, static_cast<float>(k) / kFps, fx, a_out);
        };
        int thumbAt = std::clamp(static_cast<int>(count * 0.4f), 0, count - 1);
        bool thumbDone = false;
        Image still;   // yours: for the box's picture slot
        const auto keepPage = [&](int k, const Image& a_frame) {
            Screen::Write(pictures / std::filesystem::path(std::format("f{:04}.jpg", k)), Pictures::Jpeg(a_frame.data(), kW, kH, 84));
            if (k == thumbAt && !thumbDone) {
                thumbDone = true;
                if (a_w.yours) still = a_frame;
                const auto reduced = Resize(a_frame.data(), kW, kH, 0, 0, kW, kH, kPW, kPH);
                const auto jpg = Pictures::Jpeg(reduced.data(), kPW, kPH, 88);
                Screen::Write(pictures / L"thumb.jpg", jpg);
                Screen::Write(Pictures::FolderFs() / std::filesystem::path("short_" + a_w.id + ".jpg"), jpg);
            }
        };
        // the words on screen now (for the MP4)
        const auto itemsAt = [&](float a_t) {
            std::vector<std::pair<std::string, std::string>> items;
            for (const auto& t : a_w.plan.text) {
                if (!t.is_object()) continue;
                const float from = t.value("from", 0.0f), to = t.value("to", 3.0f);
                if (a_t >= from && a_t < to) items.emplace_back(t.value("text", std::string{}), t.value("style", std::string("bold")));
            }
            return items;
        };
        const auto captionAt = [&](float a_t) {
            for (const auto& c : caps) {
                if (a_t >= c.value("from", 0.0f) && a_t < c.value("to", 0.0f)) return c.value("w", std::string{});
            }
            return std::string{};
        };
        bool mp4 = false;
        std::string why;
        if (Flag("wcShortsMp4", true)) {
            Words words;
            mp4 = Media::WriteMp4(dir / L"short.mp4", kW, kH, kFps, count, [&](int k, std::vector<std::uint8_t>& a_bgra) {
                frameAt(k, out);
                keepPage(k, out);
                a_bgra.resize(out.size());
                for (std::size_t i = 0; i < out.size(); i += 4) {
                    a_bgra[i] = out[i + 2], a_bgra[i + 1] = out[i + 1], a_bgra[i + 2] = out[i], a_bgra[i + 3] = 255;
                }
                const float t = static_cast<float>(k) / kFps;
                words.Draw(a_bgra, itemsAt(t), captionAt(t));
                return true;
            }, hasSound ? &cut : nullptr, why);
            if (!mp4) logger::info("Shorts: no MP4 for {}'s short ({})", a_w.who, why);
        }
        if (!mp4) {   // the page's frames on their own
            for (int k = 0; k < count; ++k) {
                frameAt(k, out);
                keepPage(k, out);
            }
        }
        ShortRec rec;
        rec.id = a_w.id, rec.who = a_w.who, rec.title = a_w.plan.title, rec.say = a_w.plan.say, rec.place = a_w.place, rec.when = a_w.when;
        rec.filter = a_w.plan.filter, rec.line = a_w.heard, rec.text = a_w.plan.text, rec.caps = caps, rec.tags = a_w.plan.tags, rec.effects = a_w.plan.effects;
        rec.frames = count, rec.fps = kFps, rec.secs = static_cast<float>(count) / kFps, rec.audio = hasSound, rec.mp4 = mp4, rec.walk = a_w.walk;
        rec.made = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        {
            static std::mt19937 rng{ std::random_device{}() };
            const int tier = Flare::Renown(a_w.who) > 0 ? Flare::Tier(Flare::Renown(a_w.who)) : 0;
            rec.baseViews = std::uniform_int_distribution<int>(3, 25)(rng) * (1 + tier);
        }
        {
            std::ofstream meta(pictures / L"short.json", std::ios::binary | std::ios::trunc);
            json j = ToJson(rec);
            j["sound"] = hasSound ? SoundGamePath(rec.id) : std::string{};
            if (meta) meta << Util::Dump(j, 1);
        }
        logger::info("Shorts: {}'s short \"{}\" is made: {:.1f} s, {} frames, sound {}, MP4 {}", rec.who, rec.title, rec.secs, rec.frames,
            hasSound ? "yes" : "no", mp4 ? "yes" : "no");
        Util::RunOnGameThread([rec = std::move(rec), yours = a_w.yours, still = std::move(still)]() mutable {
            const auto id = rec.id;
            const int frames = rec.frames;
            const float secs = rec.secs;
            const auto title = rec.title;
            const bool audio = rec.audio;
            Publish(std::move(rec));
            if (yours) YoursDone(id, std::move(still), frames, secs, title, audio);
        });
    }

    // Game thread: kept, shown on SkyTube, told in World chat.
    void Publish(ShortRec a_rec)
    {
        const auto id = a_rec.id, who = a_rec.who, title = a_rec.title, say = a_rec.say;
        const bool yours = Util::Lower(who) == Util::Lower(Util::PlayerName());
        const auto key = yours ? std::string{} : who;   // (in the ledger you are "")
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            Rescore();
            Ledger::Count(key, "shorts");   // 2.3.0
            Ledger::Took(key, 0, 50, "a short on SkyTube");
            g_shorts.push_back(std::move(a_rec));
            // at a limit, the new one takes the place of the lowest rated (the oldest of those): theirs, then SkyTube's
            const auto drop = [&](const std::function<bool(const ShortRec&)>& a_of, std::size_t a_most, const char* a_where) {
                for (;;) {
                    std::size_t n = 0;
                    for (const auto& r : g_shorts) n += a_of(r) ? 1 : 0;
                    if (n <= a_most) return;
                    auto worst = g_shorts.end();
                    for (auto it = g_shorts.begin(); it != g_shorts.end(); ++it) {
                        if (!a_of(*it) || it->id == id) continue;
                        if (worst == g_shorts.end() || Rating(*it) < Rating(*worst) || (Rating(*it) == Rating(*worst) && it->made < worst->made)) worst = it;
                    }
                    if (worst == g_shorts.end()) return;
                    logger::info("Shorts: \"{}\" by {} makes room ({} at most {}; rated {})", worst->title, worst->who, a_most, a_where, Rating(*worst));
                    RemoveFiles(worst->id);
                    g_shorts.erase(worst);
                }
            };
            const auto whoKey = Util::Lower(who);
            drop([&](const ShortRec& r) { return Util::Lower(r.who) == whoKey; }, static_cast<std::size_t>(yours ? 40 : Num("wcShortsPerNpc", 5, 1, 20)), "a person");
            drop([](const ShortRec&) { return true; }, static_cast<std::size_t>(Num("wcShortsKept", 60, 10, 1000)), "on SkyTube");
            SaveIndex();
        }
        SetStatus(std::format("{} posted \"{}\" on SkyTube.", who, title));
        Note(who, "posted the short \"" + title + "\" on SkyTube");
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
        if (!yours && Flag("wcShortsPost", true) && WorldChat::Enabled()) {
            WorldChat::SelfiePost(who, { { "short_" + id + ".jpg", "a still from " + who + "'s new SkyTube short, titled \"" + title + "\"" +
                                                                    (say.empty() ? std::string{} : " (in it: " + say + ")") +
                                                                    "; they post it to the world chat to get people watching" } },
                "");
        }
    }

    // ---- Your own (2.6.3) --------------------------------------------------------------------------------------------
    // The button under your avatar: what you see is filmed (Screen::Film: the game's picture without the HUD, the middle of
    // it at 9:16) with Skyrim's sound, until the open key is pressed or the time is up. Made as the others are, it goes on
    // SkyTube, and its still into the box's picture slot, for your words: the post's words are its title.
    struct Mine
    {
        int step = 0;                    // 0 no, 1 the box closes, 2 filming, 3 being made
        std::uint32_t serial = 0;
        Clock::time_point at{}, start{};
        std::int64_t qpc = 0;
        int told = -1;                   // the seconds last shown
        std::string place, when;
    } g_mine;                            // game thread
    std::atomic<bool> g_mineOn{ false };
    std::atomic<int> g_mineSound{ -1 };  // 0 starting, 1 recording, -1 not
    std::atomic<int> g_mineFrames{ 0 };
    std::string g_mineId;                // g_idxMx: the one whose still is in the slot
    int MineMost() { return Num("wcShortsYours", 30, 5, 40); }
    void MineHint(int a_left)
    {
        auto* host = Hosts::Get();
        if (host && a_left != g_mine.told) host->Call("cbSnap", Util::Dump(json{ { "state", a_left < 0 ? "filmed" : "film" }, { "left", a_left }, { "key", Menu::KeyName(static_cast<std::uint32_t>(Config::OpenKey())) } }));
        g_mine.told = a_left;
    }
    void MineEnd(bool a_keep, const char* a_why)
    {
        if (g_mine.step != 1 && g_mine.step != 2) return;
        const bool filmed = g_mine.step == 2;
        Screen::Film(nullptr);
        g_mineOn = false;
        MineHint(-1);
        Pictures::Hold(Pictures::kHoldSnap, false);
        const int sound = g_mineSound.exchange(-1);
        const float len = filmed ? std::chrono::duration<float>(Clock::now() - g_mine.start).count() : 0.0f;
        logger::info("Shorts: your own stops ({}): {:.1f} s, {} frame(s)", a_why, len, g_mineFrames.load());
        if (!a_keep || !filmed || len < 1.0f) {
            if (sound == 1) Util::Spawn("Shorts: your sound dropped", [] { std::int64_t q = 0; Media::RecordStop(q); });
            Util::Spawn("Shorts: your frames dropped", [serial = g_mine.serial] { TakeFrames(serial); });
            g_mine.step = 0;
            return;
        }
        Work w;
        w.yours = true;
        w.sound = sound == 1;
        w.who = Util::PlayerName();
        w.id = std::format("{}_{}", Slug(w.who), std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        w.place = g_mine.place, w.when = g_mine.when;
        w.plan.title = g_mine.place.empty() ? std::string("Somewhere in Skyrim") : "At " + g_mine.place;
        w.serial = g_mine.serial, w.recQpc = g_mine.qpc, w.recLen = len;
        g_mine.step = 3;
        Chat::System("Your short is being made...");
        Util::Spawn("Shorts: making your short", [w = std::move(w)]() mutable { Process(std::move(w)); });
    }
    void MineFrame()   // each frame
    {
        if (g_mine.step != 1 && g_mine.step != 2) return;
        const auto now = Clock::now();
        if (g_mine.step == 1) {
            if (now < g_mine.at) return;
            {
                std::scoped_lock lock(g_framesMx);
                g_kept[g_mine.serial].clear();
            }
            g_mineFrames = 0;
            g_mine.start = now;
            g_mine.qpc = Media::Now100ns();
            const auto from = now.time_since_epoch().count();
            if (!Screen::Film([serial = g_mine.serial, from](std::int64_t a_at, int a_w, int a_h, std::function<std::vector<std::uint8_t>()> a_make) {
                    RawFrame f;
                    f.serial = serial, f.t = std::chrono::duration<float>(Clock::duration(a_at - from)).count(), f.w = a_w, f.h = a_h, f.make = std::move(a_make);
                    PushFrame(std::move(f));
                    ++g_mineFrames;
                })) {
                MineEnd(false, "the game's picture is not found");
                Chat::System("Couldn't film: the game's picture can't be read here (Pictures > Camera says why).");
                return;
            }
            g_mine.step = 2;
            if (Flag("wcShortsSound", true)) {
                g_mineSound = 0;
                Util::Spawn("Shorts: your sound starts", [] {
                    std::string why;
                    const bool ok = Media::RecordStart(why);
                    if (!ok) logger::info("Shorts: Skyrim's sound is not recorded ({})", why);
                    int starting = 0;
                    if (!g_mineSound.compare_exchange_strong(starting, ok ? 1 : -1) && ok) {   // it is over already
                        std::int64_t q = 0;
                        Media::RecordStop(q);
                    }
                });
            }
        }
        const int left = MineMost() - static_cast<int>(std::chrono::duration<float>(now - g_mine.start).count());
        if (left <= 0) return MineEnd(true, "the time is up");
        MineHint(left);
    }
    void YoursDone(const std::string& a_id, Image a_still, int a_frames, float a_secs, const std::string& a_title, bool a_audio)
    {
        g_mine.step = 0;
        if (a_id.empty()) {
            Chat::System("Your short had no frames to keep.");
            return;
        }
        const auto prefs = Config::MediaPrefs();
        const bool showEditor = prefs.value("editor", true);
        const auto dest = prefs.value("short", std::string("ask"));
        if (!showEditor && dest == "upload") {
            Chat::System("Your short \"" + a_title + "\" was uploaded to SkyTube.");
            return;
        }
        if (!showEditor && dest == "chat") {
            Chat::System("Your short is ready. Write a few words and send it to World chat: they become its title.");
        }
        {
            std::scoped_lock lock(g_idxMx);
            g_mineId = a_id;
        }
        const json meta = { { "shortId", a_id }, { "frames", a_frames }, { "secs", a_secs }, { "title", a_title }, { "audio", a_audio } };
        if (a_still.empty() || !WorldChat::Enabled() || !Snap::Attach(std::move(a_still), kW, kH, "short", {}, meta)) return;
        Util::Spawn("Your short: the box again", [] {
            std::this_thread::sleep_for(450ms);
            Util::RunOnGameThread([] { UIState::TryOpen(); });
        });
    }

    // ---- Phantasm's events and stills (game thread) ----------------------------------------------------------------
    void OnEvent(const PHANTASM_API::Event* a_e, void*)
    {
        if (!a_e || !a_e->view) return;
        Reel* film = nullptr;
        for (auto& f : g_films) if (f.s.view == a_e->view) film = &f;
        if (!film) return;
        const Turn turn(*film);
        if (a_e->kind == PHANTASM_API::EventKind::Shown) {
            g_s.shown = true;
        } else if (a_e->kind == PHANTASM_API::EventKind::Ended) {
            g_s.view = 0;
            g_s.shown = false;
            if (g_s.step == Step::Opening || g_s.step == Step::Recording) {
                const std::string why = a_e->reason ? a_e->reason : "";
                Abort(("Phantasm's view ended: " + why).c_str());
            }
        }
    }
    void OnStill(const PHANTASM_API::Still* a_still, void* a_user)
    {
        const auto serial = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(a_user));
        Reel* film = nullptr;
        for (auto& f : g_films) if (serial && f.s.serial == serial) film = &f;
        if (!film) return;
        const Turn turn(*film);
        g_s.outstanding = std::max(0, g_s.outstanding - 1);
        if (g_s.step != Step::Recording || !a_still || !a_still->ok || !a_still->rgba || a_still->width == 0 || a_still->height == 0) return;
        if (++g_s.captured > 600) return;
        RawFrame f;
        f.serial = serial;
        f.t = std::chrono::duration<float>(Clock::now() - g_s.recStart).count();
        f.w = static_cast<int>(a_still->width), f.h = static_cast<int>(a_still->height);
        f.rgba.assign(a_still->rgba, a_still->rgba + static_cast<std::size_t>(f.w) * f.h * 4);
        PushFrame(std::move(f));
    }

    // ---- The steps (game thread) ------------------------------------------------------------------------------------
    RE::NiPoint3 HeadOf(RE::Actor* a_actor)
    {
        auto* root = a_actor->Get3D(false);
        auto* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
        return head ? head->world.translate : a_actor->GetPosition() + RE::NiPoint3{ 0, 0, 120.0f };
    }

    // Walking shorts only near the player (the NPC is drawn and animated in full there) and on foot.
    bool CanWalk(RE::Actor* a_actor)
    {
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !pc || !Flag("wcShortsWalking", true)) return false;
        const auto* st = a_actor->AsActorState();
        if (!st || st->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || a_actor->IsOnMount() || st->IsSwimming()) return false;
        return a_actor->GetPosition().GetDistance(pc->GetPosition()) <= static_cast<float>(Num("wcShortsWalkRange", 1500, 500, 3000));
    }

    void AskPlan(RE::Actor* a_actor)
    {
        json filters = json::array(), effects = json::array(), styles = json::array();
        for (const auto& f : kFilters) filters.push_back({ { "id", f.id }, { "look", f.look } });
        for (const auto& e : kEffects) effects.push_back({ { "id", e.id }, { "look", e.look } });
        for (const auto& s : kStyles) styles.push_back({ { "id", s.id }, { "look", s.look } });
        json recent = json::array();
        {
            const auto prof = WorldChat::Profile(g_s.name);
            if (prof.contains("posts") && prof["posts"].is_array()) {
                const auto& posts = prof["posts"];
                for (std::size_t i = posts.size() > 3 ? posts.size() - 3 : 0; i < posts.size(); ++i) {
                    if (posts[i].is_object() && posts[i].contains("text") && posts[i]["text"].is_string()) recent.push_back(posts[i]["text"]);
                }
            }
        }
        std::uint64_t uuid = PublicFormIDToUUID ? PublicFormIDToUUID(a_actor->GetFormID()) : 0;
        json ctx = { { "npc_name", g_s.name }, { "npc_uuid", uuid }, { "player_name", Util::PlayerName() }, { "place", g_s.place }, { "time", g_s.when },
            { "people", PeopleNear(a_actor) }, { "recent", recent }, { "filters", filters }, { "effects", effects }, { "styles", styles },
            { "nsfw", Config::Get("wcNsfw").is_boolean() && Config::Get("wcNsfw").get<bool>() }, { "can_walk", CanWalk(a_actor) } };
        const auto variant = SnLink::Row();   // 2.1.4
        const auto serial = g_s.serial;
        const bool queued = PublicSendCustomPromptToLLM && PublicSendCustomPromptToLLM("oculory_short", variant.c_str(), Util::Dump(ctx).c_str(),
            [serial, film = g_f](const char* a_response, int a_success) {
                Plan p;
                json j = json::object();
                if (a_success && a_response) {
                    const std::string text = a_response;
                    const auto open = text.find('{'), close = text.rfind('}');
                    if (open != std::string::npos && close != std::string::npos && close > open) {
                        try {
                            j = json::parse(text.substr(open, close - open + 1));
                        } catch (...) {}
                    }
                }
                if (!j.is_object()) j = json::object();
                const auto str = [&](const char* k) { return j.contains(k) && j[k].is_string() ? Util::Trim(j[k].get<std::string>()) : std::string{}; };
                p.skip = str("skip");
                p.title = str("title"), p.say = str("say"), p.mood = Util::Lower(str("mood"));
                p.filter = Util::Lower(str("filter"));
                if (p.filter.empty()) p.filter = "plain";
                if (p.title.size() > 90) p.title.resize(90);
                if (p.say.size() > 400) p.say.resize(400);
                if (j.contains("text") && j["text"].is_array()) {
                    for (const auto& t : j["text"]) {
                        if (!t.is_object() || !t.contains("text") || !t["text"].is_string()) continue;
                        auto s = Util::Trim(t["text"].get<std::string>());
                        if (s.empty()) continue;
                        if (s.size() > 120) s.resize(120);
                        auto style = t.contains("style") && t["style"].is_string() ? Util::Lower(t["style"].get<std::string>()) : std::string("bold");
                        if (std::none_of(std::begin(kStyles), std::end(kStyles), [&](const Named& n) { return style == n.id; })) style = "bold";
                        const float from = t.contains("from") && t["from"].is_number() ? std::clamp(t["from"].get<float>(), 0.0f, 30.0f) : 0.0f;
                        const float to = t.contains("to") && t["to"].is_number() ? std::clamp(t["to"].get<float>(), from + 0.5f, 30.0f) : from + 3.0f;
                        p.text.push_back({ { "text", s }, { "style", style }, { "from", from }, { "to", to } });
                        if (p.text.size() >= 3) break;
                    }
                }
                for (const char* k : { "effects", "tags" }) {
                    if (!j.contains(k) || !j[k].is_array()) continue;
                    for (const auto& e : j[k]) {
                        if (!e.is_string()) continue;
                        auto s = Util::Trim(e.get<std::string>());
                        if (std::string(k) == "effects") {
                            s = Util::Lower(s);
                            if (std::any_of(std::begin(kEffects), std::end(kEffects), [&](const Named& n) { return s == n.id; }) && p.effects.size() < 3) p.effects.push_back(s);
                        } else if (!s.empty() && p.tags.size() < 4) {
                            if (s.front() != '#') s = "#" + s;
                            p.tags.push_back(s.substr(0, 40));
                        }
                    }
                }
                p.walk = j.contains("walk") && j["walk"].is_boolean() && j["walk"].get<bool>();
                p.ok = p.skip.empty() && !p.title.empty() && !p.say.empty();
                std::scoped_lock lock(g_mx);
                film->planAnswer = std::move(p);
                film->planSerial = serial;
            });
        if (!queued) Abort("SkyrimNet would not take the plan");
    }

    void AimLens(RE::Actor* a_actor)
    {
        const auto head = HeadOf(a_actor);
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f }, up{ 0, 0, 1 };
        const auto right = Unit(Cross(ahead, up));
        g_s.lens = head + ahead * 44.0f + right * 10.0f + up * 8.0f;
        g_s.fwd = Unit(head - g_s.lens);
    }
    // A frame for the background from the lens now (Eyes::Plate: one camera hop), kept with when it was taken.
    bool AskPlate(RE::Actor* a_actor, float a_t)
    {
        const auto serial = g_s.serial;
        {
            std::scoped_lock lock(g_mx);
            if (g_f->plateBusy) return false;
            g_f->plateSerial = serial;
            g_f->plateBusy = true;
        }
        if (!Eyes::Plate(a_actor, g_s.lens, g_s.fwd, [serial, a_t, film = g_f](std::vector<std::uint8_t> a_rgba, int a_w, int a_h) {
                std::scoped_lock lock(g_mx);
                film->plateBusy = false;
                if (serial != film->plateSerial) return;
                film->plateIn = true;
                if (!a_rgba.empty() && film->plates.size() < 24) film->plates.push_back({ a_t, std::move(a_rgba), a_w, a_h });
            })) {
            std::scoped_lock lock(g_mx);
            g_f->plateBusy = false;
            return false;
        }
        return true;
    }
    // They set off with it: 10 to 14 m on, the way they face (turned a little), near the player.
    void Walk(RE::Actor* a_actor)
    {
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!pc) return;
        static std::mt19937 rng{ std::random_device{}() };
        const float range = static_cast<float>(Num("wcShortsWalkRange", 1500, 500, 3000));
        for (int tries = 0; tries < 6; ++tries) {
            const float yaw = a_actor->GetAngleZ() + std::uniform_real_distribution<float>(-0.7f, 0.7f)(rng) + (tries >= 3 ? 3.14159f : 0.0f);
            const float dist = std::uniform_real_distribution<float>(700.0f, 1000.0f)(rng);
            const auto to = a_actor->GetPosition() + RE::NiPoint3{ std::sin(yaw) * dist, std::cos(yaw) * dist, 0.0f };
            if (to.GetDistance(pc->GetPosition()) > range + 300.0f) continue;
            auto* xmarker = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000003B);   // XMarker (Skyrim.esm)
            auto ref = xmarker ? a_actor->PlaceObjectAtMe(xmarker, false) : RE::NiPointer<RE::TESObjectREFR>{};
            if (!ref) return;
            ref->SetPosition(to);
            g_s.marker = ref->GetHandle();
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSScript::Variable self;
            RE::BSScript::PackValue(&self, a_actor);
            if (!vm || !self.IsObject()) return;
            auto object = self.GetObject();
            if (!object) return;
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(ref.get()), 0.0f);
            if (vm->DispatchMethodCall(object, "PathToReference", args, none)) {
                if (g_s.held) Slate::Still(a_actor, false);   // free to walk
                g_s.held = false;
                g_s.walking = true;
                g_s.walked = true;
                logger::info("Shorts: {} films walking ({:.0f} m)", g_s.name, dist / 70.0f);
                Note(g_s.name, "films it walking");
            }
            return;
        }
        logger::info("Shorts: {} films standing (no way on near the player)", g_s.name);
    }

    void Cue(RE::Actor* a_actor)
    {
        g_s.cued = true;
        const auto fid = a_actor->GetFormID();
        auto text = std::format("{} is filming a short for SkyTube on their resonator, holding it up at arm's length, titled \"{}\". What they say into it: {}",
            g_s.name, g_s.plan.title, g_s.plan.say);
        const bool cueType = g_cueType.load();
        Util::Spawn("Shorts: the cue", [text = std::move(text), fid, cueType]() {
            if (!PublicRegisterEvent) return;
            const std::uint32_t audience[] = { fid };
            if (cueType) {
                const auto content = Util::Dump(json{ { "data", text } });
                PublicRegisterEvent(kCueEvent, content.c_str(), fid, 0, audience, 1);
            } else {   // SkyrimNet before API 20: a direct narration they answer out loud
                PublicRegisterEvent("direct_narration", (text + " They say it out loud now, into the resonator.").c_str(), fid, 0, audience, 1);
            }
        });
    }

    float BgEvery()
    {
        const auto v = Config::Get("wcShortsBgEvery");
        return std::clamp(v.is_number() ? v.get<float>() : 2.5f, 1.0f, 10.0f);
    }

    void StartRecording(RE::Actor* a_actor)
    {
        g_s.step = Step::Recording;
        g_s.recStart = Clock::now();
        g_s.recQpc = Media::Now100ns();
        g_s.stepAt = g_s.recStart;
        g_s.nextStill = g_s.recStart;
        g_s.captured = 0;
        {
            std::scoped_lock lock(g_framesMx);
            g_kept[g_s.serial].clear();
        }
        g_f->filming = true;
        if (g_s.plan.walk && CanWalk(a_actor)) Walk(a_actor);
        g_s.nextPlate = g_s.recStart + std::chrono::milliseconds(static_cast<int>(1000.0f * BgEvery()));
        {
            std::scoped_lock lock(g_mx);
            g_f->listen = a_actor->GetFormID();
            g_f->heard.clear();
            g_f->heardAt = -1.0f;
            g_f->recStart = g_s.recStart;
            g_f->audioState = Flag("wcShortsSound", true) ? 0 : -1;
            g_audioWhy = g_f->audioState < 0 ? "off in the menu" : "";
        }
        if (Flag("wcShortsSound", true)) {
            Util::Spawn("Shorts: the sound starts", [film = g_f]() {
                std::string why;
                const bool ok = Media::RecordStart(why);
                std::scoped_lock lock(g_mx);
                film->audioState = ok ? 1 : -1;
                g_audioWhy = why;
                if (!ok) logger::info("Shorts: Skyrim's sound is not recorded ({})", why);
            });
        }
        Note(g_s.name, "films a short: \"" + g_s.plan.title + "\"");
        OcEvents::Note(g_s.fid, "short", g_s.name + " filmed a SkyTube short on their resonator" + (g_s.place.empty() ? std::string{} : " at " + g_s.place) +
            (g_s.plan.title.empty() ? std::string{} : ": \"" + g_s.plan.title + "\""));   // 2.1.4: SkyrimNet events
    }

    void StopRecording(RE::Actor* a_actor, const char* a_why)
    {
        CloseView();
        g_f->filming = false;
        Work w;
        {
            std::scoped_lock lock(g_mx);
            g_f->listen = 0;
            w.heard = g_f->heard;
            w.heardAt = g_f->heardAt;
            w.sound = g_f->audioState == 1;
            if (w.sound) g_f->audioState = -1;   // Process ends its share of it
            w.plates = std::move(g_f->plates);
            g_f->plates = {};
            g_f->plateSerial = 0;
        }
        w.walk = g_s.walked;
        w.id = std::format("{}_{}", Slug(g_s.name), std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        w.who = g_s.name, w.place = g_s.place, w.when = g_s.when, w.plan = g_s.plan;
        w.serial = g_s.serial;
        w.recQpc = g_s.recQpc;
        w.recLen = std::chrono::duration<float>(Clock::now() - g_s.recStart).count();
        logger::info("Shorts: {} stops filming ({}): {:.1f} s, {} frames, {}", g_s.name, a_why, w.recLen, g_s.captured,
            w.heardAt >= 0.0f ? std::format("said \"{}\"", w.heard.substr(0, 120)) : std::string("nothing was heard"));
        if (!w.sound) DropSound(g_f);   // still starting, or refused
        Util::Spawn("Shorts: making the short", [w = std::move(w)]() mutable { Process(std::move(w)); });
        if (g_s.walking && a_actor) a_actor->StopMoving(0.0f);   // they stop where they are, to post it
        DropMarker();
        g_s.walking = false;
        // they tap away at it a while (posting it), then put it away
        g_s.step = Step::Posting;
        static std::mt19937 rng{ std::random_device{}() };
        g_s.postUntil = Clock::now() + std::chrono::milliseconds(std::uniform_int_distribution<int>(8000, 12000)(rng));
        if (a_actor) {
            Poses::HoldArm(a_actor, Poses::ArmUse::Read, g_s.hand);
            Slate::Tap(a_actor, 2);
        }
        // 2.1.5: on a live screen of theirs, the SkyTube editor: the filter picked, the title typed, the upload
        LiveScreens::Edits(g_s.name, g_s.plan.title, g_s.plan.filter, g_s.plan.tags, std::chrono::duration<float>(g_s.postUntil - Clock::now()).count());
        g_nextShort = Slate::Auto() ? Clock::now() : Clock::now() + std::chrono::minutes(Num("wcShortsMinutes", 10, 1, 240));
    }

    bool Start(RE::Actor* a_actor)
    {
        auto* film = FreeFilm();
        if (!g_api || !a_actor || !film || !Eyes::CanFilm() || !MayFilmIn(a_actor)) return false;
        for (const auto& f : g_films) if (f.s.step != Step::Idle && f.s.fid == a_actor->GetFormID()) return false;
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) return false;
        if (!Slate::InHand(a_actor, 'r')) return false;
        const Turn turn(*film);
        if (AtOnce() > 1) g_nextShort = std::max(g_nextShort, Clock::now() + 20s);   // never all at the same moment
        g_s = Session{};
        g_s.serial = ++g_serial;
        g_s.fid = a_actor->GetFormID();
        g_s.name = NameOf(a_actor);
        g_s.place = Eyes::Place(a_actor);
        g_s.when = Eyes::When();
        g_s.hand = 'r';
        g_s.step = Step::Planning;
        g_s.stepAt = Clock::now();
        Poses::HoldArm(a_actor, Poses::ArmUse::Read, 'r');
        Slate::Tap(a_actor, 1);
        Slate::Still(a_actor, true);
        g_s.held = true;
        {
            std::scoped_lock lock(g_mx);
            g_f->planAnswer.reset();
            g_f->plates.clear();
            g_f->plateIn = false;
        }
        Note(g_s.name, "gets a short ready on the " + Slate::Device());
        SetStatus(g_s.name + " is getting a short ready.");
        AskPlan(a_actor);
        return true;
    }

    // Who of those near may film one now (the people of World chat, standing free).
    RE::Actor* Nearest()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists) return nullptr;
        const auto wanted = WorldChat::Wanted();
        RE::Actor* best = nullptr;
        const float far_off = Eyes::Range(3000.0f);
        float bestD = far_off;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->IsChild()) continue;
            if (!wanted.contains(Util::Lower(NameOf(a.get()))) || !MayFilmIn(a.get())) continue;
            if (!Slate::Free(a.get(), far_off) || Slate::Taken(a.get()) || Eyes::Busy(a.get()) || Selfies::Has(a.get())) continue;
            const float d = a->GetPosition().GetDistance(player->GetPosition());
            if (d < bestD) bestD = d, best = a.get();
        }
        return best;
    }
}

namespace Shorts
{
    std::filesystem::path Folder() { return ShortsRoot(); }

    void Init()
    {
        Util::Spawn("Shorts: their pictures tidied", [] { Tidy(); });
        auto* module = ::GetModuleHandleW(L"Phantasm.dll");
        auto* get = module ? reinterpret_cast<PHANTASM_API::RequestPluginAPIFn>(::GetProcAddress(module, "RequestPluginAPI")) : nullptr;
        const auto* api = get ? static_cast<const PHANTASM_API::Interface1*>(get(PHANTASM_API::kInterface1)) : nullptr;
        if (!api || api->pluginVersion < 10000) {
            logger::info("Shorts: Phantasm 1.0.0 or later not found; no shorts are filmed");
            return;
        }
        if (api->RegisterClient("oculory-shorts", &OnEvent, nullptr, &g_client) != PHANTASM_API::Result::Ok) {
            logger::warn("Shorts: Phantasm refused the shorts' client");
            return;
        }
        g_api = api;
        logger::info("Shorts: Phantasm's live views film the shorts");
    }

    void RegisterCue()
    {
        if (!PublicRegisterEventSchema || !PublicGetVersion || PublicGetVersion() < 20) return;
        const auto flags = PublicGetVersion() >= 21 ? R"json({"ephemeral":true,"shortLived":false,"directed":"speak","staleOnPlayerSpeech":false})json"
                                                    : R"json({"ephemeral":true,"shortLived":false,"directed":"speak"})json";
        g_cueType = PublicRegisterEventSchema(kCueEvent, "SkyTube short cue (Oculory)",
            "A private cue: the speaker says their piece into their resonator now, filming a SkyTube short",
            R"json([{"name":"data","type":0,"required":true,"description":"The short and what they say in it"}])json",
            R"json({"recent_events":"{{data}}","raw":"{{data}}","compact":"{{data}}","verbose":"{{data}}"})json", flags);
        logger::info("Shorts: the '{}' event type {}", kCueEvent, g_cueType.load() ? "is registered" : "was not registered (a direct narration instead)");
    }

    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        if (!a_ready) {
            Util::RunOnGameThread([]() {
                for (auto& f : g_films) {
                    const Turn turn(f);
                    if (g_s.step != Step::Idle) Abort("the game is loading");
                }
                if (g_play.IsValid()) g_play.Stop();
                MineEnd(false, "the game is loading");
            });
        }
    }

    bool FilmingYours() { return g_mineOn.load(); }
    void FilmYours()
    {
        if (g_mine.step == 1 || g_mine.step == 2) return MineEnd(true, "you stopped it");
        if (g_mine.step == 3) return Chat::System("Your last short is still being made.");
        if (!g_worldReady.load()) return;
        if (Snap::Aiming()) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        g_mine.place = player ? Eyes::Place(player) : std::string{};
        g_mine.when = Eyes::When();
        g_mine.serial = ++g_serial;
        g_mine.at = Clock::now() + 700ms;
        g_mine.told = -2;
        g_mine.step = 1;
        g_mineOn = true;
        Pictures::Hold(Pictures::kHoldSnap, true);   // nobody else's picture meanwhile
        UIState::Close();
    }
    void Titled(const std::string& a_pic, const std::string& a_words)
    {
        const auto words = Util::Trim(a_words);
        {
            std::scoped_lock lock(g_idxMx);
            if (g_mineId.empty()) return;
            const auto it = std::find_if(g_shorts.begin(), g_shorts.end(), [&](const ShortRec& r) { return r.id == g_mineId; });
            g_mineId.clear();
            if (it == g_shorts.end()) return;
            it->post = a_pic;
            if (!words.empty()) it->title = Util::Utf8Prefix(words, 100);
            SaveIndex();
        }
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
    }

    void DiscardYours(const std::string& a_id)
    {
        if (a_id.empty()) return;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            if (g_mineId == a_id) g_mineId.clear();
            const auto it = std::find_if(g_shorts.begin(), g_shorts.end(), [&](const ShortRec& r) { return r.id == a_id; });
            if (it != g_shorts.end()) {
                RemoveFiles(it->id);
                g_shorts.erase(it);
                SaveIndex();
            }
        }
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
    }

    void FinalizeYours(const std::string& a_id, const std::string& a_stillFile, const std::string& a_dest, const std::string& a_title,
        const std::string& a_onScreen, const std::string& a_filter, const std::vector<std::string>& a_effects, float a_trimStart, float a_trimEnd, bool a_mute)
    {
        if (a_id.empty()) return;
        ShortRec snapRec;
        bool found = false;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            for (auto& r : g_shorts) {
                if (r.id != a_id) continue;
                if (!a_title.empty()) r.title = Util::Utf8Prefix(a_title, 100);
                if (!a_filter.empty()) r.filter = a_filter;
                r.effects = a_effects;
                if (!a_onScreen.empty()) {
                    r.text = json::array({ json{ { "text", Util::Utf8Prefix(a_onScreen, 120) }, { "from", 0.0f }, { "to", std::max(1.0f, r.secs) }, { "style", "bold" } } });
                } else {
                    r.text = json::array();
                }
                if (a_mute) r.audio = false;
                snapRec = r;
                found = true;
                SaveIndex();
                break;
            }
        }
        if (!found) return;
        const bool needRender = (!a_filter.empty() && a_filter != "plain") || !a_effects.empty() || !a_onScreen.empty() || a_mute ||
                                a_trimStart > 0.05f || (a_trimEnd > 0.0f && a_trimEnd < snapRec.secs - 0.1f);
        if (needRender) {
            Util::Spawn("Shorts: apply studio edits", [rec = snapRec, a_trimStart, a_trimEnd, a_mute, a_dest, a_stillFile]() mutable {
                const auto dir = Shorts::Folder() / std::filesystem::path(rec.id);
                const auto pictures = Pictures::FolderFs() / L"shorts" / std::filesystem::path(rec.id);
                const int total = std::max(1, rec.frames);
                const int i0 = std::clamp(static_cast<int>(std::lround(a_trimStart * kFps)), 0, std::max(0, total - 1));
                const int i1 = a_trimEnd > 0.0f ? std::clamp(static_cast<int>(std::lround(a_trimEnd * kFps)), i0 + 1, total) : total;
                const int newCount = std::max(1, i1 - i0);
                std::vector<Image> loaded;
                loaded.reserve(static_cast<std::size_t>(newCount));
                for (int k = i0; k < i1; ++k) {
                    const auto path = pictures / std::filesystem::path(std::format("f{:04}.jpg", k));
                    std::ifstream in(path, std::ios::binary);
                    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                    int w = 0, h = 0, n = 0;
                    if (auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4)) {
                        Image im(px, px + static_cast<std::size_t>(w) * h * 4);
                        stbi_image_free(px);
                        if (w != kW || h != kH) im = Cover(im.data(), w, h, kW, kH);
                        loaded.push_back(std::move(im));
                    }
                }
                if (!loaded.empty()) {
                    const int count = static_cast<int>(loaded.size());
                    Fx fx;
                    fx.effects = rec.effects;
                    fx.filter = &FilterOf(rec.filter);
                    fx.beat = 1.0f;
                    fx.length = static_cast<float>(count) / kFps;
                    Image out;
                    const int thumbAt = std::clamp(static_cast<int>(count * 0.4f), 0, count - 1);
                    for (int k = 0; k < count; ++k) {
                        Finish(loaded[static_cast<std::size_t>(k)], static_cast<float>(k) / kFps, fx, out);
                        Screen::Write(pictures / std::filesystem::path(std::format("f{:04}.jpg", k)), Pictures::Jpeg(out.data(), kW, kH, 84));
                        if (k == thumbAt) {
                            const auto reduced = Resize(out.data(), kW, kH, 0, 0, kW, kH, kPW, kPH);
                            const auto jpg = Pictures::Jpeg(reduced.data(), kPW, kPH, 88);
                            Screen::Write(pictures / L"thumb.jpg", jpg);
                            Screen::Write(Pictures::FolderFs() / std::filesystem::path("short_" + rec.id + ".jpg"), jpg);
                        }
                    }
                    std::error_code ec;
                    for (int k = count; k < total; ++k) {
                        std::filesystem::remove(pictures / std::filesystem::path(std::format("f{:04}.jpg", k)), ec);
                    }
                    if (a_mute) std::filesystem::remove(SoundOf(rec.id), ec);
                    rec.frames = count;
                    rec.secs = static_cast<float>(count) / kFps;
                    if (rec.text.is_array() && !rec.text.empty() && rec.text[0].is_object()) rec.text[0]["to"] = rec.secs;
                    {
                        std::scoped_lock lock(g_idxMx);
                        for (auto& r : g_shorts) {
                            if (r.id == rec.id) {
                                r.frames = rec.frames;
                                r.secs = rec.secs;
                                r.text = rec.text;
                                r.audio = rec.audio;
                                break;
                            }
                        }
                        SaveIndex();
                    }
                    std::ofstream meta(pictures / L"short.json", std::ios::binary | std::ios::trunc);
                    json j = ToJson(rec);
                    j["sound"] = rec.audio ? SoundGamePath(rec.id) : std::string{};
                    if (meta) meta << Util::Dump(j, 1);
                }
                Util::RunOnGameThread([rec, a_dest, a_stillFile]() {
                    if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
                    if (a_dest == "upload") {
                        if (!a_stillFile.empty()) Snap::Posted(a_stillFile);
                        Chat::System("Uploaded your short \"" + rec.title + "\" to SkyTube.");
                    } else if (auto* host = Hosts::Get()) {
                        host->Call("cbSnap", Util::Dump(json{ { "state", "accepted" }, { "file", a_stillFile }, { "kind", "short" }, { "caption", rec.title }, { "shortId", rec.id } }));
                    }
                });
            });
            return;
        }
        {
            const auto pictures = Pictures::FolderFs() / L"shorts" / std::filesystem::path(snapRec.id);
            std::ofstream meta(pictures / L"short.json", std::ios::binary | std::ios::trunc);
            json j = ToJson(snapRec);
            j["sound"] = snapRec.audio ? SoundGamePath(snapRec.id) : std::string{};
            if (meta) meta << Util::Dump(j, 1);
        }
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
        if (a_dest == "upload") {
            if (!a_stillFile.empty()) Snap::Posted(a_stillFile);
            Chat::System("Uploaded your short \"" + snapRec.title + "\" to SkyTube.");
        } else if (auto* host = Hosts::Get()) {
            host->Call("cbSnap", Util::Dump(json{ { "state", "accepted" }, { "file", a_stillFile }, { "kind", "short" }, { "caption", snapRec.title }, { "shortId", snapRec.id } }));
        }
    }

    bool Filming() { return g_mineOn.load() || std::any_of(g_films.begin(), g_films.end(), [](const Reel& a_f) { return a_f.filming; }); }
    bool Busy() { return FreeFilm() == nullptr; }
    bool Available() { return g_api != nullptr && Flag("wcShorts", true); }
    // 2.1.6 (Slate::Auto): no wait between two; the sandbox films one a place (g_nextShort: only after one that failed)
    bool Ready() { return Available() && !Busy() && Clock::now() >= g_nextShort; }

    bool Film(RE::Actor* a_actor) { return Available() && Clock::now() >= g_nextShort && Start(a_actor); }

    std::string FilmNow()
    {
        if (!g_api) return "Shorts need Phantasm 1.0.0 or later.";
        if (!SkyNet::Available()) return "Shorts need SkyrimNet.";
        if (Busy()) return AtOnce() > 1 ? "Enough shorts are being filmed or made already." : "A short is being filmed or made already.";
        if (!Eyes::CanFilm()) return "A picture is on its way, or a menu is open.";
        auto* a = Nearest();
        if (!a) return "Nobody of World chat near you is free (standing, idle, not talking or fighting).";
        return Start(a) ? NameOf(a) + " gets a short ready." : "They could not take their device out.";
    }

    void Heard(RE::FormID a_fid, const std::string& a_text)
    {
        if (!a_fid || a_text.empty()) return;
        std::scoped_lock lock(g_mx);
        for (auto& f : g_films) {
            if (f.listen != a_fid) continue;
            if (f.heardAt >= 0.0f) {   // a second line of the same piece: joined
                if (f.heard.size() < 600) f.heard += " " + a_text;
                return;
            }
            f.heard = a_text;
            f.heardAt = std::chrono::duration<float>(Clock::now() - f.recStart).count();
            return;
        }
    }

    void FrameOf();
    void Frame()
    {
        MineFrame();
        for (auto& f : g_films) {
            if (f.s.step == Step::Idle) continue;
            const Turn turn(f);
            FrameOf();
        }
    }
    void FrameOf()
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
        const auto now = Clock::now();
        const float inStep = std::chrono::duration<float>(now - g_s.stepAt).count();
        if (g_s.step != Step::Posting) {
            const char* why = !actor || !actor->Is3DLoaded() || actor->IsDead() ? "they are gone" : actor->IsInCombat() ? "a fight" :
                              (actor->AsActorState() && actor->AsActorState()->IsWeaponDrawn()) ? "a weapon out" : !Flag("wcShorts", true) ? "switched off" : nullptr;
            if (!why) {
                if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->speaker && topics->speaker.get().get() == actor && g_s.step != Step::Recording) why = "a talk";   // (its sound would be the talk's: given up, the device stays in hand)
                else if (Sandbox::AskedAway(actor)) why = "asked to put it away";
            }
            if (why) {
                if (actor) {   // 2.1.7: a SkyrimNet event: what cut them short
                    const std::string_view w = why;
                    const char* stop = w == "a fight" ? "they are in a fight" : w == "a weapon out" ? "they drew a weapon" : w == "asked to put it away" ? "asked to put it away" : nullptr;
                    if (stop) Sandbox::NoteStop(actor, "filming a SkyTube short with their resonator", stop);
                }
                Abort(why);
                return;
            }
        }
        switch (g_s.step) {
        case Step::Planning:
            {
                std::optional<Plan> plan;
                {
                    std::scoped_lock lock(g_mx);
                    if (g_f->planAnswer && g_f->planSerial == g_s.serial) plan = std::move(g_f->planAnswer), g_f->planAnswer.reset();
                }
                if (!plan) {
                    if (inStep > 30.0f) Abort("the plan did not come");
                    break;
                }
                if (!plan->ok) {
                    Abort(plan->skip.empty() ? "no plan came back" : ("they would not film one now: " + plan->skip).c_str());
                    break;
                }
                g_s.plan = std::move(*plan);
                logger::info("Shorts: {} plans \"{}\": {} (filter {}, effects {})", g_s.name, g_s.plan.title, g_s.plan.say, g_s.plan.filter, g_s.plan.effects.size());
                // up it comes, toward a lens before the face
                AimLens(actor);
                Slate::Tap(actor, 0);
                Poses::HoldArm(actor, Poses::ArmUse::Selfie, g_s.hand);
                Poses::SetArmLens(actor, g_s.lens);
                g_s.step = Step::Raising;
                g_s.stepAt = now;
                break;
            }
        case Step::Raising:
            if (inStep < 1.2f) break;
            g_s.step = Step::Plate;
            g_s.stepAt = now;
            break;
        case Step::Plate:
            {
                if (!g_s.platePending) {
                    if (AskPlate(actor, -1.0f)) {
                        g_s.platePending = true;
                    } else if (inStep < 2.0f) {
                        break;   // a picture on its way: a moment later
                    }
                }
                bool in = false;
                {
                    std::scoped_lock lock(g_mx);
                    in = g_f->plateIn;
                }
                if (!in && g_s.platePending && inStep < 3.0f) break;
                // the view of them
                PHANTASM_API::ViewId view = 0;
                if (g_api->OpenView(g_client, "short", g_s.fid, kW, kH, PHANTASM_API::Framing::Figure, &view) != PHANTASM_API::Result::Ok || !view) {
                    Abort("Phantasm would not open a view");
                    break;
                }
                g_s.view = view;
                g_api->SetHint(view, "hostless", "on");
                g_api->SetHint(view, "pose", "captured");
                g_api->SetHint(view, "motion", "on");
                g_api->SetHint(view, "aim", "face");
                g_api->SetHint(view, "lighting", "here");
                g_api->SetHint(view, "floor", "off");
                g_cutOut = g_api->pluginVersion >= 10400;   // 2.2.0: their own outline, nothing to guess
                if (g_cutOut.load()) g_api->SetHint(view, "backdrop", "transparent");
                g_api->SetHint(view, "weapons", "off");
                g_api->SetHint(view, "keepLook", "on");
                Poses::SetMood(actor, g_s.plan.mood);   // 2.2.0: on their own face, which Phantasm follows: with an expression of its own the lips stood still while they spoke
                g_s.step = Step::Opening;
                g_s.stepAt = now;
                break;
            }
        case Step::Opening:
            if (g_s.shown && inStep > 0.4f) StartRecording(actor);
            else if (inStep > 7.0f) Abort("Phantasm's view did not draw");
            break;
        case Step::Recording:
            {
                if (g_s.walking) AimLens(actor);   // before the face as they go
                Poses::SetArmLens(actor, g_s.lens);
                const float t = std::chrono::duration<float>(now - g_s.recStart).count();
                if (g_s.walking && now >= g_s.nextPlate) {   // the place behind them, anew
                    if (AskPlate(actor, t)) g_s.nextPlate = now + std::chrono::milliseconds(static_cast<int>(1000.0f * BgEvery()));
                }
                if (g_s.walking) {
                    auto* pc = RE::PlayerCharacter::GetSingleton();
                    if (pc && actor->GetPosition().GetDistance(pc->GetPosition()) > static_cast<float>(Num("wcShortsWalkRange", 1500, 500, 3000)) + 800.0f) {
                        actor->StopMoving(0.0f);
                        DropMarker();
                        g_s.walking = false;   // too far from the player: the rest standing
                    }
                }
                if (now >= g_s.nextStill && g_s.outstanding < 4 && g_s.view) {
                    std::uint32_t req = 0;
                    if (g_api->RequestStill(g_client, g_s.fid, kW, kH, PHANTASM_API::Framing::Figure, &OnStill,
                            reinterpret_cast<void*>(static_cast<std::uintptr_t>(g_s.serial)), &req) == PHANTASM_API::Result::Ok) {
                        ++g_s.outstanding;
                    }
                    g_s.nextStill += std::chrono::milliseconds(1000 / kFps);
                    if (g_s.nextStill < now) g_s.nextStill = now;
                }
                if (!g_s.cued && t > 0.8f) Cue(actor);
                float heardAt = -1.0f;
                std::string heard;
                {
                    std::scoped_lock lock(g_mx);
                    heardAt = g_f->heardAt;
                    heard = g_f->heard;
                }
                const float cap = static_cast<float>(Num("wcShortsMaxSeconds", 25, 5, 30)) + 3.0f;
                if (heardAt >= 0.0f) {
                    const float words = static_cast<float>(std::count(heard.begin(), heard.end(), ' ') + 1);
                    if (t > std::min(cap, heardAt + std::clamp(words / 2.6f, 1.5f, 22.0f) + 3.5f) && t > 6.0f) StopRecording(actor, "the line was said");
                } else if (t > 22.0f) {
                    StopRecording(actor, "nothing was said");
                }
                if (g_s.step == Step::Recording && t > cap + 2.0f) StopRecording(actor, "the longest a short is");
                break;
            }
        case Step::Posting:
            if (now >= g_s.postUntil || !actor || !actor->Is3DLoaded()) {
                LetGo(actor);
                g_s = Session{};
            }
            break;
        default:
            break;
        }
    }

    bool MayFilm(RE::Actor* a_actor) { return a_actor && !Util::Unavailable(a_actor) && MayFilmIn(a_actor); }   // 2.1.4: not asleep or out of it

    void Vote(const std::string& a_id, int a_vote)
    {
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            for (auto& r : g_shorts) {
                if (r.id == a_id) r.vote = std::clamp(a_vote, -1, 1);
            }
            SaveIndex();
        }
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", PageList() } }));
    }

    json MakePageItem(const ShortRec& r, std::int64_t nowUnix)
    {
        const double minutes = std::max<double>(0.0, static_cast<double>(nowUnix - r.made) / 60.0);
        const int views = ViewsOf(r, minutes);
        const auto base = "shorts/" + r.id + (r.loose ? "/" : "/frames/");
        json cmts = json::array();
        for (const auto& c : r.comments) cmts.push_back({ { "who", c.who }, { "text", c.text }, { "at", c.at } });
        json rx = json::object();
        for (const auto& [k, v] : r.reacts) if (v > 0) rx[k] = v;
        json myRx = json::array();
        for (const auto& k : r.myReacts) myRx.push_back(k);
        const auto [avgStars, starCnt] = ShortStars(r);
        float myStars = 0.0f;
        if (auto it = r.starRatings.find("player"); it != r.starRatings.end()) myStars = it->second;
        return { { "id", r.id }, { "who", r.who }, { "title", r.title }, { "base", base }, { "thumb", base + "thumb.jpg" },
            { "frames", r.frames }, { "fps", r.fps }, { "secs", r.secs }, { "text", r.text }, { "caps", r.caps }, { "tags", r.tags }, { "audio", r.audio },
            { "views", views }, { "place", r.place }, { "when", r.when }, { "made", r.made }, { "line", r.line }, { "walk", r.walk },
            { "likes", r.likes + (r.vote > 0 ? 1 : 0) }, { "dislikes", r.dislikes + (r.vote < 0 ? 1 : 0) }, { "vote", r.vote }, { "rating", Rating(r) },
            { "stars", avgStars }, { "starCount", starCnt }, { "myStars", myStars },
            { "comments", cmts }, { "reacts", rx }, { "myReacts", myRx } };
    }

    std::string Comment(const std::string& a_id, const std::string& a_who, const std::string& a_text)
    {
        const auto text = Util::Utf8Prefix(Util::Trim(a_text), 400);
        if (text.empty()) return "Write something first.";
        const auto who = Util::Trim(a_who).empty() ? Util::PlayerName() : Util::Trim(a_who);
        const auto nowUnix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        bool found = false;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            for (auto& r : g_shorts) {
                if (r.id != a_id) continue;
                r.comments.push_back({ who, text, nowUnix });
                if (r.comments.size() > 200) r.comments.erase(r.comments.begin());
                found = true;
                break;
            }
            if (found) SaveIndex();
        }
        if (!found) return "That short is no longer available.";
        Ledger::Count(Util::Trim(a_who), "tube_engage");
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", PageList() } }));
        return {};
    }

    void React(const std::string& a_id, const std::string& a_emoji)
    {
        const auto e = Util::Trim(a_emoji);
        if (e.empty()) return;
        bool changed = false;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            for (auto& r : g_shorts) {
                if (r.id != a_id) continue;
                if (r.myReacts.contains(e)) {
                    r.myReacts.erase(e);
                    if (auto it = r.reacts.find(e); it != r.reacts.end()) {
                        if (--it->second <= 0) r.reacts.erase(it);
                    }
                } else {
                    r.myReacts.insert(e);
                    ++r.reacts[e];
                }
                changed = true;
                break;
            }
            if (changed) SaveIndex();
        }
        if (changed) {
            Ledger::Count("", "tube_engage");
            if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", PageList() } }));
        }
    }

    void Rate(const std::string& a_id, float a_stars, const std::string& a_rater)
    {
        if (!Util::IsLeafName(a_id)) return;
        const float clamped = std::clamp(static_cast<float>(std::round(a_stars * 10.0f) / 10.0f), 1.0f, 5.0f);
        const std::string key = a_rater.empty() || Util::Lower(a_rater) == Util::Lower(Util::PlayerName()) ? std::string("player") : Util::Lower(a_rater);
        bool changed = false;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            for (auto& r : g_shorts) {
                if (r.id != a_id) continue;
                r.starRatings[key] = clamped;
                changed = true;
                break;
            }
            if (changed) SaveIndex();
        }
        if (changed) {
            if (key == "player") Ledger::Count("", "tube_engage");
            if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", PageList() } }));
        }
    }

    json Find(const std::string& a_id)
    {
        std::scoped_lock lock(g_idxMx);
        LoadIndex();
        Rescore();
        const auto nowUnix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        for (const auto& r : g_shorts) {
            if (r.id == a_id) return MakePageItem(r, nowUnix);
        }
        return json();
    }

    json PageList()
    {
        json out = json::array();
        std::scoped_lock lock(g_idxMx);
        LoadIndex();
        Rescore();
        const auto nowUnix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        for (auto it = g_shorts.rbegin(); it != g_shorts.rend(); ++it) out.push_back(MakePageItem(*it, nowUnix));
        return out;
    }

    void Play(const std::string& a_id)
    {
        if (g_play.IsValid()) g_play.Stop();
        if (!Util::IsLeafName(a_id)) return;
        bool audio = false;
        {
            std::scoped_lock lock(g_idxMx);
            for (auto& r : g_shorts) {
                if (r.id != a_id) continue;
                audio = r.audio;
                ++r.views;
            }
            SaveIndex();
        }
        if (!audio) return;
        auto* manager = RE::BSAudioManager::GetSingleton();
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!manager || !pc) return;
        if (!Util::SoundFromFile(g_play, SoundGamePath(a_id))) {   // 2.1.1: data-relative, priority 128
            logger::info("Shorts: the sound of {} would not play", a_id);
            return;
        }
        if (auto* root = pc->Get3D(false)) {
            auto* head = root->GetObjectByName("NPC Head [Head]");
            g_play.SetObjectToFollow(head ? head : root);
        }
        g_play.SetVolume(std::clamp(static_cast<float>(Num("wcShortsVolume", 100, 0, 100)) / 100.0f, 0.0f, 1.0f));
        g_play.Play();
    }

    void Stop()
    {
        if (g_play.IsValid()) g_play.Stop();
    }

    int Count()
    {
        std::scoped_lock lock(g_idxMx);
        LoadIndex();
        return static_cast<int>(g_shorts.size());
    }

    // 2.3.0: every short's views for its maker's achievements; 100, 500 and 1,000 of them are worth something. Game thread.
    void CountViews()
    {
        struct Seen
        {
            std::string id, who;
            int views;
            bool old;
        };
        std::vector<Seen> all;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            const auto nowUnix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            for (const auto& r : g_shorts) all.push_back({ r.id, r.who, ViewsOf(r, std::max<double>(0.0, static_cast<double>(nowUnix - r.made) / 60.0)), nowUnix - r.made > 3600 });
        }
        for (const auto& s : all) {
            Ledger::Reach(s.who, "views", s.views);
            // 2.6.4: every view of every short, for quests (the achievement is for the most on one: a later short's never counted)
            const long had = Ledger::Get(s.who, "seen:" + s.id);
            if (s.views > had) {
                Ledger::Reach(s.who, "seen:" + s.id, s.views, true);
                if (had || !s.old) Ledger::Count(s.who, "views_all", s.views - had);
            }
            for (const auto& [need, renown] : { std::pair{ 100, 2 }, std::pair{ 500, 5 }, std::pair{ 1000, 10 } }) {
                if (s.views >= need && Ledger::Once(s.who, std::format("views:{}:{}", s.id, need))) Ledger::Took(s.who, renown, 0, std::format("{} views on a short", need));
            }
        }
    }
    void Forget()
    {
        std::scoped_lock lock(g_idxMx);
        LoadIndex();
        for (const auto& r : g_shorts) RemoveFiles(r.id);
        g_shorts.clear();
        SaveIndex();
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", json::array() } }));
    }

    std::string Status()
    {
        std::string s, audio;
        int state = 0;
        {
            std::scoped_lock lock(g_mx);
            s = g_lastStatus;
            for (const auto& f : g_films) state = std::min(state, f.audioState);
            audio = g_audioWhy;
        }
        if (!g_api) return "Shorts need Phantasm 1.0.0 or later (not found).";
        std::string who;
        for (const auto& f : g_films) if (f.s.step != Step::Idle) who += (who.empty() ? "" : ", ") + f.s.name;
        if (!who.empty()) s = who + (Filmed() > 1 ? " are filming shorts now." : " is filming a short now.");
        else if (g_processing.load() > 0) s = "A short is being made.";
        if (state < 0 && !audio.empty()) s += " Skyrim's sound: not recorded (" + audio + ").";
        return s;
    }
}
