#include "Oculory.h"

#include "PublicAPI.h"
#include "Phantasm_API.h"
#include "stb_image.h"   // its implementation is PhotoMode.cpp's

// SNC:PHANTASM-VIEWS SNC:SN-WORLD-CUE SNC:SN-WORLD-API SkyTube shorts (2.1.0): an NPC near the player films a short on their resonator, selfie style, says something into
// it out loud, and posts it to SkyTube (Oculory's browser), with a word about it in World chat.
//  - The plan: the model plans it from who they are and where (oculory_short.prompt): a title, what they say, words on
//    screen, a filter, effects, the face they pull, hashtags.
//  - Filming: the device comes up by the arm alone, toward a lens before their face. The background is one frame from
//    that lens with them hidden (Eyes::Plate), softened like a phone's portrait mode. They are filmed moving with a
//    Phantasm live view of them (their live bones, the place's own light, aimed at the face): its pictures, about 15 a
//    second, are cut out of the view's plain backdrop and laid over the background.
//  - The sound: they say their piece out loud, in ordinary SkyrimNet speech (an event of type oculory_short_cue, which
//    makes them speak at once; 0171_oculory_short_cue.prompt), which you hear in the world. Meanwhile Skyrim's own sound
//    is recorded (Media.cpp: Windows 11's per-process capture), so the voice, the place's sound and the timing are
//    those of the moment, as on a real phone. On Windows 10 the capture is refused and the short has captions only.
//  - The short: frames at 15 a second (the filter and the effects drawn into them), cut to the line they said and a
//    moment either side, 5 to 30 seconds; the words on screen and word-by-word captions drawn by the page over them.
//    Each short has a folder beside the page's pictures (shorts/<id>/: the page's frames, thumb.jpg, short.json and
//    short.mp4, H.264 and AAC with the words drawn in, for watching outside the game) and its sound for the game to
//    play while SkyTube shows it (Data/Sound/FX/Oculory/shorts/<id>.wav).
//  - Who and when: the Oculory Sandbox's "film a short" step (Sandbox.cpp), and the menu's button. Needs Phantasm and
//    SkyrimNet. One at a time.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    constexpr int kW = 576, kH = 1024;      // the short (9:16, both sides multiples of 16 for the encoder)
    constexpr int kPW = 360, kPH = 640;     // the page's frames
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
        { "flash", "white flashes on the beat" },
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
    std::filesystem::path SoundOf(const std::string& a_id) { return Data() / L"Sound" / L"FX" / L"Oculory" / L"shorts" / std::filesystem::path(a_id + ".wav"); }
    std::string SoundGamePath(const std::string& a_id) { return "Sound\\FX\\Oculory\\shorts\\" + a_id + ".wav"; }

    // ---- The shorts kept (index.json beside them) ------------------------------------------------------------------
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
    };
    std::mutex g_idxMx;
    std::vector<ShortRec> g_shorts;   // newest last
    bool g_idxLoaded = false;

    json ToJson(const ShortRec& r)
    {
        return { { "id", r.id }, { "who", r.who }, { "title", r.title }, { "say", r.say }, { "place", r.place }, { "when", r.when }, { "filter", r.filter },
            { "line", r.line }, { "text", r.text }, { "caps", r.caps }, { "tags", r.tags }, { "effects", r.effects }, { "frames", r.frames }, { "fps", r.fps },
            { "secs", r.secs }, { "audio", r.audio }, { "mp4", r.mp4 }, { "made", r.made }, { "baseViews", r.baseViews }, { "views", r.views } };
    }
    ShortRec FromJson(const json& j)
    {
        ShortRec r;
        const auto s = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string{}; };
        r.id = s("id"), r.who = s("who"), r.title = s("title"), r.say = s("say"), r.place = s("place"), r.when = s("when"), r.filter = s("filter"), r.line = s("line");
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
                if (!r.id.empty() && Util::IsLeafName(r.id) && r.frames > 0) g_shorts.push_back(std::move(r));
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
        std::vector<std::uint8_t> jpg;   // kept as a JPEG (a raw frame is 2.4 MB; thirty seconds of them, over a gigabyte)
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
    };
    std::deque<RawFrame> g_raw;               // waiting to be made JPEGs
    std::vector<Captured> g_kept;             // made, for the serial below
    std::uint32_t g_keptSerial = 0;
    std::atomic<bool> g_encoderOn{ false };
    void EncoderLoop()
    {
        for (;;) {
            RawFrame f;
            {
                std::unique_lock lock(g_framesMx);
                g_framesCv.wait_for(lock, std::chrono::seconds(30), [] { return !g_raw.empty(); });
                if (g_raw.empty()) {
                    g_encoderOn = false;
                    return;
                }
                f = std::move(g_raw.front());
                g_raw.pop_front();
            }
            std::vector<std::uint8_t> rgba = std::move(f.rgba);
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
            auto jpg = Pictures::Jpeg(rgba.data(), kW, kH, 92);
            if (jpg.empty()) continue;
            std::scoped_lock lock(g_framesMx);
            if (f.serial == g_keptSerial && g_kept.size() < 600) g_kept.push_back({ f.t, std::move(jpg) });
        }
    }
    void PushFrame(RawFrame a_f)
    {
        {
            std::scoped_lock lock(g_framesMx);
            if (g_raw.size() > 24) return;   // the worker is behind: this one is dropped (the short repeats the one before)
            g_raw.push_back(std::move(a_f));
        }
        if (!g_encoderOn.exchange(true)) Util::Spawn("Shorts: frames", [] { EncoderLoop(); });
        g_framesCv.notify_one();
    }
    // The frames made for a_serial, once every one handed in is made (a moment after the recording).
    std::vector<Captured> TakeFrames(std::uint32_t a_serial)
    {
        for (int i = 0; i < 100; ++i) {
            {
                std::scoped_lock lock(g_framesMx);
                const bool waiting = std::any_of(g_raw.begin(), g_raw.end(), [&](const RawFrame& f) { return f.serial == a_serial; });
                if (!waiting) break;
            }
            std::this_thread::sleep_for(50ms);
        }
        std::this_thread::sleep_for(60ms);   // the last one being made
        std::scoped_lock lock(g_framesMx);
        std::vector<Captured> out;
        if (g_keptSerial == a_serial) out = std::move(g_kept);
        g_kept = {};
        std::sort(out.begin(), out.end(), [](const Captured& a, const Captured& b) { return a.t < b.t; });
        return out;
    }
    struct Plan
    {
        std::string title, say, filter = "plain", mood = "happy";
        json text = json::array();
        std::vector<std::string> effects, tags;
        bool ok = false;
        std::string skip;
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
    };
    Session g_s;
    std::uint32_t g_serial = 0;
    std::atomic<bool> g_filming{ false };       // recording (Eyes::CanShoot waits)
    std::atomic<RE::FormID> g_listenFid{ 0 };   // whose words are the short's (Heard)
    std::atomic<bool> g_cueType{ false };
    std::atomic<bool> g_worldReady{ false };
    std::atomic<int> g_processing{ 0 };
    Clock::time_point g_nextShort{};            // the next one may start (wcShortsMinutes)

    // Any thread: the plan's answer, the background, the words heard, the sound's start
    std::mutex g_mx;
    std::optional<Plan> g_planAnswer;
    std::uint32_t g_planSerial = 0;
    std::vector<std::uint8_t> g_plate;
    int g_plateW = 0, g_plateH = 0;
    std::uint32_t g_plateSerial = 0;
    bool g_plateIn = false;
    std::string g_heard;
    float g_heardAt = -1.0f;                    // seconds from the recording's start
    Clock::time_point g_recStart{};             // the recording's start, for Heard
    int g_audioState = 0;                       // 0 starting, 1 recording, -1 refused
    std::string g_audioWhy;
    std::string g_lastStatus = "No short filmed this session.";

    RE::BSSoundHandle g_play;                   // SkyTube playing a short's sound (game thread)

    void Note(const std::string& a_who, const std::string& a_what) { Activity::Note(a_who, a_what + " (SkyTube short)"); }

    // The sound stopped and thrown away, once its start has been answered (it may still be starting).
    void DropSound()
    {
        Util::Spawn("Shorts: the sound stops", []() {
            for (int i = 0; i < 60; ++i) {
                {
                    std::scoped_lock lock(g_mx);
                    if (g_audioState != 0) break;
                }
                std::this_thread::sleep_for(100ms);
            }
            std::int64_t q = 0;
            if (Media::Recording()) Media::RecordStop(q);
        });
    }

    void SetStatus(std::string a_s)
    {
        std::scoped_lock lock(g_mx);
        g_lastStatus = std::move(a_s);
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
    void LetGo(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        Slate::Release(a_actor);   // the arm eases out
        Slate::Still(a_actor, false);
    }
    void Abort(const char* a_why)
    {
        if (g_s.step == Step::Idle) return;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
        logger::info("Shorts: {}'s short is given up ({})", g_s.name, a_why);
        Note(g_s.name, std::string("gave up filming a short: ") + a_why);
        SetStatus(std::format("{}'s short was given up: {}.", g_s.name, a_why));
        CloseView();
        if (g_filming.exchange(false)) DropSound();
        g_listenFid = 0;
        {
            std::scoped_lock lock(g_framesMx);
            g_keptSerial = 0;
            g_kept = {};
            g_raw.clear();
        }
        LetGo(actor);
        g_s = Session{};
        g_nextShort = Clock::now() + 2min;
    }

    // ---- Picture work (a worker) ------------------------------------------------------------------------------------
    using Image = std::vector<std::uint8_t>;   // RGBA8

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
        auto quarter = Cover(a_plate.data(), a_w, a_h, kW / 4, kH / 4);
        BoxBlur(quarter, kW / 4, kH / 4, 2);
        BoxBlur(quarter, kW / 4, kH / 4, 2);
        return Resize(quarter.data(), kW / 4, kH / 4, 0, 0, kW / 4, kH / 4, kW, kH);
    }

    // Cuts the figure out of the view's plain backdrop (the colour at its corners, reached from the edges only, so dark
    // parts inside the figure stay) and lays it over the background. a_fg is kW x kH.
    void Composite(const Image& a_fg, const Image& a_bg, Image& a_out)
    {
        a_out.resize(a_bg.size());
        const int w = kW, h = kH;
        int key[3]{};
        {   // the backdrop: the median of the four corners' first pixels
            std::array<std::array<int, 4>, 3> v{};
            const std::size_t corners[4] = { 0, static_cast<std::size_t>(w - 1), static_cast<std::size_t>(h - 1) * w, static_cast<std::size_t>(h) * w - 1 };
            for (int i = 0; i < 4; ++i) {
                for (int c = 0; c < 3; ++c) v[c][i] = a_fg[corners[i] * 4 + c];
            }
            for (int c = 0; c < 3; ++c) {
                std::sort(v[c].begin(), v[c].end());
                key[c] = (v[c][1] + v[c][2]) / 2;
            }
        }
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
            ox = (std::sin(a_t * 1.7f) * 0.6f + std::sin(a_t * 4.3f) * 0.25f) * 9.0f;
            oy = (std::sin(a_t * 1.3f + 1.0f) * 0.6f + std::sin(a_t * 3.7f) * 0.25f) * 9.0f;
        }
        const bool glitch = Has(a_fx, "glitch") && a_t < 0.7f;
        const int shift = glitch ? static_cast<int>(4 + 8 * Hash(std::floor(a_t * 20.0f))) : 0;
        a_out.resize(a_comp.size());
        const float cx = w * 0.5f, cy = h * 0.42f;   // zoom toward the face
        for (int y = 0; y < h; ++y) {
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
        }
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
                    r = 2 + static_cast<int>(Hash(i * 5.0f) * 2);
                    col[0] = col[1] = col[2] = 245;
                } else if (kind == 2) {   // embers
                    px = std::fmod(sx * w + std::sin(a_t * 2 + i) * 20.0f, static_cast<float>(w));
                    py = h - std::fmod(sy * h + a_t * 90.0f * sp, static_cast<float>(h));
                    r = 2;
                    col[0] = 255, col[1] = static_cast<std::uint8_t>(140 + Hash(i * 2.0f) * 80), col[2] = 40;
                } else {   // sparkles
                    px = sx * w;
                    py = std::fmod(sy * h - a_t * 25.0f * sp + h, static_cast<float>(h));
                    if (std::sin(a_t * 3.0f + i * 1.7f) < 0.3f) continue;
                    r = 2;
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
            const float p = std::fmod(std::max(0.0f, a_t - a_fx.beat), 0.5f);
            if (a_t >= a_fx.beat) flash = std::max(0.0f, 0.55f - p * 2.2f);
        }
        const float hc = std::cos(f.hue * 0.0174533f), hs = std::sin(f.hue * 0.0174533f);
        const int bar = Has(a_fx, "letterbox") ? h * 9 / 100 : 0;
        const float grainSeed = std::floor(a_t * kFps);
        for (int y = 0; y < h; ++y) {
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
        }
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
            _big = font(52, FW_HEAVY), _mid = font(36, FW_BOLD), _little = font(26, FW_SEMIBOLD), _cap = font(40, FW_HEAVY);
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
                if (style == "pov") Text(w, _mid, { 28, 70, kW - 28, 230 }, DT_LEFT, RGB(255, 255, 255), false);
                else if (style == "caption") Text(w, _mid, { 36, 680, kW - 36, 820 }, DT_CENTER, RGB(255, 255, 255), true);
                else if (style == "neon") Text(w, _big, { 30, 230, kW - 30, 450 }, DT_CENTER, RGB(90, 255, 235), false);
                else if (style == "subtle") Text(w, _little, { 40, 900, kW - 40, 990 }, DT_CENTER, RGB(235, 235, 235), false);
                else Text(w, _big, { 30, 330, kW - 30, 600 }, DT_CENTER, RGB(255, 255, 255), false);
            }
            if (!a_caption.empty()) Text(Wide(a_caption), _cap, { 30, 760, kW - 30, 900 }, DT_CENTER, RGB(255, 236, 120), false);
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
        Image plate;
        int plateW = 0, plateH = 0;
        std::string heard;
        float heardAt = -1.0f;
        std::int64_t recQpc = 0;
        float recLen = 0.0f;
        bool sound = false;
    };

    void Publish(ShortRec a_rec);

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
        const float maxLen = static_cast<float>(Num("wcShortsMaxSeconds", 25, 5, 30));
        float t0 = 0.5f, t1 = std::min(a_w.recLen, 10.0f);
        if (voice >= 0.0f) {
            t0 = std::max(0.3f, voice - 1.2f);
            t1 = std::min(a_w.recLen, voice + spoken + 1.2f);
        }
        if (t1 - t0 < 5.0f) t0 = std::max(0.0f, t1 - 5.0f);
        if (t1 - t0 < 5.0f) t1 = std::min(a_w.recLen, t0 + 5.0f);
        if (t1 - t0 > maxLen) t1 = t0 + maxLen;
        const int count = std::max(1, static_cast<int>((t1 - t0) * kFps));
        if (a_w.frames.empty() || t1 <= t0) {
            logger::info("Shorts: {}'s short had no frames to keep", a_w.who);
            SetStatus(a_w.who + "'s short had no frames to keep.");
            return;
        }
        const auto dir = FolderOf(a_w.id);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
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
        // the frames
        const auto bg = PrepareBackground(a_w.plate, a_w.plateW, a_w.plateH);
        Fx fx;
        fx.effects = a_w.plan.effects;
        fx.filter = &FilterOf(a_w.plan.filter);
        fx.beat = voice >= 0.0f ? voice - t0 : 1.0f;
        fx.length = static_cast<float>(count) / kFps;
        const float capStart = voice >= 0.0f ? voice - t0 : -1.0f;
        const json caps = Flag("wcShortsCaptions", true) && capStart >= 0.0f ? Captions(a_w.heard, capStart, spoken) : json::array();
        int lastSrc = -1;
        Image src, comp, out;
        const auto frameAt = [&](int k, Image& a_out) {
            const float t = t0 + static_cast<float>(k) / kFps;
            // the newest frame drawn by then
            int pick = 0;
            for (int i = 0; i < static_cast<int>(a_w.frames.size()); ++i) {
                if (a_w.frames[i].t <= t) pick = i;
                else break;
            }
            if (pick != lastSrc) {
                const auto& f = a_w.frames[pick];
                int w = 0, h = 0, n = 0;
                if (auto* px = stbi_load_from_memory(f.jpg.data(), static_cast<int>(f.jpg.size()), &w, &h, &n, 4)) {
                    src.assign(px, px + static_cast<std::size_t>(w) * h * 4);
                    stbi_image_free(px);
                    if (w != kW || h != kH) src = Cover(src.data(), w, h, kW, kH);
                    Composite(src, bg, comp);
                } else if (comp.empty()) {
                    comp = bg;
                }
                lastSrc = pick;
            }
            Finish(comp, static_cast<float>(k) / kFps, fx, a_out);
        };
        int thumbAt = std::clamp(static_cast<int>(count * 0.4f), 0, count - 1);
        bool thumbDone = false;
        const auto keepPage = [&](int k, const Image& a_frame) {
            const auto reduced = Resize(a_frame.data(), kW, kH, 0, 0, kW, kH, kPW, kPH);
            const auto jpg = Pictures::Jpeg(reduced.data(), kPW, kPH, 82);
            Screen::Write(dir / std::filesystem::path(std::format("f{:04}.jpg", k)), jpg);
            if (k == thumbAt && !thumbDone) {
                thumbDone = true;
                Screen::Write(dir / L"thumb.jpg", jpg);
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
        rec.frames = count, rec.fps = kFps, rec.secs = static_cast<float>(count) / kFps, rec.audio = hasSound, rec.mp4 = mp4;
        rec.made = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        {
            static std::mt19937 rng{ std::random_device{}() };
            const int tier = Flare::Renown(a_w.who) > 0 ? Flare::Tier(Flare::Renown(a_w.who)) : 0;
            rec.baseViews = std::uniform_int_distribution<int>(3, 25)(rng) * (1 + tier);
        }
        {
            std::ofstream meta(dir / L"short.json", std::ios::binary | std::ios::trunc);
            json j = ToJson(rec);
            j["sound"] = hasSound ? SoundGamePath(rec.id) : std::string{};
            if (meta) meta << Util::Dump(j, 1);
        }
        logger::info("Shorts: {}'s short \"{}\" is made: {:.1f} s, {} frames, sound {}, MP4 {}", rec.who, rec.title, rec.secs, rec.frames,
            hasSound ? "yes" : "no", mp4 ? "yes" : "no");
        Util::RunOnGameThread([rec = std::move(rec)]() mutable { Publish(std::move(rec)); });
    }

    // Game thread: kept, shown on SkyTube, told in World chat.
    void Publish(ShortRec a_rec)
    {
        const auto id = a_rec.id, who = a_rec.who, title = a_rec.title, say = a_rec.say;
        {
            std::scoped_lock lock(g_idxMx);
            LoadIndex();
            g_shorts.push_back(std::move(a_rec));
            const auto kept = static_cast<std::size_t>(Num("wcShortsKept", 30, 1, 200));
            while (g_shorts.size() > kept) {
                RemoveFiles(g_shorts.front().id);
                g_shorts.erase(g_shorts.begin());
            }
            SaveIndex();
        }
        SetStatus(std::format("{} posted \"{}\" on SkyTube.", who, title));
        Note(who, "posted the short \"" + title + "\" on SkyTube");
        if (auto* host = Hosts::Get()) host->CallBrowser("obShorts", Util::Dump(json{ { "shorts", Shorts::PageList() } }));
        if (Flag("wcShortsPost", true) && WorldChat::Enabled()) {
            WorldChat::SelfiePost(who, { { "short_" + id + ".jpg", "a still from " + who + "'s new SkyTube short, titled \"" + title + "\"" +
                                                                    (say.empty() ? std::string{} : " (in it: " + say + ")") +
                                                                    "; they post it to the world chat to get people watching" } },
                "");
        }
    }

    // ---- Phantasm's events and stills (game thread) ----------------------------------------------------------------
    void OnEvent(const PHANTASM_API::Event* a_e, void*)
    {
        if (!a_e || a_e->view != g_s.view || !g_s.view) return;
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
        if (serial != g_s.serial) return;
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
            { "nsfw", Config::Get("wcNsfw").is_boolean() && Config::Get("wcNsfw").get<bool>() } };
        const auto variantValue = Config::Get("wcVariant");
        auto variant = variantValue.is_string() ? Util::Trim(variantValue.get<std::string>()) : std::string{};
        if (variant.empty()) variant = "oculory_network";
        const auto serial = g_s.serial;
        const bool queued = PublicSendCustomPromptToLLM && PublicSendCustomPromptToLLM("oculory_short", variant.c_str(), Util::Dump(ctx).c_str(),
            [serial](const char* a_response, int a_success) {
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
                p.ok = p.skip.empty() && !p.title.empty() && !p.say.empty();
                std::scoped_lock lock(g_mx);
                g_planAnswer = std::move(p);
                g_planSerial = serial;
            });
        if (!queued) Abort("SkyrimNet would not take the plan");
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
            g_keptSerial = g_s.serial;
            g_kept.clear();
        }
        g_filming = true;
        g_listenFid = a_actor->GetFormID();
        {
            std::scoped_lock lock(g_mx);
            g_heard.clear();
            g_heardAt = -1.0f;
            g_recStart = g_s.recStart;
            g_audioState = Flag("wcShortsSound", true) ? 0 : -1;
            g_audioWhy = g_audioState < 0 ? "off in the menu" : "";
        }
        if (Flag("wcShortsSound", true)) {
            Util::Spawn("Shorts: the sound starts", []() {
                std::string why;
                const bool ok = Media::RecordStart(why);
                std::scoped_lock lock(g_mx);
                g_audioState = ok ? 1 : -1;
                g_audioWhy = why;
                if (!ok) logger::info("Shorts: Skyrim's sound is not recorded ({})", why);
            });
        }
        Note(g_s.name, "films a short: \"" + g_s.plan.title + "\"");
    }

    void StopRecording(RE::Actor* a_actor, const char* a_why)
    {
        CloseView();
        g_filming = false;
        g_listenFid = 0;
        Work w;
        {
            std::scoped_lock lock(g_mx);
            w.heard = g_heard;
            w.heardAt = g_heardAt;
            w.sound = g_audioState == 1;
            w.plate = std::move(g_plate);
            w.plateW = g_plateW, w.plateH = g_plateH;
            g_plate = {};
        }
        w.id = std::format("{}_{}", Slug(g_s.name), std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        w.who = g_s.name, w.place = g_s.place, w.when = g_s.when, w.plan = g_s.plan;
        w.serial = g_s.serial;
        w.recQpc = g_s.recQpc;
        w.recLen = std::chrono::duration<float>(Clock::now() - g_s.recStart).count();
        logger::info("Shorts: {} stops filming ({}): {:.1f} s, {} frames, {}", g_s.name, a_why, w.recLen, g_s.captured,
            w.heardAt >= 0.0f ? std::format("said \"{}\"", w.heard.substr(0, 120)) : std::string("nothing was heard"));
        if (!w.sound) DropSound();   // still starting, or refused
        Util::Spawn("Shorts: making the short", [w = std::move(w)]() mutable { Process(std::move(w)); });
        // they tap away at it a while (posting it), then put it away
        g_s.step = Step::Posting;
        static std::mt19937 rng{ std::random_device{}() };
        g_s.postUntil = Clock::now() + std::chrono::milliseconds(std::uniform_int_distribution<int>(8000, 12000)(rng));
        if (a_actor) {
            Poses::HoldArm(a_actor, Poses::ArmUse::Read, g_s.hand);
            Slate::Tap(a_actor, 2);
        }
        g_nextShort = Clock::now() + std::chrono::minutes(Num("wcShortsMinutes", 10, 1, 240));
    }

    bool Start(RE::Actor* a_actor)
    {
        if (!g_api || !a_actor || g_s.step != Step::Idle || g_processing.load() > 0 || !Eyes::CanShoot()) return false;
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) return false;
        if (!Slate::InHand(a_actor, 'r')) return false;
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
        {
            std::scoped_lock lock(g_mx);
            g_planAnswer.reset();
            g_plate = {};
            g_plateIn = false;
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
        float bestD = 3000.0f;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->IsChild()) continue;
            if (!wanted.contains(Util::Lower(NameOf(a.get())))) continue;
            if (!Slate::Free(a.get(), 3000.0f) || Slate::Holds(a.get()) || Eyes::Busy(a.get()) || Selfies::Has(a.get())) continue;
            const float d = a->GetPosition().GetDistance(player->GetPosition());
            if (d < bestD) bestD = d, best = a.get();
        }
        return best;
    }
}

namespace Shorts
{
    void Init()
    {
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
                if (g_s.step != Step::Idle) Abort("the game is loading");
                if (g_play.IsValid()) g_play.Stop();
            });
        }
    }

    bool Filming() { return g_filming.load(); }
    bool Busy() { return g_s.step != Step::Idle || g_processing.load() > 0; }
    bool Available() { return g_api != nullptr && Flag("wcShorts", true); }
    bool Ready() { return Available() && !Busy() && Clock::now() >= g_nextShort; }

    bool Film(RE::Actor* a_actor) { return Available() && Clock::now() >= g_nextShort && Start(a_actor); }

    std::string FilmNow()
    {
        if (!g_api) return "Shorts need Phantasm 1.0.0 or later.";
        if (!SkyNet::Available()) return "Shorts need SkyrimNet.";
        if (Busy()) return "A short is being filmed or made already.";
        if (!Eyes::CanShoot()) return "A picture is on its way, or a menu is open.";
        auto* a = Nearest();
        if (!a) return "Nobody of World chat near you is free (standing, idle, not talking or fighting).";
        return Start(a) ? NameOf(a) + " gets a short ready." : "They could not take their device out.";
    }

    void Heard(RE::FormID a_fid, const std::string& a_text)
    {
        if (!a_fid || a_fid != g_listenFid.load() || a_text.empty()) return;
        std::scoped_lock lock(g_mx);
        if (g_heardAt >= 0.0f) {   // a second line of the same piece: joined
            if (g_heard.size() < 600) g_heard += " " + a_text;
            return;
        }
        g_heard = a_text;
        g_heardAt = std::chrono::duration<float>(Clock::now() - g_recStart).count();
    }

    void Frame()
    {
        if (g_s.step == Step::Idle) return;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_s.fid);
        const auto now = Clock::now();
        const float inStep = std::chrono::duration<float>(now - g_s.stepAt).count();
        if (g_s.step != Step::Posting) {
            const char* why = !actor || !actor->Is3DLoaded() || actor->IsDead() ? "they are gone" : actor->IsInCombat() ? "a fight" :
                              (actor->AsActorState() && actor->AsActorState()->IsWeaponDrawn()) ? "a weapon out" : !Flag("wcShorts", true) ? "switched off" : nullptr;
            if (!why) {
                if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->speaker && topics->speaker.get().get() == actor && g_s.step != Step::Recording) why = "a talk";
            }
            if (why) {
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
                    if (g_planAnswer && g_planSerial == g_s.serial) plan = std::move(g_planAnswer), g_planAnswer.reset();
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
                const auto head = HeadOf(actor);
                const float yaw = actor->GetAngleZ();
                const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f }, up{ 0, 0, 1 };
                const auto right = Unit(Cross(ahead, up));
                g_s.lens = head + ahead * 44.0f + right * 10.0f + up * 8.0f;
                g_s.fwd = Unit(head - g_s.lens);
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
                    const auto serial = g_s.serial;
                    {
                        std::scoped_lock lock(g_mx);
                        g_plateSerial = serial;
                    }
                    if (Eyes::Plate(actor, g_s.lens, g_s.fwd, [serial](std::vector<std::uint8_t> a_rgba, int a_w, int a_h) {
                            std::scoped_lock lock(g_mx);
                            if (serial != g_plateSerial) return;
                            g_plate = std::move(a_rgba);
                            g_plateW = a_w, g_plateH = a_h;
                            g_plateIn = true;
                        })) {
                        g_s.platePending = true;
                    } else if (inStep < 2.0f) {
                        break;   // a picture on its way: a moment later
                    }
                }
                bool in = false;
                {
                    std::scoped_lock lock(g_mx);
                    in = g_plateIn;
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
                g_api->SetHint(view, "weapons", "off");
                g_api->SetHint(view, "keepLook", "on");
                static const std::unordered_set<std::string> kMoods{ "happy", "sad", "angry", "afraid", "surprised", "puzzled", "disgusted", "neutral" };
                if (kMoods.contains(g_s.plan.mood)) g_api->SetHint(view, "expression", g_s.plan.mood.c_str());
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
                Poses::SetArmLens(actor, g_s.lens);
                const float t = std::chrono::duration<float>(now - g_s.recStart).count();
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
                    heardAt = g_heardAt;
                    heard = g_heard;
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

    json PageList()
    {
        json out = json::array();
        std::scoped_lock lock(g_idxMx);
        LoadIndex();
        const auto nowUnix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        for (auto it = g_shorts.rbegin(); it != g_shorts.rend(); ++it) {
            const auto& r = *it;
            const double minutes = std::max<double>(0.0, static_cast<double>(nowUnix - r.made) / 60.0);
            const int views = r.baseViews + r.views + static_cast<int>(std::sqrt(minutes) * (2.0 + r.baseViews * 0.15));
            out.push_back({ { "id", r.id }, { "who", r.who }, { "title", r.title }, { "base", "shorts/" + r.id + "/" }, { "thumb", "shorts/" + r.id + "/thumb.jpg" },
                { "frames", r.frames }, { "fps", r.fps }, { "secs", r.secs }, { "text", r.text }, { "caps", r.caps }, { "tags", r.tags }, { "audio", r.audio },
                { "views", views }, { "place", r.place }, { "when", r.when }, { "made", r.made }, { "line", r.line } });
        }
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
        for (const char* prefix : { "Data\\", "" }) {
            RE::BSResource::ID id;
            const auto path = std::string(prefix) + SoundGamePath(a_id);
            id.GenerateFromPath(path.c_str());
            g_play = RE::BSSoundHandle{};
            manager->GetSoundHandleByFile(g_play, id, 0x1A, 0);
            if (g_play.IsValid()) break;
        }
        if (!g_play.IsValid()) {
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
            state = g_audioState;
            audio = g_audioWhy;
        }
        if (!g_api) return "Shorts need Phantasm 1.0.0 or later (not found).";
        if (g_s.step != Step::Idle) s = g_s.name + " is filming a short now.";
        else if (g_processing.load() > 0) s = "A short is being made.";
        if (state < 0 && !audio.empty()) s += " Skyrim's sound: not recorded (" + audio + ").";
        return s;
    }
}
