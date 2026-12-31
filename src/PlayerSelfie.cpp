#include "Oculory.h"
#include "ArmPose.h"

// SNC:PHANTASM-VIEWS Your own selfie (2.2.0), from the button under your avatar beside the chatbox. In first person your body
// is not drawn in the world and in third person your camera is behind you, so it is put together as the shorts are: the
// place behind you, one frame from a lens before your face with you hidden (Eyes::Plate, never seen on your screen), and
// you over it, head and shoulders, drawn by Phantasm with your own outline as you look and are dressed now. It goes in
// World chat's picture slot, described like any picture of yours, and the box opens again for your words.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    using Image = std::vector<std::uint8_t>;   // RGBA8
    constexpr int kW = 1600, kH = 2000;        // 4:5, as NPCs' selfies

    struct Run
    {
        std::uint32_t serial = 0;
        bool on = false, asked = false;
        Clock::time_point since{};
        bool placeIn = false, meIn = false;
        Image place, me;
        int pw = 0, ph = 0, mw = 0, mh = 0;
        float shiftX = 0.0f, shiftY = 0.0f, rollDeg = 0.0f;
        std::string target = "face";
    };
    std::mutex g_mx;
    Run g_run;   // g_mx

    void Reopen()   // the box, once it may open again
    {
        Util::Spawn("Your selfie: the box again", [] {
            std::this_thread::sleep_for(450ms);
            Util::RunOnGameThread([] { UIState::TryOpen(); });
        });
    }
    void GiveUp(const std::string& a_why)
    {
        {
            std::scoped_lock lock(g_mx);
            ++g_run.serial;
            g_run.on = false;
            g_run.place = {}, g_run.me = {};
        }
        logger::info("Your selfie: not taken ({})", a_why);
        Chat::System("Couldn't take the selfie: " + a_why + ".");
    }

    float Light(int a_v)   // sRGB to linear
    {
        const float s = static_cast<float>(a_v) / 255.0f;
        return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
    }
    std::uint8_t Byte(float a_l)
    {
        a_l = std::clamp(a_l, 0.0f, 1.0f);
        return static_cast<std::uint8_t>((a_l <= 0.0031308f ? a_l * 12.92f : 1.055f * std::pow(a_l, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f);
    }
    // The figure (premultiplied by its alpha in linear light) before the place, its lowest part at the picture's edge, its
    // light brought half way to the place's.
    Image Together(const Run& a_r)
    {
        Image out(static_cast<std::size_t>(kW) * kH * 4);
        const float zoom = std::max(static_cast<float>(kW) / a_r.pw, static_cast<float>(kH) / a_r.ph);
        const float ox = (a_r.pw - kW / zoom) * 0.5f, oy = (a_r.ph - kH / zoom) * 0.5f;
        double placeLight = 0.0;
        for (int y = 0; y < kH; ++y) {
            const float sy = std::clamp((static_cast<float>(y) + 0.5f) / zoom + oy - 0.5f, 0.0f, static_cast<float>(a_r.ph - 1));
            const int y0 = static_cast<int>(sy), y1 = std::min(y0 + 1, a_r.ph - 1);
            for (int x = 0; x < kW; ++x) {
                const float sx = std::clamp((static_cast<float>(x) + 0.5f) / zoom + ox - 0.5f, 0.0f, static_cast<float>(a_r.pw - 1));
                const int x0 = static_cast<int>(sx), x1 = std::min(x0 + 1, a_r.pw - 1);
                const float ax = sx - static_cast<float>(x0), ay = sy - static_cast<float>(y0);
                auto* d = &out[(static_cast<std::size_t>(y) * kW + x) * 4];
                const auto at = [&](int a_x, int a_y, int a_c) { return static_cast<float>(a_r.place[(static_cast<std::size_t>(a_y) * a_r.pw + a_x) * 4 + a_c]); };
                for (int c = 0; c < 3; ++c) {
                    d[c] = static_cast<std::uint8_t>((at(x0, y0, c) * (1 - ax) + at(x1, y0, c) * ax) * (1 - ay) + (at(x0, y1, c) * (1 - ax) + at(x1, y1, c) * ax) * ay + 0.5f);
                }
                d[3] = 255;
                if ((x & 7) == 0 && (y & 7) == 0) placeLight += d[0] * 0.299 + d[1] * 0.587 + d[2] * 0.114;
            }
        }
        placeLight /= (kW / 8) * (kH / 8) * 255.0;
        int first = a_r.mh, last = 0, minX = a_r.mw, maxX = 0;
        double mine = 0.0;
        std::size_t n = 0;
        for (int y = 0; y < a_r.mh; ++y) {
            int row = 0;
            for (int x = 0; x < a_r.mw; ++x) {
                const auto* p = &a_r.me[(static_cast<std::size_t>(y) * a_r.mw + x) * 4];
                if (p[3] < 200) continue;
                ++row, ++n;
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                mine += p[0] * 0.299 + p[1] * 0.587 + p[2] * 0.114;
            }
            if (row > a_r.mw / 20) {
                if (y < first) first = y;
                last = y;
            }
        }
        mine = n ? mine / static_cast<double>(n) / 255.0 : 0.4;
        const float gain = std::pow(std::clamp(static_cast<float>(0.5 + 0.5 * (placeLight * 1.15) / std::max(0.05, mine)), 0.55f, 1.25f), 2.2f);
        const bool bodyTarget = a_r.target != "face" && last > first + 64 && maxX > minX + 16;
        const float cx = static_cast<float>(kW) * (0.5f + a_r.shiftX);
        const float cy = bodyTarget ? (static_cast<float>(kH) * (0.5f + a_r.shiftY))
                                    : (static_cast<float>(kH - 1 - last) + static_cast<float>(a_r.mh) * 0.5f + static_cast<float>(kH) * a_r.shiftY);
        const float bh = static_cast<float>(std::max(1, last - first));
        const float fracY = a_r.target == "bust" ? 0.27f : a_r.target == "groin" ? 0.50f : 0.49f;
        const float fracSpan = a_r.target == "bust" ? 0.38f : 0.36f;
        const float scaleInv = bodyTarget ? (bh * fracSpan / static_cast<float>(kH)) : 1.0f;
        const float mcx = bodyTarget ? static_cast<float>(minX + maxX) * 0.5f : static_cast<float>(a_r.mw) * 0.5f;
        const float mcy = bodyTarget ? (static_cast<float>(first) + bh * fracY) : static_cast<float>(a_r.mh) * 0.5f;
        const float rad = a_r.rollDeg * ArmPose::kDegToRad;
        const float cs = std::cos(rad), sn = std::sin(rad);
        for (int y = 0; y < kH; ++y) {
            const float dy = (static_cast<float>(y) - cy) * scaleInv;
            for (int x = 0; x < kW; ++x) {
                const float dx = (static_cast<float>(x) - cx) * scaleInv;
                const int mx = static_cast<int>(std::lround(mcx + dx * cs + dy * sn));
                const int my = static_cast<int>(std::lround(mcy - dx * sn + dy * cs));
                if (mx < 0 || mx >= a_r.mw || my < 0 || my >= a_r.mh) continue;
                const auto* p = &a_r.me[(static_cast<std::size_t>(my) * a_r.mw + mx) * 4];
                if (!p[3]) continue;
                auto* d = &out[(static_cast<std::size_t>(y) * kW + x) * 4];
                const float a = p[3] / 255.0f;
                for (int c = 0; c < 3; ++c) d[c] = Byte(std::min(Light(p[c]) * gain, a) + Light(d[c]) * (1.0f - a));
            }
        }
        return out;
    }
}

namespace PlayerSelfie
{
    void Take()
    {
        if (!WorldChat::Enabled()) {
            Chat::System("Pictures go to World chat, which is off (SKSE Menu Framework: Oculory > World chat).");
            return;
        }
        if (!Pictures::StudioReady()) {
            Chat::System("Your selfie needs Phantasm, which draws you for it.");
            return;
        }
        {
            std::scoped_lock lock(g_mx);
            if (g_run.on) return;
            const auto serial = g_run.serial + 1;
            g_run = {};
            g_run.serial = serial;
            g_run.on = true;
            g_run.since = Clock::now();
        }
        UIState::Close();   // (no picture is taken over an open box)
    }

    void Frame()
    {
        std::uint32_t serial;
        bool asked;
        {
            std::scoped_lock lock(g_mx);
            if (!g_run.on) return;
            serial = g_run.serial;
            asked = g_run.asked;
            if (asked && g_run.placeIn && g_run.meIn) {   // both here: put together on a worker
                g_run.on = false;
                Util::Spawn("Your selfie", [run = std::move(g_run)]() {
                    if (run.place.empty() || run.me.empty() || run.pw < 16 || run.ph < 16) {
                        const std::string why = run.me.empty() ? "Phantasm did not draw you" : "the place behind you could not be read";
                        Util::RunOnGameThread([why] { GiveUp(why); });
                        return;
                    }
                    auto pic = Together(run);
                    Util::RunOnGameThread([pic = std::move(pic)]() mutable {
                        logger::info("Your selfie: taken ({}x{})", kW, kH);
                        if (Snap::Attach(std::move(pic), kW, kH, "selfie", { Util::PlayerName() })) Reopen();
                        else GiveUp("the picture button is in use");
                    });
                });
                g_run = {};
                g_run.serial = serial + 1;
                return;
            }
            if (Clock::now() - g_run.since < 6s) {
                if (asked) return;
            } else {
                Util::RunOnGameThread([asked] { GiveUp(asked ? "it took too long" : "not while a menu is open, in a talk, or while someone else's picture is taken"); });
                g_run.on = false;
                return;
            }
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->Is3DLoaded()) return;
        const float yaw = player->GetAngleZ();
        const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f }, right{ std::cos(yaw), -std::sin(yaw), 0.0f }, up{ 0.0f, 0.0f, 1.0f };
        const auto head = Eyes::Head(player);
        auto* root = player->Get3D(false);
        const float s = root ? std::clamp(root->world.scale, 0.3f, 3.0f) : 1.0f;

        RE::NiPoint3 lens = head + ahead * 44.0f + right * 9.0f + RE::NiPoint3{ 0.0f, 0.0f, 9.0f };
        RE::NiPoint3 to = (head - lens) / std::max(1.0f, (head - lens).Length());
        RE::NiPoint3 plateUp{};
        float plateTall = 0.0f;
        std::string portraitHints = "aim=face;turn=8;pitch=6;zoom=1;lighting=";
        float shiftX = 0.0f, shiftY = 0.0f, rollDeg = 0.0f;
        std::string target = "face";

        if (const auto picked = SelfieStudio::PickAngle(player->GetFormID())) {
            const auto& a = picked->angle;
            target = a.target;
            SelfieStudio::NoteUsed(player->GetFormID(), a.title);
            float tgtY = 4.0f, tgtZ = 3.0f;
            if (a.target == "bust") tgtY = 10.0f, tgtZ = -21.0f;
            else if (a.target == "groin") tgtY = 6.0f, tgtZ = -52.0f;
            else if (a.target == "butt") tgtY = -10.0f, tgtZ = -52.0f;
            const auto aimPt = head + (up * tgtZ + ahead * tgtY) * s;
            const auto phoneAt = head + (right * a.at[0] + ahead * a.at[1] + up * a.at[2]) * s;
            const auto dev = ArmPose::TurnDevice(phoneAt, aimPt, up, a.yaw, a.pitch, a.roll);
            lens = dev.at + dev.normal * (3.0f * s);
            to = dev.normal;
            plateUp = dev.up;
            plateTall = SelfieStudio::PicFullTanV();
            const float dx = a.at[0], dy = a.at[1] - tgtY, dz = a.at[2] - tgtZ;
            const float dist = std::max(14.0f, std::sqrt(dx * dx + dy * dy + dz * dz));
            const float turnHint = -std::atan2(dx, dy) * 57.29578f;
            const float pitchHint = std::clamp(std::atan2(dz, std::max(6.0f, std::hypot(dx, dy))) * 57.29578f, -65.0f, 65.0f);
            const auto [tanH, tanV] = SelfieStudio::PicHalfTans();
            shiftX = std::clamp(-0.5f * std::tan(a.yaw * ArmPose::kDegToRad) / std::max(0.15f, tanH), -0.42f, 0.42f);
            shiftY = std::clamp(0.5f * std::tan(a.pitch * ArmPose::kDegToRad) / std::max(0.15f, tanV), -0.35f, 0.35f);
            rollDeg = std::clamp(a.roll, -60.0f, 60.0f);
            if (a.target == "face") {
                const float zoomHint = std::clamp(36.0f / dist, 0.65f, 1.65f);
                portraitHints = std::format("aim=face;turn={:.0f};pitch={:.0f};zoom={:.2f};lighting=",
                    std::clamp(turnHint, -75.0f, 75.0f), pitchHint, zoomHint);
            } else {
                portraitHints = std::format("turn={:.0f};pitch={:.0f};weapons=off;lighting=", turnHint, pitchHint);
            }
        }

        if (!Eyes::Plate(player, lens, to, [serial](Image a_rgba, int a_w, int a_h) {
                std::scoped_lock lock(g_mx);
                if (g_run.serial != serial) return;
                g_run.place = std::move(a_rgba), g_run.pw = a_w, g_run.ph = a_h, g_run.placeIn = true;
            }, plateTall, plateUp)) return;   // not just now: the next frame
        const auto* cell = player->GetParentCell();
        const auto* cal = RE::Calendar::GetSingleton();
        const float hour = cal ? cal->GetHour() : 12.0f;
        const std::string light = cell && cell->IsInteriorCell() ? "hearth" : hour > 6.0f && hour < 19.5f ? "daylight" : "moonlight";
        const auto onMe = [serial](Image a_rgba, int a_w, int a_h) {
            std::scoped_lock lock(g_mx);
            if (g_run.serial != serial) return;
            g_run.me = std::move(a_rgba), g_run.mw = a_w, g_run.mh = a_h, g_run.meIn = true;
        };
        const bool okMe = target == "face" ? Pictures::Portrait(player->GetFormID(), kW, kH, portraitHints + light, onMe)
                                           : Pictures::Cutout(player->GetFormID(), kW, kH, portraitHints + light, onMe);
        if (!okMe) {
            GiveUp("Phantasm would not draw you");
            return;
        }
        std::scoped_lock lock(g_mx);
        g_run.shiftX = shiftX;
        g_run.shiftY = shiftY;
        g_run.rollDeg = rollDeg;
        g_run.target = target;
        g_run.asked = true;
    }
}
