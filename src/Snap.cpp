#include "Oculory.h"

#include "PublicAPI.h"

#include "stb_image.h"   // 2.6.4 (its implementation is PhotoMode.cpp's)

#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <set>

// SNC:SN-SNAP: the picture button by the input (1.12.0): the player posts a screenshot, or a part of one, to World.
//
//  1. Aim: the box steps aside so the camera moves; the feed shows a hint. The open key takes the picture, any menu
//     opening (Esc, Tab) gives up.
//  2. Grab: our views hide for a moment, then the next Present of the game's swap chain copies its back buffer (what
//     is on screen, the game's HUD included) to memory. The swap chain's Present is hooked through its vtable the
//     first time a picture is taken; the hook does nothing at other times.
//  3. Pick: the box opens over the frozen frame (written as player_snap_frame_<n>.jpg beside the meme pictures). A drag
//     cuts out a part, a click takes it all, Esc gives up.
//  4. Describe: the cut is saved as player_snap_<time>.jpg (at most 2560 px on its long side since 2.0.8; a 1280 px copy is sent) and sent through
//     SkyrimNet with the prompt oculory_describe_picture on its vision LLM row (the [image] block of SkyrimNet's
//     prompt templates, as its OmniSight prompts use). The description is kept in snaps.json, and that is what NPCs
//     read when the picture is posted.
//
// The page shows each step through cbSnap({state, ...}): aim, pick, saving, describing, ready, failed, cancel.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    namespace W = REX::W32;

    enum class Step { Idle, Aim, Grab, Pick };

    std::mutex g_mx;   // everything below
    Step g_step = Step::Idle;
    std::uint32_t g_serial = 0;   // each picture attempt; a timer of an older one does nothing

    // The frame, as RGBA, for cutting.
    std::vector<std::uint8_t> g_frame;
    int g_fw = 0, g_fh = 0;

    // Who was on screen when the picture was taken (names, and where on the screen, 0..1 from the top left), and where
    // and when: given to the description with those inside the cut (1.13.0).
    struct OnScreen
    {
        std::string name;
        float x = 0.0f, y = 0.0f;          // their head
        std::string what;                  // 2.6.1: "a Dark Elf woman"
        float bx = -1.0f, by = -1.0f;      // their chest, and their hips: a cut may leave the head out
        float hx = -1.0f, hy = -1.0f;
        bool bare = false;                 // 2.8.9: non-player actor wearing nothing on body
        std::string Told(bool a_head) const
        {
            return name + (what.empty() ? "" : " (" + what + (a_head ? ")" : "; their face is not in it)"));
        }
    };
    std::vector<OnScreen> g_onScreen;
    std::string g_place, g_when;

    // file -> description ("" while it is described or when that failed); kept in snaps.json.
    std::map<std::string, std::string> g_desc, g_kind;   // g_kind (2.6.4): "selfie", "photo", "snip", "short", "meme", "upload"
    std::map<std::string, std::vector<std::string>> g_bare;   // 2.8.9: bare NPCs visible in this player capture
    std::set<std::string> g_busy;
    std::vector<json> g_skybook;   // 2.8.4: player pictures uploaded directly to SkyBook (player_skybook.json)

    // The Present hook.
    W::IDXGISwapChain* g_swap = nullptr;
    std::atomic<bool> g_armed{ false };
    std::atomic<std::int64_t> g_armAt{ 0 };   // steady_clock ticks
    using PresentFn = W::HRESULT (*)(W::IDXGISwapChain*, std::uint32_t, std::uint32_t);
    PresentFn g_present = nullptr;

    // The frozen screen for the cut: a new name each time (the page's engine keeps images by URL).
    std::string FrameFile(std::uint32_t a_serial) { return std::format("player_snap_frame_{}.jpg", a_serial); }
    void ClearFrames()
    {
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(Pictures::FolderFs(), ec)) {
            const auto name = e.path().filename().string();
            if (name.starts_with("player_snap_frame")) std::filesystem::remove(e.path(), ec);
        }
    }
    constexpr auto kPrompt = "oculory_describe_picture";
    // 2.0.8: the picture kept is up to 2560 px on its long side (1280 before) at JPEG quality 92 (above 90 stb keeps the
    // colour at full resolution); the vision row is sent a copy of at most 1280 px, as before.
    constexpr int kKeptQuality = 92, kVisionMax = 1280;   // (2.8.0: the size is wcPictureSize: the screen's own)

    // 2.6.4: a picture of yours by its name (not the frozen screen of the cut), and its small copy
    bool MineName(std::string_view a_file) { return a_file.starts_with("player_snap_") && !a_file.starts_with("player_snap_frame") && a_file.ends_with(".jpg"); }
    std::string SmallName(std::string a_file) { std::replace(a_file.begin(), a_file.end(), '/', '_'); return a_file; }   // 2.6.6: (some lie in a folder)
    std::filesystem::path SmallOf(const std::string& a_file) { return Pictures::FolderFs() / L"snapthumbs" / std::filesystem::path(SmallName(a_file)); }

    std::filesystem::path StoreFile() { return Pictures::FolderFs() / L"snaps.json"; }
    std::filesystem::path SkyBookFile() { return Pictures::FolderFs() / L"player_skybook.json"; }

    void SaveSkyBook()   // g_mx held
    {
        try {
            std::filesystem::create_directories(Pictures::FolderFs());
            std::ofstream out(SkyBookFile(), std::ios::binary | std::ios::trunc);
            out << Util::Dump(json(g_skybook), 1);
        } catch (...) {}
    }

    std::vector<std::uint8_t> Base64Decode(std::string_view a_in)
    {
        if (const auto comma = a_in.find(','); comma != std::string_view::npos) a_in.remove_prefix(comma + 1);
        static constexpr std::array<int, 256> kDec = [] {
            std::array<int, 256> t{};
            t.fill(-1);
            for (int i = 0; i < 26; ++i) t[static_cast<std::size_t>('A' + i)] = i;
            for (int i = 0; i < 26; ++i) t[static_cast<std::size_t>('a' + i)] = 26 + i;
            for (int i = 0; i < 10; ++i) t[static_cast<std::size_t>('0' + i)] = 52 + i;
            t['+'] = 62;
            t['/'] = 63;
            return t;
        }();
        std::vector<std::uint8_t> out;
        out.reserve(a_in.size() * 3 / 4);
        int val = 0, valb = -8;
        for (const unsigned char c : a_in) {
            if (c == '=') break;
            const int d = kDec[c];
            if (d < 0) continue;
            val = (val << 6) + d;
            valb += 6;
            if (valb >= 0) {
                out.push_back(static_cast<std::uint8_t>((val >> valb) & 0xFF));
                valb -= 8;
            }
        }
        return out;
    }

    void Push(const json& a_state)
    {
        if (auto* host = Hosts::Get()) host->Call("cbSnap", Util::Dump(a_state));
    }

    void Load()
    {
        static bool loaded = false;
        if (loaded) return;
        loaded = true;
        try {
            std::ifstream in(StoreFile(), std::ios::binary);
            if (!in) return;
            const auto j = json::parse(in, nullptr, false);
            if (!j.is_object()) return;
            for (const auto all = j.value("snaps", json::object()); const auto& [file, d] : all.items()) {
                if (d.is_string()) g_desc[file] = d.get<std::string>();
            }
            for (const auto all = j.value("kinds", json::object()); const auto& [file, k] : all.items()) {
                if (k.is_string()) g_kind[file] = k.get<std::string>();
            }
            for (const auto all = j.value("bare", json::object()); const auto& [file, arr] : all.items()) {
                if (arr.is_array()) {
                    std::vector<std::string> names;
                    for (const auto& s : arr) if (s.is_string() && !s.get<std::string>().empty()) names.push_back(s.get<std::string>());
                    if (!names.empty()) g_bare[file] = std::move(names);
                }
            }
        } catch (...) {}
        try {
            std::ifstream sb(SkyBookFile(), std::ios::binary);
            if (sb) {
                const auto arr = json::parse(sb, nullptr, false);
                if (arr.is_array()) {
                    for (const auto& item : arr) if (item.is_object()) g_skybook.push_back(item);
                }
            }
        } catch (...) {}
    }

    void Save()   // g_mx held
    {
        json snaps = json::object();
        for (const auto& [file, d] : g_desc) {
            if (!d.empty()) snaps[file] = d;
        }
        try {
            std::filesystem::create_directories(Pictures::FolderFs());
            std::ofstream out(StoreFile(), std::ios::binary | std::ios::trunc);
            out << Util::Dump({ { "snaps", snaps }, { "kinds", json(g_kind) }, { "bare", json(g_bare) } }, 1);
        } catch (...) {}
    }

    bool WriteFile(const std::filesystem::path& a_path, const std::vector<std::uint8_t>& a_bytes)
    {
        if (a_bytes.empty()) return false;
        try {
            std::filesystem::create_directories(a_path.parent_path());
            std::ofstream out(a_path, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(a_bytes.data()), static_cast<std::streamsize>(a_bytes.size()));
            return static_cast<bool>(out);
        } catch (...) {
            return false;
        }
    }

    // A box-filtered copy of a part of an RGBA image, fitted inside a_max on its long side (never enlarged).
    std::vector<std::uint8_t> Scaled(const std::vector<std::uint8_t>& a_src, int a_sw, int a_x, int a_y, int a_w, int a_h,
        int a_max, int& a_ow, int& a_oh)
    {
        const double f = std::min(1.0, static_cast<double>(a_max) / std::max(a_w, a_h));
        a_ow = std::max(1, static_cast<int>(std::lround(a_w * f)));
        a_oh = std::max(1, static_cast<int>(std::lround(a_h * f)));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(a_ow) * a_oh * 4);
        const double sx = static_cast<double>(a_w) / a_ow, sy = static_cast<double>(a_h) / a_oh;
        for (int y = 0; y < a_oh; ++y) {
            const int y0 = a_y + static_cast<int>(y * sy), y1 = std::max(y0 + 1, a_y + static_cast<int>((y + 1) * sy));
            for (int x = 0; x < a_ow; ++x) {
                const int x0 = a_x + static_cast<int>(x * sx), x1 = std::max(x0 + 1, a_x + static_cast<int>((x + 1) * sx));
                std::uint32_t sum[3] = {};
                std::uint32_t n = 0;
                for (int yy = y0; yy < y1; ++yy) {
                    const auto* row = a_src.data() + (static_cast<std::size_t>(yy) * a_sw + x0) * 4;
                    for (int xx = x0; xx < x1; ++xx, row += 4) {
                        sum[0] += row[0];
                        sum[1] += row[1];
                        sum[2] += row[2];
                        ++n;
                    }
                }
                auto* o = out.data() + (static_cast<std::size_t>(y) * a_ow + x) * 4;
                o[0] = static_cast<std::uint8_t>(sum[0] / n);
                o[1] = static_cast<std::uint8_t>(sum[1] / n);
                o[2] = static_cast<std::uint8_t>(sum[2] / n);
                o[3] = 255;
            }
        }
        return out;
    }

    std::string Base64(const std::vector<std::uint8_t>& a_in)
    {
        static constexpr char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve((a_in.size() + 2) / 3 * 4);
        std::size_t i = 0;
        for (; i + 2 < a_in.size(); i += 3) {
            const std::uint32_t v = (a_in[i] << 16) | (a_in[i + 1] << 8) | a_in[i + 2];
            out += k[(v >> 18) & 63];
            out += k[(v >> 12) & 63];
            out += k[(v >> 6) & 63];
            out += k[v & 63];
        }
        if (i < a_in.size()) {
            const std::uint32_t v = (a_in[i] << 16) | (i + 1 < a_in.size() ? a_in[i + 1] << 8 : 0);
            out += k[(v >> 18) & 63];
            out += k[(v >> 12) & 63];
            out += i + 1 < a_in.size() ? k[(v >> 6) & 63] : '=';
            out += '=';
        }
        return out;
    }

    float Half(std::uint16_t a_h)
    {
        const std::uint32_t sign = (a_h & 0x8000u) << 16, exp = (a_h >> 10) & 0x1F, man = a_h & 0x3FF;
        std::uint32_t bits;
        if (exp == 0) {
            if (man == 0) {
                bits = sign;
            } else {   // subnormal
                int e = -1;
                std::uint32_t m = man;
                do { ++e; m <<= 1; } while (!(m & 0x400));
                bits = sign | ((127 - 15 - e) << 23) | ((m & 0x3FF) << 13);
            }
        } else if (exp == 31) {
            bits = sign | 0x7F800000u | (man << 13);
        } else {
            bits = sign | ((exp + 112) << 23) | (man << 13);
        }
        float f;
        std::memcpy(&f, &bits, sizeof f);
        return f;
    }

    // The back buffer's rows (tightly packed) to RGBA8. Formats a swap chain uses; anything else gives false.
    bool ToRgba(const std::vector<std::uint8_t>& a_raw, int a_w, int a_h, W::DXGI_FORMAT a_fmt, std::vector<std::uint8_t>& a_out)
    {
        const std::size_t n = static_cast<std::size_t>(a_w) * a_h;
        a_out.assign(n * 4, 255);
        switch (a_fmt) {
        case W::DXGI_FORMAT_R8G8B8A8_UNORM:
        case W::DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            for (std::size_t i = 0; i < n; ++i) {
                std::memcpy(&a_out[i * 4], &a_raw[i * 4], 3);
            }
            return true;
        case W::DXGI_FORMAT_B8G8R8A8_UNORM:
        case W::DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        case W::DXGI_FORMAT_B8G8R8X8_UNORM:
        case W::DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
            for (std::size_t i = 0; i < n; ++i) {
                a_out[i * 4] = a_raw[i * 4 + 2];
                a_out[i * 4 + 1] = a_raw[i * 4 + 1];
                a_out[i * 4 + 2] = a_raw[i * 4];
            }
            return true;
        case W::DXGI_FORMAT_R10G10B10A2_UNORM:
            for (std::size_t i = 0; i < n; ++i) {
                std::uint32_t v;
                std::memcpy(&v, &a_raw[i * 4], 4);
                a_out[i * 4] = static_cast<std::uint8_t>((v & 0x3FF) >> 2);
                a_out[i * 4 + 1] = static_cast<std::uint8_t>(((v >> 10) & 0x3FF) >> 2);
                a_out[i * 4 + 2] = static_cast<std::uint8_t>(((v >> 20) & 0x3FF) >> 2);
            }
            return true;
        case W::DXGI_FORMAT_R16G16B16A16_FLOAT:   // scRGB (HDR output): linear, 1.0 = SDR white
            for (std::size_t i = 0; i < n; ++i) {
                for (int c = 0; c < 3; ++c) {
                    std::uint16_t h;
                    std::memcpy(&h, &a_raw[i * 8 + c * 2], 2);
                    const float lin = std::clamp(Half(h), 0.0f, 1.0f);
                    const float s = lin <= 0.0031308f ? lin * 12.92f : 1.055f * std::pow(lin, 1.0f / 2.4f) - 0.055f;
                    a_out[i * 4 + c] = static_cast<std::uint8_t>(std::lround(std::clamp(s, 0.0f, 1.0f) * 255.0f));
                }
            }
            return true;
        default:
            return false;
        }
    }

    int BytesPerPixel(W::DXGI_FORMAT a_fmt) { return a_fmt == W::DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : 4; }

    std::atomic<bool> g_quick{ false };   // 2.2.0: no aiming and no cut: what you look at, whole (Snap::Quick)

    void Fail(const std::string& a_why)
    {
        g_quick = false;
        {
            std::scoped_lock lock(g_mx);
            g_step = Step::Idle;
            ++g_serial;
            g_frame.clear();
        }
        g_armed = false;
        Pictures::Hold(Pictures::kHoldSnap, false);
        logger::warn("Picture button: {}", a_why);
        Util::RunOnGameThread([a_why]() {
            UIState::HideForSnap(false);
            Push({ { "state", "cancel" } });
            Chat::System("Couldn't take the picture: " + a_why + ".");
        });
    }

    // Worker: the grabbed rows to the frame and its preview, then the box opens over it.
    void AfterGrab(std::vector<std::uint8_t> a_raw, int a_w, int a_h, W::DXGI_FORMAT a_fmt, std::uint32_t a_serial)
    {
        Util::Spawn("Snap.cpp:275 worker", [raw = std::move(a_raw), a_w, a_h, a_fmt, a_serial]() {
            std::vector<std::uint8_t> rgba;
            if (!ToRgba(raw, a_w, a_h, a_fmt, rgba)) {
                Fail(std::format("the screen is in a format Oculory can't read ({})", static_cast<int>(a_fmt)));
                return;
            }
            if (g_quick.exchange(false)) {
                std::vector<std::string> people, bare;
                {
                    std::scoped_lock lock(g_mx);
                    if (g_serial != a_serial) return;
                    auto seen = g_onScreen;
                    std::sort(seen.begin(), seen.end(), [](const OnScreen& a, const OnScreen& b) { return a.x < b.x; });
                    for (const auto& o : seen) {
                        if (people.size() < 6 && o.x >= 0.0f) people.push_back(o.Told(true));
                        if (o.bare && bare.size() < 6) bare.push_back(o.name);
                    }
                    g_step = Step::Idle;
                }
                Pictures::Hold(Pictures::kHoldSnap, false);
                Util::RunOnGameThread([rgba = std::move(rgba), a_w, a_h, people = std::move(people), bare = std::move(bare)]() mutable {
                    UIState::HideForSnap(false);
                    json meta = json::object();
                    if (!bare.empty()) meta["bare"] = bare;
                    Snap::Attach(std::move(rgba), a_w, a_h, "photo", std::move(people), meta);
                });
                std::this_thread::sleep_for(450ms);   // (the box may not open again at once)
                Util::RunOnGameThread([] { UIState::TryOpen(); });
                return;
            }
            int pw = 0, ph = 0;
            const auto preview = Scaled(rgba, a_w, 0, 0, a_w, a_h, 1920, pw, ph);
            ClearFrames();
            const bool written = WriteFile(Pictures::FolderFs() / FrameFile(a_serial), Pictures::Jpeg(preview.data(), pw, ph, 85));
            {
                std::scoped_lock lock(g_mx);
                if (g_serial != a_serial) return;
                g_frame = std::move(rgba);
                g_fw = a_w;
                g_fh = a_h;
                g_step = written ? Step::Pick : Step::Idle;
            }
            if (!written) {
                Fail("its preview could not be written to the pictures folder");
                return;
            }
            Pictures::Hold(Pictures::kHoldSnap, false);   // the frame is frozen: NPC pictures may go on
            logger::info("Picture button: took the screen ({}x{}); waiting for the cut", a_w, a_h);
            Util::RunOnGameThread([a_serial]() {
                UIState::HideForSnap(false);
                Push({ { "state", "pick" }, { "frame", FrameFile(a_serial) }, { "n", a_serial } });
                if (!UIState::TryOpen()) {
                    {
                        std::scoped_lock lock(g_mx);
                        g_step = Step::Idle;
                    }
                    Push({ { "state", "cancel" } });
                    Chat::System("Couldn't open the box to cut the picture out; try again.");
                }
            });
        });
    }

    // On the thread that renders: a texture's rows (tightly packed) and format, or why not (2.1.6: any texture; the back
    // buffer through ReadBack). Takes over the reference to it.
    std::string ReadTexture(W::ID3D11Texture2D* back, std::vector<std::uint8_t>& raw, W::D3D11_TEXTURE2D_DESC& d)
    {
        W::ID3D11Device* dev = nullptr;
        W::ID3D11DeviceContext* ctx = nullptr;
        W::ID3D11Texture2D* resolved = nullptr;
        W::ID3D11Texture2D* staging = nullptr;
        std::string why;
        if (!back) {
            why = "the game's screen buffer could not be read";
        } else {
            back->GetDesc(&d);
            back->GetDevice(&dev);
            if (dev) dev->GetImmediateContext(&ctx);
            if (!dev || !ctx) why = "no Direct3D device";
        }
        W::ID3D11Texture2D* src = back;
        if (why.empty() && d.sampleDesc.count > 1) {   // a multisampled buffer is resolved first
            auto rd = d;
            rd.sampleDesc = { 1, 0 };
            rd.usage = W::D3D11_USAGE_DEFAULT;
            rd.bindFlags = 0;
            rd.cpuAccessFlags = 0;
            rd.miscFlags = 0;
            if (dev->CreateTexture2D(&rd, nullptr, &resolved) < 0 || !resolved) why = "the screen could not be resolved";
            else {
                ctx->ResolveSubresource(resolved, 0, back, 0, d.format);
                src = resolved;
            }
        }
        if (why.empty()) {
            auto sd = d;
            sd.mipLevels = 1;
            sd.arraySize = 1;
            sd.sampleDesc = { 1, 0 };
            sd.usage = W::D3D11_USAGE_STAGING;
            sd.bindFlags = 0;
            sd.cpuAccessFlags = W::D3D11_CPU_ACCESS_READ;
            sd.miscFlags = 0;
            if (dev->CreateTexture2D(&sd, nullptr, &staging) < 0 || !staging) why = "no room for a copy of the screen";
        }
        if (why.empty()) {
            ctx->CopyResource(staging, src);
            W::D3D11_MAPPED_SUBRESOURCE m{};
            if (ctx->Map(staging, 0, W::D3D11_MAP_READ, 0, &m) < 0 || !m.data) {
                why = "the copy of the screen could not be read";
            } else {
                const std::size_t row = static_cast<std::size_t>(d.width) * BytesPerPixel(d.format);
                raw.resize(row * d.height);
                for (std::uint32_t y = 0; y < d.height; ++y) {
                    std::memcpy(raw.data() + row * y, static_cast<const std::uint8_t*>(m.data) + static_cast<std::size_t>(m.rowPitch) * y, row);
                }
                ctx->Unmap(staging, 0);
            }
        }
        if (staging) staging->Release();
        if (resolved) resolved->Release();
        if (ctx) ctx->Release();
        if (dev) dev->Release();
        if (back) back->Release();
        return why;
    }
    std::string ReadBack(W::IDXGISwapChain* a_sc, std::vector<std::uint8_t>& raw, W::D3D11_TEXTURE2D_DESC& d)
    {
        W::ID3D11Texture2D* back = nullptr;
        if (a_sc->GetBuffer(0, W::IID_ID3D11Texture2D, reinterpret_cast<void**>(&back)) < 0) back = nullptr;
        return ReadTexture(back, raw, d);
    }

    // The player's picture: the armed frame's back buffer to AfterGrab.
    void Grab(W::IDXGISwapChain* a_sc)
    {
        std::vector<std::uint8_t> raw;
        W::D3D11_TEXTURE2D_DESC d{};
        const auto why = ReadBack(a_sc, raw, d);
        std::uint32_t serial;
        {
            std::scoped_lock lock(g_mx);
            serial = g_serial;
        }
        if (!why.empty()) {
            Util::Spawn("Snap.cpp:390 worker", [why]() { Fail(why); });
            return;
        }
        AfterGrab(std::move(raw), static_cast<int>(d.width), static_cast<int>(d.height), d.format, serial);
    }

    // An NPC's eye picture (Eyes.cpp): the frames the camera hook marks as moved to the NPC's eyes. The last of them is
    // read; while g_hopHold, none of them is shown (the screen keeps its last frame), nor are the two after it, while the
    // HUD comes back.
    // The third: temporal anti-aliasing has settled on the new view. 2.0.0: wcHopFrames (3 to 30) lets a depth-of-field
    // focus settle too; the hold lasts as long as those frames take (at least 400 ms).
    std::atomic<int> g_hopFrames{ 3 };
    std::atomic<bool> g_hopDof{ false };   // ReShade's depth of field was switched off for this hop
    std::atomic<bool> g_hopActive{ false }, g_hopHold{ false }, g_hopMarked{ false };
    std::atomic<int> g_hopSeen{ 0 }, g_holdAfter{ 0 };
    // 2.0.0: with the hold on, nothing presented during a hop is shown, marked or not, and the hold after it lasts at
    // least 45 ms as well as two presents. Frame generation presents twice per game frame (a made-up frame between two
    // real ones): 1.17.0 kept back only the present that came first after each moved frame, so the real frame from the
    // NPC's lens went out right after it, a flash of their view. The hold gives up after 400 ms, so a hop whose frames
    // never come can't freeze the screen.
    std::atomic<std::int64_t> g_hopSince{ 0 }, g_holdUntil{ 0 };
    // 2.0.4: after the frame is read, the screen stays held until the game thread has put the HUD, Oculory's views, the
    // device and the camera back (Eyes' RestoreVisuals, a frame or two), at most 250 ms. 2.0.3 let frames through 45 ms
    // after the read while the HUD was still hidden until the picture had been converted: the HUD and the box blinked
    // off at every picture.
    std::atomic<bool> g_waitRestore{ false };
    // 2.1.4: and until Oculory's box has drawn again (Screen::Painted), 350 ms at most: Magelight shows a view brought
    // back only once its page has drawn afresh, so the box (and with it the screen) blinked after each picture
    std::atomic<bool> g_paintWait{ false };
    std::atomic<std::int64_t> g_paintCap{ 0 };
    // the probe's account of each hold: presents held and how long
    std::atomic<int> g_heldPresents{ 0 };
    std::atomic<std::int64_t> g_heldSince{ 0 };
    std::mutex g_hopMx;
    Screen::Pixels g_hopDone;

    // 2.0.5: the screen is held by showing its last frame again, not by skipping presents. A skipped present is a
    // stall of 0.1 to 0.4 s, and a variable-refresh display (G-Sync or FreeSync, OLED and VA panels most of all)
    // flickers in brightness at a sudden stall like that: the white or dark flash at every picture, whatever the NPC's
    // lens saw (one far away behind walls too). Now each present's back buffer is copied (on the GPU, a fraction of a
    // millisecond) while nothing is held, and while the screen is held that copy goes back into the back buffer and is
    // presented as usual, so the display's refresh never stops. Setting: wcHoldRefresh. A multisampled back buffer,
    // or a copy that cannot be made, falls back to skipping.
    W::ID3D11Texture2D* g_kept = nullptr;
    W::D3D11_TEXTURE2D_DESC g_keptDesc{};
    bool g_keptValid = false;
    bool KeepRefresh()
    {
        static std::int64_t s_at = 0;
        static bool s_on = true;
        const auto now = Clock::now().time_since_epoch().count();
        if (now - s_at > std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(2)).count()) {   // read now and then
            s_at = now;
            const auto v = Config::Get("wcHoldRefresh");
            s_on = !v.is_boolean() || v.get<bool>();
        }
        return s_on;
    }
    // The back buffer as it is now, kept (before it is presented). Render thread.
    void KeepFrame(W::IDXGISwapChain* a_sc)
    {
        W::ID3D11Texture2D* back = nullptr;
        if (a_sc->GetBuffer(0, W::IID_ID3D11Texture2D, reinterpret_cast<void**>(&back)) < 0 || !back) return;
        W::D3D11_TEXTURE2D_DESC d{};
        back->GetDesc(&d);
        W::ID3D11Device* dev = nullptr;
        W::ID3D11DeviceContext* ctx = nullptr;
        back->GetDevice(&dev);
        if (dev) dev->GetImmediateContext(&ctx);
        if (dev && ctx && d.sampleDesc.count == 1) {
            if (g_kept && (g_keptDesc.width != d.width || g_keptDesc.height != d.height || g_keptDesc.format != d.format)) {
                g_kept->Release();
                g_kept = nullptr;
                g_keptValid = false;
            }
            if (!g_kept) {
                auto kd = d;
                kd.mipLevels = 1;
                kd.arraySize = 1;
                kd.usage = W::D3D11_USAGE_DEFAULT;
                kd.bindFlags = 0;
                kd.cpuAccessFlags = 0;
                kd.miscFlags = 0;
                if (dev->CreateTexture2D(&kd, nullptr, &g_kept) < 0) g_kept = nullptr;
                g_keptDesc = d;
            }
            if (g_kept) {
                ctx->CopyResource(g_kept, back);
                g_keptValid = true;
            }
        }
        if (ctx) ctx->Release();
        if (dev) dev->Release();
        back->Release();
    }
    // The kept frame back into the back buffer, to be presented again; false when there is none that fits. Render thread.
    bool ShowKept(W::IDXGISwapChain* a_sc)
    {
        if (!g_kept || !g_keptValid) return false;
        W::ID3D11Texture2D* back = nullptr;
        if (a_sc->GetBuffer(0, W::IID_ID3D11Texture2D, reinterpret_cast<void**>(&back)) < 0 || !back) return false;
        W::D3D11_TEXTURE2D_DESC d{};
        back->GetDesc(&d);
        bool ok = false;
        if (d.width == g_keptDesc.width && d.height == g_keptDesc.height && d.format == g_keptDesc.format && d.sampleDesc.count == 1) {
            W::ID3D11Device* dev = nullptr;
            W::ID3D11DeviceContext* ctx = nullptr;
            back->GetDevice(&dev);
            if (dev) dev->GetImmediateContext(&ctx);
            if (ctx) {
                ctx->CopyResource(back, g_kept);
                ok = true;
                ctx->Release();
            }
            if (dev) dev->Release();
        }
        back->Release();
        static bool s_logged = false;
        if (!s_logged) {
            s_logged = true;
            logger::info("Pictures: the screen is held by showing its last frame again{}", ok ? "" : " (not possible here: presents are skipped instead)");
        }
        return ok;
    }
    // A present that is held: the last frame again (presented), or nothing (skipped).
    W::HRESULT HeldPresent(W::IDXGISwapChain* a_this, std::uint32_t a_sync, std::uint32_t a_flags)
    {
        if (KeepRefresh() && ShowKept(a_this)) return g_present(a_this, a_sync, a_flags);
        return 0;   // S_OK: not shown
    }

    // 2.1.8: the NPC's view never leaves the renderer. Holding the screen at Present (above) is too late where frame
    // generation runs (DLSS's through Streamline, a mod's): it makes its in-between frames from a copy of the scene taken
    // before the HUD, and those showed the NPC's picture, without the HUD, for as long as a picture took. Now the frame is
    // taken where the finished scene comes out of the game's post-processing, and your own last view goes back into the
    // game's buffer right there: the HUD is drawn over that, live, and whatever copies the scene after it copies that.
    //  - g_world: your view as it left that place, copied on every frame that is yours.
    //  - Whether that place really is the last word on the world is looked at first, on your own frames, against the frame
    //    as the first menu finds it (Check): alike three times, it is good. Not alike, NPCs take no pictures at all
    //    (wcPictureHidden, on), rather than one that shows.
    struct Kept
    {
        W::ID3D11Texture2D* tex = nullptr;
        W::D3D11_TEXTURE2D_DESC desc{};
        bool valid = false;
    };
    Kept g_world, g_shot;                      // render thread
    std::atomic<int> g_source{ -1 };           // -1 not looked at yet, 0 not usable, 1 good
    std::atomic<bool> g_sourceHooked{ false }, g_sourceHop{ false };
    std::atomic<bool> g_covered{ false };      // this frame's world was covered with yours
    std::atomic<bool> g_checking{ false };     // this frame's world was copied to be compared
    std::atomic<int> g_alike{ 0 }, g_unlike{ 0 }, g_failed{ 0 };   // g_failed: checks that ended badly
    bool g_shotReady = false;
    const void* g_sceneTex = nullptr;          // the buffer the scene was in as post-processing ended (compared only)

    // The game's frame buffer as it is now (a reference to release), with its device and context.
    struct Buffer
    {
        W::ID3D11Texture2D* tex = nullptr;
        W::D3D11_TEXTURE2D_DESC desc{};
        W::ID3D11Device* dev = nullptr;
        W::ID3D11DeviceContext* ctx = nullptr;
        RE::BSGraphics::RendererData* rd = nullptr;
        ~Buffer() { if (tex) tex->Release(); }
        explicit operator bool() const { return tex && dev && ctx; }
    };
    void FrameBuffer(Buffer& a_out)
    {
        auto* rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        if (!rd) return;
        a_out.rd = rd;
        a_out.ctx = reinterpret_cast<W::ID3D11DeviceContext*>(rd->context);
        a_out.dev = reinterpret_cast<W::ID3D11Device*>(rd->forwarder);
        auto* rtv = reinterpret_cast<W::ID3D11RenderTargetView*>(rd->renderTargets[RE::RENDER_TARGETS::kFRAMEBUFFER].RTV);
        if (!rtv) return;
        W::ID3D11Resource* res = nullptr;
        rtv->GetResource(&res);
        if (!res) return;
        if (res->QueryInterface(W::IID_ID3D11Texture2D, reinterpret_cast<void**>(&a_out.tex)) < 0) a_out.tex = nullptr;
        res->Release();
        if (a_out.tex) a_out.tex->GetDesc(&a_out.desc);
        if (a_out.tex && (a_out.desc.sampleDesc.count != 1 || a_out.desc.width < 640 || a_out.desc.height < 360)) {
            a_out.tex->Release();
            a_out.tex = nullptr;
        }
    }
    bool Fits(const Kept& a_k, const W::D3D11_TEXTURE2D_DESC& a_d) { return a_k.tex && a_k.desc.width == a_d.width && a_k.desc.height == a_d.height && a_k.desc.format == a_d.format; }
    bool KeepCopy(Kept& a_k, const Buffer& a_b)
    {
        if (a_k.tex && !Fits(a_k, a_b.desc)) {
            a_k.tex->Release();
            a_k.tex = nullptr;
        }
        a_k.valid = false;
        if (!a_k.tex) {
            auto kd = a_b.desc;
            kd.mipLevels = 1;
            kd.arraySize = 1;
            kd.usage = W::D3D11_USAGE_DEFAULT;
            kd.bindFlags = 0;
            kd.cpuAccessFlags = 0;
            kd.miscFlags = 0;
            if (a_b.dev->CreateTexture2D(&kd, nullptr, &a_k.tex) < 0) a_k.tex = nullptr;
            if (!a_k.tex) return false;
            a_k.desc = a_b.desc;
        }
        a_b.ctx->CopySubresourceRegion(a_k.tex, 0, 0, 0, 0, a_b.tex, 0, nullptr);
        a_k.valid = true;
        return true;
    }
    // 2.6.1: a quick picture. The one above draws ten frames and more from the lens so that the upscaler and the effects
    // settle on it, and your view stood still for all of them and until they had let go of it again, 0.7 to 0.9 s; and
    // Community Shaders hands the depth and the motion of whatever was drawn to frame generation before the effects run,
    // so the frames made up in between were bent by the lens's: the flicker over everything, Oculory's browser too.
    // Now: one more frame of yours, of which everything the effects, the upscaler and frame generation read is kept as
    // they begin; two whole frames from the lens (whole ones of their own, so every renderer lights them), the picture
    // taken as their effects would begin, and what was kept put in the place of what they drew: from there on, for whoever
    // reads it, the frame is yours again, standing still. Nothing has to settle, before or after.
    std::atomic<bool> g_brief{ false }, g_quickKept{ false }, g_hopBad{ false };   // g_hopBad: the marked frame is no use, but not yours either
    std::atomic<int> g_quickFails{ 0 };
    float g_shotW = 1.0f, g_shotH = 1.0f;      // the part of it the world was drawn in
    bool LensFrame() { return g_hopActive.load() && (!g_brief.load() || g_hopMarked.load()); }
    void QuickBefore();
    void QuickAfter(bool a_lens);
    // Frames not to be shown now: a hop's own, and those after it until everything is back (as PresentHook has it).
    bool NotYours(std::int64_t a_now)
    {
        if (g_hopActive.load()) return LensFrame();
        if (g_waitRestore.load()) return a_now < g_holdUntil.load();
        return g_holdAfter.load() > 0 || a_now < g_holdUntil.load();
    }
    // 2.6.3: your own short (Shorts::FilmYours): the finished scene, before the HUD and every page go on it, fifteen times a
    // second: the middle of it, as tall as the screen and nine sixteenths as wide. The card copies, a later frame reads: no
    // frame waits for one.
    constexpr int kFilmFps = 15;
    std::atomic<bool> g_filmOn{ false };
    std::mutex g_filmMx;
    Screen::FilmSink g_filmSink;       // g_filmMx
    struct FilmSlot
    {
        W::ID3D11Texture2D* tex = nullptr;
        W::D3D11_TEXTURE2D_DESC desc{};
        std::int64_t at = 0;
        bool out = false;
        int looked = 0;
    };
    std::array<FilmSlot, 4> g_filmSlots;   // render thread
    std::int64_t g_filmNext = 0;
    void FilmFrame(const Buffer& a_b)
    {
        if (!g_filmOn.load()) {
            for (auto& s : g_filmSlots) {
                if (s.tex) s.tex->Release();
                s = {};
            }
            g_filmNext = 0;
            return;
        }
        const int bpp = BytesPerPixel(a_b.desc.format);
        for (auto& s : g_filmSlots) {
            if (!s.out || ++s.looked < 2) continue;
            W::D3D11_MAPPED_SUBRESOURCE m{};
            if (a_b.ctx->Map(s.tex, 0, W::D3D11_MAP_READ, s.looked > 30 ? 0 : 0x100000, &m) < 0 || !m.data) continue;   // (0x100000: don't wait for it)
            const auto w = static_cast<int>(s.desc.width), h = static_cast<int>(s.desc.height);
            const std::size_t row = static_cast<std::size_t>(w) * bpp;
            auto raw = std::make_shared<std::vector<std::uint8_t>>(row * h);
            for (int y = 0; y < h; ++y) std::memcpy(raw->data() + row * y, static_cast<const std::uint8_t*>(m.data) + static_cast<std::size_t>(m.rowPitch) * y, row);
            a_b.ctx->Unmap(s.tex, 0);
            s.out = false;
            Screen::FilmSink sink;
            {
                std::scoped_lock lock(g_filmMx);
                sink = g_filmSink;
            }
            if (sink) sink(s.at, w, h, [raw, w, h, fmt = s.desc.format] {
                std::vector<std::uint8_t> rgba;
                if (!ToRgba(*raw, w, h, fmt, rgba)) rgba.clear();
                return rgba;
            });
        }
        const auto now = Clock::now().time_since_epoch().count();
        const auto step = std::chrono::duration_cast<Clock::duration>(std::chrono::microseconds(1000000 / kFilmFps)).count();
        if (now < g_filmNext) return;
        const auto slot = std::find_if(g_filmSlots.begin(), g_filmSlots.end(), [](const FilmSlot& s) { return !s.out; });
        if (slot == g_filmSlots.end()) return;   // the card is behind: this one is left out
        g_filmNext = g_filmNext + step > now ? g_filmNext + step : now + step;
        auto d = a_b.desc;
        d.width = std::min(a_b.desc.width, a_b.desc.height * 9 / 16) & ~1u;
        d.height = a_b.desc.height & ~1u;
        d.mipLevels = 1, d.arraySize = 1, d.usage = W::D3D11_USAGE_STAGING, d.bindFlags = 0, d.cpuAccessFlags = W::D3D11_CPU_ACCESS_READ, d.miscFlags = 0;
        if (slot->tex && (slot->desc.width != d.width || slot->desc.height != d.height || slot->desc.format != d.format)) slot->tex->Release(), slot->tex = nullptr;
        if (!slot->tex) {
            if (a_b.dev->CreateTexture2D(&d, nullptr, &slot->tex) < 0) slot->tex = nullptr;
            if (!slot->tex) return;
            slot->desc = d;
        }
        W::D3D11_BOX box{};
        box.left = (a_b.desc.width - d.width) / 2, box.right = box.left + d.width, box.top = 0, box.bottom = d.height, box.front = 0, box.back = 1;
        a_b.ctx->CopySubresourceRegion(slot->tex, 0, 0, 0, 0, a_b.tex, 0, &box);
        slot->out = true, slot->looked = 0, slot->at = now;
    }
    // Render thread, as the finished scene comes out of post-processing.
    void SceneDone()
    {
        if (g_source.load() == 0) return;
        Buffer b;
        FrameBuffer(b);
        if (!b) return;
        if (g_source.load() < 0) {   // not looked at yet: this frame's, for Check
            if (!g_hopActive.load() && !g_checking.load() && KeepCopy(g_world, b)) g_sceneTex = b.tex, g_checking = true;
            return;
        }
        if (!NotYours(Clock::now().time_since_epoch().count())) {
            KeepCopy(g_world, b);
            FilmFrame(b);   // 2.6.3
            return;
        }
        if (!g_sourceHop.load()) return;
        if (!g_brief.load() && g_hopActive.load() && g_hopMarked.load() && !g_hopBad.load() && g_hopSeen.load() + 1 >= g_hopFrames.load()) g_shotReady = KeepCopy(g_shot, b);
        if (!g_world.valid || !Fits(g_world, b.desc)) return;
        b.ctx->CopySubresourceRegion(b.tex, 0, 0, 0, 0, g_world.tex, 0, nullptr);
        // nothing moves in it, whatever the camera's jump says (frame generation goes by this)
        if (auto* mv = reinterpret_cast<W::ID3D11RenderTargetView*>(b.rd->renderTargets[RE::RENDER_TARGETS::kMOTION_VECTOR].RTV)) {
            const float still[4]{};
            b.ctx->ClearRenderTargetView(mv, still);
        }
        g_covered = true;
    }
    // 2.1.9: set while the world is drawn a second time in one frame (ExtraView below).
    std::atomic<bool> g_extraOn{ false }, g_extraPost{ false };
    void ExtraScene();
    // 2.6.0: what is bound to the graphics card where the game itself binds nothing: the pixel shader's constant buffers
    // from 3 and textures from 16 up (Community Shaders' settings, its table of lights, shadows, cube maps...). It binds
    // several of them once a frame, and the upscaler and the effects at the end of your view leave others there: the
    // hidden camera's view, drawn after them in the same frame, had everything that asks for light or shadow black, and
    // only hair, eyes and flames came out. So they are looked at as your own world is finished, before the effects, and
    // put there again for the second view. What was there after your view goes back after it.
    struct Slots
    {
        static constexpr std::uint32_t kBufferFrom = 3, kBuffers = 11, kViewFrom = 16, kViews = 112;   // to the ends of 14 and 128
        std::array<W::ID3D11Buffer*, kBuffers> ps{}, vs{}, cs{};
        std::array<W::ID3D11ShaderResourceView*, kViews> views{};
        bool taken = false;
        void Take(W::ID3D11DeviceContext* a_ctx)
        {
            Drop();
            a_ctx->PSGetConstantBuffers(kBufferFrom, kBuffers, ps.data());
            a_ctx->VSGetConstantBuffers(kBufferFrom, kBuffers, vs.data());
            a_ctx->CSGetConstantBuffers(kBufferFrom, kBuffers, cs.data());
            a_ctx->PSGetShaderResources(kViewFrom, kViews, views.data());
            taken = true;
        }
        void Put(W::ID3D11DeviceContext* a_ctx) const
        {
            if (!taken) return;
            constexpr std::uint32_t kPerFrame = 12 - kBufferFrom;   // the camera's own buffer: the game's to bind
            for (std::uint32_t i = 0; i < kBuffers; ++i) {
                if (i == kPerFrame) continue;
                a_ctx->PSSetConstantBuffers(kBufferFrom + i, 1, &ps[i]);
                a_ctx->VSSetConstantBuffers(kBufferFrom + i, 1, &vs[i]);
                a_ctx->CSSetConstantBuffers(kBufferFrom + i, 1, &cs[i]);
            }
            a_ctx->PSSetShaderResources(kViewFrom, kViews, views.data());
        }
        void Drop()
        {
            const auto let = [](auto& a_all) {
                for (auto*& p : a_all) {
                    if (p) p->Release();
                    p = nullptr;
                }
            };
            let(ps), let(vs), let(cs), let(views);
            taken = false;
        }
        std::string Differs(const Slots& a_other) const   // for the log: which were not the same any more
        {
            std::string out;
            for (std::uint32_t i = 0; i < kBuffers; ++i) if (ps[i] != a_other.ps[i]) out += std::format("{}b{}", out.empty() ? "" : " ", kBufferFrom + i);
            for (std::uint32_t i = 0; i < kViews; ++i) if (views[i] != a_other.views[i]) out += std::format("{}t{}", out.empty() ? "" : " ", kViewFrom + i);
            return out.empty() ? "none" : out;
        }
    };
    Slots g_worldSlots;   // render thread
    void WorldSlots();
    struct ScenePost
    {
        static void thunk(void* a_this, std::uint32_t a_2, std::uint32_t a_target, void* a_4, bool a_5)
        {
            if (g_extraOn.load()) {   // 2.1.9: a second view's (SecondView below): with the effects, or taken before them
                if (g_extraPost.load()) func(a_this, a_2, a_target, a_4, a_5);
                Util::Safely("The second camera: its finished scene", [] { ExtraScene(); });
                return;
            }
            Util::Safely("The second camera: your world's bindings", [] { WorldSlots(); });   // 2.6.0
            const bool quick = g_brief.load() && g_hopActive.load(), lens = quick && LensFrame();   // 2.6.1
            if (quick) Util::Safely("Pictures: a quick one", [] { QuickBefore(); });
            func(a_this, a_2, a_target, a_4, a_5);
            Util::Safely("Pictures: the finished scene", [] { SceneDone(); });
            if (quick) Util::Safely("Pictures: a quick one's end", [&] { QuickAfter(lens); });
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
    // Game thread, once: the call to the image space effects that end in the frame buffer (100430, 107148; the place
    // Community Shaders hooks for its upscaling), as the outermost of whoever hooked it before.
    void HookScene()
    {
        if (g_sourceHooked.exchange(true)) return;
        if (REL::Module::IsVR()) {
            g_source = 0;
            return;
        }
        const auto site = RELOCATION_ID(100430, 107148).address() + REL::Relocate(0x1F0, 0x1E7);
        if (*reinterpret_cast<const std::uint8_t*>(site) != 0xE8) {
            g_source = 0;
            logger::warn("Pictures: the end of the game's post-processing is not where it should be; NPCs' pictures cannot be kept off the screen here");
            return;
        }
        ScenePost::func = SKSE::GetTrampoline().write_call<5>(site, ScenePost::thunk);
    }

    // 2.1.6: the world before the HUD. Until 2.1.5 the game's menus were switched off while an NPC's picture was taken
    // (UI::ShowMenus), to keep the HUD out of it. Magelight draws every mod's HUD and pages in the game's UI pass, so all
    // of them went with it, World chat too, and came back late: the blink at each picture. Now nothing is hidden: the
    // frame is copied just before the first menu draws (each menu class's PostDisplay is hooked, once), where it is the
    // world alone. Where the UI is drawn into a buffer of its own (frame generation), that copy is empty and the back
    // buffer is the world alone instead: told apart at the first picture.
    W::ID3D11Texture2D* g_preUi = nullptr;
    W::D3D11_TEXTURE2D_DESC g_preUiDesc{};
    std::atomic<bool> g_uiSeen{ false };      // the first menu of this frame has come
    std::atomic<bool> g_preUiReady{ false };  // this frame's copy is there
    std::atomic<bool> g_hopLive{ false };     // this hop leaves the HUD on
    std::atomic<bool> g_uiUnknown{ false };   // neither way works here: the menus are switched off as before
    std::atomic<int> g_uiApart{ -1 };         // -1 not known yet, 0 the UI is drawn over the world, 1 into a buffer of its own
    std::mutex g_menuMx;
    std::map<void**, void (*)(RE::IMenu*)> g_menuDraw;   // a menu class's vtable -> its own PostDisplay

    void CopyWorld()
    {
        auto* rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        auto* ctx = rd ? reinterpret_cast<W::ID3D11DeviceContext*>(rd->context) : nullptr;
        auto* dev = rd ? reinterpret_cast<W::ID3D11Device*>(rd->forwarder) : nullptr;
        if (!ctx || !dev) return;
        W::ID3D11Resource* res = nullptr;
        // the target the game has asked for (it binds it only at the next draw), else the one bound
        if (auto* state = RE::BSGraphics::RendererShadowState::GetSingleton()) {
            const auto idx = static_cast<std::int32_t>(state->GetRuntimeData().renderTargets[0]);
            if (idx >= 0 && idx < static_cast<std::int32_t>(RE::RENDER_TARGETS::kTOTAL)) {
                if (auto* rtv = reinterpret_cast<W::ID3D11RenderTargetView*>(rd->renderTargets[idx].RTV)) rtv->GetResource(&res);
            }
        }
        if (!res) {
            W::ID3D11RenderTargetView* rtv = nullptr;
            ctx->OMGetRenderTargets(1, &rtv, nullptr);
            if (rtv) {
                rtv->GetResource(&res);
                rtv->Release();
            }
        }
        if (!res) return;
        W::ID3D11Texture2D* tex = nullptr;
        if (res->QueryInterface(W::IID_ID3D11Texture2D, reinterpret_cast<void**>(&tex)) < 0) tex = nullptr;
        res->Release();
        if (!tex) return;
        W::D3D11_TEXTURE2D_DESC d{};
        tex->GetDesc(&d);
        if (d.sampleDesc.count == 1 && d.width >= 640 && d.height >= 360) {
            if (g_preUi && (g_preUiDesc.width != d.width || g_preUiDesc.height != d.height || g_preUiDesc.format != d.format)) {
                g_preUi->Release();
                g_preUi = nullptr;
            }
            if (!g_preUi) {
                auto kd = d;
                kd.mipLevels = 1;
                kd.arraySize = 1;
                kd.usage = W::D3D11_USAGE_DEFAULT;
                kd.bindFlags = 0;
                kd.cpuAccessFlags = 0;
                kd.miscFlags = 0;
                if (dev->CreateTexture2D(&kd, nullptr, &g_preUi) < 0) g_preUi = nullptr;
                g_preUiDesc = d;
            }
            if (g_preUi) {
                ctx->CopySubresourceRegion(g_preUi, 0, 0, 0, 0, tex, 0, nullptr);
                g_preUiReady = true;
            }
        }
        tex->Release();
    }
    // Three small squares of a frame's middle, one after another.
    std::vector<std::uint8_t> Squares(const Buffer& a_b, W::ID3D11Texture2D* a_from)
    {
        constexpr std::uint32_t kSide = 96;
        std::vector<std::uint8_t> out;
        for (const std::uint32_t q : { 1u, 2u, 3u }) {
            auto d = a_b.desc;
            d.width = d.height = kSide;
            d.mipLevels = d.arraySize = 1;
            d.usage = W::D3D11_USAGE_DEFAULT;
            d.bindFlags = d.cpuAccessFlags = d.miscFlags = 0;
            W::ID3D11Texture2D* small_ = nullptr;
            if (a_b.dev->CreateTexture2D(&d, nullptr, &small_) < 0 || !small_) return {};
            const std::uint32_t x = a_b.desc.width * q / 4 - kSide / 2, y = a_b.desc.height / 2 - kSide / 2;
            const W::D3D11_BOX box{ x, y, 0, x + kSide, y + kSide, 1 };
            a_b.ctx->CopySubresourceRegion(small_, 0, 0, 0, 0, a_from, 0, &box);
            std::vector<std::uint8_t> raw;
            W::D3D11_TEXTURE2D_DESC got{};
            if (!ReadTexture(small_, raw, got).empty()) return {};   // (takes the reference)
            out.insert(out.end(), raw.begin(), raw.end());
        }
        return out;
    }
    // Render thread, as the first menu of a frame is about to draw: is the world still as post-processing left it?
    void Check()
    {
        if (!g_checking.exchange(false) || g_source.load() >= 0 || !g_world.valid) return;
        Buffer b;
        FrameBuffer(b);
        if (!b) return;
        bool same = false;
        float alike = 0.0f;
        if (Fits(g_world, b.desc)) {
            // another buffer by now: the HUD has one of its own here (some frame generation), and the world's is left alone
            const auto before = Squares(b, g_world.tex), now = b.tex == g_sceneTex ? Squares(b, b.tex) : before;
            if (before.empty() || before.size() != now.size()) return;
            const std::size_t bpp = BytesPerPixel(b.desc.format), n = before.size() / bpp;
            std::size_t eq = 0, lit = 0;
            for (std::size_t i = 0; i < n; ++i) {
                eq += std::memcmp(&before[i * bpp], &now[i * bpp], bpp == 4 ? 3 : bpp) == 0;
                bool any = false;
                for (std::size_t k = 0; k < (bpp == 4 ? 3 : bpp); ++k) any = any || now[i * bpp + k];
                lit += any;
            }
            if (lit * 20 < n) return;   // a black screen (a fade, a load) says nothing
            alike = static_cast<float>(eq) / static_cast<float>(n);
            same = alike > 0.9f;
        }
        if (same) {
            if (++g_alike < 3) return;
            g_source = 1;
            std::string gen;   // for a report: who makes frames here
            for (const auto& [dll, what] : { std::pair{ L"sl.dlss_g.dll", "DLSS frame generation" }, std::pair{ L"nvngx_dlssg.dll", "DLSS frame generation's model" },
                     std::pair{ L"amd_fidelityfx_framegeneration_dx12.dll", "FSR frame generation" }, std::pair{ L"sl.interposer.dll", "Streamline" } }) {
                if (::GetModuleHandleW(dll)) gen += (gen.empty() ? "" : ", ") + std::string(what);
            }
            logger::info("Pictures: NPCs' pictures are taken out of the frame before it is shown ({}x{}, format {}); your own view stays on the screen (loaded here: {})", b.desc.width, b.desc.height,
                static_cast<int>(b.desc.format), gen.empty() ? "no frame generation" : gen);
        } else if (++g_unlike >= 60) {   // (a panel over the middle may be up just now: looked at again later, Prepare)
            g_unlike = 0, g_alike = 0;
            g_source = 0;
            ++g_failed;
            logger::warn("Pictures: something draws over the world after the game's post-processing here ({:.0f}% alike), so an NPC's picture could show on your screen: none are taken (Never show NPCs' pictures, wcPictureHidden)", alike * 100.0f);
        }
    }

    void MenuDraws(RE::IMenu* a_menu)
    {
        if (g_checking.load()) Util::Safely("Pictures: the check", [] { Check(); });
        if (g_hopLive.load() && !g_sourceHop.load() && g_hopActive.load() && g_hopMarked.load() && g_hopSeen.load() + 1 >= g_hopFrames.load() && !g_uiSeen.exchange(true)) {
            Util::Safely("Pictures: the world before the HUD", [] { CopyWorld(); });
        }
        void (*own)(RE::IMenu*) = nullptr;
        {
            std::scoped_lock lock(g_menuMx);
            if (const auto it = g_menuDraw.find(*reinterpret_cast<void***>(a_menu)); it != g_menuDraw.end()) own = it->second;
        }
        if (own) own(a_menu);
    }
    // Game thread, before a hop: the menus that are up have their PostDisplay hooked (a class once for good).
    bool WatchMenus()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return false;
        int up = 0;
        for (const auto& menu : ui->menuStack) {
            if (!menu) continue;
            auto** vtbl = *reinterpret_cast<void***>(menu.get());
            void** slot = &vtbl[6];   // PostDisplay
            if (*slot == reinterpret_cast<void*>(&MenuDraws)) {
                ++up;
                continue;
            }
            std::scoped_lock lock(g_menuMx);
            if (g_menuDraw.contains(vtbl)) continue;   // someone hooked it after us: they call ours
            DWORD old = 0;
            if (!::VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) continue;
            g_menuDraw[vtbl] = reinterpret_cast<void (*)(RE::IMenu*)>(*slot);
            *slot = reinterpret_cast<void*>(&MenuDraws);
            ::VirtualProtect(slot, sizeof(void*), old, &old);
            ++up;
        }
        return up > 0;
    }
    // How much of a picture is nothing at all (exactly 0), 0 to 1, from some 4000 of its pixels.
    float Empty(const std::vector<std::uint8_t>& a_raw, const W::D3D11_TEXTURE2D_DESC& a_d)
    {
        const std::size_t bpp = BytesPerPixel(a_d.format), count = bpp ? a_raw.size() / bpp : 0;
        if (!count) return 1.0f;
        const std::size_t step = std::max<std::size_t>(1, count / 4001);
        std::size_t n = 0, zero = 0;
        for (std::size_t i = step / 2; i < count; i += step, ++n) {
            bool none = true;
            for (std::size_t b = 0; b < (bpp == 4 ? 3 : bpp); ++b) none = none && a_raw[i * bpp + b] == 0;   // the alpha of an 8-bit frame says nothing
            zero += none;
        }
        return n ? static_cast<float>(zero) / static_cast<float>(n) : 1.0f;
    }
    // The hop's picture with the HUD left on: the copy from before the menus, or the back buffer where the UI has a
    // buffer of its own. Render thread.
    std::string ReadWorld(W::IDXGISwapChain* a_sc, std::vector<std::uint8_t>& a_raw, W::D3D11_TEXTURE2D_DESC& a_d)
    {
        if (g_sourceHop.load()) {   // 2.1.8
            if (!g_shotReady || !g_shot.tex) return "the frame was not there";
            g_shot.tex->AddRef();
            return ReadTexture(g_shot.tex, a_raw, a_d);
        }
        if (g_uiApart.load() == 1) return ReadBack(a_sc, a_raw, a_d);
        if (!g_preUiReady.load() || !g_preUi) {
            g_uiUnknown = true;
            logger::warn("Pictures: the frame could not be copied before the HUD; the HUD is hidden for pictures from now on, as before 2.1.6");
            return "the frame before the HUD was not there";
        }
        g_preUi->AddRef();
        auto why = ReadTexture(g_preUi, a_raw, a_d);
        if (!why.empty() || g_uiApart.load() == 0) return why;
        // the first picture: is it the world?
        const float copy = Empty(a_raw, a_d);
        std::vector<std::uint8_t> back;
        W::D3D11_TEXTURE2D_DESC bd{};
        if (ReadBack(a_sc, back, bd).empty()) {
            const float screen = Empty(back, bd);
            const bool apart = copy > 0.5f && screen < copy - 0.25f;
            g_uiApart = apart ? 1 : 0;
            logger::info("Pictures: the HUD stays on while an NPC takes one ({}; {}x{}, format {}; empty: {:.0f}% before the HUD, {:.0f}% of the back buffer)",
                apart ? "it is drawn into a buffer of its own here" : "the frame is taken just before it is drawn", a_d.width, a_d.height, static_cast<int>(a_d.format), copy * 100.0f, screen * 100.0f);
            if (apart) {
                a_raw = std::move(back);
                a_d = bd;
            }
        }
        return {};
    }

    // ---- 2.2.0: a picture's pixels, read without the game waiting for them --------------------------------------------
    // Until 2.1.9 the frame's copy was read at once: the game stood still until the graphics card had come to it and
    // 40 MB and more had been copied, 8 ms on a quiet card and 84 on a busy one. Now the card is asked for the copy, each
    // later present looks whether it is there (never waiting; half a second at most), and a worker takes the pixels.
    void PixelsToPicture(std::vector<std::uint8_t> a_raw, const W::D3D11_TEXTURE2D_DESC& a_d, const std::string& a_why, const Screen::Pixels& a_done)
    {
        if (!a_why.empty()) {
            a_done({}, 0, 0, a_why);
            return;
        }
        std::vector<std::uint8_t> rgba;
        if (!ToRgba(a_raw, static_cast<int>(a_d.width), static_cast<int>(a_d.height), a_d.format, rgba)) {
            if (g_hopLive.load() && !g_sourceHop.load() && g_uiApart.load() != 1) g_uiUnknown = true;   // 2.1.6: the back buffer next time
            a_done({}, 0, 0, std::format("the screen is in a format Oculory can't read ({})", static_cast<int>(a_d.format)));
            return;
        }
        a_done(std::move(rgba), static_cast<int>(a_d.width), static_cast<int>(a_d.height), {});
    }
    struct Late   // the render thread's, but for state
    {
        W::ID3D11Texture2D* staging = nullptr;
        W::D3D11_TEXTURE2D_DESC desc{};
        std::atomic<int> state{ 0 };   // 0 free, 1 the card is copying, 2 a worker reads it, 3 read: to be let go of
        int looked = 0;
        std::int64_t since = 0, used = 0;
        Screen::Pixels done;
        std::uint32_t w = 0, h = 0;    // 2.5.0: the part of it that was drawn (an upscaler draws the world smaller), 0 all of it
        bool dark = false;             // 2.6.0: a black one is no picture (the hidden camera's)
        bool tone = false;             // 2.5.0: the main colour, taken before the game's effects: Oculory's own tone curve
    };
    Late g_late, g_extraLate;          // a hop's picture; the hidden camera's
    bool ToneToRgba(const std::vector<std::uint8_t>& a_raw, int a_w, int a_h, W::DXGI_FORMAT a_fmt, std::vector<std::uint8_t>& a_out);
    float DarkShare(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h, int a_pw, int a_ph);   // 2.6.0
    // 2.6.1: the world as an upscaler has it drawn, smaller than the screen, made as large as the screen: a sharp curve
    // through four pixels (Lanczos, clamped to them so nothing rings), across and then down. A worker thread.
    std::vector<std::uint8_t> Enlarged(const std::vector<std::uint8_t>& a_in, int a_w, int a_h, int a_ow, int a_oh)
    {
        struct Tap
        {
            int at[4];
            float w[4];
        };
        const auto taps = [](int a_from, int a_to) {
            std::vector<Tap> out(static_cast<std::size_t>(a_to));
            const auto curve = [](float x) {
                x = std::abs(x);
                if (x < 1e-4f) return 1.0f;
                if (x >= 2.0f) return 0.0f;
                const float p = 3.14159265f * x;
                return 2.0f * std::sin(p) * std::sin(p * 0.5f) / (p * p);
            };
            for (int i = 0; i < a_to; ++i) {
                const float c = (static_cast<float>(i) + 0.5f) * static_cast<float>(a_from) / static_cast<float>(a_to) - 0.5f;
                const int base = static_cast<int>(std::floor(c)) - 1;
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) out[i].at[k] = std::clamp(base + k, 0, a_from - 1), sum += out[i].w[k] = curve(c - static_cast<float>(base + k));
                for (float& w : out[i].w) w /= sum;
            }
            return out;
        };
        const auto mix = [](const std::uint8_t* const (&a_p)[4], const float (&a_w)[4], int a_c) {
            float v = 0.0f;
            for (int k = 0; k < 4; ++k) v += static_cast<float>(a_p[k][a_c]) * a_w[k];
            const float lo = std::min(a_p[1][a_c], a_p[2][a_c]), hi = std::max(a_p[1][a_c], a_p[2][a_c]);
            return static_cast<std::uint8_t>(std::clamp(v, std::max(0.0f, lo - 12.0f), std::min(255.0f, hi + 12.0f)) + 0.5f);
        };
        const auto tx = taps(a_w, a_ow), ty = taps(a_h, a_oh);
        std::vector<std::uint8_t> wide(static_cast<std::size_t>(a_ow) * a_h * 4), out(static_cast<std::size_t>(a_ow) * a_oh * 4);
        for (int y = 0; y < a_h; ++y) {
            const auto* row = &a_in[static_cast<std::size_t>(y) * a_w * 4];
            auto* to = &wide[static_cast<std::size_t>(y) * a_ow * 4];
            for (int x = 0; x < a_ow; ++x, to += 4) {
                const auto& t = tx[x];
                const std::uint8_t* const p[4] = { row + t.at[0] * 4, row + t.at[1] * 4, row + t.at[2] * 4, row + t.at[3] * 4 };
                for (int c = 0; c < 3; ++c) to[c] = mix(p, t.w, c);
                to[3] = 255;
            }
        }
        for (int y = 0; y < a_oh; ++y) {
            const auto& t = ty[y];
            const std::uint8_t* const r[4] = { &wide[static_cast<std::size_t>(t.at[0]) * a_ow * 4], &wide[static_cast<std::size_t>(t.at[1]) * a_ow * 4],
                &wide[static_cast<std::size_t>(t.at[2]) * a_ow * 4], &wide[static_cast<std::size_t>(t.at[3]) * a_ow * 4] };
            auto* to = &out[static_cast<std::size_t>(y) * a_ow * 4];
            for (int x = 0; x < a_ow; ++x, to += 4) {
                const std::uint8_t* const p[4] = { r[0] + x * 4, r[1] + x * 4, r[2] + x * 4, r[3] + x * 4 };
                for (int c = 0; c < 3; ++c) to[c] = mix(p, t.w, c);
                to[3] = 255;
            }
        }
        return out;
    }
    bool LateStart(Late& a_l, const Kept& a_shot, Screen::Pixels& a_done)
    {
        if (a_l.state.load() != 0 || !a_shot.tex || !a_shot.valid) return false;
        W::ID3D11Device* dev = nullptr;
        a_shot.tex->GetDevice(&dev);
        if (!dev) return false;
        W::ID3D11DeviceContext* ctx = nullptr;
        dev->GetImmediateContext(&ctx);
        if (a_l.staging && (a_l.desc.width != a_shot.desc.width || a_l.desc.height != a_shot.desc.height || a_l.desc.format != a_shot.desc.format)) {
            a_l.staging->Release();
            a_l.staging = nullptr;
        }
        if (!a_l.staging) {
            auto sd = a_shot.desc;
            sd.mipLevels = 1;
            sd.arraySize = 1;
            sd.sampleDesc = { 1, 0 };
            sd.usage = W::D3D11_USAGE_STAGING;
            sd.bindFlags = 0;
            sd.cpuAccessFlags = W::D3D11_CPU_ACCESS_READ;
            sd.miscFlags = 0;
            if (dev->CreateTexture2D(&sd, nullptr, &a_l.staging) < 0) a_l.staging = nullptr;
            a_l.desc = a_shot.desc;
        }
        const bool ok = ctx && a_l.staging;
        if (ok) {
            ctx->CopySubresourceRegion(a_l.staging, 0, 0, 0, 0, a_shot.tex, 0, nullptr);
            a_l.done = std::move(a_done);
            a_l.looked = 0;
            a_l.since = Clock::now().time_since_epoch().count();
            a_l.state = 1;
        }
        if (ctx) ctx->Release();
        dev->Release();
        return ok;
    }
    void LateTick(Late& a_l, std::int64_t a_now)   // each present
    {
        const int state = a_l.state.load();
        if (state == 2 || !a_l.staging) return;
        const auto since = [&](std::int64_t a_then) { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::duration(a_now - a_then)).count(); };
        if (state == 0) {
            if (since(a_l.used) > 120000) {   // two minutes without a picture: its memory back
                a_l.staging->Release();
                a_l.staging = nullptr;
            }
            return;
        }
        W::ID3D11Device* dev = nullptr;
        W::ID3D11DeviceContext* ctx = nullptr;
        a_l.staging->GetDevice(&dev);
        if (dev) dev->GetImmediateContext(&ctx);
        if (ctx && state == 3) {
            ctx->Unmap(a_l.staging, 0);
            a_l.used = a_now;
            a_l.state = 0;
        } else if (ctx) {
            constexpr std::uint32_t kDontWait = 0x100000;                                   // D3D11_MAP_FLAG_DO_NOT_WAIT
            constexpr auto kStillDrawing = static_cast<W::HRESULT>(0x887A000A);             // DXGI_ERROR_WAS_STILL_DRAWING
            ++a_l.looked;
            const auto waited = since(a_l.since);
            W::D3D11_MAPPED_SUBRESOURCE m{};
            const auto hr = ctx->Map(a_l.staging, 0, W::D3D11_MAP_READ, waited > 500 ? 0 : kDontWait, &m);
            if (hr >= 0 && m.data) {
                a_l.state = 2;
                Util::Spawn("Snap.cpp: a picture's pixels", [l = &a_l, tone = a_l.tone, check = a_l.dark, w = a_l.w, h = a_l.h, m, d = a_l.desc, looked = a_l.looked, waited, done = std::move(a_l.done)]() mutable {
                    std::vector<std::uint8_t> raw;
                    std::string why;
                    const int fullW = static_cast<int>(d.width), fullH = static_cast<int>(d.height);
                    if (w && w < d.width) d.width = w;
                    if (h && h < d.height) d.height = h;
                    try {
                        const std::size_t row = static_cast<std::size_t>(d.width) * BytesPerPixel(d.format);
                        raw.resize(row * d.height);
                        for (std::uint32_t y = 0; y < d.height; ++y) std::memcpy(raw.data() + row * y, static_cast<const std::uint8_t*>(m.data) + static_cast<std::size_t>(m.rowPitch) * y, row);
                    } catch (...) {
                        why = "no memory for the picture";
                    }
                    l->state = 3;   // let go of at the next present
                    logger::info("Pictures: the picture's pixels came {} ms later, at present {} after it (your game did not wait for them)", waited, looked);
                    if (!tone) return PixelsToPicture(std::move(raw), d, why, done);
                    std::vector<std::uint8_t> rgba;
                    const int iw = static_cast<int>(d.width), ih = static_cast<int>(d.height);
                    if (why.empty() && !ToneToRgba(raw, iw, ih, d.format, rgba)) why = std::format("a format Oculory can't read ({})", static_cast<int>(d.format));
                    if (why.empty() && check) {   // 2.6.0
                        const float dark = DarkShare(rgba, iw, ih, iw, ih);
                        if (dark > 0.62f) why = std::format("{} ({:.0f}% of it black)", Screen::kUnlit, dark * 100.0f);
                    }
                    if (why.empty() && (iw < fullW || ih < fullH)) return done(Enlarged(rgba, iw, ih, fullW, fullH), fullW, fullH, {});   // 2.6.1
                    done(std::move(rgba), why.empty() ? iw : 0, why.empty() ? ih : 0, why);
                });
            } else if (hr != kStillDrawing) {
                auto done = std::move(a_l.done);
                a_l.used = a_now;
                a_l.state = 0;
                Util::Spawn("Snap.cpp: no pixels", [done = std::move(done)] { done({}, 0, 0, "the copy of the screen could not be read"); });
            }
        }
        if (ctx) ctx->Release();
        if (dev) dev->Release();
    }
    void ExtraIdle(std::int64_t a_now);
    void HopOver()
    {
        if (g_brief.exchange(false)) {   // 2.6.1: nothing to wait for: the next frame is yours, and nobody has seen another
            g_quickKept = false;
            g_hopActive = false;
            return;
        }
        if (g_hopHold.load() || g_sourceHop.load()) {   // set before the hop ends, so no present slips through between
            g_holdAfter = 2;
            g_holdUntil = (Clock::now() + std::chrono::milliseconds(250)).time_since_epoch().count();
            g_waitRestore = true;
        }
        g_hopActive = false;
        if (g_hopDof.exchange(false)) Reshade::DofRestore();
    }
    // How long your own view stood still for a picture, for the log: presents, how long in all, and the longest one.
    struct Still
    {
        int frames = 0;
        std::int64_t from = 0, last = 0, longest = 0;
    } g_still;   // the render thread's
    void StillFrame(std::int64_t a_now, bool a_still)
    {
        auto& s = g_still;
        if (a_still) {
            if (s.frames++ == 0) s.from = s.last = a_now, s.longest = 0;
            s.longest = std::max(s.longest, a_now - s.last);
            s.last = a_now;
        } else if (s.frames > 0) {
            const auto ms = [](std::int64_t a_t) { return std::chrono::duration<double, std::milli>(Clock::duration(a_t)).count(); };
            logger::info("Pictures: your view stood still for {} frame(s) for it, {:.0f} ms (the longest frame {:.0f} ms)", s.frames, ms(a_now - s.from), ms(std::max(s.longest, a_now - s.last)));
            s.frames = 0;
        }
    }

    void HopFrame(W::IDXGISwapChain* a_sc)
    {
        const int n = ++g_hopSeen;
        if (n < g_hopFrames.load()) return;
        const bool quick = g_brief.load();
        if (g_late.state.load() == 0) {   // 2.6.1: a quick one is from before the effects
            const auto part = [&](std::uint32_t a_n, float a_s) { return quick && a_s > 0.2f && a_s < 0.999f ? static_cast<std::uint32_t>(static_cast<float>(a_n) * a_s) & ~1u : 0u; };
            g_late.tone = quick, g_late.dark = false;
            g_late.w = part(g_shot.desc.width, g_shotW), g_late.h = part(g_shot.desc.height, g_shotH);
        }
        if (g_sourceHop.load() && g_shotReady) {   // 2.2.0: read later, nothing waits
            Screen::Pixels done;
            {
                std::scoped_lock lock(g_hopMx);
                done = std::move(g_hopDone);
                g_hopDone = nullptr;
            }
            bool later = false;
            try {
                later = done && LateStart(g_late, g_shot, done);
            } catch (...) {}
            if (later) {
                HopOver();
                return;
            }
            std::scoped_lock lock(g_hopMx);
            g_hopDone = std::move(done);
        }
        if (quick) {   // (nothing else could read it)
            Screen::Pixels done;
            {
                std::scoped_lock lock(g_hopMx);
                done = std::move(g_hopDone);
                g_hopDone = nullptr;
            }
            const bool drawn = g_shotReady;
            HopOver();
            if (!drawn && ++g_quickFails == 2) logger::warn("Pictures: the quick way gave nothing twice; pictures are taken the slow way until the game is started again");
            if (done) Util::Spawn("Snap.cpp: no quick picture", [done = std::move(done), drawn] { done({}, 0, 0, drawn ? "the picture before it is still being read" : "nothing was drawn"); });
            return;
        }
        std::vector<std::uint8_t> raw;
        W::D3D11_TEXTURE2D_DESC d{};
        std::string why;
        try {
            why = g_hopLive.load() ? ReadWorld(a_sc, raw, d) : ReadBack(a_sc, raw, d);
        } catch (...) {
            why = "reading the screen threw an error";
        }
        Screen::Pixels done;
        {
            std::scoped_lock lock(g_hopMx);
            done = std::move(g_hopDone);
            g_hopDone = nullptr;
        }
        HopOver();
        if (!done) return;
        Util::Spawn("Snap.cpp:426 worker", [raw = std::move(raw), d, why, done = std::move(done)]() mutable {
            PixelsToPicture(std::move(raw), d, why, done);
        });
    }

    W::HRESULT PresentHook(W::IDXGISwapChain* a_this, std::uint32_t a_sync, std::uint32_t a_flags)
    {
        if (a_this == g_swap) {
            Poses::ArmDrawn();   // 2.1.6
            const auto now = Clock::now().time_since_epoch().count();
            // 2.1.8: a frame whose world was covered with yours goes out as it is, its HUD live; one that was not is held
            const bool covered = g_covered.exchange(false);
            Util::Safely("Pictures: the pixels", [&] { LateTick(g_late, now), LateTick(g_extraLate, now), ExtraIdle(now); });   // 2.2.0
            const bool lens = LensFrame();
            StillFrame(now, lens || (g_waitRestore.load() && now < g_holdUntil.load()) || g_holdAfter.load() > 0);
            const auto held = [&] { return covered ? g_present(a_this, a_sync, a_flags) : HeldPresent(a_this, a_sync, a_flags); };
            if (g_hopActive.load()) {
                const auto holdFor = std::chrono::milliseconds(std::max(400, g_hopFrames.load() * 45));
                const bool hold = lens && (g_hopHold.load() || g_sourceHop.load()) && now - g_hopSince.load() < std::chrono::duration_cast<Clock::duration>(holdFor).count();
                if (g_hopMarked.exchange(false) && !g_hopBad.exchange(false)) HopFrame(a_this);
                g_uiSeen = false;
                g_preUiReady = false;
                g_shotReady = false;
                if (hold) return held();
            } else if (g_waitRestore.load()) {   // 2.0.4: until the game thread has put everything back (250 ms at most)
                if (now < g_holdUntil.load()) return held();
                g_waitRestore = false;
                g_holdAfter = 0;
            } else if (g_holdAfter.load() > 0 || now < g_holdUntil.load() || (g_paintWait.load() && now < g_paintCap.load())) {
                if (g_holdAfter.load() > 0) --g_holdAfter;
                if (g_heldPresents.fetch_add(1) == 0) g_heldSince = now;
                return held();
            }
            if (g_paintWait.exchange(false)) Probe::Note("the screen moved on without the box's word that it had drawn (350 ms)");
            if (const int held = g_heldPresents.exchange(0); held > 0) {
                const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::duration(now - g_heldSince.load())).count();
                Probe::Note(std::format("the screen was held after the picture: {} present(s), {} ms", held, ms));
            }
            if (g_source.load() == 1) g_keptValid = false;   // (never an old one)
            else if (!g_hopActive.load() && KeepRefresh()) KeepFrame(a_this);   // 2.0.5: the frame a hold would show again
            if (g_armed.load() && Clock::now().time_since_epoch().count() >= g_armAt.load()) {
                g_armed = false;
                try {
                    Grab(a_this);
                } catch (...) {
                    Util::Spawn("Snap.cpp:456 worker", []() { Fail("reading the screen threw an error"); });
                }
            }
        }
        return g_present(a_this, a_sync, a_flags);
    }

    // Game thread. The game's swap chain, with our Present in its vtable.
    bool Hook()
    {
        if (g_present) return true;
        auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
        if (!renderer) return false;
        auto* sc = renderer->GetRuntimeData().renderWindows[0].swapChain;
        if (!sc) return false;
        auto** vtbl = *reinterpret_cast<void***>(sc);
        void** slot = &vtbl[8];   // IUnknown 3, IDXGIObject 4, IDXGIDeviceSubObject 1, then Present
        DWORD old = 0;
        if (!::VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) return false;
        g_present = reinterpret_cast<PresentFn>(*slot);
        *slot = reinterpret_cast<void*>(&PresentHook);
        ::VirtualProtect(slot, sizeof(void*), old, &old);
        g_swap = sc;
        logger::info("Pictures: the swap chain's Present is hooked (the picture button, eye pictures)");
        return true;
    }

    // ---- 2.1.9: a second camera -----------------------------------------------------------------------------------
    // The world drawn twice in one frame: yours as always, then once more from another place, copied out, and your frame
    // put back before the HUD goes on it. Your camera is never seen to move and no frame of yours is held.
    //  - Where: Main::DrawWorld (35559, 36558) calls Main::RenderPlayerView (35560, 36559), which builds the lists of what
    //    is in view, the shadow maps, the world and (seen on the first use) the post-processing. The call is wrapped: after
    //    yours, the same function runs again with the camera moved. After, not before: what others keep per frame
    //    (Community Shaders' depth pyramid, for one) is made by the first view of a frame, and that must be yours.
    //  - What the second view overwrites and later parts of the frame still read is kept and put back: the frame buffer,
    //    the main colour, the main depth, the motion vectors, and the camera matrices the engine keeps from frame to frame
    //    (motion vectors are worked out from the last ones).
    //  - The effects (tone mapping, and the upscaler's and Community Shaders' hooks on them) keep a history over frames.
    //    With a_post they run for the second view too, which that history then holds one frame of; without, its picture is
    //    taken before them, from the main colour, and given a tone curve of Oculory's own.
    // Everything here runs on the thread that draws the world.
    struct ExtraJob
    {
        bool post = false, read = true;
        std::function<bool()> place;       // the camera to its place; false: not now
        std::function<void()> back;        // and back, whatever happened
        std::function<void(Screen::ExtraResult)> done;   // a worker thread
        Screen::Pixels pixels;             // 2.5.0: a real picture: only this, read without anything waiting for it
        std::uint32_t serial = 0;
    };
    std::mutex g_extraMx;
    std::optional<ExtraJob> g_extraJob;
    std::atomic<bool> g_extraWanted{ false };
    void WorldSlots()   // your own world is drawn, its effects to come: only for a frame that a hidden picture follows
    {
        if (!g_extraWanted.load()) return;
        Buffer b;
        FrameBuffer(b);
        if (b) g_worldSlots.Take(b.ctx);
    }
    // 2.6.0: how the second view is begun: 0 with your world's bindings; 1 the same, as a new frame by the game's own count
    // (what the game does once a frame is done again); 2 with neither. Eyes.cpp goes on to the next when pictures come
    // out unlit, and keeps the one that works (hcWay).
    std::atomic<int> g_way{ 0 };
    // How much of a picture (its first a_pw x a_ph) is black, 0 to 1. A dark cellar has some 20%, a view without light 75 and more.
    float DarkShare(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h, int a_pw, int a_ph)
    {
        const int pw = a_pw > 0 && a_pw < a_w ? a_pw : a_w, ph = a_ph > 0 && a_ph < a_h ? a_ph : a_h;
        std::size_t n = 0, dark = 0;
        for (int y = ph / 120; y < ph; y += std::max(1, ph / 60)) {
            for (int x = pw / 160; x < pw; x += std::max(1, pw / 80)) {
                const auto* p = &a_rgba[(static_cast<std::size_t>(y) * a_w + x) * 4];
                ++n;
                if (std::max({ p[0], p[1], p[2] }) <= 5) ++dark;
            }
        }
        return n ? static_cast<float>(dark) / static_cast<float>(n) : 0.0f;
    }
    Kept g_extraShot, g_extraOwn, g_extraMain, g_extraDepth, g_extraMotion;
    bool g_extraShotReady = false, g_extraPostInside = false;
    std::int64_t g_extraUsed = 0;                 // render thread: the last picture's time
    std::atomic<int> g_extraViews{ 0 };           // 2.5.0: pictures the hidden camera drew this session
    std::atomic<float> g_extraCost{ 0.0f };       // ms on the processor, on average
    std::atomic<bool> g_extraInUse{ false };      // its textures are there
    int g_extraDrawn = 0;

    // A whole texture kept (every mip, any format), and put back.
    bool KeepWhole(Kept& a_k, W::ID3D11Texture2D* a_tex, const Buffer& a_b)
    {
        a_k.valid = false;
        if (!a_tex) return false;
        W::D3D11_TEXTURE2D_DESC d{};
        a_tex->GetDesc(&d);
        if (a_k.tex && !(a_k.desc.width == d.width && a_k.desc.height == d.height && a_k.desc.format == d.format && a_k.desc.mipLevels == d.mipLevels && a_k.desc.arraySize == d.arraySize)) {
            a_k.tex->Release();
            a_k.tex = nullptr;
        }
        if (!a_k.tex) {
            auto kd = d;
            kd.usage = W::D3D11_USAGE_DEFAULT;
            kd.cpuAccessFlags = 0;
            kd.miscFlags = 0;
            if (a_b.dev->CreateTexture2D(&kd, nullptr, &a_k.tex) < 0) a_k.tex = nullptr;
            if (!a_k.tex) return false;
            a_k.desc = d;
        }
        a_b.ctx->CopyResource(a_k.tex, a_tex);
        a_k.valid = true;
        return true;
    }
    void PutWhole(const Kept& a_k, W::ID3D11Texture2D* a_tex, const Buffer& a_b)
    {
        if (a_k.valid && a_k.tex && a_tex) a_b.ctx->CopyResource(a_tex, a_k.tex);
    }
    void Drop(Kept& a_k)
    {
        if (a_k.tex) a_k.tex->Release();
        a_k = {};
    }
    W::ID3D11Texture2D* Target(RE::BSGraphics::RendererData* a_rd, RE::RENDER_TARGET a_t) { return a_rd ? reinterpret_cast<W::ID3D11Texture2D*>(a_rd->renderTargets[a_t].texture) : nullptr; }
    W::ID3D11Texture2D* MainDepth()
    {
        auto* r = RE::BSGraphics::Renderer::GetSingleton();
        return r ? reinterpret_cast<W::ID3D11Texture2D*>(r->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].texture) : nullptr;
    }

    // The second view's scene, as its post-processing begins (or has ended, with a_post).
    void ExtraScene()
    {
        g_extraPostInside = true;
        if (g_extraShotReady) return;
        Buffer b;
        FrameBuffer(b);
        if (!b) return;
        g_extraShotReady = KeepWhole(g_extraShot, g_extraPost.load() ? b.tex : Target(b.rd, RE::RENDER_TARGETS::kMAIN), b);
    }

    // The matrices the engine keeps for each camera from one frame to the next (BSGraphics::State's cache: 0x290 bytes a
    // camera on SE and AE, each beginning with the camera's address).
    struct CameraCache
    {
        std::vector<std::uint8_t> bytes;
        void* at = nullptr;
        std::size_t count = 0;
        static constexpr std::size_t kOne = 0x290;
        void Keep()
        {
            bytes.clear();
            auto* state = RE::BSGraphics::State::GetSingleton();
            if (!state) return;
            auto& cache = state->GetRuntimeData().cameraDataCacheA;
            count = cache.size();
            at = cache.data();
            if (!at || count == 0 || count > 64) return;
            // it is what it should be: one of them is the world's camera
            const auto* world = RE::Main::WorldRootCamera();
            bool found = false;
            for (std::size_t i = 0; i < count; ++i) found = found || *reinterpret_cast<void**>(static_cast<std::uint8_t*>(at) + i * kOne) == world;
            if (!found) return;
            bytes.assign(static_cast<std::uint8_t*>(at), static_cast<std::uint8_t*>(at) + count * kOne);
        }
        bool Put() const
        {
            auto* state = RE::BSGraphics::State::GetSingleton();
            if (bytes.empty() || !state) return false;
            auto& cache = state->GetRuntimeData().cameraDataCacheA;
            if (static_cast<void*>(cache.data()) != at || cache.size() < count) return false;
            std::memcpy(at, bytes.data(), bytes.size());
            return true;
        }
    };

    // ---- 2.6.1: a quick picture (see g_brief) -----------------------------------------------------------------------
    struct OwnFrameSet   // what the effects, the upscaler and frame generation read of a frame: the render thread's
    {
        static constexpr std::array kColors{ RE::RENDER_TARGETS::kMAIN, RE::RENDER_TARGETS::kMOTION_VECTOR, RE::RENDER_TARGETS::kNORMAL_TAAMASK_SSRMASK,
            RE::RENDER_TARGETS::kUNDERWATER_MASK, RE::RENDER_TARGETS::kREFRACTION_NORMALS, RE::RENDER_TARGETS::kSAO_CAMERAZ, RE::RENDER_TARGETS::kTEMPORAL_AA_MASK };
        static constexpr std::array kDepths{ RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN, RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN_COPY, RE::RENDER_TARGETS_DEPTHSTENCIL::kPOST_ZPREPASS_COPY };
        std::array<Kept, kColors.size()> colors;
        std::array<Kept, kDepths.size()> depths;
        CameraCache cameras;
        std::int64_t used = 0;
        bool there = false;
        static W::ID3D11Texture2D* Depth(std::size_t i)
        {
            auto* r = RE::BSGraphics::Renderer::GetSingleton();
            return r ? reinterpret_cast<W::ID3D11Texture2D*>(r->GetDepthStencilData().depthStencils[kDepths[i]].texture) : nullptr;
        }
        bool Keep(const Buffer& a_b)
        {
            there = true;
            for (std::size_t i = 0; i < colors.size(); ++i) KeepWhole(colors[i], Target(a_b.rd, kColors[i]), a_b);
            for (std::size_t i = 0; i < depths.size(); ++i) KeepWhole(depths[i], Depth(i), a_b);
            return colors[0].valid && colors[1].valid && depths[0].valid;   // the world's colour, motion and depth it must be
        }
        void Put(const Buffer& a_b) const
        {
            for (std::size_t i = 0; i < colors.size(); ++i) PutWhole(colors[i], Target(a_b.rd, kColors[i]), a_b);
            for (std::size_t i = 0; i < depths.size(); ++i) PutWhole(depths[i], Depth(i), a_b);
        }
        void Drop()
        {
            for (auto& k : colors) ::Drop(k);
            for (auto& k : depths) ::Drop(k);
            there = false;
        }
    } g_ownSet;
    void QuickBefore()   // the effects of a frame are about to begin
    {
        Buffer b;
        FrameBuffer(b);
        if (!b) return;
        if (!LensFrame()) {   // yours, the last one before the lens: kept (again, if the camera could not go yet)
            g_ownSet.used = Clock::now().time_since_epoch().count();
            if (!g_ownSet.Keep(b)) {
                g_quickFails = 2;
                g_quickKept = false;
                logger::warn("Pictures: no room on the graphics card to keep a frame of yours; pictures are taken the slow way");
            }
            return;
        }
        if (!g_hopBad.load() && g_hopSeen.load() + 1 >= g_hopFrames.load()) {
            const auto& scale = RE::BSGraphics::State::GetSingleton()->GetRuntimeData();
            g_shotW = scale.dynamicResolutionWidthRatio, g_shotH = scale.dynamicResolutionHeightRatio;
            g_shotReady = KeepWhole(g_shot, Target(b.rd, RE::RENDER_TARGETS::kMAIN), b);
        }
        g_ownSet.Put(b);
        if (auto* mv = reinterpret_cast<W::ID3D11RenderTargetView*>(b.rd->renderTargets[RE::RENDER_TARGETS::kMOTION_VECTOR].RTV)) {
            const float still[4]{};   // nothing moves: it is the same frame again
            b.ctx->ClearRenderTargetView(mv, still);
        }
    }
    void QuickAfter(bool a_lens)   // and have ended
    {
        if (a_lens) {
            g_ownSet.cameras.Put();   // the next frame's motion goes from your last view, not from the lens
            return;
        }
        g_ownSet.cameras.Keep();
        g_quickKept = g_quickFails.load() < 2 && g_world.valid;
        static bool s_said = false;
        if (g_quickKept.load() && !std::exchange(s_said, true)) {
            int colors = 0, depths = 0;
            for (const auto& k : g_ownSet.colors) colors += k.valid;
            for (const auto& k : g_ownSet.depths) depths += k.valid;
            const auto& d = g_ownSet.colors[0].desc;
            const auto& scale = RE::BSGraphics::State::GetSingleton()->GetRuntimeData();
            logger::info("Pictures: quick ones, {} frame(s) from the lens (kept of your frame: {} image(s), {} depth(s), cameras {}; {}x{} format {}, scale {:.3f} x {:.3f})", g_hopFrames.load(), colors, depths,
                g_ownSet.cameras.bytes.empty() ? "no" : "yes", d.width, d.height, static_cast<int>(d.format), scale.dynamicResolutionWidthRatio, scale.dynamicResolutionHeightRatio);
            spdlog::default_logger()->flush();   // should the game stop in the first one, this is the last line
        }
    }

    // What a second view cost the graphics card: two timestamps round it, read some frames later without waiting.
    struct GpuClock
    {
        W::ID3D11Query *disjoint = nullptr, *from = nullptr, *to = nullptr;
        bool out = false;
        bool Begin(const Buffer& a_b)
        {
            if (out) return false;
            const auto make = [&](W::ID3D11Query*& a_q, W::D3D11_QUERY a_what) {
                if (a_q) return true;
                const W::D3D11_QUERY_DESC d{ a_what, 0 };
                if (a_b.dev->CreateQuery(&d, &a_q) < 0) a_q = nullptr;
                return a_q != nullptr;
            };
            if (!make(disjoint, W::D3D11_QUERY_TIMESTAMP_DISJOINT) || !make(from, W::D3D11_QUERY_TIMESTAMP) || !make(to, W::D3D11_QUERY_TIMESTAMP)) return false;
            a_b.ctx->Begin(disjoint);
            a_b.ctx->End(from);
            return out = true;
        }
        void End(const Buffer& a_b)
        {
            if (!out) return;
            a_b.ctx->End(to);
            a_b.ctx->End(disjoint);
        }
        // Milliseconds; -1 not there yet, -2 it cannot be told.
        float Read(const Buffer& a_b)
        {
            if (!out) return -2.0f;
            W::D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
            std::uint64_t t0 = 0, t1 = 0;
            if (a_b.ctx->GetData(disjoint, &dj, sizeof dj, 0) != 0 || a_b.ctx->GetData(from, &t0, sizeof t0, 0) != 0 || a_b.ctx->GetData(to, &t1, sizeof t1, 0) != 0) return -1.0f;
            out = false;
            if (dj.disjoint || !dj.frequency || t1 < t0) return -2.0f;
            return static_cast<float>(static_cast<double>(t1 - t0) * 1000.0 / static_cast<double>(dj.frequency));
        }
    } g_extraClock;

    // The view just drawn, waiting for its pixels and its time on the card.
    struct ExtraAfter
    {
        bool on = false, read = false, post = false;
        int frames = 0;
        Screen::ExtraResult r;
        std::function<void(Screen::ExtraResult)> done;
    } g_extraAfter;

    float Ms(Clock::duration a_d) { return std::chrono::duration<float, std::milli>(a_d).count(); }

    // The main colour (linear light, nothing over 1 cut) to a picture: exposed by its own average, a filmic curve.
    bool ToneToRgba(const std::vector<std::uint8_t>& a_raw, int a_w, int a_h, W::DXGI_FORMAT a_fmt, std::vector<std::uint8_t>& a_out)
    {
        const std::size_t n = static_cast<std::size_t>(a_w) * a_h;
        const auto small10 = [](std::uint32_t v) { return Half(static_cast<std::uint16_t>((v & 0x3FF) << 5)); };   // 5e5m to 5e10m
        const auto small11 = [](std::uint32_t v) { return Half(static_cast<std::uint16_t>((v & 0x7FF) << 4)); };   // 5e6m
        const auto at = [&](std::size_t i, float (&c)[3]) {
            if (a_fmt == W::DXGI_FORMAT_R11G11B10_FLOAT) {
                std::uint32_t v;
                std::memcpy(&v, &a_raw[i * 4], 4);
                c[0] = small11(v), c[1] = small11(v >> 11), c[2] = small10(v >> 22);
            } else {
                std::uint16_t h[3];
                std::memcpy(h, &a_raw[i * 8], 6);
                for (int k = 0; k < 3; ++k) c[k] = Half(h[k]);
            }
            for (float& f : c) f = std::isfinite(f) && f > 0.0f ? f : 0.0f;
        };
        if (a_fmt != W::DXGI_FORMAT_R11G11B10_FLOAT && a_fmt != W::DXGI_FORMAT_R16G16B16A16_FLOAT) return false;
        if (a_raw.size() < n * static_cast<std::size_t>(BytesPerPixel(a_fmt))) return false;
        double sum = 0.0;
        std::size_t counted = 0;
        for (std::size_t i = 0; i < n; i += 97) {
            float c[3];
            at(i, c);
            sum += std::log(1.0e-4 + 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]);
            ++counted;
        }
        const float average = static_cast<float>(std::exp(sum / static_cast<double>(std::max<std::size_t>(1, counted))));
        const float gain = std::clamp(0.18f / std::max(average, 1.0e-4f), 0.25f, 6.0f);
        a_out.resize(n * 4);
        for (std::size_t i = 0; i < n; ++i) {
            float c[3];
            at(i, c);
            for (int k = 0; k < 3; ++k) {
                const float x = c[k] * gain;
                const float y = std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
                a_out[i * 4 + k] = static_cast<std::uint8_t>(std::lround(std::pow(y, 1.0f / 1.6f) * 255.0f));
            }
            a_out[i * 4 + 3] = 255;
        }
        return true;
    }

    // Later frames: the pixels are read and the time asked for.
    void ExtraRead()
    {
        auto& a = g_extraAfter;
        if (!a.on || ++a.frames < 4) return;
        Buffer b;
        FrameBuffer(b);
        if (b && a.r.gpuMs < 0.0f && a.r.gpuMs > -1.5f) a.r.gpuMs = g_extraClock.Read(b);
        if (a.r.gpuMs == -1.0f && a.frames < 30) return;
        g_extraClock.out = false;
        a.on = false;
        auto r = std::move(a.r);
        auto done = std::move(a.done);
        a.done = nullptr;
        std::vector<std::uint8_t> raw;
        W::D3D11_TEXTURE2D_DESC d{};
        if (a.read && r.error.empty()) {
            if (!g_extraShotReady || !g_extraShot.tex) {
                r.error = "nothing was drawn";
            } else if (const int bpp = BytesPerPixel(g_extraShot.desc.format); g_extraShot.desc.format == W::DXGI_FORMAT_R32G32B32A32_FLOAT || bpp <= 0) {
                r.error = std::format("a format that cannot be read ({})", static_cast<int>(g_extraShot.desc.format));
            } else {
                const auto t0 = Clock::now();
                g_extraShot.tex->AddRef();
                r.error = ReadTexture(g_extraShot.tex, raw, d);
                r.readMs = Ms(Clock::now() - t0);
            }
        }
        std::vector<std::uint8_t> own;
        W::D3D11_TEXTURE2D_DESC od{};
        if (a.read && r.error.empty() && !a.post && g_extraMain.valid && g_extraMain.tex && BytesPerPixel(g_extraMain.desc.format) > 0) {
            g_extraMain.tex->AddRef();
            if (!ReadTexture(g_extraMain.tex, own, od).empty()) own.clear();
        }
        Util::Spawn("The second camera's picture", [raw = std::move(raw), own = std::move(own), od, d, post = a.post, read = a.read, r = std::move(r), done = std::move(done)]() mutable {
            if (read && r.error.empty()) {
                r.w = static_cast<int>(d.width), r.h = static_cast<int>(d.height), r.format = static_cast<int>(d.format);
                if (!(post ? ToRgba(raw, r.w, r.h, d.format, r.rgba) : ToneToRgba(raw, r.w, r.h, d.format, r.rgba))) r.error = std::format("a format that cannot be read ({})", r.format);
                else r.dark = DarkShare(r.rgba, r.w, r.h, post ? 0 : static_cast<int>(static_cast<float>(r.w) * r.scaleW), post ? 0 : static_cast<int>(static_cast<float>(r.h) * r.scaleH));
                if (!own.empty() && ToneToRgba(own, static_cast<int>(od.width), static_cast<int>(od.height), od.format, r.own)) {   // 2.6.0: your own world, the same way
                    r.ownW = static_cast<int>(od.width), r.ownH = static_cast<int>(od.height);
                    r.ownDark = DarkShare(r.own, r.ownW, r.ownH, static_cast<int>(static_cast<float>(r.ownW) * r.scaleW), static_cast<int>(static_cast<float>(r.ownH) * r.scaleH));
                }
            }
            if (done) done(std::move(r));
        });
    }

    // How much your own view's middle changed since the last frame, for the test (Screen::WatchOwn): 0 to 255, on average.
    std::atomic<int> g_ownWatch{ 0 };   // frames still to measure
    std::vector<std::uint8_t> g_ownLast;
    std::vector<float> g_ownMoved;      // under g_extraMx
    void OwnFrame()
    {
        if (g_ownWatch.load() <= 0) return;
        Buffer b;
        FrameBuffer(b);
        if (!b) return;
        const auto raw = Squares(b, b.tex);
        std::vector<std::uint8_t> rgba;
        const int bpp = BytesPerPixel(b.desc.format), n = bpp > 0 ? static_cast<int>(raw.size()) / bpp : 0;
        if (n <= 0 || !ToRgba(raw, n, 1, b.desc.format, rgba)) {
            g_ownWatch = 0;
            return;
        }
        if (g_ownLast.size() == rgba.size()) {
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < rgba.size(); ++i) sum += i % 4 == 3 ? 0u : static_cast<std::uint64_t>(std::abs(static_cast<int>(rgba[i]) - static_cast<int>(g_ownLast[i])));
            std::scoped_lock lock(g_extraMx);
            g_ownMoved.push_back(static_cast<float>(static_cast<double>(sum) / (static_cast<double>(n) * 3.0)));
        }
        g_ownLast = std::move(rgba);
        if (--g_ownWatch == 0) g_ownLast.clear();
    }

    void (*g_beforeDraw)() = nullptr;   // 2.6.1 (WatchDraw)
    void (*g_afterDraw)() = nullptr;
    struct PlayerView
    {
        static void thunk(void* a_main, bool a_2, bool a_3)
        {
            if (g_beforeDraw) Util::Safely("The frame before the world is drawn", [] { g_beforeDraw(); });
            func(a_main, a_2, a_3);
            if (g_afterDraw) Util::Safely("The frame after the world is drawn", [] { g_afterDraw(); });
            if (g_ownWatch.load() > 0) Util::Safely("The second camera: your view", [] { OwnFrame(); });
            if (g_extraAfter.on) Util::Safely("The second camera: the picture", [] { ExtraRead(); });
            if (g_extraWanted.load()) Util::Safely("The second camera", [&] { Again(a_main, a_2, a_3); });
        }
        static void Again(void* a_main, bool a_2, bool a_3)
        {
            if (g_extraAfter.on || g_extraLate.state.load() != 0 || g_hopActive.load() || NotYours(Clock::now().time_since_epoch().count())) return;   // the next frame
            // 2.6.0: asked for after your world's bindings could be looked at: the next frame (three at most: the effects may not be in this call)
            static int s_unseen = 0;
            if (!g_worldSlots.taken && g_way.load() != 2 && ++s_unseen <= 3) return;
            s_unseen = 0;
            ExtraJob job;
            {
                std::scoped_lock lock(g_extraMx);
                g_extraWanted = false;
                if (!g_extraJob) return;
                job = std::move(*g_extraJob);
                g_extraJob.reset();
            }
            Screen::ExtraResult r;
            const auto refuse = [&](std::string a_why) {
                r.error = std::move(a_why);
                if (job.pixels) return Util::Spawn("The hidden camera's answer", [pixels = std::move(job.pixels), why = r.error] { pixels({}, 0, 0, why); });
                if (job.done) Util::Spawn("The second camera's answer", [done = std::move(job.done), r]() mutable { done(std::move(r)); });
            };
            Buffer b;
            FrameBuffer(b);
            if (!b) return refuse("the frame buffer could not be read");
            const auto begun = Clock::now();
            auto* main = Target(b.rd, RE::RENDER_TARGETS::kMAIN);
            auto* motion = Target(b.rd, RE::RENDER_TARGETS::kMOTION_VECTOR);
            auto* depth = MainDepth();
            if (!KeepWhole(g_extraOwn, b.tex, b) || !KeepWhole(g_extraMain, main, b)) return refuse("no room for a copy of your frame");
            KeepWhole(g_extraMotion, motion, b);
            KeepWhole(g_extraDepth, depth, b);
            CameraCache cameras;
            cameras.Keep();
            auto& scale = RE::BSGraphics::State::GetSingleton()->GetRuntimeData();
            const float sw = scale.dynamicResolutionWidthRatio, sh = scale.dynamicResolutionHeightRatio;
            if (job.place && !job.place()) {
                if (job.back) job.back();
                return refuse("the camera could not be put there");
            }
            const bool first = g_extraDrawn++ < 6;
            if (first) {
                logger::info("Second camera: drawing the world again ({}; {}x{} format {}, main {}, depth {}, motion {}; cameras kept: {}; dynamic resolution {:.3f} x {:.3f})",
                    job.post ? "with the effects" : "before the effects", b.desc.width, b.desc.height, static_cast<int>(b.desc.format), static_cast<int>(g_extraMain.desc.format),
                    g_extraDepth.valid ? "kept" : "not kept", g_extraMotion.valid ? "kept" : "not kept", cameras.bytes.empty() ? "no" : std::to_string(cameras.count), sw, sh);
                spdlog::default_logger()->flush();   // a crash in there is then found by this line
            }
            g_extraShotReady = g_extraPostInside = false;
            g_extraPost = job.post;
            const bool clocked = !job.pixels && g_extraClock.Begin(b);
            const auto drawing = Clock::now();
            const int way = g_way.load();   // 2.6.0
            Slots after;
            after.Take(b.ctx);
            if (first) logger::info("Second camera: way {}; bound otherwise than while your world was drawn: {}", way, g_worldSlots.taken ? g_worldSlots.Differs(after) : std::string("not looked at"));
            if (way != 2) g_worldSlots.Put(b.ctx);
            if (way == 1) ++RE::BSGraphics::State::GetSingleton()->frameCount;
            g_extraOn = true;
            func(a_main, a_2, a_3);
            g_extraOn = false;
            after.Put(b.ctx);
            after.Drop();
            g_worldSlots.Drop();
            r.cpuMs = Ms(Clock::now() - drawing);
            if (clocked) g_extraClock.End(b);
            r.postInside = g_extraPostInside;
            if (!g_extraShotReady && !job.post) g_extraShotReady = KeepWhole(g_extraShot, Target(b.rd, RE::RENDER_TARGETS::kMAIN), b);   // the effects come later here
            if (job.back) job.back();
            const bool put = cameras.Put();
            PutWhole(g_extraMain, main, b);
            PutWhole(g_extraDepth, depth, b);
            PutWhole(g_extraMotion, motion, b);
            PutWhole(g_extraOwn, b.tex, b);
            const float sw2 = scale.dynamicResolutionWidthRatio, sh2 = scale.dynamicResolutionHeightRatio;
            scale.dynamicResolutionWidthRatio = sw;
            scale.dynamicResolutionHeightRatio = sh;
            r.scaleW = sw, r.scaleH = sh;
            r.allMs = Ms(Clock::now() - begun);
            r.gpuMs = clocked ? -1.0f : -2.0f;
            if (first) {
                logger::info("Second camera: drawn in {:.1f} ms ({:.1f} ms with everything kept and put back); the effects ran {}; cameras {}; dynamic resolution after it {:.3f} x {:.3f}",
                    r.cpuMs, r.allMs, r.postInside ? "inside the view" : "not inside the view", put ? "put back" : "NOT put back", sw2, sh2);
                spdlog::default_logger()->flush();
            }
            g_extraInUse = true;
            g_extraUsed = Clock::now().time_since_epoch().count();
            if (job.pixels) {   // 2.5.0
                const int n = ++g_extraViews;
                g_extraCost = g_extraCost.load() + (r.allMs - g_extraCost.load()) / static_cast<float>(std::min(n, 20));
                g_extraLate.tone = !job.post, g_extraLate.dark = true;
                const auto part = [&](std::uint32_t a_n, float a_s) { return !job.post && a_s > 0.2f && a_s < 0.999f ? static_cast<std::uint32_t>(static_cast<float>(a_n) * a_s) & ~1u : 0u; };
                g_extraLate.w = part(g_extraShot.desc.width, sw), g_extraLate.h = part(g_extraShot.desc.height, sh);
                if (!g_extraShotReady || !LateStart(g_extraLate, g_extraShot, job.pixels)) return refuse("nothing was drawn, or it could not be copied");
                return;
            }
            g_extraAfter = { true, job.read, job.post, 0, std::move(r), std::move(job.done) };
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
    // Render thread, each present: two minutes without a picture, and the textures it needs are given back.
    void ExtraIdle(std::int64_t a_now)
    {
        if (g_ownSet.there && !g_hopActive.load() && Clock::duration(a_now - g_ownSet.used) > std::chrono::minutes(2)) g_ownSet.Drop();   // 2.6.1
        if (!g_extraInUse.load() || g_extraWanted.load() || g_extraAfter.on || g_extraLate.state.load() != 0) return;
        if (Clock::duration(a_now - g_extraUsed) < std::chrono::minutes(2)) return;
        for (auto* k : { &g_extraShot, &g_extraOwn, &g_extraMain, &g_extraDepth, &g_extraMotion }) Drop(*k);
        g_extraShotReady = false, g_extraInUse = false;
    }
    std::atomic<int> g_viewHook{ 0 };   // 0 not tried, 1 in, -1 not here
    std::string g_viewWhy;
    bool HookView()
    {
        if (g_viewHook.load() != 0) return g_viewHook.load() == 1;
        g_viewHook = -1;
        if (REL::Module::IsVR()) {
            g_viewWhy = "not for Skyrim VR";
            return false;
        }
        const auto draws = RELOCATION_ID(35559, 36558).address(), view = RELOCATION_ID(35560, 36559).address();
        const auto calls = [&](std::uintptr_t a_at) {
            if (*reinterpret_cast<const std::uint8_t*>(a_at) != 0xE8) return std::uintptr_t{ 0 };
            return a_at + 5 + *reinterpret_cast<const std::int32_t*>(a_at + 1);
        };
        std::uintptr_t site = 0;
        if (calls(draws + 0x11D) == view) site = draws + 0x11D;
        for (std::uintptr_t at = draws; !site && at < draws + 0x400; ++at) {
            if (calls(at) == view) site = at;
        }
        if (!site && calls(draws + 0x11D)) {   // the right place, already wrapped by someone (a jump back out to their module)
            const auto to = calls(draws + 0x11D);
            const auto base = REL::Module::get().base();
            if (to < base || to > base + REL::Module::get().segment(REL::Segment::textx).size() + 0x1000) site = draws + 0x11D;
        }
        if (!site) {
            g_viewWhy = "the call that draws your view was not found in this version of the game";
            logger::warn("Second camera: {}", g_viewWhy);
            return false;
        }
        PlayerView::func = SKSE::GetTrampoline().write_call<5>(site, PlayerView::thunk);
        g_viewHook = 1;
        logger::info("Second camera: the call that draws your view is wrapped (+{:X})", site - draws);
        return true;
    }

    // A timer that gives up a step left too long (an aim nobody finished, a grab that never came).
    void Watch(std::uint32_t a_serial, Step a_step, std::chrono::seconds a_after, const char* a_why)
    {
        Util::Spawn("Snap.cpp:486 worker", [a_serial, a_step, a_after, a_why]() {
            std::this_thread::sleep_for(a_after);
            {
                std::scoped_lock lock(g_mx);
                if (g_serial != a_serial || g_step != a_step) return;
            }
            Fail(a_why);
        });
    }

    void AskDescription(const std::string& a_file, const std::vector<std::uint8_t>& a_jpg, const std::vector<std::string>& a_people,
        const std::string& a_place, const std::string& a_when, bool a_shared = false)
    {
        const bool canAsk = SkyNet::Available() && PublicSendCustomPromptToLLM && PublicGetVersion && PublicGetVersion() >= 8;
        if (!canAsk) {
            {
                std::scoped_lock lock(g_mx);
                g_busy.erase(a_file);
            }
            Push({ { "state", "failed" }, { "file", a_file }, { "why", "SkyrimNet isn't running" } });
            return;
        }
        const auto rowValue = Config::Get("wcVisionRow");
        auto row = rowValue.is_string() ? Util::Trim(rowValue.get<std::string>()) : std::string{};
        if (row.empty()) row = "vision";
        const auto nsfw = Config::Get("wcNsfw");
        const json ctx = { { "imageDataUrl", "data:image/jpeg;base64," + Base64(a_jpg) }, { "player_name", Util::PlayerName() },
            { "nsfw", nsfw.is_boolean() && nsfw.get<bool>() }, { "people", a_people }, { "place", a_place }, { "time", a_when }, { "shared", a_shared } };
        logger::info("Picture button: asking SkyrimNet's '{}' row to describe {} ({} KB)", row, a_file, a_jpg.size() / 1024);
        const bool queued = PublicSendCustomPromptToLLM(kPrompt, row.c_str(), Util::Dump(ctx).c_str(), [a_file](const char* a_response, int a_success) {
            auto text = Util::Trim(a_response ? a_response : "");
            while (text.size() >= 2 && (text.front() == '"' || text.front() == '\'') && text.back() == text.front()) text = Util::Trim(text.substr(1, text.size() - 2));
            for (const char* lead : { "Description:", "description:" }) {
                if (text.starts_with(lead)) text = Util::Trim(text.substr(std::strlen(lead)));
            }
            std::replace(text.begin(), text.end(), '\n', ' ');
            if (text.size() > 600) text = text.substr(0, 600);
            const bool ok = a_success && !text.empty();
            {
                std::scoped_lock lock(g_mx);
                g_busy.erase(a_file);
                if (ok) {
                    g_desc[a_file] = text;
                    Save();
                }
            }
            if (ok) {
                logger::info("Picture button: {} is described ({} chars)", a_file, text.size());
                Push({ { "state", "ready" }, { "file", a_file }, { "desc", text } });
            } else {
                logger::warn("Picture button: no description for {}: {}", a_file, a_success ? "an empty answer" : text.substr(0, 300));
                Push({ { "state", "failed" }, { "file", a_file }, { "why", "the vision model gave no description" } });
            }
        });
        if (!queued) {
            {
                std::scoped_lock lock(g_mx);
                g_busy.erase(a_file);
            }
            Push({ { "state", "failed" }, { "file", a_file }, { "why", "SkyrimNet would not take the request" } });
        }
    }
}

namespace Snap
{
    void Begin()
    {
        if (!WorldChat::Enabled()) {
            Chat::System("Pictures go to World chat, which is off (SKSE Menu Framework: Oculory > World chat).");
            return;
        }
        std::uint32_t serial;
        {
            std::scoped_lock lock(g_mx);
            Load();
            if (g_step != Step::Idle && g_step != Step::Pick) return;
            g_step = Step::Aim;
            serial = ++g_serial;
        }
        if (!Hook()) {
            {
                std::scoped_lock lock(g_mx);
                g_step = Step::Idle;
            }
            Chat::System("Couldn't take a picture: the game's renderer isn't ready.");
            return;
        }
        UIState::Close();
        Pictures::Hold(Pictures::kHoldSnap, true);   // no NPC picture session meanwhile (its carrier menus, the GPU)
        Push({ { "state", "aim" }, { "key", Menu::KeyName(static_cast<std::uint32_t>(Config::OpenKey())) } });
        logger::debug("Picture button: aiming");
        Watch(serial, Step::Aim, 180s, "nothing was taken for three minutes");
    }

    void Quick()
    {
        if (!WorldChat::Enabled()) {
            Chat::System("Pictures go to World chat, which is off (SKSE Menu Framework: Oculory > World chat).");
            return;
        }
        {
            std::scoped_lock lock(g_mx);
            Load();
            if (g_step != Step::Idle) return;
            g_step = Step::Aim;
            ++g_serial;
        }
        if (!Hook()) {
            {
                std::scoped_lock lock(g_mx);
                g_step = Step::Idle;
            }
            Chat::System("Couldn't take a picture: the game's renderer isn't ready.");
            return;
        }
        UIState::Close();
        Pictures::Hold(Pictures::kHoldSnap, true);
        g_quick = true;
        Shoot();
    }

    bool Aiming()
    {
        std::scoped_lock lock(g_mx);
        return g_step == Step::Aim;
    }

    void Shoot()
    {
        std::uint32_t serial;
        {
            std::scoped_lock lock(g_mx);
            if (g_step != Step::Aim) return;
            g_step = Step::Grab;
            serial = g_serial;
        }
        // Who is on screen now, and where (the head's place projected through the game's camera, in sight of it).
        std::vector<OnScreen> seen;
        auto* cam = RE::Main::WorldRootCamera();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* camera = RE::PlayerCamera::GetSingleton();
        const auto look = [&](RE::Actor* a, const std::string& name) {
            if (!a || !cam || name.empty() || a->IsDead() || !a->Is3DLoaded()) return;
            const auto place = [&](const RE::NiPoint3& a_at, float& a_x, float& a_y) {
                float x = 0.0f, y = 0.0f, z = 0.0f;
                if (!cam->WorldPtToScreenPt3(a_at, x, y, z, 1e-5f) || z < 0.0f || x < 0.0f || x > 1.0f || y < 0.0f || y > 1.0f) return false;
                a_x = x, a_y = 1.0f - y;
                return true;
            };
            OnScreen o{ name, -1.0f, -1.0f };
            bool any = place(Eyes::Head(a), o.x, o.y);
            if (auto* body = a->Get3D(false)) {   // 2.6.1: a picture of somebody without their head is still one of them
                if (const auto* chest = body->GetObjectByName("NPC Spine2 [Spn2]")) any = place(chest->world.translate, o.bx, o.by) || any;
                if (const auto* hips = body->GetObjectByName("NPC Pelvis [Pelv]")) any = place(hips->world.translate, o.hx, o.hy) || any;
            }
            if (!any) return;
            bool unused = false;
            if (a != player && player && !player->HasLineOfSight(a, unused)) return;
            o.bare = (a != player) && Eyes::Bare(a);
            if (const auto* race = a->GetRace(); race && race->GetFullName() && *race->GetFullName()) {
                const auto kind = Util::GameText(race->GetFullName());
                const auto* npc = a->GetActorBase();
                const char* sex = race->IsChildRace() ? " child" : !npc ? "" : npc->GetSex() == RE::SEX::kFemale ? " woman" : npc->GetSex() == RE::SEX::kMale ? " man" : "";
                o.what = (std::string("AEIOUaeiou").find(kind.front()) != std::string::npos ? "an " : "a ") + kind + sex;
            }
            seen.push_back(std::move(o));
        };
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& handle : lists->highActorHandles) {
                auto a = handle.get();
                if (Util::Gone(a.get())) continue;
                const char* raw = a->GetDisplayFullName();
                look(a.get(), raw && *raw ? Util::GameText(raw) : std::string{});
            }
        }
        if (player && camera && camera->IsInThirdPerson()) look(player, Util::PlayerName());
        {
            std::scoped_lock lock(g_mx);
            g_onScreen = std::move(seen);
            g_place = player ? Eyes::Place(player) : std::string{};
            g_when = Eyes::When();
        }
        UIState::HideForSnap(true);   // our views out of the picture; they come back with the frame
        Push({ { "state", "grab" } });
        g_armAt = (Clock::now() + 150ms).time_since_epoch().count();
        g_armed = true;
        Watch(serial, Step::Grab, 5s, "the screen could not be read in time");
    }

    void Cancel(const char* a_why)
    {
        {
            std::scoped_lock lock(g_mx);
            if (g_step == Step::Idle) return;
            g_step = Step::Idle;
            ++g_serial;
            g_frame.clear();
            g_frame.shrink_to_fit();
        }
        g_armed = false;
        Pictures::Hold(Pictures::kHoldSnap, false);
        UIState::HideForSnap(false);
        Push({ { "state", "cancel" } });
        Util::Spawn("Snap.cpp:645 worker", ClearFrames);
        logger::debug("Picture button: given up ({})", a_why);
    }

    void Cut(const std::string& a_arg)
    {
        json a;
        try { a = json::parse(a_arg); } catch (...) { return; }
        std::vector<std::uint8_t> frame;
        int fw = 0, fh = 0;
        std::vector<OnScreen> onScreen;
        std::string place, when;
        {
            std::scoped_lock lock(g_mx);
            if (g_step != Step::Pick || g_frame.empty()) return;
            onScreen = g_onScreen;
            place = g_place;
            when = g_when;
            g_step = Step::Idle;
            frame = std::move(g_frame);
            g_frame = {};
            fw = g_fw;
            fh = g_fh;
        }
        const auto num = [&a](const char* k, double d) { const auto v = a.value(k, json()); return v.is_number() ? v.get<double>() : d; };
        double x = std::clamp(num("x", 0.0), 0.0, 1.0), y = std::clamp(num("y", 0.0), 0.0, 1.0);
        double w = std::clamp(num("w", 1.0), 0.0, 1.0 - x), h = std::clamp(num("h", 1.0), 0.0, 1.0 - y);
        if (w * fw < 16 || h * fh < 16) x = 0, y = 0, w = 1, h = 1;   // too small to mean anything: the whole screen
        const int px = static_cast<int>(x * fw), py = static_cast<int>(y * fh);
        const int pw = std::clamp(static_cast<int>(w * fw), 1, fw - px), ph = std::clamp(static_cast<int>(h * fh), 1, fh - py);
        std::vector<std::string> people, bare;   // those inside the cut, left to right
        const auto across = [](const OnScreen& o) { return o.x >= 0.0f ? o.x : o.bx >= 0.0f ? o.bx : o.hx; };
        std::sort(onScreen.begin(), onScreen.end(), [&](const OnScreen& a, const OnScreen& b) { return across(a) < across(b); });
        for (const auto& o : onScreen) {
            const bool head = o.x >= x && o.x <= x + w && o.y >= y - 0.05 && o.y <= y + h + 0.05;
            const auto in = [&](float a_x, float a_y) { return a_x >= x && a_x <= x + w && a_y >= y && a_y <= y + h; };
            if (head || in(o.bx, o.by) || in(o.hx, o.hy)) {
                if (people.size() < 6) people.push_back(o.Told(head));
                if (o.bare && bare.size() < 6) bare.push_back(o.name);
            }
        }
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const std::string file = std::format("player_snap_{}.jpg", stamp);
        Push({ { "state", "saving" } });
        Util::Spawn("Snap.cpp:683 worker", [frame = std::move(frame), fw, px, py, pw, ph, file, people = std::move(people), bare = std::move(bare), place, when]() {
            ClearFrames();
            int ow = 0, oh = 0;
            // 2.0.8: up to 2560 px (1280 before), JPEG at 92 (full colour: stb keeps chroma whole above 90); the vision
            // row gets a 1280 px copy
            auto pic = Scaled(frame, fw, px, py, pw, ph, Pictures::LongSide(), ow, oh);
            Neural::Process(pic, ow, oh, "your picture");   // 2.0.8: through DLSS NR first, when it is on
            const auto jpg = Pictures::Jpeg(pic.data(), ow, oh, kKeptQuality);
            if (!WriteFile(Pictures::FolderFs() / std::filesystem::path(file), jpg)) {
                Push({ { "state", "failed" }, { "file", "" }, { "why", "the picture could not be saved" } });
                return;
            }
            Pictures::KeepSmall(file, pic, ow, oh);   // 2.8.0
            {
                std::scoped_lock lock(g_mx);
                g_busy.insert(file);
                g_desc[file] = "";
                g_kind[file] = "snip";
                if (!bare.empty()) g_bare[file] = bare;
                Save();
            }
            logger::info("Picture button: cut {}x{} at {},{} -> {} ({}x{})", pw, ph, px, py, file, ow, oh);
            Push({ { "state", "describing" }, { "file", file }, { "kind", "snip" } });
            AskDescription(file, Screen::VisionJpeg(pic, ow, oh, kVisionMax), people, place, when);
        });
    }

    bool Attach(std::vector<std::uint8_t> a_rgba, int a_w, int a_h, const std::string& a_from, std::vector<std::string> a_people, const json& a_meta)
    {
        {
            std::scoped_lock lock(g_mx);
            Load();
            if (g_step != Step::Idle) return false;   // the player is taking one with the button
        }
        if (a_rgba.size() < static_cast<std::size_t>(a_w) * a_h * 4 || a_w < 16 || a_h < 16) return false;
        auto* player = RE::PlayerCharacter::GetSingleton();
        const bool shared = a_from == "image";   // 2.6.6: from your PC (Share.cpp): not a picture of this place, nor for NR
        const std::string kind = shared ? "upload" : a_from;
        const auto place = player && !shared ? Eyes::Place(player) : std::string{};
        const auto when = shared ? std::string{} : Eyes::When();
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const std::string file = std::format("player_snap_{}.jpg", stamp);
        // 2.8.9: capture bare NPCs visible in this in-game photo/selfie for nude consent checks
        std::vector<std::string> bare;
        if (a_meta.is_object() && a_meta.contains("bare") && a_meta["bare"].is_array()) {
            for (const auto& s : a_meta["bare"]) if (s.is_string() && !s.get<std::string>().empty()) bare.push_back(s.get<std::string>());
        } else if (!shared && player) {
            auto* cam = RE::Main::WorldRootCamera();
            if (auto* lists = RE::ProcessLists::GetSingleton(); cam && lists) {
                for (auto& handle : lists->highActorHandles) {
                    auto a = handle.get();
                    if (!a || a.get() == player || Util::Gone(a.get()) || a->IsDead() || !a->Is3DLoaded() || !Eyes::Bare(a.get())) continue;
                    if (a->GetPosition().GetDistance(player->GetPosition()) > 900.0f) continue;
                    float sx = 0, sy = 0, sz = 0;
                    const auto head = Eyes::Head(a.get());
                    if (!cam->WorldPtToScreenPt3(head, sx, sy, sz, 1e-5f) || sz < 0.0f || sx < 0.0f || sx > 1.0f || sy < 0.0f || sy > 1.0f) continue;
                    bool los = false;
                    if (!player->HasLineOfSight(a.get(), los)) continue;
                    const char* raw = a->GetDisplayFullName();
                    if (raw && *raw && bare.size() < 6) bare.push_back(Util::GameText(raw));
                }
            }
        }
        Util::Spawn("Attached picture", [rgba = std::move(a_rgba), a_w, a_h, file, place, when, a_from, kind, shared, people = std::move(a_people), bare = std::move(bare), meta = a_meta]() {
            int ow = 0, oh = 0;
            auto pic = Scaled(rgba, a_w, 0, 0, a_w, a_h, shared ? 2560 : Pictures::LongSide(), ow, oh);
            if (!shared) Neural::Process(pic, ow, oh, a_from.c_str());
            const auto jpg = Pictures::Jpeg(pic.data(), ow, oh, kKeptQuality);
            if (!WriteFile(Pictures::FolderFs() / std::filesystem::path(file), jpg)) {
                logger::warn("Picture button: the {} picture could not be saved", a_from);
                return;
            }
            Pictures::KeepSmall(file, pic, ow, oh);   // 2.8.0
            {
                std::scoped_lock lock(g_mx);
                g_busy.insert(file);
                g_desc[file] = "";
                g_kind[file] = kind;
                if (!bare.empty()) g_bare[file] = bare;
                Save();
            }
            logger::info("Picture button: a {} picture is attached as {} ({}x{})", a_from, file, ow, oh);
            json ev = { { "state", "attach" }, { "file", file }, { "from", a_from }, { "kind", kind } };
            if (meta.is_object()) {
                for (const auto& [k, v] : meta.items()) ev[k] = v;
            }
            Push(ev);
            AskDescription(file, Screen::VisionJpeg(pic, ow, oh, kVisionMax), people, place, when, shared);
        });
        return true;
    }

    json SkyBookUploads()
    {
        std::scoped_lock lock(g_mx);
        Load();
        json out = json::array();
        for (auto it = g_skybook.rbegin(); it != g_skybook.rend(); ++it) {
            auto row = *it;
            const auto f = row.value("f", std::string{});
            if (const auto d = g_desc.find(f); d != g_desc.end() && !d->second.empty() && row.value("d", std::string{}).empty()) {
                row["d"] = d->second;
            }
            out.push_back(std::move(row));
        }
        return out;
    }

    void ApplyEdit(const std::string& a_arg)
    {
        json j;
        try { j = json::parse(a_arg); } catch (...) { return; }
        const auto file = Util::JStr(j, "file");
        const auto kind = Util::JStr(j, "kind");
        const auto dest = Util::JStr(j, "dest");   // "chat" or "upload"
        const auto caption = Util::Trim(Util::JStr(j, "caption"));
        if (kind == "short") {
            const auto shortId = Util::JStr(j, "shortId");
            const auto title = Util::Trim(Util::JStr(j, "title"));
            const auto onScreen = Util::Trim(Util::JStr(j, "onScreen"));
            const auto filter = Util::JStr(j, "filter");
            std::vector<std::string> effects;
            if (j.contains("effects") && j["effects"].is_array()) {
                for (const auto& e : j["effects"]) if (e.is_string()) effects.push_back(e.get<std::string>());
            }
            const float trimStart = j.contains("trimStart") && j["trimStart"].is_number() ? static_cast<float>(j["trimStart"].get<double>()) : 0.0f;
            const float trimEnd = j.contains("trimEnd") && j["trimEnd"].is_number() ? static_cast<float>(j["trimEnd"].get<double>()) : -1.0f;
            const bool mute = j.value("mute", false);
            Shorts::FinalizeYours(shortId, file, dest == "upload" ? "upload" : "chat", title.empty() ? caption : title, onScreen, filter, effects, trimStart, trimEnd, mute);
            return;
        }
        const bool edited = j.value("edited", false);
        const auto dataUrl = Util::JStr(j, "dataUrl");
        const auto memeText = Util::Trim(Util::JStr(j, "memeText"));
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto place = player ? Eyes::Place(player) : std::string{};
        const auto when = Eyes::When();
        const auto publishSkyBook = [kind, caption, place](const std::string& a_outFile, const std::string& a_desc) {
            const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            const std::string label = kind == "selfie" ? "selfie" : kind == "meme" ? "meme" : kind == "snip" ? "snip" : kind == "upload" ? "image" : "photo";
            {
                std::scoped_lock lock(g_mx);
                Load();
                g_skybook.push_back({ { "f", a_outFile }, { "k", label }, { "d", a_desc }, { "cap", caption }, { "at", place }, { "id", std::format("sb_{}", stamp) } });
                if (g_skybook.size() > 200) g_skybook.erase(g_skybook.begin());
                SaveSkyBook();
            }
            Walls::PostPicture(a_outFile, caption);
            Browser::RefreshPlayerPictures();
            WorldChat::NoteNudeUpload(a_outFile, caption);
            Util::RunOnGameThread([label] { Chat::System("Uploaded your " + label + " to SkyBook."); });
        };

        if (edited && !dataUrl.empty()) {
            const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            const std::string outFile = std::format("player_snap_{}.jpg", stamp);
            const bool toSkyBook = dest == "upload";
            Util::Spawn("Snap.cpp: apply studio edit", [file, outFile, kind, toSkyBook, dataUrl, caption, memeText, place, when, publishSkyBook]() {
                auto bytes = Base64Decode(dataUrl);
                int w = 0, h = 0, n = 0;
                auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4);
                if (!px || w < 16 || h < 16) {
                    if (px) stbi_image_free(px);
                    Push({ { "state", "failed" }, { "file", "" }, { "why", "could not decode edited image" } });
                    return;
                }
                std::vector<std::uint8_t> rgba(px, px + static_cast<std::size_t>(w) * h * 4);
                stbi_image_free(px);
                int ow = 0, oh = 0;
                auto pic = Scaled(rgba, w, 0, 0, w, h, Pictures::LongSide(), ow, oh);
                const auto jpg = Pictures::Jpeg(pic.data(), ow, oh, kKeptQuality);
                if (!WriteFile(Pictures::FolderFs() / std::filesystem::path(outFile), jpg)) {
                    Push({ { "state", "failed" }, { "file", "" }, { "why", "could not save edited image" } });
                    return;
                }
                Pictures::KeepSmall(outFile, pic, ow, oh);
                {
                    std::scoped_lock lock(g_mx);
                    Load();
                    g_busy.insert(outFile);
                    g_desc[outFile] = "";
                    g_kind[outFile] = kind.empty() ? "photo" : kind;
                    if (!file.empty()) {
                        if (const auto bi = g_bare.find(file); bi != g_bare.end() && !bi->second.empty()) g_bare[outFile] = bi->second;
                    }
                    Save();
                }
                if (!file.empty() && file != outFile && MineName(file)) Drop(file);
                if (toSkyBook) {
                    publishSkyBook(outFile, memeText.empty() ? caption : memeText);
                    if (!file.empty()) Push({ { "state", "gone" }, { "file", file } });
                    AskDescription(outFile, Screen::VisionJpeg(pic, ow, oh, kVisionMax), {}, place, when, kind == "upload" || kind == "meme");
                } else {
                    Push({ { "state", "accepted" }, { "file", outFile }, { "oldFile", file }, { "kind", kind }, { "caption", caption }, { "describing", true } });
                    AskDescription(outFile, Screen::VisionJpeg(pic, ow, oh, kVisionMax), {}, place, when, kind == "upload" || kind == "meme");
                }
            });
            return;
        }

        if (file.empty()) return;
        if (dest == "upload") {
            const auto desc = Describe(file);
            publishSkyBook(file, desc.empty() ? caption : desc);
            Push({ { "state", "gone" }, { "file", file } });
        } else {
            Push({ { "state", "accepted" }, { "file", file }, { "kind", kind }, { "caption", caption }, { "describing", false } });
        }
    }

    void Posted(const std::string& a_file) { if (MineName(a_file)) Push({ { "state", "gone" }, { "file", a_file } }); }

    void Drop(const std::string& a_file)
    {
        if (!a_file.starts_with("player_snap_") || !Util::IsLeafName(a_file)) return;
        Push({ { "state", "gone" }, { "file", a_file } });   // 2.6.6
        {
            std::scoped_lock lock(g_mx);
            g_desc.erase(a_file);
            g_kind.erase(a_file);
            g_bare.erase(a_file);
            g_busy.erase(a_file);
            Save();
        }
        std::error_code ec;
        Pictures::Remove(a_file);
        std::filesystem::remove(SmallOf(a_file), ec);
        logger::debug("Picture button: {} dropped", a_file);
    }

    std::vector<std::string> BareSubjects(const std::string& a_file)
    {
        if (a_file.empty()) return {};
        std::scoped_lock lock(g_mx);
        Load();
        const auto it = g_bare.find(a_file);
        return it == g_bare.end() ? std::vector<std::string>{} : it->second;
    }

    void RemoveSkyBookPicture(const std::string& a_file)
    {
        if (a_file.empty()) return;
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            Load();
            const auto before = g_skybook.size();
            std::erase_if(g_skybook, [&](const json& item) { return item.value("f", std::string{}) == a_file; });
            if (g_skybook.size() != before) {
                SaveSkyBook();
                changed = true;
            }
        }
        if (changed) Browser::RefreshPlayerPictures();
    }

    bool Owns(const std::string& a_file)
    {
        if (!a_file.starts_with("player_snap_")) return false;
        {
            std::scoped_lock lock(g_mx);
            Load();
            if (g_desc.contains(a_file)) return true;
        }
        // 2.6.4: one of an earlier session that was never described
        std::error_code ec;
        return MineName(a_file) && Util::IsLeafName(a_file) && std::filesystem::exists(Pictures::FolderFs() / std::filesystem::path(a_file), ec);
    }

    std::string KindOf(const std::string& a_file)
    {
        if (!MineName(a_file)) return {};
        std::scoped_lock lock(g_mx);
        Load();
        const auto it = g_kind.find(a_file);
        return it == g_kind.end() ? "photo" : it->second;
    }

    // 2.6.4: the emoji panel's Photos tab: what you took, newest first, each with a small copy for the panel (they are up to
    // 2560 pixels wide: sixty of them at once are too much for a page). Those that have none yet get it here, a dozen at a time.
    void SendMine()
    {
        static std::atomic<bool> s_busy{ false };
        if (s_busy.exchange(true)) return;
        Util::Spawn("Your photos", [] {
            Util::Safely("Your photos", [] {
                struct One { std::string file, who, desc; bool selfie = false; std::int64_t ms = 0; int day = 0; };
                std::vector<One> all;
                std::error_code ec;
                for (const auto& e : std::filesystem::directory_iterator(Pictures::FolderFs(), ec)) {
                    if (auto name = e.path().filename().string(); MineName(name)) all.push_back({ std::move(name) });
                }
                std::sort(all.begin(), all.end(), [](const One& a, const One& b) { return a.file > b.file; });   // the name carries when it was taken
                if (all.size() > 500) all.resize(500);
                for (auto& o : all) {
                    const std::string_view stamp = std::string_view(o.file).substr(std::strlen("player_snap_"));
                    std::from_chars(stamp.data(), stamp.data() + stamp.size(), o.ms);
                    o.desc = Snap::Describe(o.file), o.selfie = Snap::KindOf(o.file) == "selfie";
                }
                // 2.6.6: then everyone's selfies and photos, the newest first
                std::vector<One> theirs;
                for (const auto& [who, list] : Eyes::List()) {
                    for (const auto& e : list) {
                        if (e.nsfw && !Eyes::ShowsNsfw("wcNsfwBook")) continue;
                        theirs.push_back({ e.file, who, e.description, e.selfie && !e.photo, 0, e.day });
                    }
                }
                std::stable_sort(theirs.begin(), theirs.end(), [](const One& a, const One& b) { return a.day > b.day; });
                if (theirs.size() > 400) theirs.resize(400);
                all.insert(all.end(), std::make_move_iterator(theirs.begin()), std::make_move_iterator(theirs.end()));
                json out = json::array();
                const auto send = [&out](bool a_more) {
                    if (auto* host = Hosts::Get()) host->Call("cbPhotos", Util::Dump(json{ { "photos", out }, { "more", a_more } }));
                };
                int made = 0;
                for (const auto& o : all) {
                    if (!std::filesystem::exists(SmallOf(o.file), ec)) {
                        std::ifstream in(Pictures::FolderFs() / std::filesystem::path(o.file), std::ios::binary);
                        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                        int w = 0, h = 0, n = 0, ow = 0, oh = 0;
                        auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4);
                        if (!px) continue;   // not a picture (any more)
                        const std::vector<std::uint8_t> whole(px, px + static_cast<std::size_t>(w) * h * 4);
                        stbi_image_free(px);
                        const auto little = Scaled(whole, w, 0, 0, w, h, 320, ow, oh);
                        if (!WriteFile(SmallOf(o.file), Pictures::Jpeg(little.data(), ow, oh, 85))) continue;
                        if (++made % 12 == 0) send(true);
                    }
                    out.push_back({ { "f", o.file }, { "t", SmallName(o.file) }, { "d", o.desc }, { "ms", o.ms }, { "w", o.who }, { "k", o.selfie ? "selfie" : "photo" } });
                }
                if (made) logger::info("Picture button: {} small copies made for the emoji panel", made);
                send(false);
            });
            s_busy = false;
        });
    }

    std::string Describe(const std::string& a_file)
    {
        std::scoped_lock lock(g_mx);
        Load();
        const auto it = g_desc.find(a_file);
        return it == g_desc.end() ? std::string{} : it->second;
    }
}

namespace Screen
{
    bool Hook() { return ::Hook(); }
    bool Film(FilmSink a_sink)   // 2.6.3
    {
        if (a_sink && (!::Hook() || g_source.load() != 1)) return false;
        const bool on = static_cast<bool>(a_sink);
        {
            std::scoped_lock lock(g_filmMx);
            g_filmSink = std::move(a_sink);
        }
        g_filmOn = on;
        return true;
    }

    bool BeginHop(bool a_hold, Pixels a_done, int a_frames)
    {
        if (!::Hook() || g_hopActive.load() || g_armed.load()) return false;
        // 2.1.8: only where it can be kept off the screen
        const bool hidden = g_source.load() == 1 && g_world.valid;
        if (!hidden && (g_source.load() == 1 || !MayHop())) return false;
        g_sourceHop = hidden;
        g_shotReady = false;
        {   // 2.6.1
            const auto quick = Config::Get("wcQuick");
            g_brief = hidden && g_sourceHooked.load() && g_quickFails.load() < 2 && (!quick.is_boolean() || quick.get<bool>());
            g_quickKept = false;
            g_hopBad = false;
        }
        {
            std::scoped_lock lock(g_hopMx);
            g_hopDone = std::move(a_done);
        }
        g_hopSeen = 0;
        g_hopMarked = false;
        g_hopHold = a_hold;
        g_uiSeen = false;
        g_preUiReady = false;
        {   // 2.1.6: the HUD left on
            const auto live = Config::Get("wcKeepHud");
            g_hopLive = hidden || ((!live.is_boolean() || live.get<bool>()) && !g_uiUnknown.load() && WatchMenus());
        }
        {
            const auto frames = Config::Get("wcHopFrames");
            g_hopFrames = a_frames > 0 ? a_frames : std::clamp(frames.is_number() ? frames.get<int>() : 10, 3, 30);   // 2.1.1: 10 by default
            if (g_brief.load()) {   // 2.6.1: the first has its shadows and lists of lights still from your place; the second is right
                const auto few = Config::Get("wcQuickFrames");
                g_hopFrames = std::clamp(few.is_number() ? few.get<int>() : 2, 1, 6);
            }
            const auto mode = Config::Get("wcReshadeMode");
            const auto m = mode.is_string() ? mode.get<std::string>() : std::string("dof");
            g_hopDof = !hidden && m != "off" &&   // (2.1.8: the picture is taken before ReShade, which goes on over your own view)
                        Reshade::DofOff(m == "all") > 0;
        }
        g_hopSince = Clock::now().time_since_epoch().count();
        g_hopActive = true;
        return true;
    }
    bool MayHop()
    {
        if (g_source.load() == 1) return true;
        const auto never = Config::Get("wcPictureHidden");
        return never.is_boolean() && !never.get<bool>();
    }
    void MarkHopFrame(bool a_good)
    {
        g_hopBad = !a_good;
        g_hopMarked = true;
    }
    bool Quick() { return g_brief.load(); }
    bool QuickReady()   // 2.6.1: the next picture would be a quick one
    {
        const auto quick = Config::Get("wcQuick");
        return g_source.load() == 1 && g_sourceHooked.load() && g_quickFails.load() < 2 && (!quick.is_boolean() || quick.get<bool>());
    }
    bool WatchDraw(void (*a_before)(), void (*a_after)())
    {
        if (!HookView()) return false;
        g_beforeDraw = a_before, g_afterDraw = a_after;
        return true;
    }
    bool LensNow() { return !g_brief.load() || g_quickKept.load(); }   // 2.6.1: a quick picture's camera waits until a frame of yours is kept
    void Prepare()
    {
        if (g_source.load() == 1 || !::Hook()) return;
        if (g_source.load() == 0) {   // looked at again a minute later, a few times
            static auto s_again = Clock::now() + std::chrono::seconds(60);
            static int s_seen = 0;
            if (const int f = g_failed.load(); f == 0 || f > 5) return;
            else if (f != s_seen) s_seen = f, s_again = Clock::now() + std::chrono::seconds(60);
            if (Clock::now() < s_again) return;
            g_source = -1;
        }
        HookScene();
        static auto s_next = Clock::now();
        if (Clock::now() < s_next) return;
        s_next = Clock::now() + std::chrono::seconds(1);
        WatchMenus();
    }
    // 2.1.9: a second view asked for: drawn after your own frame, the next one that can take it. Game thread.
    bool BeginExtra(bool a_post, bool a_read, std::function<bool()> a_place, std::function<void()> a_back, std::function<void(ExtraResult)> a_done)
    {
        if (!HookView()) return false;
        HookScene();   // 2.6.0: its bindings
        std::scoped_lock lock(g_extraMx);
        if (g_extraJob) return false;
        g_extraJob = ExtraJob{ a_post, a_read, std::move(a_place), std::move(a_back), std::move(a_done), nullptr, 0 };
        g_extraWanted = true;
        return true;
    }
    // 2.5.0: the hidden camera: one picture, drawn after your own frame and read some frames later, on a worker, without
    // anything waiting for it. One at a time: false while another is on its way. Game thread.
    bool HiddenHere() { return g_viewHook.load() >= 0 && !REL::Module::IsVR(); }
    bool HiddenFree()
    {
        std::scoped_lock lock(g_extraMx);
        return !g_extraJob && !g_extraAfter.on && g_extraLate.state.load() == 0;
    }
    std::uint32_t Hidden(bool a_post, std::function<bool()> a_place, std::function<void()> a_back, Pixels a_done)   // its number, 0 not now
    {
        static std::uint32_t s_serial = 0;
        if (!::Hook() || !HookView() || !HiddenFree()) return 0;
        HookScene();
        std::scoped_lock lock(g_extraMx);
        g_extraJob = ExtraJob{ a_post, true, std::move(a_place), std::move(a_back), nullptr, std::move(a_done), ++s_serial };
        g_extraWanted = true;
        return s_serial;
    }
    bool HiddenCancel(std::uint32_t a_serial)   // not drawn yet: taken back
    {
        std::scoped_lock lock(g_extraMx);
        if (!g_extraJob || g_extraJob->serial != a_serial) return false;
        g_extraWanted = false;
        g_extraJob.reset();
        return true;
    }
    void SetWay(int a_way) { g_way = std::clamp(a_way, 0, kWays - 1); }   // 2.6.0
    int Way() { return g_way.load(); }
    std::pair<int, float> HiddenCost() { return { g_extraViews.load(), g_extraCost.load() }; }
    void CancelExtra()
    {
        std::scoped_lock lock(g_extraMx);
        g_extraWanted = false;
        g_extraJob.reset();
    }
    // The textures a second view needed, given back. On the thread that draws the world, no view on its way.
    void EndExtra()
    {
        for (auto* k : { &g_extraShot, &g_extraOwn, &g_extraMain, &g_extraDepth, &g_extraMotion }) Drop(*k);
        g_extraShotReady = false;
    }
    std::string ExtraWhyNot() { return g_viewHook.load() < 0 ? g_viewWhy : std::string{}; }
    void WatchOwn(int a_frames)
    {
        if (!HookView()) return;
        std::scoped_lock lock(g_extraMx);
        g_ownMoved.clear();
        g_ownWatch = a_frames;
    }
    std::vector<float> OwnMoved()
    {
        std::scoped_lock lock(g_extraMx);
        return g_ownMoved;
    }

    std::string HiddenStatus()
    {
        const int is = g_source.load();
        return is == 1 ? "NPCs' pictures stay off your screen: they are taken out of the frame before it is shown." :
               is == 0 ? "NPCs' pictures cannot be kept off your screen here (Oculory.log says why): with this on, none are taken." :
                         "Looked at within a few seconds of play.";
    }
    bool HudStays() { return g_hopLive.load(); }
    void HopRestored()
    {
        if (!g_waitRestore.exchange(false)) return;
        // the frame being drawn may still be the one from before: four more presents (frame generation makes one up
        // between two real ones) and at least 90 ms. 2.0.5: twice 2.0.4's, so temporal anti-aliasing (or DLSS), which
        // blends the last frames, has let go of the NPC's view before the screen moves on.
        g_holdAfter = 4;
        g_holdUntil = (Clock::now() + std::chrono::milliseconds(90)).time_since_epoch().count();
    }
    void ExpectPaint()
    {
        if (!g_waitRestore.load() && !g_hopActive.load()) return;   // only for a picture's hold
        g_paintCap = (Clock::now() + std::chrono::milliseconds(350)).time_since_epoch().count();
        g_paintWait = true;
    }
    void Painted()
    {
        if (!g_paintWait.exchange(false)) return;
        // a few more presents for the frame Magelight composites from it
        g_holdAfter = std::max(g_holdAfter.load(), 3);
        const auto until = (Clock::now() + std::chrono::milliseconds(60)).time_since_epoch().count();
        if (until > g_holdUntil.load()) g_holdUntil = until;
    }
    bool HopActive() { return g_hopActive.load(); }
    std::string ReshadeStatus() { return Reshade::Status(); }
    void EndHop()
    {
        g_waitRestore = false;
        g_hopActive = false;
        g_hopMarked = false;
        g_brief = g_quickKept = false;
        if (g_hopDof.exchange(false)) Reshade::DofRestore();
        std::scoped_lock lock(g_hopMx);
        g_hopDone = nullptr;
    }

    std::vector<std::uint8_t> Fit(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_x, int a_y, int a_cw, int a_ch, int a_max, int& a_ow, int& a_oh)
    {
        return Scaled(a_rgba, a_w, a_x, a_y, a_cw, a_ch, a_max, a_ow, a_oh);
    }
    std::string Base64Of(const std::vector<std::uint8_t>& a_bytes) { return Base64(a_bytes); }
    std::vector<std::uint8_t> VisionJpeg(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h, int a_max)
    {
        if (std::max(a_w, a_h) <= a_max) return Pictures::Jpeg(a_rgba.data(), a_w, a_h, 88);
        int ow = 0, oh = 0;
        const auto reduced = Scaled(a_rgba, a_w, 0, 0, a_w, a_h, a_max, ow, oh);   // not "small": windows.h defines it
        return Pictures::Jpeg(reduced.data(), ow, oh, 88);
    }
    bool Write(const std::filesystem::path& a_path, const std::vector<std::uint8_t>& a_bytes) { return WriteFile(a_path, a_bytes); }
}
