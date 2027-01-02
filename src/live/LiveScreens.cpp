#include "Oculory.h"
#include "../MarkCore.h"

#include "live/ScreenCore.h"
#include "stb_image.h"   // its implementation is PhotoMode.cpp's

#include <condition_variable>
#include <cstring>
#include <array>
#include <format>
#include <fstream>
#include <list>
#include <tuple>

// Live device screens (2.1.4, phase 1), the game's side. While an NPC scrolls World chat on the resonance slate, its
// glass shows the World feed as it is, moving with their fingertip: the hand that taps and slides on the screen
// (Poses::ArmFrame) and the feed on it read the same program (ScreenCore.h), so a swipe drags the posts with it
// and a tap presses the post under the finger.
//  - Slots: at most wcLiveMax screens (4; 8 at most) at once, the nearest to the camera within wcLiveRange. Each slot
//    has a D3D11 texture of Oculory's own (472 x 1024 with mips) in a texture object of its own (2.1.8, OwnSource), put on
//    the slate's glass as its picture and its glow, the way Poses::ShowOnScreen puts a photo there; the frames go into it.
//  - Frames are drawn on one worker thread (fonts from Windows: Segoe UI, Segoe UI Emoji; Arial if missing), and put in
//    the textures on the game's main thread between its frames: 30 a second within 2 m, 15 to 6 m, 4 beyond.
//  - The feed is World chat's newest posts with their writers' avatars and pictures, drawn as the chatbox draws them
//    (2.7.1). It is refreshed when a program ends (about every 30 s): the posts being read stay in place when new ones
//    come in under them, and who is at the newest sees them come in.
//  - The slot's clock stands still while the game is paused, as the finger does.
// 2.1.5 (phases 2 to 4): the screen follows what they do on it (ScreenApps.cpp). Slate, Sandbox, World chat, Party, Eyes
// and Shorts tell it (Writes, Reacts, Shops, Visits, Camera, Shot, Edits, Notify): the post typed key by key and sent as
// it goes out, a reaction tapped on its post as it lands, the Flare shop and what they buy, a SkyBook page with its
// pictures, the camera and the photo just taken, the SkyTube editor, whispers and party lines as banners, and the lock
// and home screens when the device has just come out. The device is the slate, or EnaPoser's phone when it is everyone's
// (wcDevicePhone): its "Picture" panel is measured once (its vertices: where on the panel each part of the picture goes,
// and where the fingertip touches) and shows the same screen.

namespace
{
    using Clock = std::chrono::steady_clock;
    namespace W = REX::W32;

    constexpr int kSlots = 8;
    constexpr int kW = 472, kH = 1024;
    constexpr int kTexW = 512, kTexH = 1024;   // standard POT texture; high mode uses 944x2048 -> 1024x2048 POT!
    bool HighResSetting()
    {
        const auto v = Config::Get("wcLiveRes");
        return !v.is_string() || Util::Lower(v.get<std::string>()) != "standard";
    }
    int MaxCloseFpsSetting()
    {
        const auto v = Config::Get("wcLiveMaxFps");
        const int n = v.is_number() ? static_cast<int>(std::lround(v.get<double>())) : 60;
        return n >= 50 ? 60 : 30;
    }
    bool CrispScrollSetting()
    {
        const auto v = Config::Get("wcLiveScrollStyle");
        return !v.is_string() || Util::Lower(v.get<std::string>()) != "smooth";
    }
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
    // 2.1.5: a program (the feed it was made over is in it). The game thread reads the fingertip from it (const); the
    // worker draws it and adds the banners that come in meanwhile.
    struct Episode
    {
        Live::Program program;
        int w = kW, h = kH;
    };

    // 2.1.5: EnaPoser's phone's screen panel, measured from its vertices: the panel's point for a texture spot
    // (pos = a + u * b + v * c, in the shape's own space), its face, and the part of the texture it shows.
    struct Panel
    {
        bool ok = false;
        RE::NiPoint3 a, b, c, normal{ 0.0f, 0.0f, 1.0f };
        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
        RE::NiPoint2 scale{ 1.0f, 1.0f }, offset{ 0.0f, 0.0f };   // 2.6.0: the material's, for the texture to fill it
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
        std::string key, name;            // 2.1.5: whose (lower case; as written), for what they do on it
        bool intro = false;               // 2.1.5: the device just came out: the first program opens from the lock screen
        bool phone = false;               // 2.1.5: EnaPoser's phone's panel, not the slate's glass
        Panel panel;                      // its measure (phone)
        RE::NiPointer<RE::NiAVObject> glass;   // the shape the screen is on (the phone's panel: the fingertip)
        std::uint64_t taken = 0;          // the last activity made into a program
    };
    std::mutex g_mx;
    Shared g_shared[kSlots];
    std::condition_variable g_wake;
    std::string g_statusTime = "12:00";   // g_mx: the game's clock for the status bar
    std::string g_statusDate;             // g_mx: 2.1.5: the game's date, for the lock and home screens
    std::string g_player;                 // g_mx: the player's name, for their posts

    // The episode at a_t seconds since the slot began, and how far into it; the next takes over when the current ends
    // (the finger waits at the end of a program until the next one is there). g_mx held.
    std::shared_ptr<Episode> At(Shared& a_s, float a_t, float& a_local)
    {
        while (a_s.cur && a_s.next && a_t >= a_s.curStart + a_s.cur->program.Length()) {
            a_s.curStart += a_s.cur->program.Length();
            a_s.cur = std::move(a_s.next);
            a_s.next.reset();
        }
        if (!a_s.cur) return nullptr;
        a_local = std::clamp(a_t - a_s.curStart, 0.0f, a_s.cur->program.Length());
        return a_s.cur;
    }

    // ---- what they do on it (2.1.5): from the game's threads to the worker --------------------------------------------
    struct Pending
    {
        std::uint64_t serial = 0;
        std::string key;              // whose (lower case)
        double at = 0.0;              // when (ClockNow)
        Live::Activity act;
        std::string picture;          // Write / Show: image file (absolute path or under pictures/)
        std::string whose;            // Profile / Show: whose page
        std::string bought;           // Shop / Show: item name
    };
    struct NoticeIn
    {
        std::string key;
        double at = 0.0;
        Live::Notice n;
    };
    std::mutex g_pendMx;
    std::vector<Pending> g_pending;      // g_pendMx
    std::vector<NoticeIn> g_noticesIn;   // g_pendMx
    std::uint64_t g_serial = 0;          // g_pendMx
    std::atomic<int> g_programs{ 0 };    // made from an activity (the menu's status)

    // ---- the GPU side (g_gpuMx: the worker hands frames over, the main thread puts them up) ----------------------------
    struct Gpu
    {
        std::vector<std::uint8_t> frame;   // RGBA frameW x frameH, waiting to go up
        int frameW = kTexW, frameH = kTexH;
        int texW = 0, texH = 0;
        bool fresh = false;
        W::ID3D11Texture2D* tex = nullptr;
        W::ID3D11ShaderResourceView* srv = nullptr;
        // 2.1.6: a renderer texture of Oculory's own; 2.1.8: in a texture object of its own as well (OwnSource)
        RE::BSGraphics::Texture own{};
        std::vector<std::uint8_t> scaled;             // 2.9.4: CPU brightness/soft-knee LUT-scaled upload buffer (keeps g.frame pristine for live brightness updates)
        bool phone = false;                           // 2.9.4: EnaPoser phone panel (no glow map)
        bool ready = false;                           // a first frame is in it
        int meanCpu = -1;                             // how bright the last frame was, 0 to 255 (the log)
        bool failed = false;
    };
    std::mutex g_gpuMx;
    Gpu g_gpu[kSlots];
    struct WhiteGpu
    {
        W::ID3D11Texture2D* tex = nullptr;
        W::ID3D11ShaderResourceView* srv = nullptr;
        RE::BSGraphics::Texture own{};
        bool failed = false;
    };
    WhiteGpu g_whiteGpu;

    // The texture object on each slot's glass (OwnSource). Never freed.
    RE::NiPointer<RE::NiSourceTexture>* g_keep = new RE::NiPointer<RE::NiSourceTexture>[kSlots];

    // ---- the game thread's side of a slot -----------------------------------------------------------------------------
    struct Bound
    {
        RE::FormID fid = 0;
        RE::NiPointer<RE::NiAVObject> slate;
        RE::NiPointer<RE::BSGeometry> glass;
        std::string diffuse, glow;          // the glass as it was, put back when the slot lets go
        float mult = 1.0f, spec = 1.0f;
        float lastBright = -1.0f;           // 2.9.4: last applied wcLiveBright for live real-time slider updates
        RE::NiColor color{ 1.0f, 1.0f, 1.0f };
        bool glowFeature = false;
        bool phone = false;                 // 2.1.5: EnaPoser's phone's panel (its diffuse, not a glow)
        bool waiting = true;                // just bound: nothing checked yet
        bool told = false;                  // 2.1.6: its two-second line is in the log
        Clock::time_point since{};
    };
    Bound g_bound[kSlots];   // game thread
    struct Candidate
    {
        RE::FormID fid = 0;
        RE::NiPointer<RE::NiAVObject> slate;
        float dist = 0.0f, score = 0.0f;
        std::string key, name;      // 2.1.5
        float outFor = 99.0f;       // 2.1.5: seconds since the device came out
        bool phone = false;         // 2.1.5: EnaPoser's phone
        bool showing = false;       // actively showing screen to someone: top slot priority & 30 fps
    };
    std::vector<Candidate> g_wants;   // game thread, this frame's
    std::atomic<int> g_live{ 0 };
    std::atomic<bool> g_workerUp{ false };
    std::atomic<int> g_framesDrawn{ 0 }, g_uploads{ 0 };
    int g_told = 0;                     // game thread: lines in the log so far
    std::atomic<bool> g_fontsMissing{ false };

    // 2.9.4: Calibrated screen brightness curve for Community Shaders Linear Lighting + HDR:
    // Shader formula: color = BaseColor * (SceneLighting + EmitColor * GlowColor * glowmapMult).
    // Binding CPU LUT-scaled OwnSource on diffuseTexture + neutral 1.0 white OwnWhite on glowTexture:
    //  1) cuts diffuse BaseColor * SceneLighting by 6-18x in bright taverns so bright photos NEVER clip to white;
    //  2) eliminates OwnSource * OwnSource contrast squaring;
    //  3) keeps dark UI jet-black (LUT[0] == 0) and makes wcLiveBright (10..200%) respond accurately & live!
    float LiveBrightSetting() { return Setting("wcLiveBright", 85.0f, 10.0f, 200.0f) / 100.0f; }
    float LiveEmissiveMult(float a_b) { return std::clamp(2.20f * std::pow(std::max(a_b, 0.05f), 1.20f), 0.08f, 4.50f); }
    void BuildScreenLut(std::array<std::uint8_t, 256>& a_lut, float a_b, bool a_phone)
    {
        const float sMax = a_phone
            ? std::clamp(0.88f * std::pow(std::max(a_b, 0.05f), 0.45f), 0.25f, 1.00f)
            : std::clamp(0.49f * std::pow(std::max(a_b, 0.05f), 0.35f), 0.16f, 0.65f);
        for (int i = 0; i < 256; ++i) {
            float x = static_cast<float>(i) / 255.0f;
            if (x > 0.78f) x = 0.78f + (x - 0.78f) * 0.45f;   // gentle highlight soft-knee preserves detail in bright photos
            const int v = static_cast<int>(std::lround(std::clamp(x * sMax, 0.0f, 1.0f) * 255.0f));
            a_lut[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::clamp(v, 0, 255));
        }
    }
    std::string SlotPath(int a_i) { return std::format("textures\\Oculory\\live\\screen{}.dds", a_i); }

    RE::BSGeometry* Glass(RE::NiAVObject* a_slate, bool a_phone = false)
    {
        RE::BSGeometry* found = nullptr;
        if (!a_slate) return nullptr;
        const char* want = a_phone ? "picture" : "slatescreen";   // 2.1.5: EnaPoser's phone's screen panel
        RE::BSVisit::TraverseScenegraphGeometries(a_slate, [&](RE::BSGeometry* a_geom) {
            if (a_geom && Util::Lower(a_geom->name.c_str()) == want) {
                found = a_geom;
                return RE::BSVisit::BSVisitControl::kStop;
            }
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        return found;
    }

    // A new material on the glass alone with these textures (as Poses::ShowOnScreen does). Returns the glow texture it
    // took (null for a material without a glow map).
    // 2.1.8: a_slot 0 or more: that slot's own live texture (OwnSource) goes on it, over the files named here.
    RE::NiSourceTexture* OwnSource(int a_i, RE::NiSourceTexture* a_like);
    RE::NiSourceTexture* OwnWhite(RE::NiSourceTexture* a_like);
    RE::NiSourceTexture* Retexture(RE::BSGeometry* a_geom, const std::string& a_diffuse, const std::string& a_glow, float a_mult, float a_spec,
        const RE::NiColor& a_color, int a_slot = -1, const Panel* a_fit = nullptr)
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
        if (a_fit) for (int i = 0; i < 2; ++i) fresh->texCoordScale[i] = a_fit->scale, fresh->texCoordOffset[i] = a_fit->offset;
        const bool glow = material->GetFeature() == RE::BSShaderMaterial::Feature::kGlowMap;
        if (auto* set = RE::BSShaderTextureSet::Create()) {
            set->SetTexturePath(RE::BSTextureSet::Texture::kDiffuse, a_diffuse.c_str());
            set->SetTexturePath(RE::BSTextureSet::Texture::kNormal, "textures\\Oculory\\slate\\slate_screen_n.dds");
            if (glow) set->SetTexturePath(RE::BSTextureSet::Texture::kGlowMap, a_glow.c_str());
            fresh->OnLoadTextureSet(0, set);
        }
        // a hair's difference a slot (the glass does not shine, so nobody sees it): the engine may share one material
        // between two shapes whose materials are alike
        if (a_slot >= 0) fresh->specularPower = 200.0f + 0.25f * static_cast<float>(a_slot + 1);
        lighting->SetMaterial(fresh, true);
        lighting->SetupGeometry(a_geom);
        lighting->FinishSetupGeometry(a_geom);
        if (glow) {
            if (lighting->emissiveColor) *lighting->emissiveColor = a_color;
            lighting->emissiveMult = a_mult;
        }
        if (a_slot >= 0) {
            using Flag8 = RE::BSShaderProperty::EShaderPropertyFlag8;
            lighting->SetFlags(Flag8::kSpecular, false);
            lighting->SetFlags(Flag8::kReceiveShadows, false);
            lighting->SetFlags(Flag8::kCastShadows, false);
        }
        fresh->~BSLightingShaderMaterialBase();
        RE::MemoryManager::GetSingleton()->GetThreadScrapHeap()->Deallocate(fresh);
        if (!lighting->material) return nullptr;
        auto* now = static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material);
        auto* lit = glow ? static_cast<RE::BSLightingShaderMaterialGlowmap*>(now) : nullptr;
        if (a_slot >= 0) {   // 2.9.4: LUT-scaled OwnSource on diffuseTexture + neutral 1.0 OwnWhite on glowTexture (no pixel^2 blowout!)
            auto* like = lit && lit->glowTexture ? lit->glowTexture.get() : now->diffuseTexture.get();
            auto* own = OwnSource(a_slot, like);
            if (!own) return nullptr;
            now->diffuseTexture.reset(own);
            if (lit) {
                auto* white = OwnWhite(like);
                lit->glowTexture.reset(white ? white : own);
            }
            return own;
        }
        return now->diffuseTexture.get();
    }

    // 2.1.8: the live texture of a slot as the engine sees one: a texture object of Oculory's own, a copy of a loaded one
    // with our renderer texture in it, never freed and in none of the engine's lists. Until 2.1.7 a small placeholder file
    // was loaded for each slot and its renderer texture swapped; the log of a session with black screens shows two people's
    // screens fighting over one and the same texture, which is what the engine gives for a file it does not take: its
    // shared black one. Now no file has to load for a screen to show.
    bool ReadySlot(int a_i);
    bool ReadyWhite();
    RE::NiSourceTexture* OwnSource(int a_i, RE::NiSourceTexture* a_like)
    {
        static std::array<RE::NiSourceTexture*, kSlots> s_own{};
        auto& own = s_own[static_cast<std::size_t>(a_i)];
        if (own) return own;
        if (!a_like || !ReadySlot(a_i)) return nullptr;
        auto* mem = static_cast<std::byte*>(RE::malloc(sizeof(RE::NiSourceTexture)));
        if (!mem) return nullptr;
        std::memcpy(mem, reinterpret_cast<const std::byte*>(a_like), sizeof(RE::NiSourceTexture));
        auto* tex = reinterpret_cast<RE::NiSourceTexture*>(mem);
        tex->_refCount = 1;   // ours, for good
        ::new (static_cast<void*>(&tex->name)) RE::BSFixedString(SlotPath(a_i).c_str());
        tex->prev = tex->next = nullptr;
        tex->resourceStream = nullptr;
        tex->rendererTexture = &g_gpu[a_i].own;
        own = tex;
        return own;
    }

    // 2.9.4: Shared 1x1 neutral white (1.0, 1.0, 1.0, 1.0) NiSourceTexture for glowTexture so GlowColor == 1.0 everywhere.
    RE::NiSourceTexture* OwnWhite(RE::NiSourceTexture* a_like)
    {
        static RE::NiSourceTexture* s_white = nullptr;
        if (s_white) return s_white;
        if (!a_like || !ReadyWhite()) return nullptr;
        auto* mem = static_cast<std::byte*>(RE::malloc(sizeof(RE::NiSourceTexture)));
        if (!mem) return nullptr;
        std::memcpy(mem, reinterpret_cast<const std::byte*>(a_like), sizeof(RE::NiSourceTexture));
        auto* tex = reinterpret_cast<RE::NiSourceTexture*>(mem);
        tex->_refCount = 1;   // ours, for good
        ::new (static_cast<void*>(&tex->name)) RE::BSFixedString("textures\\Oculory\\live\\white.dds");
        tex->prev = tex->next = nullptr;
        tex->resourceStream = nullptr;
        tex->rendererTexture = &g_whiteGpu.own;
        s_white = tex;
        return s_white;
    }

    // 2.9.4: OwnSource now lives on diffuseTexture for both slate and EnaPoser phone panels.
    RE::NiSourceTexture* ScreenTex(RE::BSGeometry* a_geom, bool)
    {
        auto* lighting = a_geom ? a_geom->lightingShaderProp_cast() : nullptr;
        auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
        return material ? material->diffuseTexture.get() : nullptr;
    }

    // 2.1.5: EnaPoser's phone's panel measured from its vertices (positions and texture spots), once a shape: a plane
    // fitted to them, pos = a + u * b + v * c, and the part of the texture the panel shows. Game thread.
    Panel MeasurePanel(RE::BSGeometry* a_geom)
    {
        Panel p;
        auto* tri = a_geom ? a_geom->AsTriShape() : nullptr;
        if (!tri) return p;
        auto& rt = a_geom->GetGeometryRuntimeData();
        auto* rd = rt.rendererData;
        const std::uint32_t count = tri->GetTrishapeRuntimeData().vertexCount;
        if (!rd || !rd->rawVertexData || count < 3) return p;
        auto desc = rt.vertexDesc;
        if (!desc.HasFlag(RE::BSGraphics::Vertex::VF_VERTEX) || !desc.HasFlag(RE::BSGraphics::Vertex::VF_UV)) return p;
        const std::uint32_t size = desc.GetSize();
        const std::uint32_t uvAt = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_TEXCOORD0);
        const bool full = desc.HasFlag(RE::BSGraphics::Vertex::VF_FULLPREC);
        const auto half = [](std::uint16_t a_h) {
            const std::uint32_t sign = (a_h & 0x8000u) << 16, exp = (a_h >> 10) & 0x1Fu, man = a_h & 0x3FFu;
            std::uint32_t bits;
            if (exp == 0) bits = sign;   // tiny values as zero
            else if (exp == 31) bits = sign | 0x7F800000u | (man << 13);
            else bits = sign | ((exp + 112) << 23) | (man << 13);
            float f;
            std::memcpy(&f, &bits, 4);
            return f;
        };
        // least squares: x = a + b u + c v for each coordinate
        double su = 0, sv = 0, suu = 0, svv = 0, suv = 0, n = 0;
        double sx[3]{}, sux[3]{}, svx[3]{};
        float u0 = 9, v0 = 9, u1 = -9, v1 = -9;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint8_t* vtx = rd->rawVertexData + static_cast<std::size_t>(i) * size;
            float pos[3];
            if (full) std::memcpy(pos, vtx, 12);
            else {
                std::uint16_t h[3];
                std::memcpy(h, vtx, 6);
                for (int k = 0; k < 3; ++k) pos[k] = half(h[k]);
            }
            std::uint16_t uv[2];
            std::memcpy(uv, vtx + uvAt, 4);
            const float u = half(uv[0]), v = half(uv[1]);
            u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
            su += u, sv += v, suu += u * u, svv += v * v, suv += u * v, n += 1;
            for (int k = 0; k < 3; ++k) sx[k] += pos[k], sux[k] += u * pos[k], svx[k] += v * pos[k];
        }
        // solve [n su sv; su suu suv; sv suv svv] [a b c] = [sx sux svx]
        const double m[3][3] = { { n, su, sv }, { su, suu, suv }, { sv, suv, svv } };
        const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        if (std::fabs(det) < 1e-9 || u1 - u0 < 0.05f || v1 - v0 < 0.05f) return p;
        float out[3][3];
        for (int k = 0; k < 3; ++k) {
            const double r[3] = { sx[k], sux[k], svx[k] };
            for (int col = 0; col < 3; ++col) {
                double mm[3][3];
                for (int i = 0; i < 3; ++i) {
                    for (int j = 0; j < 3; ++j) mm[i][j] = j == col ? r[i] : m[i][j];
                }
                const double d = mm[0][0] * (mm[1][1] * mm[2][2] - mm[1][2] * mm[2][1]) - mm[0][1] * (mm[1][0] * mm[2][2] - mm[1][2] * mm[2][0]) +
                                 mm[0][2] * (mm[1][0] * mm[2][1] - mm[1][1] * mm[2][0]);
                out[col][k] = static_cast<float>(d / det);
            }
        }
        p.a = { out[0][0], out[0][1], out[0][2] }, p.b = { out[1][0], out[1][1], out[1][2] }, p.c = { out[2][0], out[2][1], out[2][2] };
        // 2.6.0: EnaPoser's panel shows 92% of a texture's width and goes round to its top again at the bottom: the material's
        // own offset and scale (Retexture) fit the picture to it, and from here on the panel is the whole texture.
        p.a = p.a + p.b * u0 + p.c * v0;
        p.b = p.b * (u1 - u0), p.c = p.c * (v1 - v0);
        p.scale = { 1.0f / (u1 - u0), 1.0f / (v1 - v0) }, p.offset = { -u0 * p.scale.x, -v0 * p.scale.y };
        // its face: u goes right and v down, so whoever reads it is on the side of v x u. (Until 2.5.0 this came out on the
        // back of the phone, and the finger worked from behind.)
        auto nrm = p.c.Cross(p.b);
        const float len = nrm.Length();
        if (len < 1e-6f) return p;
        nrm = nrm / len;
        p.normal = nrm;
        p.ok = true;
        const float wl = (p.b * (p.u1 - p.u0)).Length(), hl = (p.c * (p.v1 - p.v0)).Length();
        logger::info("Live screens: EnaPoser's phone panel: {} vertices, its texture u {:.2f}-{:.2f} v {:.2f}-{:.2f}, {:.2f} x {:.2f} units ({:.2f} wide to high; the screen is {:.2f})",
            count, p.u0, p.u1, p.v0, p.v1, wl, hl, hl > 0.0f ? wl / hl : 0.0f, 472.0f / 1024.0f);
        return p;
    }

    bool BindPhone(int a_i, const Candidate& a_w, RE::BSGeometry* a_glass, RE::BSLightingShaderProperty* a_lighting, RE::BSLightingShaderMaterialBase* a_material);

    // The slot's screen on this slate. Game thread.
    bool Bind(int a_i, const Candidate& a_w)
    {
        auto* glass = Glass(a_w.slate.get(), a_w.phone);
        auto* lighting = glass ? glass->lightingShaderProp_cast() : nullptr;
        auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
        if (!material) return false;
        if (a_w.phone) return BindPhone(a_i, a_w, glass, lighting, material);
        if (material->GetFeature() != RE::BSShaderMaterial::Feature::kGlowMap) return false;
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
        const float bright = LiveBrightSetting();
        b.lastBright = bright;
        {
            std::scoped_lock glock(g_gpuMx);
            g_gpu[a_i].phone = false;
        }
        // 2.9.4: LUT-scaled OwnSource on diffuse + neutral white OwnWhite on glow (specular = 0, no photo blowout)
        auto* tex = Retexture(glass, "textures\\Oculory\\slate\\slate_screen_g.dds", "textures\\Oculory\\slate\\slate_screen_g.dds", LiveEmissiveMult(bright), 0.0f, { 1.0f, 1.0f, 1.0f }, a_i);
        if (!tex) {
            b = {};
            return false;
        }
        g_keep[a_i].reset(tex);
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
            s.key = a_w.key, s.name = a_w.name;
            s.intro = a_w.outFor < 1.2f && Flag("wcLiveIntro", true);
            s.phone = false;
            s.panel = {};
            s.glass.reset(glass);
            s.taken = 0;
        }
        g_wake.notify_all();
        return true;
    }

    // 2.1.5: the slot's screen on EnaPoser's phone: its "Picture" panel takes the frames as its colour (it has no glow
    // map), measured from its vertices so the picture fits it and the fingertip lands where the screen has it.
    bool BindPhone(int a_i, const Candidate& a_w, RE::BSGeometry* a_glass, RE::BSLightingShaderProperty* a_lighting, RE::BSLightingShaderMaterialBase* a_material)
    {
        auto panel = MeasurePanel(a_glass);
        if (!panel.ok) {
            static bool said = false;
            if (!said) {
                said = true;
                logger::info("Live screens: EnaPoser's phone panel could not be measured (its vertices are not readable); the phone keeps its picture");
            }
            return false;
        }
        auto& b = g_bound[a_i];
        b = {};
        b.fid = a_w.fid;
        b.slate = a_w.slate;
        b.glass.reset(a_glass);
        b.phone = true;
        if (auto* set = a_material->textureSet.get()) {
            const char* d = set->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);
            b.diffuse = d ? d : "";
        }
        b.mult = a_lighting->emissiveMult;
        b.spec = a_material->specularColorScale;
        if (a_lighting->emissiveColor) b.color = *a_lighting->emissiveColor;
        b.glowFeature = false;
        b.since = Clock::now();
        b.lastBright = LiveBrightSetting();
        {
            std::scoped_lock glock(g_gpuMx);
            g_gpu[a_i].phone = true;
        }
        auto* tex = Retexture(a_glass, "textures\\Oculory\\slate\\slate_screen_g.dds", {}, b.mult, 0.0f, b.color, a_i, &panel);
        if (!tex) {
            b = {};
            return false;
        }
        g_keep[a_i].reset(tex);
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
            s.key = a_w.key, s.name = a_w.name;
            s.intro = a_w.outFor < 1.2f && Flag("wcLiveIntro", true);
            s.phone = true;
            s.panel = panel;
            s.glass.reset(a_glass);
            s.taken = 0;
        }
        g_wake.notify_all();
        return true;
    }

    // The slot lets go: the glass as it was. Game thread.
    void Unbind(int a_i)
    {
        auto& b = g_bound[a_i];
        if (b.glass && b.glowFeature) Retexture(b.glass.get(), b.diffuse, b.glow, b.mult, b.spec, b.color);
        else if (b.glass && b.phone && !b.diffuse.empty()) Retexture(b.glass.get(), b.diffuse, {}, b.mult, b.spec, b.color);   // 2.1.5
        b = {};
        std::scoped_lock lock(g_mx);
        auto& s = g_shared[a_i];
        s.active = false;
        ++s.gen;
        s.fid = 0;
        s.slate.reset();
        s.glass.reset();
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

    // Words as the screen shows them: the marks left out (2.6.6), emojis of the player's own by their signs (2.7.1).
    std::string Shown(const std::string& a_text) { return Emojis::Signs(MarkCore::Strip(a_text)); }
    void OwnEmojis(Live::Fonts& a_fonts, std::uint32_t& a_seen)   // the worker: their pictures, again after a change
    {
        const auto now = Emojis::Version();
        if (now == a_seen) return;
        a_seen = now;
        Images read;
        const auto all = Emojis::AllSigns();
        const int side = all.size() > 150 ? 64 : 128;   // 2.8.0: there may be a thousand: smaller then, a line's height is less
        for (const auto& [sign, file] : all) {
            if (const auto img = read.Get(file, side)) a_fonts.Picture(sign, *img);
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

    using Roles = std::unordered_map<std::string, std::string>;
    std::shared_ptr<const Live::Image> FaceOf(const std::string& a_who, const Roles& a_roles, Images& a_images)
    {
        const auto it = a_roles.find(Util::Lower(a_who));
        const auto av = Pictures::AvatarOf(a_who, it == a_roles.end() ? std::string{} : it->second);
        return av.empty() ? nullptr : a_images.Get(Hosts::Root() / std::filesystem::path(av), 128);
    }
    // A post of World's as a screen draws it. Worker thread.
    Live::Post PostOf(const WorldChat::FeedPost& a_f, const Roles& a_roles, Images& a_images, const std::string& a_player)
    {
        Live::Post p;
        p.id = a_f.id;
        p.who = a_f.player ? (a_player.empty() ? std::string("You") : a_player) : a_f.who;
        p.type = a_f.type;
        p.text = Shown(a_f.text);
        p.time = Age(a_f.ms);
        p.likes = a_f.likes, p.dislikes = a_f.dislikes;
        for (const auto& [e, n] : a_f.emoji) p.reactions.emplace_back(Emojis::Signs(e), n);
        if (a_f.boosts > 0) p.reactions.emplace_back("\u2728", a_f.boosts);
        if (a_f.who.empty() && !a_f.player) {   // the Network's own line
            p.nameColor = a_f.type == "hardcore" ? 0xE0483C : 0xC9A35A;
            if (a_f.type == "news") p.avatar = a_images.Get(Hosts::Root() / L"avatars" / L"emblem_news.png", 128);
        } else {
            p.nameColor = ParseColor(Flare::ColorOf(p.who));
            p.avatar = FaceOf(p.who, a_roles, a_images);
        }
        if (!a_f.reText.empty()) {   // 2.7.1: what it answers, over it
            p.reWho = a_f.reWho.empty() ? std::string("The Network") : a_f.reWho;
            p.reText = Shown(a_f.reText);
            p.reColor = a_f.reWho.empty() ? 0xC9A35A : ParseColor(Flare::ColorOf(a_f.reWho));
            if (!a_f.reWho.empty()) p.reAvatar = FaceOf(a_f.reWho, a_roles, a_images);
        }
        if (!a_f.pic.empty()) {
            const auto pictures = Pictures::FolderFs();
            p.picture = a_images.Get(Pictures::SmallOrFull(a_f.pic), 480);
            if (!p.picture && a_f.id) p.picture = a_images.Get(pictures / L"posted" / std::filesystem::path(std::format("{}_{}", a_f.id, a_f.pic)), 480);
        }
        return p;
    }
    Roles RolesNow()
    {
        Roles roles;
        for (const auto& p : WorldChat::Network()) roles[Util::Lower(p.name)] = p.role;
        return roles;
    }

    // The feed as it is now: World chat's newest posts with their writers' avatars and pictures. Worker thread.
    constexpr std::size_t kPosts = 60;   // 2.7.1: as far up as anybody reads (24 before: they came to the end in two swipes)
    std::vector<Live::Post> BuildPosts(Images& a_images)
    {
        std::string player;
        {
            std::scoped_lock lock(g_mx);
            player = g_player;
        }
        const auto roles = RolesNow();
        std::vector<Live::Post> out;
        for (const auto& f : WorldChat::Recent(kPosts)) out.push_back(PostOf(f, roles, a_images, player));
        return out;
    }

    // 2.7.1: the chat on the screens in the face and with the avatars the chatbox has it in (Appearance).
    void AsChatbox(Live::Fonts& a_fonts, Live::Device& a_dev)
    {
        const auto page = Config::PageSettings();
        const auto part = [](const json& a_j, const char* a_k) { return a_j.is_object() && a_j.contains(a_k) && a_j[a_k].is_object() ? a_j[a_k] : json::object(); };
        const auto style = part(page, "style");
        const auto own = part(part(page, "styles"), "general");
        const auto font = Util::JStr(own, "font").empty() ? Util::JStr(style, "font") : Util::JStr(own, "font");
        static const auto s_windows = [] {
            wchar_t dir[MAX_PATH]{};
            const auto n = ::GetWindowsDirectoryW(dir, MAX_PATH);
            return std::filesystem::path(n ? std::wstring(dir, n) : std::wstring(L"C:\\Windows")) / L"Fonts";
        }();
        const auto file = font == "sans" ? s_windows / L"bahnschrift.ttf" : font == "book" ? Hosts::Root() / L"fonts" / L"EBGaramond-Regular.ttf" : s_windows / L"georgia.ttf";
        std::error_code ec;
        std::string path;
        Util::Safely("Live screens: the chat's face", [&] {
            if (std::filesystem::is_regular_file(file, ec)) path = file.string();   // a path this code page cannot say: the text face instead
        });
        a_fonts.Reading(path);
        const auto size = style.contains("avatarSize") && style["avatarSize"].is_number() ? style["avatarSize"].get<float>() : 200.0f;
        a_dev.Avatars(std::clamp(size, 50.0f, 300.0f) / 100.0f);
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
        std::uint64_t noticesSeen = 0;
    };

    // ---- 2.1.5: an activity's data, gathered on the worker -----------------------------------------------------------
    std::uint32_t KindColor(const std::string& a_kind, const std::string& a_style)
    {
        static const std::pair<const char*, std::uint32_t> styles[] = { { "ember", 0xFF8A3C }, { "frost", 0x8AD8FF }, { "verdant", 0x7BE07B }, { "gold", 0xF0C060 },
            { "blood", 0xE0483C }, { "void", 0xB39DFF }, { "royal", 0x6A8CFF }, { "rose", 0xF2A6C8 } };
        for (const auto& [k, c] : styles) {
            if (a_style.find(k) != std::string::npos) return c;
        }
        if (a_kind == "frame") return 0xF0C060;
        if (a_kind == "badge") return 0xF2A6C8;
        if (a_kind == "adorn") return 0xD8A050;
        if (a_kind == "filter") return 0xC0A080;
        if (a_kind == "emoji") return 0xF5D76E;
        return 0x5AD8FF;
    }

    // The shop as their device shows it: a dozen of the catalogue (what they buy among them), their points.
    void FillShop(Live::Activity& a_act, const std::string& a_name, const std::string& a_bought)
    {
        const auto cat = Shop::Catalog();
        const auto items = cat.is_object() ? cat.value("items", json::array()) : json::array();
        std::vector<Live::ShopItem> all;
        int bought = -1;
        for (const auto& it : items) {
            if (!it.is_object()) continue;
            Live::ShopItem si;
            si.name = it.value("name", std::string{});
            si.kind = it.value("kind", std::string{});
            si.desc = it.value("desc", std::string{});
            si.price = it.value("price", 0);
            si.color = KindColor(si.kind, it.value("style", std::string{}));
            if (si.name.empty()) continue;
            if (!a_bought.empty() && si.name == a_bought) bought = static_cast<int>(all.size());
            all.push_back(std::move(si));
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::vector<int> order(all.size());
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
        std::shuffle(order.begin(), order.end(), rng);
        if (order.size() > 12) order.resize(12);
        if (bought >= 0 && std::find(order.begin(), order.end(), bought) == order.end()) order[std::uniform_int_distribution<std::size_t>(0, order.size() - 1)(rng)] = bought;
        for (const int i : order) {
            if (i == bought) a_act.bought = static_cast<int>(a_act.items.size());
            a_act.items.push_back(all[static_cast<std::size_t>(i)]);
        }
        a_act.points = Shop::PointsOf(a_name);
        if (a_act.bought >= 0) a_act.points += a_act.items[static_cast<std::size_t>(a_act.bought)].price;   // what they had before it
    }

    // A SkyBook page: who they are, their pictures (newest first, a dozen at most), their posts.
    void FillPerson(Live::Activity& a_act, const std::string& a_whose, Images& a_images)
    {
        auto& per = a_act.person;
        const auto j = WorldChat::Profile(a_whose);
        per.name = j.value("name", a_whose);
        per.role = j.value("title", j.value("role", std::string{}));
        per.color = ParseColor(j.value("color", std::string{}));
        per.tier = j.value("tierName", std::string{});
        per.renown = j.value("renown", 0);
        if (const auto b = j.value("badge", std::string{}); !b.empty()) {
            const auto cat = Flare::BadgeCatalog();
            per.badge = cat.contains(b) ? cat[b].value("label", b) : b;
        }
        if (const auto av = j.value("avatar", std::string{}); !av.empty()) per.avatar = a_images.Get(Hosts::Root() / std::filesystem::path(av), 200);
        if (const auto fr = j.value("friends", json{}); fr.is_object()) per.friends = fr.value("count", 0);
        for (const auto& p : j.value("posts", json::array())) {
            if (per.posts.size() >= 4 || !p.is_object()) break;
            Live::Post q;
            q.id = 0xFF000000u + static_cast<std::uint32_t>(per.posts.size());
            q.who = per.name, q.type = p.value("type", std::string("chat")), q.text = Shown(p.value("text", std::string{}));
            q.nameColor = per.color, q.avatar = per.avatar;
            if (!q.text.empty()) per.posts.push_back(std::move(q));
        }
        for (const auto& pic : Eyes::Of(per.name)) {
            if (per.pictures.size() >= 12) break;
            if (auto img = a_images.Get(Pictures::SmallOrFull(pic.file), 320)) per.pictures.push_back(img);
        }
    }
    void Worker()
    {
        Live::Fonts fonts;
        std::uint32_t emojisSeen = 0;
        bool fontsTried = false, fontsOk = false;
        Live::Device dev;
        bool curHigh = HighResSetting();
        int curW = curHigh ? (kW * 2) : kW;
        int curH = curHigh ? (kH * 2) : kH;
        int curTexW = curHigh ? (kTexW * 2) : kTexW;
        int curTexH = curHigh ? (kTexH * 2) : kTexH;
        dev.Size(curW, curH);
        Images images;
        Work work[kSlots];
        std::array<std::uint64_t, kSlots> prevHash{};
        Live::Canvas placed(curW, curH);   // a frame put where the phone's panel shows it
        std::uint32_t seed = static_cast<std::uint32_t>(Clock::now().time_since_epoch().count());
        const auto nextSeed = [&]() {
            seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
            return seed;
        };
        std::shared_ptr<Live::Feed> latest;
        // a program for an activity, from where the finger and the feed of the one before are at a_local
        const auto make = [&](const Episode* a_prev, float a_local, Live::Activity a_act) {
            AsChatbox(fonts, dev);
            auto feed = std::make_shared<Live::Feed>();
            feed->AsChat();
            if (latest) feed->From(*latest);   // 2.7.1: the posts drawn already, for any screen
            feed->Set(BuildPosts(images));
            dev.Lay(fonts, *feed);
            latest = feed;
            float hx = -1, hy = -1, scroll0 = 0, arrive = 0;
            if (a_prev) {
                const auto& pp = a_prev->program;
                const float at = std::clamp(a_local, 0.0f, pp.Length());
                const auto f = pp.FingerAt(at);
                const float sx = static_cast<float>(curW) / std::max(1, a_prev->w);
                const float sy = static_cast<float>(curH) / std::max(1, a_prev->h);
                hx = f.x * sx, hy = f.y * sy;
                const int span = pp.SpanAt(at);
                if (!pp.Spans().empty() && pp.Spans()[static_cast<std::size_t>(span)].page <= Live::Page::Compose && pp.Spans()[static_cast<std::size_t>(span)].page >= Live::Page::Feed) {
                    // new posts under the others: what they were reading stays where it was; at the newest, they see them come in
                    if (auto* was = pp.FeedOf(at); was && !was->Posts().empty()) std::tie(scroll0, arrive) = feed->Follow(*was, pp.ChatScroll(span, at), dev.View().h);
                }
            }
            auto ep = std::make_shared<Episode>();
            ep->w = curW, ep->h = curH;
            a_act.crispScroll = CrispScrollSetting();
            ep->program = Live::Program::Build(fonts, dev, feed, a_act, nextSeed(), hx, hy, scroll0, arrive);
            return ep;
        };
        for (;;) {
            bool any = false;
            Util::Safely("Live screens: the worker", [&] {
                const bool wantHigh = HighResSetting();
                if (wantHigh != curHigh) {
                    curHigh = wantHigh;
                    curW = curHigh ? (kW * 2) : kW;
                    curH = curHigh ? (kH * 2) : kH;
                    curTexW = curHigh ? (kTexW * 2) : kTexW;
                    curTexH = curHigh ? (kTexH * 2) : kTexH;
                    dev.Size(curW, curH);
                    placed = Live::Canvas(curW, curH);
                    latest.reset();
                    prevHash.fill(0);
                    std::scoped_lock lock(g_mx);
                    for (auto& s : g_shared) {
                        if (s.active) {
                            s.cur.reset();
                            s.next.reset();
                        }
                    }
                }
                for (int i = 0; i < kSlots; ++i) {
                    std::uint32_t gen;
                    bool active, needFirst, needNext, intro, phone;
                    int fps;
                    double epoch;
                    std::shared_ptr<Episode> cur;
                    std::string key, name;
                    std::uint64_t taken;
                    Panel panel;
                    float curStart;
                    {
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        active = s.active, gen = s.gen, fps = s.fps, epoch = s.epoch;
                        needFirst = active && !s.cur;
                        const float t = static_cast<float>(ClockNow() - epoch);
                        needNext = active && s.cur && !s.next && t > s.curStart + s.cur->program.Length() - 4.0f;
                        cur = s.cur, key = s.key, name = s.name, taken = s.taken, intro = s.intro, phone = s.phone, panel = s.panel, curStart = s.curStart;
                    }
                    if (!active) continue;
                    any = true;
                    if (!fontsTried) {
                        fontsTried = true;
                        fontsOk = LoadFonts(fonts);
                        g_fontsMissing = !fontsOk;
                    }
                    if (!fontsOk) continue;
                    OwnEmojis(fonts, emojisSeen);   // 2.7.1
                    auto& w = work[i];
                    if (w.gen != gen) w = { gen, 0.0, 0 };
                    dev.owner = name;
                    // 2.1.5: what they do now: the newest activity of theirs not made into a program yet
                    std::optional<Pending> pend;
                    std::vector<Live::Notice> notices;
                    {
                        std::scoped_lock lock(g_pendMx);
                        const double now = ClockNow();
                        std::erase_if(g_pending, [&](const Pending& p) { return now - p.at > 20.0; });
                        std::erase_if(g_noticesIn, [&](const NoticeIn& n) { return now - n.at > 10.0; });
                        // one still under way (a screen that came on after it began shows the rest of it)
                        for (const auto& p : g_pending) {
                            if (p.key == key && p.serial > taken && now - p.at < std::max(1.0, static_cast<double>(p.act.seconds) - 0.5)) pend = p;
                        }
                        for (const auto& n : g_noticesIn) {
                            if (n.key == key && static_cast<std::uint64_t>(n.at * 1000.0) > w.noticesSeen) notices.push_back(n.n), w.noticesSeen = static_cast<std::uint64_t>(n.at * 1000.0);
                        }
                    }
                    if (pend) {
                        auto act = pend->act;
                        std::string player;
                        {
                            std::scoped_lock lock(g_mx);
                            player = g_player;
                        }
                        switch (act.kind) {
                        case Live::Activity::Kind::Write:
                            if (!pend->picture.empty()) act.picture = images.Get(Pictures::SmallOrFull(pend->picture), 480);
                            break;
                        case Live::Activity::Kind::React:
                            if (const auto fp = WorldChat::PostById(act.post)) act.target = PostOf(*fp, RolesNow(), images, player);
                            break;
                        case Live::Activity::Kind::Shop: FillShop(act, name, pend->bought); break;
                        case Live::Activity::Kind::Profile: FillPerson(act, pend->whose.empty() ? name : pend->whose, images); break;
                        case Live::Activity::Kind::Watch:
                        case Live::Activity::Kind::Show:
                            if (!pend->picture.empty()) {
                                std::filesystem::path fp(pend->picture);
                                if (!fp.is_absolute()) fp = Pictures::SmallOrFull(pend->picture);
                                act.picture = images.Get(fp, 480);
                            }
                            if (act.showKind == "post" && act.post) {
                                if (const auto fp = WorldChat::PostById(act.post)) {
                                    act.target = PostOf(*fp, RolesNow(), images, player);
                                    if (!act.picture && act.target.picture) act.picture = act.target.picture;
                                }
                            } else if (act.showKind == "profile") {
                                FillPerson(act, pend->whose.empty() ? name : pend->whose, images);
                            } else if (act.showKind == "shop") {
                                FillShop(act, name, pend->bought);
                                if (act.bought >= 0 && act.bought < static_cast<int>(act.items.size())) {
                                    auto picked = act.items[static_cast<std::size_t>(act.bought)];
                                    act.items = { std::move(picked) };
                                }
                            }
                            break;
                        default: break;
                        }
                        act.intro = intro && !cur;
                        // the age of the activity is taken off its time (the post goes out when it was asked to)
                        act.seconds = std::max(0.8f, act.seconds - static_cast<float>(ClockNow() - pend->at));
                        const float local = cur ? static_cast<float>(ClockNow() - epoch) - curStart : 0.0f;
                        auto ep = make(cur.get(), local, act);
                        ++g_programs;
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        if (s.gen == gen) {
                            s.cur = std::move(ep);
                            s.curStart = static_cast<float>(ClockNow() - s.epoch);
                            s.next.reset();
                            s.taken = pend->serial;
                            s.intro = false;
                            cur = s.cur;
                        }
                    } else if (needFirst || needNext) {
                        Live::Activity act;
                        act.kind = Live::Activity::Kind::Scroll;
                        act.seconds = kScriptSeconds;
                        act.intro = needFirst && intro;
                        const float local = cur ? cur->program.Length() : 0.0f;
                        auto ep = make(needFirst ? nullptr : cur.get(), local, act);
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        if (s.gen == gen) {
                            if (!s.cur) {
                                s.cur = std::move(ep);
                                s.curStart = static_cast<float>(ClockNow() - s.epoch);
                                s.intro = false;
                            } else if (!s.next) {
                                s.next = std::move(ep);
                            }
                        }
                    }
                    // banners: on the program showing now, from now (the worker alone reads them)
                    if (!notices.empty()) {
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        if (s.gen == gen && s.cur) {
                            const float local = static_cast<float>(ClockNow() - s.epoch) - s.curStart;
                            for (auto& n : notices) {
                                n.at = local + 0.15f;
                                s.cur->program.Notices().push_back(std::move(n));
                            }
                        }
                    }
                    const double now = ClockNow();
                    if (now < w.nextFrame) continue;
                    float local = 0.0f;
                    std::shared_ptr<Episode> ep;
                    std::string time, date;
                    {
                        std::scoped_lock lock(g_mx);
                        auto& s = g_shared[i];
                        if (s.gen != gen) continue;
                        ep = At(s, static_cast<float>(now - s.epoch) + kLead, local);
                        time = g_statusTime;
                        date = g_statusDate;
                    }
                    if (!ep) continue;
                    dev.Status().time = time;
                    dev.date = date;
                    const auto* img = &dev.Render(fonts, ep->program, local);
                    // the phone's panel shows part of its texture: the frame goes into that part
                    if (phone && panel.ok && (panel.u0 > 0.01f || panel.v0 > 0.01f || panel.u1 < 0.99f || panel.v1 < 0.99f)) {
                        placed.NoClip();
                        placed.Clear(Live::Hex(0x000000));
                        placed.Draw(*img, { panel.u0 * curW, panel.v0 * curH, (panel.u1 - panel.u0) * curW, (panel.v1 - panel.v0) * curH });
                        img = &placed.Img();
                    }
                    w.nextFrame = now + 1.0 / std::max(1, fps);
                    // 2.9.9: Fast sampled FNV-1a frame fingerprint — skip redundant resample & GPU mipmap uploads on static frames!
                    std::uint64_t fHash = 14695981039346656037ull ^ (static_cast<std::uint64_t>(curTexW) << 32) ^ static_cast<std::uint64_t>(curTexH);
                    {
                        const auto* p = img->px.data();
                        const std::size_t total = img->px.size();
                        for (std::size_t off = 0; off + 3 < total; off += 64) {
                            const std::uint32_t v = static_cast<std::uint32_t>(p[off]) | (static_cast<std::uint32_t>(p[off + 1]) << 8) | (static_cast<std::uint32_t>(p[off + 2]) << 16);
                            fHash ^= v;
                            fHash *= 1099511628211ull;
                        }
                    }
                    if (fHash == prevHash[i]) {
                        std::scoped_lock lock(g_gpuMx);
                        if (g_gpu[i].ready && g_gpu[i].texW == curTexW && g_gpu[i].texH == curTexH) continue;
                    }
                    prevHash[i] = fHash;
                    std::scoped_lock lock(g_gpuMx);
                    auto& g = g_gpu[i];
                    {   // 2.1.6: lift dark UI shades against game tone mapping; 2.8.7/2.9.9: resample curW x curH -> POT curTexW x curTexH for clean GPU mips & DLSS 5 NR
                        static const auto kLift = [] {
                            std::array<std::uint8_t, 256> t{};
                            for (int v = 0; v < 256; ++v) t[static_cast<std::size_t>(v)] = static_cast<std::uint8_t>(std::lround(255.0 * std::pow(v / 255.0, 0.72)));
                            return t;
                        }();
                        static const auto buildMap = [](int a_srcW, int a_dstW) {
                            std::vector<std::pair<int, std::uint16_t>> m(static_cast<std::size_t>(a_dstW));
                            for (int x = 0; x < a_dstW; ++x) {
                                const float sx = (static_cast<float>(x) + 0.5f) * static_cast<float>(a_srcW) / static_cast<float>(a_dstW) - 0.5f;
                                const int x0 = std::clamp(static_cast<int>(std::floor(sx)), 0, a_srcW - 1);
                                const float f = std::clamp(sx - static_cast<float>(x0), 0.0f, 1.0f);
                                m[static_cast<std::size_t>(x)] = { x0, static_cast<std::uint16_t>(std::lround(f * 256.0f)) };
                            }
                            return m;
                        };
                        static const auto kMapStd = buildMap(kW, kTexW);
                        static const auto kMapHi = buildMap(kW * 2, kTexW * 2);
                        const auto& xMap = curHigh ? kMapHi : kMapStd;
                        const int srcW = img->w, srcH = img->h;
                        if (srcW <= 0 || srcH <= 0 || img->px.size() < static_cast<std::size_t>(srcW) * srcH * 4) continue;
                        g.frameW = curTexW;
                        g.frameH = curTexH;
                        g.frame.assign(static_cast<std::size_t>(curTexW) * curTexH * 4, 255);
                        const auto* src = img->px.data();
                        auto* dst = g.frame.data();
                        std::uint64_t sum = 0, n = 0;
                        const int copyH = std::min(srcH, curTexH);
                        for (int y = 0; y < copyH; ++y) {
                            const auto* srow = src + static_cast<std::size_t>(y) * srcW * 4;
                            auto* drow = dst + static_cast<std::size_t>(y) * curTexW * 4;
                            for (int x = 0; x < curTexW; ++x) {
                                const auto [rawX0, w1] = xMap[static_cast<std::size_t>(x)];
                                const int x0 = std::min(rawX0, srcW - 1);
                                const int x1 = std::min(x0 + 1, srcW - 1);
                                const std::uint32_t w0 = 256u - w1;
                                const auto* p0 = srow + x0 * 4;
                                const auto* p1 = srow + x1 * 4;
                                auto* o = drow + x * 4;
                                o[0] = kLift[(p0[0] * w0 + p1[0] * w1 + 128u) >> 8];
                                o[1] = kLift[(p0[1] * w0 + p1[1] * w1 + 128u) >> 8];
                                o[2] = kLift[(p0[2] * w0 + p1[2] * w1 + 128u) >> 8];
                                o[3] = 255;
                            }
                            if ((y & 15) == 0) {
                                for (int x = 0; x < curTexW; x += 16, ++n) sum += drow[x * 4] + drow[x * 4 + 1] + drow[x * 4 + 2];
                            }
                        }
                        g.meanCpu = n ? static_cast<int>(sum / (3 * n)) : 0;
                    }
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

    // Our texture for a slot (main thread): power-of-two 512x1024 or 1024x2048, with full GPU mip chain.
    std::uint8_t MipCount(int a_w, int a_h)
    {
        int m = std::max(a_w, a_h), levels = 1;
        while (m > 1) { m >>= 1; ++levels; }
        return static_cast<std::uint8_t>(levels);
    }
    bool MakeTexture(W::ID3D11Device* a_dev, Gpu& a_g, int a_w = 0, int a_h = 0)
    {
        const int wantW = a_w > 0 ? a_w : (HighResSetting() ? kTexW * 2 : kTexW);
        const int wantH = a_h > 0 ? a_h : (HighResSetting() ? kTexH * 2 : kTexH);
        if (a_g.tex && a_g.texW == wantW && a_g.texH == wantH) return true;
        if (a_g.failed) return false;
        W::D3D11_TEXTURE2D_DESC d{};
        d.width = static_cast<std::uint32_t>(wantW), d.height = static_cast<std::uint32_t>(wantH);
        d.mipLevels = 0;   // the full chain
        d.arraySize = 1;
        d.format = W::DXGI_FORMAT_R8G8B8A8_UNORM;
        d.sampleDesc.count = 1;
        d.usage = W::D3D11_USAGE_DEFAULT;
        d.bindFlags = W::D3D11_BIND_SHADER_RESOURCE | W::D3D11_BIND_RENDER_TARGET;
        d.miscFlags = W::D3D11_RESOURCE_MISC_GENERATE_MIPS;
        W::ID3D11Texture2D* newTex = nullptr;
        if (a_dev->CreateTexture2D(&d, nullptr, &newTex) < 0 || !newTex) {
            a_g.failed = true;
            logger::warn("Live screens: a screen's texture could not be made");
            return false;
        }
        W::D3D11_SHADER_RESOURCE_VIEW_DESC v{};
        v.format = d.format;
        v.viewDimension = W::D3D11_SRV_DIMENSION_TEXTURE2D;
        v.texture2D.mostDetailedMip = 0;
        v.texture2D.mipLevels = static_cast<std::uint32_t>(-1);
        W::ID3D11ShaderResourceView* newSrv = nullptr;
        if (a_dev->CreateShaderResourceView(newTex, &v, &newSrv) < 0 || !newSrv) {
            newTex->Release();
            a_g.failed = true;
            logger::warn("Live screens: a screen's texture view could not be made");
            return false;
        }
        // Keep recently retired textures alive briefly so in-flight GPU frames never sample a freed resource on live resolution switch.
        static std::vector<std::pair<W::ID3D11Texture2D*, W::ID3D11ShaderResourceView*>> s_retired;
        if (a_g.tex || a_g.srv) {
            s_retired.emplace_back(a_g.tex, a_g.srv);
            while (s_retired.size() > 16) {
                if (s_retired.front().second) s_retired.front().second->Release();
                if (s_retired.front().first) s_retired.front().first->Release();
                s_retired.erase(s_retired.begin());
            }
            a_g.ready = false;
        }
        a_g.tex = newTex;
        a_g.srv = newSrv;
        a_g.texW = wantW;
        a_g.texH = wantH;
        a_g.own.texture = reinterpret_cast<::ID3D11Resource*>(a_g.tex);
        a_g.own.resourceView = reinterpret_cast<::ID3D11ShaderResourceView*>(a_g.srv);
        a_g.own.width = static_cast<std::uint16_t>(wantW);
        a_g.own.height = static_cast<std::uint16_t>(wantH);
        a_g.own.mips = MipCount(wantW, wantH);
        a_g.own.format = 28;        // DXGI_FORMAT_R8G8B8A8_UNORM
        a_g.own.refCount = 1 << 20; // never the engine's to free
        return true;
    }
    // Main thread, before a slot's texture goes on a glass: made, and the dark of a screen just waking until the first frame.
    bool ReadySlot(int a_i)
    {
        auto* rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        auto* dev = rd ? rd->forwarder : nullptr;
        auto* ctx = rd ? rd->context : nullptr;
        if (!dev || !ctx) return false;
        std::scoped_lock lock(g_gpuMx);
        auto& g = g_gpu[a_i];
        if (g.own.resourceView) return true;
        if (!MakeTexture(dev, g)) return false;
        const int tw = g.texW, th = g.texH;
        std::vector<std::uint8_t> dark(static_cast<std::size_t>(tw) * th * 4, 255);
        for (std::size_t k = 0; k + 3 < dark.size(); k += 4) dark[k] = 14, dark[k + 1] = 24, dark[k + 2] = 32;
        ctx->UpdateSubresource(g.tex, 0, nullptr, dark.data(), static_cast<std::uint32_t>(tw * 4), 0);
        ctx->GenerateMips(g.srv);
        return true;
    }
    // 2.9.4: Main thread: create shared 1x1 solid white (255,255,255,255) texture for glowTexture.
    bool ReadyWhite()
    {
        if (g_whiteGpu.own.resourceView) return true;
        if (g_whiteGpu.failed) return false;
        auto* rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        auto* dev = rd ? rd->forwarder : nullptr;
        auto* ctx = rd ? rd->context : nullptr;
        if (!dev || !ctx) return false;
        W::D3D11_TEXTURE2D_DESC d{};
        d.width = 1, d.height = 1, d.mipLevels = 1, d.arraySize = 1;
        d.format = W::DXGI_FORMAT_R8G8B8A8_UNORM;
        d.sampleDesc.count = 1;
        d.usage = W::D3D11_USAGE_DEFAULT;
        d.bindFlags = W::D3D11_BIND_SHADER_RESOURCE;
        if (dev->CreateTexture2D(&d, nullptr, &g_whiteGpu.tex) < 0 || !g_whiteGpu.tex) {
            g_whiteGpu.failed = true;
            return false;
        }
        W::D3D11_SHADER_RESOURCE_VIEW_DESC v{};
        v.format = d.format;
        v.viewDimension = W::D3D11_SRV_DIMENSION_TEXTURE2D;
        v.texture2D.mostDetailedMip = 0;
        v.texture2D.mipLevels = 1;
        if (dev->CreateShaderResourceView(g_whiteGpu.tex, &v, &g_whiteGpu.srv) < 0 || !g_whiteGpu.srv) {
            g_whiteGpu.tex->Release();
            g_whiteGpu.tex = nullptr;
            g_whiteGpu.failed = true;
            return false;
        }
        const std::uint8_t px[4] = { 255, 255, 255, 255 };
        ctx->UpdateSubresource(g_whiteGpu.tex, 0, nullptr, px, 4, 0);
        g_whiteGpu.own = {};
        g_whiteGpu.own.texture = reinterpret_cast<::ID3D11Resource*>(g_whiteGpu.tex);
        g_whiteGpu.own.resourceView = reinterpret_cast<::ID3D11ShaderResourceView*>(g_whiteGpu.srv);
        g_whiteGpu.own.width = 1, g_whiteGpu.own.height = 1, g_whiteGpu.own.mips = 1, g_whiteGpu.own.format = 28;
        g_whiteGpu.own.refCount = 1 << 20;
        return true;
    }
    // The fresh frames into the screens' textures, on the game's main thread between its frames (where it uses the
    // device context itself), at most three a call; each has its own picture from its first frame on.
    void Upload()
    {
        auto* rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        auto* dev = rd ? rd->forwarder : nullptr;
        auto* ctx = rd ? rd->context : nullptr;
        if (!dev || !ctx) return;
        const float bright = LiveBrightSetting();
        std::array<std::uint8_t, 256> lutSlate{}, lutPhone{};
        BuildScreenLut(lutSlate, bright, false);
        BuildScreenLut(lutPhone, bright, true);
        std::scoped_lock lock(g_gpuMx);
        int uploads = 0;
        for (auto& g : g_gpu) {
            if (!g.fresh || uploads >= 3) continue;
            const int tw = g.frameW > 0 ? g.frameW : kTexW;
            const int th = g.frameH > 0 ? g.frameH : kTexH;
            if (!MakeTexture(dev, g, tw, th)) {
                g.fresh = false;
                continue;
            }
            if (g.tex && g.texW == tw && g.texH == th && g.frame.size() >= static_cast<std::size_t>(tw) * th * 4) {
                const auto& lut = g.phone ? lutPhone : lutSlate;
                g.scaled.resize(g.frame.size());
                const std::uint8_t* src = g.frame.data();
                std::uint8_t* dst = g.scaled.data();
                const std::size_t n = g.frame.size();
                for (std::size_t i = 0; i + 3 < n; i += 4) {
                    dst[i] = lut[src[i]];
                    dst[i + 1] = lut[src[i + 1]];
                    dst[i + 2] = lut[src[i + 2]];
                    dst[i + 3] = 255;
                }
                ctx->UpdateSubresource(g.tex, 0, nullptr, g.scaled.data(), static_cast<std::uint32_t>(tw * 4), 0);
                ctx->GenerateMips(g.srv);
            }
            g.fresh = false;
            ++uploads;
            g.ready = true;
        }
        g_uploads += uploads;
    }
    // 2.1.6: the texture on this slot's glass is ours, whatever the engine did to it since the last frame. Game thread.
    void Show(int a_i, const std::string& a_name)
    {
        auto& b = g_bound[a_i];
        auto* src = b.glass ? ScreenTex(b.glass.get(), b.phone) : nullptr;
        std::scoped_lock lock(g_gpuMx);
        auto& g = g_gpu[a_i];
        const double since = std::chrono::duration<double>(Clock::now() - b.since).count();
        if (src && src->rendererTexture == &g.own && g.ready) {
            if (static bool said = false; !said) {
                said = true;
                logger::info("Live screens: a screen shows Oculory's frames");
            }
        }
        // the first few screens, two seconds on: what is on the glass, for a report of a dark one
        if (!b.told && since > 2.0) {
            b.told = true;
            if (g_told++ < 12) {
                auto* lighting = b.glass ? b.glass->lightingShaderProp_cast() : nullptr;
                auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
                int alike = 0;   // other screens on the same material: there should be none
                for (int k = 0; k < kSlots; ++k) {
                    auto* l = k != a_i && g_bound[k].glass ? g_bound[k].glass->lightingShaderProp_cast() : nullptr;
                    if (l && lighting && l->material == lighting->material) ++alike;
                }
                logger::info("Live screens: {}'s after 2 s ({} sharing its material): texture {}, ours {}, first frame {}, the last frame's brightness {}, glow x{:.2f} ({}), {} frame(s) drawn, {} sent, the glass {}",
                    a_name, alike, src ? "there" : "MISSING", src && src->rendererTexture == &g.own ? "on it" : "NOT ON IT", g.ready ? "in" : "NOT IN", g.meanCpu,
                    lighting ? lighting->emissiveMult : -1.0f,
                    material ? (material->GetFeature() == RE::BSShaderMaterial::Feature::kGlowMap ? "a glow map" : "no glow map") : "no material", g_framesDrawn.load(), g_uploads.load(),
                    b.glass && b.glass->GetAppCulled() ? "HIDDEN" : "shown");
            }
        }
    }
}

namespace
{
    // 2.1.5: an activity for a screen of theirs (any thread); kept a few seconds for a screen that comes on meanwhile
    void Queue(const std::string& a_name, Live::Activity a_act, std::string a_picture = {}, std::string a_whose = {}, std::string a_bought = {})
    {
        if (a_name.empty() || !Flag("wcLiveScreens", true) || !Flag("wcLiveApps", true)) return;
        Pending p;
        p.key = Util::Lower(a_name);
        p.at = ClockNow();
        p.act = std::move(a_act);
        p.picture = std::move(a_picture), p.whose = std::move(a_whose), p.bought = std::move(a_bought);
        {
            std::scoped_lock lock(g_pendMx);
            p.serial = ++g_serial;
            std::erase_if(g_pending, [&](const Pending& q) { return q.key == p.key; });   // the newest only
            g_pending.push_back(std::move(p));
        }
        g_wake.notify_all();
    }
}

namespace LiveScreens
{
    void Want(RE::Actor* a_actor, RE::NiAVObject* a_slate, float a_outFor, bool a_phone)
    {
        if (!a_actor || !a_slate || !Flag("wcLiveScreens", true)) return;
        if (a_phone && !Flag("wcLivePhone", true)) return;
        auto* pc = RE::PlayerCamera::GetSingleton();
        auto* cam = pc ? pc->cameraRoot.get() : nullptr;
        const auto from = cam ? cam->world.translate : a_actor->GetPosition();
        Candidate w;
        w.fid = a_actor->GetFormID();
        w.slate.reset(a_slate);
        w.dist = from.GetDistance(a_slate->world.translate);
        w.name = Util::GameText(a_actor->GetDisplayFullName());
        w.key = Util::Lower(w.name);
        w.outFor = a_outFor;
        w.phone = a_phone;
        w.showing = Slate::Showing(a_actor);
        g_wants.push_back(std::move(w));
    }

    void Writes(const std::string& a_name, const std::string& a_where, const std::string& a_text, float a_seconds, const std::string& a_picture)
    {
        if (a_text.empty()) return;
        Live::Activity a;
        a.kind = Live::Activity::Kind::Write;
        a.where = a_where.empty() ? std::string("World") : a_where;
        a.text = Shown(a_text);
        a.pace = Slate::TypeSpeed();   // 2.6.6
        a.seconds = a_seconds;
        Queue(a_name, std::move(a), a_picture);
    }

    void Reacts(const std::string& a_name, std::uint32_t a_post, const std::string& a_emoji, const std::string& a_boost, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::React;
        a.post = a_post;
        a.emoji = a_emoji.empty() ? std::string("\U0001F44D") : Emojis::Signs(a_emoji);
        a.boost = a_boost;
        a.seconds = a_seconds;
        Queue(a_name, std::move(a));
    }

    void Shops(const std::string& a_name, const std::string& a_bought, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Shop;
        a.seconds = a_seconds;
        Queue(a_name, std::move(a), {}, {}, a_bought);
    }

    void Visits(const std::string& a_name, const std::string& a_whose, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Profile;
        a.seconds = a_seconds;
        Queue(a_name, std::move(a), {}, a_whose);
    }

    void Scrolls(const std::string& a_name, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Scroll;
        a.seconds = std::max(6.0f, a_seconds);
        Queue(a_name, std::move(a));
    }

    void Rests(const std::string& a_name, float a_seconds)
    {
        using Kind = Live::Activity::Kind;
        const auto key = Util::Lower(a_name);
        {   // what they write, react to or photograph goes on to its end
            std::scoped_lock lock(g_mx);
            for (auto& s : g_shared) {
                if (!s.active || s.key != key || !s.cur) continue;
                const auto kind = s.cur->program.Act().kind;
                if (kind != Kind::Scroll && kind != Kind::Rest && kind != Kind::Shop && kind != Kind::Profile && ClockNow() - s.epoch < s.curStart + s.cur->program.Length() - 1.0f) return;
            }
        }
        {
            std::scoped_lock lock(g_pendMx);
            for (const auto& p : g_pending) if (p.key == key && p.act.kind != Kind::Scroll && p.act.kind != Kind::Rest && ClockNow() - p.at < p.act.seconds) return;
        }
        Live::Activity a;
        a.kind = Kind::Rest;
        a.seconds = std::max(5.0f, a_seconds);
        Queue(a_name, std::move(a));
    }

    std::optional<bool> Quiet(RE::Actor* a_actor, float a_seconds)
    {
        if (!a_actor || g_live.load() == 0) return std::nullopt;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock lock(g_mx);
        for (auto& s : g_shared) {
            if (!s.active || s.fid != fid) continue;
            float local = 0.0f;
            const auto ep = At(s, static_cast<float>(ClockNow() - s.epoch), local);
            if (!ep) return std::nullopt;
            return ep->program.Quiet(local, a_seconds);
        }
        return std::nullopt;
    }

    void Camera(const std::string& a_name, bool a_selfie, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Camera;
        a.selfie = a_selfie;
        a.seconds = a_seconds;
        Queue(a_name, std::move(a));
    }

    void Shot(const std::string& a_name, const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h, bool a_selfie, float a_seconds)
    {
        if (a_name.empty() || a_w <= 0 || a_h <= 0 || a_rgba.size() < static_cast<std::size_t>(a_w) * a_h * 4) return;
        if (!Flag("wcLiveScreens", true) || !Flag("wcLiveApps", true)) return;
        // only for a screen that is live (or about to be): a copy at most 480 wide, by averaging
        const int ow = std::min(a_w, 480), oh = std::max(1, a_h * ow / a_w);
        auto img = std::make_shared<Live::Image>();
        img->w = ow, img->h = oh;
        img->px.assign(static_cast<std::size_t>(ow) * oh * 4, 0);
        for (int y = 0; y < oh; ++y) {
            const int sy0 = y * a_h / oh, sy1 = std::max(sy0 + 1, (y + 1) * a_h / oh);
            for (int x = 0; x < ow; ++x) {
                const int sx0 = x * a_w / ow, sx1 = std::max(sx0 + 1, (x + 1) * a_w / ow);
                std::uint32_t acc[4]{};
                int n = 0;
                for (int sy = sy0; sy < sy1; sy += std::max(1, (sy1 - sy0) / 3)) {
                    for (int sx = sx0; sx < sx1; sx += std::max(1, (sx1 - sx0) / 3)) {
                        const auto* px = &a_rgba[(static_cast<std::size_t>(sy) * a_w + sx) * 4];
                        for (int c = 0; c < 4; ++c) acc[c] += px[c];
                        ++n;
                    }
                }
                auto* o = &img->px[(static_cast<std::size_t>(y) * ow + x) * 4];
                for (int c = 0; c < 3; ++c) o[c] = static_cast<std::uint8_t>(acc[c] / std::max(1, n));
                o[3] = 255;
            }
        }
        Live::Activity a;
        a.kind = Live::Activity::Kind::Review;
        a.selfie = a_selfie;
        a.picture = img;
        a.seconds = a_seconds;
        Queue(a_name, std::move(a));
    }

    void Edits(const std::string& a_name, const std::string& a_title, const std::string& a_filter, const std::vector<std::string>& a_tags, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Edit;
        a.text = a_title;
        a.pace = Slate::TypeSpeed();
        a.filter = a_filter;
        a.tags = a_tags;
        a.seconds = a_seconds;
        Queue(a_name, std::move(a));
    }

    void Watches(const std::string& a_name, const std::string& a_title, float a_seconds, const std::string& a_picture)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Watch;
        a.showKind = "short";
        a.showTitle = "SkyTube Short";
        a.showSub = a_title;
        a.text = Shown(a_title);
        a.seconds = std::max(6.0f, a_seconds);
        Queue(a_name, std::move(a), a_picture);
    }

    void ShowContent(const std::string& a_name, const ShowSpec& a_spec, float a_seconds)
    {
        Live::Activity a;
        a.kind = Live::Activity::Kind::Show;
        a.showKind = a_spec.kind.empty() ? std::string("photo") : a_spec.kind;
        a.showTitle = a_spec.title;
        a.showSub = a_spec.subtitle;
        a.text = Shown(a_spec.text);
        a.post = a_spec.postId;
        a.seconds = std::max(8.0f, a_seconds);
        Queue(a_name, std::move(a), a_spec.imagePath, a_spec.whose, a_spec.whose);
    }

    void Notify(const std::string& a_name, const std::string& a_from, const std::string& a_text, const std::string& a_kind)
    {
        if (a_name.empty() || a_text.empty() || !Flag("wcLiveScreens", true) || !Flag("wcLiveApps", true) || g_live.load() == 0) return;
        NoticeIn n;
        n.key = Util::Lower(a_name);
        n.at = ClockNow();
        n.n.from = a_from.empty() ? std::string("the Network") : a_from;
        n.n.text = Shown(a_text);
        n.n.kind = a_kind;
        {
            std::scoped_lock lock(g_pendMx);
            g_noticesIn.push_back(std::move(n));
        }
        g_wake.notify_all();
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
        std::erase_if(wants, [&](const Candidate& w) { return failed.contains(w.slate.get()) || (!w.showing && w.dist > range * (bound(w) ? 1.1f : 1.0f)); });
        for (auto& w : wants) w.score = w.showing ? w.dist * 0.05f : w.dist * (bound(w) ? 0.8f : 1.0f);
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
        std::vector<std::pair<int, std::string>> shows;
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
            const float curBright = LiveBrightSetting();
            if (!b.waiting && b.glass && ScreenTex(b.glass.get(), b.phone) != g_keep[slot].get()) {
                auto* tex = b.phone ? Retexture(b.glass.get(), "textures\\Oculory\\slate\\slate_screen_g.dds", {}, b.mult, 0.0f, b.color, slot) :
                                      Retexture(b.glass.get(), "textures\\Oculory\\slate\\slate_screen_g.dds", "textures\\Oculory\\slate\\slate_screen_g.dds", LiveEmissiveMult(curBright), 0.0f, { 1.0f, 1.0f, 1.0f }, slot);
                if (tex) {
                    g_keep[slot].reset(tex);
                    b.lastBright = curBright;
                    b.waiting = true;
                }
            } else if (b.glass && std::abs(b.lastBright - curBright) > 0.005f) {
                // 2.9.4: Live real-time brightness update on active screens whenever wcLiveBright slider moves!
                b.lastBright = curBright;
                if (!b.phone) {
                    if (auto* lighting = b.glass->lightingShaderProp_cast()) lighting->emissiveMult = LiveEmissiveMult(curBright);
                }
                std::scoped_lock glock(g_gpuMx);
                if (!g_gpu[slot].frame.empty()) g_gpu[slot].fresh = true;
            }
            // 2.1.6: the texture the glass really has shows our frames, checked every frame (Show)
            b.waiting = false;
            shows.emplace_back(slot, w.name);
            const int nearFps = MaxCloseFpsSetting();
            const int fps = (w.showing || w.dist <= 140.0f) ? nearFps : w.dist <= 420.0f ? 15 : 4;
            std::scoped_lock lock(g_mx);
            g_shared[slot].fps = fps;
        }
        g_live = live;
        if (live > 0) {
            Upload();
            for (const auto& [slot, name] : shows) Show(slot, name);
        }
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
                std::string date;
                if (auto* cal = RE::Calendar::GetSingleton()) {   // 2.1.5: "Morndas, 17th of Last Seed"
                    const int day = static_cast<int>(cal->GetDay());
                    const char* th = (day % 100 >= 11 && day % 100 <= 13) ? "th" : day % 10 == 1 ? "st" : day % 10 == 2 ? "nd" : day % 10 == 3 ? "rd" : "th";
                    date = std::format("{}, {}{} of {}", cal->GetDayName(), day, th, cal->GetMonthName());
                }
                const auto player = Util::PlayerName();
                std::scoped_lock lock(g_mx);
                g_statusTime = time;
                g_statusDate = date;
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
            const float ew = static_cast<float>(std::max(1, ep->w));
            const float eh = static_cast<float>(std::max(1, ep->h));
            const auto f = ep->program.FingerAt(local);
            Tip t;
            RE::NiPoint3 n, u;
            auto toWorld = [&](float a_px, float a_py) -> RE::NiPoint3 {
                if (s.phone) {
                    const auto& p = s.panel;
                    const float tu = p.u0 + (a_px / ew) * (p.u1 - p.u0), tv = p.v0 + (a_py / eh) * (p.v1 - p.v0);
                    return s.glass->world * (p.a + p.b * tu + p.c * tv + p.normal * 0.05f);
                }
                const float x = (a_px / ew - 0.5f) * Live::kGlassW, y = (0.5f - a_py / eh) * Live::kGlassH;
                return s.slate->world * RE::NiPoint3{ x, y, Live::kGlassZ + 0.05f };
            };
            if (s.phone) {   // 2.1.5: EnaPoser's phone: screen pixels to the panel's texture spot, then by its measure
                if (!s.panel.ok || !s.glass) return std::nullopt;
                const auto& p = s.panel;
                const auto& wt = s.glass->world;
                t.at = toWorld(f.x, f.y);
                n = wt.rotate * p.normal;
                u = wt.rotate * (p.c * -1.0f);   // up the screen: against the texture's v
            } else {
                const auto& wt = s.slate->world;
                t.at = toWorld(f.x, f.y);
                t.hasGlass = true;
                t.gx = std::clamp(f.x / ew - 0.5f, -0.5f, 0.5f);
                t.gy = std::clamp(0.5f - f.y / eh, -0.5f, 0.5f);
                n = wt.rotate * RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
                u = wt.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
            }
            const float nl = n.Length(), ul = u.Length();
            if (nl < 1e-4f || ul < 1e-4f) return std::nullopt;
            t.normal = n / nl, t.up = u / ul;
            t.lift = std::clamp(f.lift, 0.0f, 1.0f);
            t.touching = f.touching;
            t.dual = f.dual;
            if (f.dual) {
                t.leftAt = toWorld(f.lx, f.ly);
                t.rightAt = toWorld(f.rx, f.ry);
                if (t.hasGlass) {
                    t.lgx = std::clamp(f.lx / ew - 0.5f, -0.5f, 0.5f);
                    t.lgy = std::clamp(0.5f - f.ly / eh, -0.5f, 0.5f);
                    t.rgx = std::clamp(f.rx / ew - 0.5f, -0.5f, 0.5f);
                    t.rgy = std::clamp(0.5f - f.ry / eh, -0.5f, 0.5f);
                }
                t.leftLift = std::clamp(f.lLift, 0.0f, 1.0f);
                t.rightLift = std::clamp(f.rLift, 0.0f, 1.0f);
                t.leftTouch = f.lTouch;
                t.rightTouch = f.rTouch;
            }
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
        if (live == 0) return g_framesDrawn.load() ? "None live right now." : "None yet: they come on when an NPC near you takes the device out.";
        return std::format("{} live now ({} frames drawn so far; {} of what people did on them shown).", live, g_framesDrawn.load(), g_programs.load());
    }
}
