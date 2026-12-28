#include "Oculory.h"

#include "live/ScreenCore.h"
#include "stb_image.h"   // its implementation is PhotoMode.cpp's

#include <condition_variable>
#include <format>
#include <fstream>
#include <list>

// Live device screens (2.1.4, phase 1), the game's side. While an NPC scrolls World chat on the resonance slate, its
// glass shows the World feed as it is, moving with their fingertip: the hand that taps and slides on the screen
// (Poses::ArmFrame) and the feed on it read the same screen script (ScreenCore.h), so a swipe drags the posts with it
// and a tap presses the post under the finger.
//  - Slots: at most wcLiveMax screens (4; 8 at most) at once, the nearest to the camera within wcLiveRange. Each slot
//    has its own texture path (textures\Oculory\live\screen<n>.dds, a tiny placeholder in the download) put on the slate's
//    glass as its glow, the way Poses::ShowOnScreen puts a picture there. Once the game has loaded it, the placeholder's
//    D3D11 texture is swapped for one of Oculory's own (472 x 1024 with mips), and the frames go into that.
//  - Frames are drawn on one worker thread (fonts from Windows: Segoe UI, Segoe UI Emoji; Arial if missing), and put in
//    the textures on the game's main thread between its frames: 30 a second within 2 m, 15 to 6 m, 4 beyond.
//  - The feed is World chat's newest posts with their writers' avatars and pictures. It is refreshed when a script ends
//    (about every 30 s), the posts in view kept in place when new ones come in on top.
//  - The slot's clock stands still while the game is paused, as the finger does.

namespace
{
    using Clock = std::chrono::steady_clock;
    namespace W = REX::W32;

    constexpr int kSlots = 8;
    constexpr int kW = 472, kH = 1024;
    constexpr float kScriptSeconds = 30.0f;
    constexpr float kLead = 0.025f;   // frames are drawn this far ahead (they show a frame or two after they are drawn)

    float Setting(const char* a_key, float a_default, float a_min, float a_max)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? v.get<float>() : a_default, a_min, a_max);
    }
    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }

    // ---- the clock: real time, standing still while the game is paused ------------------------------------------------
    std::mutex g_clockMx;
    double g_clockBase = 0.0;
    Clock::time_point g_clockAt = Clock::now();
    bool g_clockRunning = true;
    double ClockNow()
    {
        std::scoped_lock lock(g_clockMx);
        return g_clockBase + (g_clockRunning ? std::chrono::duration<double>(Clock::now() - g_clockAt).count() : 0.0);
    }
    // Each frame (game thread): running unless the game is paused. A long gap since the last frame (a menu that stops
    // the game's frames, a load) is taken out, so the screens and fingers carry on where they were.
    void ClockRun(bool a_run)
    {
        static Clock::time_point last{};
        const auto now = Clock::now();
        std::scoped_lock lock(g_clockMx);
        if (g_clockRunning && last != Clock::time_point{} && now - last > std::chrono::milliseconds(250))
            g_clockBase -= std::chrono::duration<double>(now - last).count() - 1.0 / 60.0;
        last = now;
        if (a_run == g_clockRunning) return;
        if (g_clockRunning) g_clockBase += std::chrono::duration<double>(now - g_clockAt).count();
        g_clockAt = now;
        g_clockRunning = a_run;
    }

    // ---- what the slots share ---------------------------------------------------------------------------------------------
    // A script and the feed it was made over. The game thread reads the script (const); the worker draws the feed.
    struct Episode
    {
        Live::Script script;
        Live::Feed feed;
    };

    struct Shared   // g_mx
    {
        bool active = false;
        std::uint32_t gen = 0;            // a new binding: the worker starts over
        RE::FormID fid = 0;
        RE::NiPointer<RE::NiAVObject> slate;
        int fps = 30;
        double epoch = 0.0;               // the slot clock's start (ClockNow)
        std::shared_ptr<Episode> cur, next;
        float curStart = 0.0f;            // seconds since epoch where cur began
    };
    std::mutex g_mx;
    Shared g_shared[kSlots];
    std::condition_variable g_wake;
    std::string g_statusTime = "12:00";   // g_mx: the game's clock for the status bar
    std::string g_player;                 // g_mx: the player's name, for their posts

    // The episode at a_t seconds since the slot began, and how far into it; the next takes over when the current ends
    // (the finger waits at the end of a script until the next one is there). g_mx held.
    std::shared_ptr<Episode> At(Shared& a_s, float a_t, float& a_local)
    {
        while (a_s.cur && a_s.next && a_t >= a_s.curStart + a_s.cur->script.Length()) {
            a_s.curStart += a_s.cur->script.Length();
            a_s.cur = std::move(a_s.next);
            a_s.next.reset();
        }
        if (!a_s.cur) return nullptr;
        a_local = std::clamp(a_t - a_s.curStart, 0.0f, a_s.cur->script.Length());
        return a_s.cur;
    }

    // ---- the GPU side (g_gpuMx: the worker hands frames over, the main thread puts them up) ----------------------------
    struct Gpu
    {
        std::vector<std::uint8_t> frame;   // RGBA kW x kH, waiting to go up
        bool fresh = false;
        RE::BSGraphics::Texture* target = nullptr;   // the placeholder's renderer texture (kept alive by g_keep)
        W::ID3D11Texture2D* tex = nullptr;
        W::ID3D11ShaderResourceView* srv = nullptr;
        RE::BSGraphics::Texture* swapped = nullptr;   // the renderer texture that shows ours
        bool failed = false;
    };
    std::mutex g_gpuMx;
    Gpu g_gpu[kSlots];

    // The placeholders' textures, held for good so the engine never frees them (and with them our views). Never freed.
    RE::NiPointer<RE::NiSourceTexture>* g_keep = new RE::NiPointer<RE::NiSourceTexture>[kSlots];

    // ---- the game thread's side of a slot -----------------------------------------------------------------------------
    struct Bound
    {
        RE::FormID fid = 0;
        RE::NiPointer<RE::NiAVObject> slate;
        RE::NiPointer<RE::BSGeometry> glass;
        std::string diffuse, glow;          // the glass as it was, put back when the slot lets go
        float mult = 1.0f, spec = 1.0f;
        RE::NiColor color{ 1.0f, 1.0f, 1.0f };
        bool glowFeature = false;
        bool waiting = true;                // for the engine to load the placeholder
        Clock::time_point since{};
    };
    Bound g_bound[kSlots];   // game thread
    struct Candidate
    {
        RE::FormID fid = 0;
        RE::NiPointer<RE::NiAVObject> slate;
        float dist = 0.0f, score = 0.0f;
    };
    std::vector<Candidate> g_wants;   // game thread, this frame's
    std::atomic<int> g_live{ 0 };
    std::atomic<bool> g_workerUp{ false };
    std::atomic<int> g_framesDrawn{ 0 }, g_uploads{ 0 };
    std::atomic<bool> g_fontsMissing{ false };

    std::string SlotPath(int a_i) { return std::format("textures\\Oculory\\live\\screen{}.dds", a_i); }

    RE::BSGeometry* Glass(RE::NiAVObject* a_slate)
    {
        RE::BSGeometry* found = nullptr;
        if (!a_slate) return nullptr;
        RE::BSVisit::TraverseScenegraphGeometries(a_slate, [&](RE::BSGeometry* a_geom) {
            if (a_geom && Util::Lower(a_geom->name.c_str()) == "slatescreen") {
                found = a_geom;
                return RE::BSVisit::BSVisitControl::kStop;
            }
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        return found;
    }

    // A new material on the glass alone with these textures (as Poses::ShowOnScreen does). Returns the glow texture it
    // took (null for a material without a glow map).
    RE::NiSourceTexture* Retexture(RE::BSGeometry* a_geom, const std::string& a_diffuse, const std::string& a_glow, float a_mult, float a_spec,
        const RE::NiColor& a_color)
    {
        auto* lighting = a_geom ? a_geom->lightingShaderProp_cast() : nullptr;
        auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
        if (!material) return nullptr;
        auto* fresh = RE::BSLightingShaderMaterialBase::CreateMaterial(material->GetFeature());
        if (!fresh) return nullptr;
        fresh->CopyMembers(material);
        fresh->ClearTextures();
        fresh->materialAlpha = 1.0f;
        fresh->specularColorScale = a_spec;
        const bool glow = material->GetFeature() == RE::BSShaderMaterial::Feature::kGlowMap;
        if (auto* set = RE::BSShaderTextureSet::Create()) {
            set->SetTexturePath(RE::BSTextureSet::Texture::kDiffuse, a_diffuse.c_str());
            set->SetTexturePath(RE::BSTextureSet::Texture::kNormal, "textures\\Oculory\\slate\\slate_screen_n.dds");
            if (glow) set->SetTexturePath(RE::BSTextureSet::Texture::kGlowMap, a_glow.c_str());
            fresh->OnLoadTextureSet(0, set);
        }
        lighting->SetMaterial(fresh, true);
        lighting->SetupGeometry(a_geom);
        lighting->FinishSetupGeometry(a_geom);
        if (glow) {
            if (lighting->emissiveColor) *lighting->emissiveColor = a_color;
            lighting->emissiveMult = a_mult;
        }
        fresh->~BSLightingShaderMaterialBase();
        RE::MemoryManager::GetSingleton()->GetThreadScrapHeap()->Deallocate(fresh);
        if (!glow || !lighting->material) return nullptr;
        return static_cast<RE::BSLightingShaderMaterialGlowmap*>(lighting->material)->glowTexture.get();
    }

    RE::NiSourceTexture* GlowOf(RE::BSGeometry* a_geom)
    {
        auto* lighting = a_geom ? a_geom->lightingShaderProp_cast() : nullptr;
        auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
        if (!material || material->GetFeature() != RE::BSShaderMaterial::Feature::kGlowMap) return nullptr;
        return static_cast<RE::BSLightingShaderMaterialGlowmap*>(material)->glowTexture.get();
    }

    // The slot's screen on this slate. Game thread.
    bool Bind(int a_i, const Candidate& a_w)
    {
        auto* glass = Glass(a_w.slate.get());
        auto* lighting = glass ? glass->lightingShaderProp_cast() : nullptr;
        auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
        if (!material || material->GetFeature() != RE::BSShaderMaterial::Feature::kGlowMap) return false;
        auto& b = g_bound[a_i];
        b = {};
        b.fid = a_w.fid;
        b.slate = a_w.slate;
        b.glass.reset(glass);
        if (auto* set = material->textureSet.get()) {
            const char* d = set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);
            const char* g = set->GetTexturePath(RE::BSTextureSet::Texture::kGlowMap);
            b.diffuse = d ? d : "";
            b.glow = g ? g : "";
        }
        if (b.diffuse.empty()) b.diffuse = "textures\\Oculory\\slate\\slate_screen_d.dds";
        if (b.glow.empty()) b.glow = "textures\\Oculory\\slate\\slate_screen_g.dds";
        b.mult = lighting->emissiveMult;
        b.spec = material->specularColorScale;
        if (lighting->emissiveColor) b.color = *lighting->emissiveColor;
        b.glowFeature = true;
        b.since = Clock::now();
        const float bright = Setting("wcScreenBright", 45.0f, 10.0f, 150.0f) / 100.0f;
        auto* tex = Retexture(glass, "textures\\Oculory\\slate\\slate_screen_off.dds", SlotPath(a_i), bright, 0.0f, { 1.0f, 1.0f, 1.0f });
        if (tex) g_keep[a_i].reset(tex);
        b.waiting = true;
        {
            std::scoped_lock lock(g_mx);
            auto& s = g_shared[a_i];
            s.active = true;
            ++s.gen;
            s.fid = a_w.fid;
            s.slate = a_w.slate;
            s.epoch = ClockNow();
            s.cur.reset();
            s.next.reset();
            s.curStart = 0.0f;
        }
        g_wake.notify_all();
        return true;
    }

    // The slot lets go: the glass as it was. Game thread.
    void Unbind(int a_i)
    {
        auto& b = g_bound[a_i];
        if (b.glass && b.glowFeature) Retexture(b.glass.get(), b.diffuse, b.glow, b.mult, b.spec, b.color);
        b = {};
        std::scoped_lock lock(g_mx);
        auto& s = g_shared[a_i];
        s.active = false;
        ++s.gen;
        s.fid = 0;
        s.slate.reset();
        s.cur.reset();
        s.next.reset();
    }

    // ---- the worker ---------------------------------------------------------------------------------------------------
    // Pictures and avatars, read once and made small (worker thread only).
    class Images
    {
    public:
        std::shared_ptr<const Live::Image> Get(const std::filesystem::path& a_path, int a_maxW)
        {
            const auto key = a_path.wstring() + L"|" + std::to_wstring(a_maxW);
            const auto now = Clock::now();
            for (auto it = m_list.begin(); it != m_list.end(); ++it) {
                if (it->key != key) continue;
                if (!it->img && now - it->when > std::chrono::seconds(60)) {   // not there before: looked for again (a portrait may come)
                    m_list.erase(it);
                    break;
                }
                m_list.splice(m_list.begin(), m_list, it);
                return it->img;
            }
            std::shared_ptr<const Live::Image> img;
            std::error_code ec;
            if (std::filesystem::is_regular_file(a_path, ec)) img = Read(a_path, a_maxW);
            m_list.push_front({ key, img, now });
            while (m_list.size() > 64) m_list.pop_back();
            return img;
        }

    private:
        static std::shared_ptr<const Live::Image> Read(const std::filesystem::path& a_path, int a_maxW)
        {
            std::vector<std::uint8_t> bytes;
            {
                std::ifstream in(a_path, std::ios::binary);
                if (!in) return nullptr;
                bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            }
            int w = 0, h = 0, n = 0;
            auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4);
            if (!px) return nullptr;
            auto img = std::make_shared<Live::Image>();
            if (w <= a_maxW) {
                img->w = w, img->h = h;
                img->px.assign(px, px + static_cast<std::size_t>(w) * h * 4);
            } else {   // shrunk by averaging (box filter)
                const int ow = a_maxW, oh = std::max(1, h * a_maxW / w);
                img->w = ow, img->h = oh;
                img->px.assign(static_cast<std::size_t>(ow) * oh * 4, 0);
                for (int y = 0; y < oh; ++y) {
                    const int sy0 = y * h / oh, sy1 = std::max(sy0 + 1, (y + 1) * h / oh);
                    for (int x = 0; x < ow; ++x) {
                        const int sx0 = x * w / ow, sx1 = std::max(sx0 + 1, (x + 1) * w / ow);
                        std::uint32_t acc[4]{};
                        for (int sy = sy0; sy < sy1; ++sy) {
                            const auto* row = px + (static_cast<std::size_t>(sy) * w) * 4;
                            for (int sx = sx0; sx < sx1; ++sx) {
                                for (int c = 0; c < 4; ++c) acc[c] += row[sx * 4 + c];
                            }
                        }
                        const std::uint32_t cnt = static_cast<std::uint32_t>((sy1 - sy0) * (sx1 - sx0));
                        auto* o = &img->px[(static_cast<std::size_t>(y) * ow + x) * 4];
                        for (int c = 0; c < 4; ++c) o[c] = static_cast<std::uint8_t>(acc[c] / cnt);
                    }
                }
            }
            stbi_image_free(px);
            return img;
        }
        struct Entry
        {
            std::wstring key;
            std::shared_ptr<const Live::Image> img;
            Clock::time_point when;
        };
        std::list<Entry> m_list;
    };

    std::uint32_t ParseColor(const std::string& a_hex)
    {
        if (a_hex.size() != 7 || a_hex[0] != '#') return 0xD8E6EE;
        try {
            return static_cast<std::uint32_t>(std::stoul(a_hex.substr(1), nullptr, 16));
        } catch (...) {
            return 0xD8E6EE;
        }
    }

    std::string Age(std::int64_t a_ms)
    {
        if (a_ms <= 0) return {};
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const auto s = std::max<std::int64_t>(0, (now - a_ms) / 1000);
        if (s < 60) return "now";
        if (s < 3600) return std::format("{}m", s / 60);
        if (s < 86400) return std::format("{}h", s / 3600);
        return std::format("{}d", s / 86400);
    }

    // The feed as it is now: World chat's newest posts with their writers' avatars and pictures. Worker thread.
    std::vector<Live::Post> BuildPosts(Images& a_images)
    {
        std::string player;
        {
            std::scoped_lock lock(g_mx);
            player = g_player;
        }
        std::unordered_map<std::string, std::string> roles;
        for (const auto& p : WorldChat::Network()) roles[Util::Lower(p.name)] = p.role;
        const auto root = Hosts::Root();
        const auto pictures = Pictures::FolderFs();
        std::vector<Live::Post> out;
        for (const auto& f : WorldChat::Recent(24)) {
            Live::Post p;
            p.id = f.id;
            p.who = f.player ? (player.empty() ? std::string("You") : player) : f.who;
            p.type = f.type;
            p.text = f.text;
            p.time = Age(f.ms);
            p.likes = f.likes, p.dislikes = f.dislikes;
            p.reactions = f.emoji;
            if (f.boosts > 0) p.reactions.emplace_back("\u2728", f.boosts);
            if (f.who.empty() && !f.player) {   // the Network's own line
                p.nameColor = f.type == "hardcore" ? 0xE0483C : 0xC9A35A;
                if (f.type == "news") p.avatar = a_images.Get(root / L"avatars" / L"emblem_news.png", 128);
            } else {
                p.nameColor = ParseColor(Flare::ColorOf(p.who));
                const auto rit = roles.find(Util::Lower(p.who));
                const auto av = Pictures::AvatarOf(p.who, rit == roles.end() ? std::string{} : rit->second);
                if (!av.empty()) p.avatar = a_images.Get(root / std::filesystem::path(av), 128);
            }
            if (!f.pic.empty()) {
                p.picture = a_images.Get(pictures / std::filesystem::path(f.pic), 480);
                if (!p.picture && f.id) p.picture = a_images.Get(pictures / L"posted" / std::filesystem::path(std::format("{}_{}", f.id, f.pic)), 480);
            }
            out.push_back(std::move(p));
        }
        return out;
    }

    bool LoadFonts(Live::Fonts& a_fonts)
    {
        wchar_t windows[MAX_PATH]{};
        const auto n = ::GetWindowsDirectoryW(windows, MAX_PATH);
        const std::filesystem::path dir = std::filesystem::path(n ? std::wstring(windows, n) : std::wstring(L"C:\\Windows")) / L"Fonts";
        const auto pick = [&](std::initializer_list<const wchar_t*> a_names) {
            std::error_code ec;
            for (const auto* name : a_names) {
                const auto p = dir / name;
                if (std::filesystem::is_regular_file(p, ec)) return p.string();
            }
            return std::string{};
        };
        const auto reg = pick({ L"segoeui.ttf", L"arial.ttf", L"tahoma.ttf" });
        const auto bold = pick({ L"segoeuib.ttf", L"arialbd.ttf", L"tahomabd.ttf" });
        const auto emoji = pick({ L"seguiemj.ttf" });
        const bool ok = !reg.empty() && a_fonts.Load(reg, bold.empty() ? reg : bold, emoji);
        logger::info("Live screens: fonts {} (text {}, emoji {})", ok ? "loaded" : "could not be loaded", reg.empty() ? "none" : std::filesystem::path(reg).filename().string(),
            emoji.empty() ? "none" : "Segoe UI Emoji");
        return ok;
    }

    struct Work   // the worker's own
    {
        std::uint32_t gen = ~0u;
        double nextFrame = 0.0;
    };

    void Worker()
    {
        Live::Fonts fonts;
        bool fontsTried = false, fontsOk = false;
        Live::Device dev;
        dev.Size(kW, kH);
        Images images;
        Work work[kSlots];
        std::uint32_t seed = static_cast<std::uint32_t>(Clock::now().time_since_epoch().count());
        const auto nextSeed = [&]() {
            seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
            return seed;
        };
        const auto make = [&](const Episode* a_prev) {
            auto ep = std::make_shared<Episode>();
            ep->feed.Set(BuildPosts(images));
            float hx = -1, hy = -1, scroll0 = 0;
            if (a_prev) {
                const auto f = a_prev->script.FingerAt(a_prev->script.Length());
                hx = f.x, hy = f.y;
                scroll0 = a_prev->script.ScrollEnd();
                // new posts on top: the posts that were in view stay where they were
                dev.Lay(fonts, ep->feed);
                if (!a_prev->feed.Posts().empty()) {
                    Live::Rect was, now;
                    const auto id = a_prev->feed.Posts().front().id;
                    if (a_prev->feed.CardOf(id, was) && ep->feed.CardOf(id, now)) scroll0 += now.y - was.y;
                }
            }
            ep->script = dev.MakeScrolling(fonts, ep->feed, nextSeed(), kScriptSeconds, hx, hy, scroll0);
            return ep;
        };
        for (;;) {
            bool any = false;
            Util::Safely("Live screens: the worker", [&] {
                for (int i = 0; i < kSlots; ++i) {
                    std::uint32_t gen;
                    bool active, needFirst, needNext;
                    int fps;
                    double epoch;
                    std::shared_ptr<Episode> cur;
                    {
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        active = s.active, gen = s.gen, fps = s.fps, epoch = s.epoch;
                        needFirst = active && !s.cur;
                        const float t = static_cast<float>(ClockNow() - epoch);
                        needNext = active && s.cur && !s.next && t > s.curStart + s.cur->script.Length() - 4.0f;
                        cur = s.cur;
                    }
                    if (!active) continue;
                    any = true;
                    if (!fontsTried) {
                        fontsTried = true;
                        fontsOk = LoadFonts(fonts);
                        g_fontsMissing = !fontsOk;
                    }
                    if (!fontsOk) continue;
                    auto& w = work[i];
                    if (w.gen != gen) w = { gen, 0.0 };
                    if (needFirst || needNext) {
                        auto ep = make(needFirst ? nullptr : cur.get());
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        if (s.gen == gen) {
                            if (!s.cur) {
                                s.cur = std::move(ep);
                                s.curStart = static_cast<float>(ClockNow() - s.epoch);
                            } else if (!s.next) {
                                s.next = std::move(ep);
                            }
                        }
                    }
                    const double now = ClockNow();
                    if (now < w.nextFrame) continue;
                    float local = 0.0f;
                    std::shared_ptr<Episode> ep;
                    std::string time;
                    {
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        if (s.gen != gen) continue;
                        ep = At(s, static_cast<float>(now - s.epoch) + kLead, local);
                        time = g_statusTime;
                    }
                    if (!ep) continue;
                    dev.Status().time = time;
                    const auto& img = dev.Render(fonts, ep->feed, &ep->script, local);
                    w.nextFrame = now + 1.0 / std::max(1, fps);
                    std::scoped_lock lock(g_gpuMx);
                    auto& g = g_gpu[i];
                    g.frame.assign(img.px.begin(), img.px.end());
                    g.fresh = true;
                    ++g_framesDrawn;
                }
            });
            std::unique_lock lock(g_mx);
            if (!any) g_wake.wait_for(lock, std::chrono::milliseconds(500));
            else g_wake.wait_for(lock, std::chrono::milliseconds(4));
        }
    }

    void StartWorker()
    {
        if (g_workerUp.exchange(true)) return;
        Util::Spawn("Live screens: the worker", []() { Worker(); });
    }

    // Our texture for a slot (main thread): 472 x 1024, with mips the GPU makes from each frame.
    bool MakeTexture(W::ID3D11Device* a_dev, Gpu& a_g)
    {
        if (a_g.tex) return true;
        if (a_g.failed) return false;
        W::D3D11_TEXTURE2D_DESC d{};
        d.width = kW, d.height = kH;
        d.mipLevels = 0;   // the full chain
        d.arraySize = 1;
        d.format = W::DXGI_FORMAT_R8G8B8A8_UNORM;
        d.sampleDesc.count = 1;
        d.usage = W::D3D11_USAGE_DEFAULT;
        d.bindFlags = W::D3D11_BIND_SHADER_RESOURCE | W::D3D11_BIND_RENDER_TARGET;
        d.miscFlags = W::D3D11_RESOURCE_MISC_GENERATE_MIPS;
        if (a_dev->CreateTexture2D(&d, nullptr, &a_g.tex) < 0 || !a_g.tex) {
            a_g.tex = nullptr;
            a_g.failed = true;
            logger::warn("Live screens: a screen's texture could not be made");
            return false;
        }
        W::D3D11_SHADER_RESOURCE_VIEW_DESC v{};
        v.format = d.format;
        v.viewDimension = W::D3D11_SRV_DIMENSION_TEXTURE2D;
        v.texture2D.mostDetailedMip = 0;
        v.texture2D.mipLevels = static_cast<std::uint32_t>(-1);
        if (a_dev->CreateShaderResourceView(a_g.tex, &v, &a_g.srv) < 0 || !a_g.srv) {
            a_g.tex->Release();
            a_g.tex = nullptr;
            a_g.srv = nullptr;
            a_g.failed = true;
            logger::warn("Live screens: a screen's texture view could not be made");
            return false;
        }
        return true;
    }
    // The fresh frames into the screens' textures, on the game's main thread between its frames (where it uses the
    // device context itself), at most three a call; a placeholder shows ours from its first frame on.
    void Upload()
    {
        auto* rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        auto* dev = rd ? rd->forwarder : nullptr;
        auto* ctx = rd ? rd->context : nullptr;
        if (!dev || !ctx) return;
        std::scoped_lock lock(g_gpuMx);
        int uploads = 0;
        for (auto& g : g_gpu) {
            if (!g.fresh || !g.target || uploads >= 3) continue;
            if (!MakeTexture(dev, g)) {
                g.fresh = false;
                continue;
            }
            ctx->UpdateSubresource(g.tex, 0, nullptr, g.frame.data(), kW * 4, 0);
            ctx->GenerateMips(g.srv);
            g.fresh = false;
            ++uploads;
            if (g.swapped != g.target) {   // the placeholder shows ours from now on (the engine holds a reference)
                g.tex->AddRef();
                g.srv->AddRef();
                g.target->texture = reinterpret_cast<::ID3D11Resource*>(g.tex);
                g.target->resourceView = reinterpret_cast<::ID3D11ShaderResourceView*>(g.srv);
                g.swapped = g.target;
                if (static bool said = false; !said) {
                    said = true;
                    logger::info("Live screens: a screen shows Oculory's frames");
                }
            }
        }
        g_uploads += uploads;
    }
}

namespace LiveScreens
{
    void Want(RE::Actor* a_actor, RE::NiAVObject* a_slate)
    {
        if (!a_actor || !a_slate || !Flag("wcLiveScreens", true)) return;
        auto* pc = RE::PlayerCamera::GetSingleton();
        auto* cam = pc ? pc->cameraRoot.get() : nullptr;
        const auto from = cam ? cam->world.translate : a_actor->GetPosition();
        Candidate w;
        w.fid = a_actor->GetFormID();
        w.slate.reset(a_slate);
        w.dist = from.GetDistance(a_slate->world.translate);
        g_wants.push_back(std::move(w));
    }

    void Frame()
    {
        auto* ui = RE::UI::GetSingleton();
        ClockRun(!(ui && ui->GameIsPaused()));
        auto wants = std::move(g_wants);
        g_wants.clear();
        const bool on = Flag("wcLiveScreens", true);
        if (!on) wants.clear();
        const int most = static_cast<int>(Setting("wcLiveMax", 4.0f, 1.0f, static_cast<float>(kSlots)));
        const float range = Setting("wcLiveRange", 840.0f, 140.0f, 3000.0f);
        // a screen already live keeps its place over one about as near (no swapping back and forth every frame)
        const auto bound = [](const Candidate& w) {
            return std::any_of(std::begin(g_bound), std::end(g_bound), [&](const Bound& b) { return b.fid == w.fid && b.slate == w.slate; });
        };
        static std::unordered_set<RE::NiAVObject*> failed;   // slates whose glass took no live screen (not tried again)
        if (failed.size() > 64) failed.clear();
        std::erase_if(wants, [&](const Candidate& w) { return failed.contains(w.slate.get()) || w.dist > range * (bound(w) ? 1.1f : 1.0f); });
        for (auto& w : wants) w.score = w.dist * (bound(w) ? 0.8f : 1.0f);
        std::sort(wants.begin(), wants.end(), [](const Candidate& a, const Candidate& b) { return a.score < b.score; });
        if (static_cast<int>(wants.size()) > most) wants.resize(most);
        // slots whose NPC is no longer wanted (or holds another slate now) let go
        for (int i = 0; i < kSlots; ++i) {
            auto& b = g_bound[i];
            if (!b.fid) continue;
            const auto it = std::find_if(wants.begin(), wants.end(), [&](const Candidate& w) { return w.fid == b.fid && w.slate == b.slate; });
            if (it == wants.end()) Unbind(i);
        }
        int live = 0;
        for (const auto& w : wants) {
            int slot = -1;
            for (int i = 0; i < kSlots; ++i) {
                if (g_bound[i].fid == w.fid) slot = i;
            }
            if (slot < 0) {
                for (int i = 0; i < kSlots && slot < 0; ++i) {
                    if (!g_bound[i].fid) slot = i;
                }
                if (slot < 0) continue;
                if (!Bind(slot, w)) {
                    failed.insert(w.slate.get());
                    logger::debug("Live screens: a slate's glass could not take a live screen");
                    continue;
                }
                StartWorker();
                if (static bool said = false; !said) {
                    said = true;
                    logger::info("Live screens: the first screen is live ({:.0f} units away)", w.dist);
                }
            }
            ++live;
            auto& b = g_bound[slot];
            // something else put its own texture on the glass (a picture): ours again
            if (!b.waiting && b.glass && GlowOf(b.glass.get()) != g_keep[slot].get()) {
                const float bright = Setting("wcScreenBright", 45.0f, 10.0f, 150.0f) / 100.0f;
                if (auto* tex = Retexture(b.glass.get(), "textures\\Oculory\\slate\\slate_screen_off.dds", SlotPath(slot), bright, 0.0f, { 1.0f, 1.0f, 1.0f })) {
                    g_keep[slot].reset(tex);
                    b.waiting = true;
                }
            }
            // the placeholder loaded: its renderer texture to the render thread
            if (b.waiting) {
                auto* src = g_keep[slot].get();
                if (src && src->rendererTexture && src->rendererTexture->resourceView) {
                    b.waiting = false;
                    std::scoped_lock lock(g_gpuMx);
                    g_gpu[slot].target = src->rendererTexture;
                } else if (Clock::now() - b.since > std::chrono::seconds(5)) {
                    if (static bool said = false; !said) {
                        said = true;
                        logger::warn("Live screens: {} did not load (is Oculory's textures folder installed?)", SlotPath(slot));
                    }
                }
            }
            const int fps = w.dist <= 140.0f ? 30 : w.dist <= 420.0f ? 15 : 4;
            std::scoped_lock lock(g_mx);
            g_shared[slot].fps = fps;
        }
        g_live = live;
        if (live > 0) Upload();
        if (live > 0) {
            static auto lastTick = Clock::now() - std::chrono::seconds(2);
            if (Clock::now() - lastTick > std::chrono::seconds(1)) {   // the status bar's clock and the player's name
                lastTick = Clock::now();
                std::string time = "12:00";
                if (auto* cal = RE::Calendar::GetSingleton()) {
                    const float h = cal->GetHour();
                    const int hh = static_cast<int>(h) % 24, mm = static_cast<int>((h - std::floor(h)) * 60.0f) % 60;
                    time = std::format("{:02}:{:02}", hh, mm);
                }
                const auto player = Util::PlayerName();
                std::scoped_lock lock(g_mx);
                g_statusTime = time;
                g_player = player;
            }
        }
    }

    std::optional<Tip> Fingertip(RE::Actor* a_actor)
    {
        if (!a_actor || g_live.load() == 0) return std::nullopt;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock lock(g_mx);
        for (auto& s : g_shared) {
            if (!s.active || s.fid != fid || !s.slate) continue;
            float local = 0.0f;
            const auto ep = At(s, static_cast<float>(ClockNow() - s.epoch), local);
            if (!ep) return std::nullopt;
            const auto f = ep->script.FingerAt(local);
            // screen pixels to the glass in the slate's model (tools/slate: u = 0.5 + x / W, v = 0.5 - y / H), then the world
            const float x = (f.x / kW - 0.5f) * Live::kGlassW, y = (0.5f - f.y / kH) * Live::kGlassH;
            const auto& wt = s.slate->world;
            Tip t;
            t.at = wt * RE::NiPoint3{ x, y, Live::kGlassZ + 0.05f };
            auto n = wt.rotate * RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
            auto u = wt.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
            const float nl = n.Length(), ul = u.Length();
            if (nl < 1e-4f || ul < 1e-4f) return std::nullopt;
            t.normal = n / nl, t.up = u / ul;
            t.lift = std::clamp(f.lift, 0.0f, 1.0f);
            t.touching = f.touching;
            return t;
        }
        return std::nullopt;
    }

    int Count() { return g_live.load(); }

    std::string Status()
    {
        if (!Flag("wcLiveScreens", true)) return "Off.";
        if (g_fontsMissing.load()) return "Windows' fonts could not be read, so the screens stay as they are.";
        const int live = g_live.load();
        if (live == 0) return g_framesDrawn.load() ? "None live right now." : "None yet: they come on when an NPC near you scrolls World chat on the slate.";
        return std::format("{} live now ({} frames drawn so far).", live, g_framesDrawn.load());
    }
}
