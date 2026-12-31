#include "Oculory.h"
#include "ArmPose.h"

// SNC:SMF-API Selfie Studio: pose the arm and phone on a real NPC in the world, see the aim line, picture frame,
// live checks and hidden-camera preview, save angle profiles to Data/SKSE/Plugins/Oculory/selfie_angles.json, and
// pick from those profiles for every selfie without restrictions.

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "SKSEMenuFramework.h"

#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <format>
#include <mutex>
#include <random>
#include <unordered_map>

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    using AngleCore::Angle;
    using AngleCore::CameraFrame;
    using AngleCore::CheckReport;
    using AngleCore::Vec3;

    constexpr float kPicFullTanV = 0.48f;   // consistent vertical full-frame half-tangent for angle-profile selfies
    constexpr float kPickRadiusPx = 12.0f;
    constexpr float kFineScale = 0.2f;      // Ctrl fine-adjustment multiplier

    inline Vec3 ToV3(const RE::NiPoint3& p) { return { p.x, p.y, p.z }; }
    inline RE::NiPoint3 ToNi(const Vec3& p) { return { p.x, p.y, p.z }; }

    std::filesystem::path GameFolder()
    {
        wchar_t buf[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path();
    }
    std::filesystem::path AnglesPath()
    {
        return GameFolder() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"selfie_angles.json";
    }

    // ---- Shared state (g_mx). Never call another function that locks g_mx while holding g_mx. -----------------------
    struct Candidate
    {
        RE::FormID fid = 0;
        std::string name;
        float distance = 0.0f;
        bool crosshair = false;
        bool isPlayer = false;
    };

    std::mutex g_mx;
    bool g_loaded = false;
    bool g_lastReadOk = true;
    std::string g_fileError;
    std::filesystem::file_time_type g_fileMtime{};
    bool g_hasMtime = false;
    std::vector<Angle> g_angles;
    std::unordered_map<RE::FormID, std::string> g_lastUsed;

    std::atomic<bool> g_worldReady{ false };
    std::atomic<bool> g_openFlag{ false };
    std::atomic<RE::FormID> g_editingFid{ 0 };

    // Pending UI -> game-thread requests
    bool g_openReq = false;
    bool g_closeReq = false;
    RE::FormID g_reqActor = 0;
    bool g_switchActorReq = false;
    bool g_syncReachedReq = false;
    bool g_previewNowReq = false;

    // Active studio editing state (protected by g_mx)
    RE::FormID g_actorFid = 0;
    std::string g_actorName;
    int g_selectedIdx = -1;   // index into g_angles, or -1 for an unsaved new angle
    Angle g_draft{};
    std::uint64_t g_draftRev = 1;
    bool g_draftDirty = false;
    AngleCore::History g_history;
    std::string g_saveMsg;
    bool g_saveMsgWarn = false;

    // Game-thread -> render-thread snapshot (protected by g_mx)
    Poses::ArmSnapshot g_snap{};
    CameraFrame g_cam{};
    CheckReport g_checks{};
    std::vector<Candidate> g_candidates;
    bool g_dragging = false;

    // Live hidden-camera preview state (protected by g_mx)
    std::string g_previewPath;         // game-folder-relative path for SMF LoadTexture
    std::string g_disposePreviewPath;  // previous texture path to dispose on render thread
    int g_previewW = 0, g_previewH = 0;
    std::uint64_t g_previewRev = 0;
    std::string g_previewStatus;

    // Game-thread-only preview tracking
    std::uint32_t g_previewSerial = 0;
    Clock::time_point g_lastPreviewAt{};
    Clock::time_point g_previewStartedAt{};
    Clock::time_point g_lastCandidatesAt{};
    int g_previewSlot = 0;
    RE::FormID g_heldActor = 0;

    // SMF window & HUD handles (render thread / Init)
    SKSEMenuFramework::Model::WindowInterface* g_studioWin = nullptr;
    bool g_smfRegistered = false;
    bool g_orbiting = false;

    // ---- JSON load/save helpers (caller holds g_mx) -----------------------------------------------------------------
    void ReloadLocked(bool a_force)
    {
        const auto path = AnglesPath();
        std::error_code ec;
        const bool exists = std::filesystem::exists(path, ec);
        if (!a_force && g_loaded) {
            if (!exists) {
                if (!g_hasMtime) return;
            } else {
                const auto mt = std::filesystem::last_write_time(path, ec);
                if (!ec && g_hasMtime && mt == g_fileMtime) return;
            }
        }
        g_loaded = true;
        if (exists && !ec) {
            const auto mt = std::filesystem::last_write_time(path, ec);
            g_hasMtime = !ec;
            if (!ec) g_fileMtime = mt;
        } else {
            g_hasMtime = false;
        }

        const auto res = AngleCore::LoadFile(path);
        if (res.ok) {
            g_lastReadOk = true;
            g_fileError.clear();
            g_angles = res.angles;
            if (res.skipped > 0) {
                logger::warn("SelfieStudio: skipped {} broken angle profile(s) in selfie_angles.json", res.skipped);
            }
            if (g_selectedIdx >= static_cast<int>(g_angles.size())) g_selectedIdx = g_angles.empty() ? -1 : 0;
        } else {
            g_lastReadOk = false;
            g_fileError = res.error;
            if (g_angles.empty()) g_angles = AngleCore::Defaults();
            logger::error("SelfieStudio: could not read selfie_angles.json ({}); file will not be overwritten", res.error);
        }
    }

    bool WriteAnglesLocked(std::string& a_msg, bool& a_warn)
    {
        std::string why;
        const bool ok = AngleCore::SaveFile(AnglesPath(), g_angles, g_lastReadOk, &why);
        if (!ok) {
            a_msg = why.empty() ? "Could not save selfie_angles.json." : why;
            a_warn = true;
            return false;
        }
        std::error_code ec;
        const auto mt = std::filesystem::last_write_time(AnglesPath(), ec);
        if (!ec) {
            g_fileMtime = mt;
            g_hasMtime = true;
        }
        g_lastReadOk = true;
        g_fileError.clear();
        a_msg = "Saved to Data/SKSE/Plugins/Oculory/selfie_angles.json.";
        a_warn = false;
        return true;
    }

    void SelectIndexLocked(int a_idx)
    {
        if (a_idx >= 0 && a_idx < static_cast<int>(g_angles.size())) {
            g_selectedIdx = a_idx;
            g_draft = g_angles[static_cast<std::size_t>(a_idx)];
        } else {
            g_selectedIdx = -1;
            g_draft = AngleCore::Defaults().front();
            g_draft.title = AngleCore::UniqueTitle("Custom angle", g_angles);
        }
        g_history.Clear();
        g_draftDirty = false;
        ++g_draftRev;
    }

    void BumpDraftLocked()
    {
        g_draft = AngleCore::Clamp(std::move(g_draft));
        g_draftDirty = true;
        ++g_draftRev;
    }

    // ---- Hidden-camera placement for Studio preview (game thread) ---------------------------------------------------
    RE::NiPoint3 Column(const RE::NiMatrix3& m, int c) { return { m.entry[0][c], m.entry[1][c], m.entry[2][c] }; }
    void SetColumn(RE::NiMatrix3& m, int c, const RE::NiPoint3& v)
    {
        m.entry[0][c] = v.x;
        m.entry[1][c] = v.y;
        m.entry[2][c] = v.z;
    }
    std::optional<RE::NiMatrix3> LookRotation(const RE::NiMatrix3& a_now, const RE::NiPoint3& a_nowFwd, const RE::NiPoint3& a_fwd, const RE::NiPoint3& a_up)
    {
        const RE::NiPoint3 worldUp{ 0.0f, 0.0f, 1.0f };
        int cf = 0, cu = 0;
        float bf = -1.0f, bu = -1.0f;
        for (int c = 0; c < 3; ++c) {
            const float d = std::abs(ArmPose::Dot(Column(a_now, c), a_nowFwd));
            if (d > bf) bf = d, cf = c;
        }
        for (int c = 0; c < 3; ++c) {
            if (c == cf) continue;
            const float d = std::abs(ArmPose::Dot(Column(a_now, c), worldUp));
            if (d > bu) bu = d, cu = c;
        }
        if (bf < 0.8f || bu < 0.3f) return std::nullopt;
        const int cr = 3 - cf - cu;
        const float sf = ArmPose::Dot(Column(a_now, cf), a_nowFwd) >= 0.0f ? 1.0f : -1.0f;
        const float su = ArmPose::Dot(Column(a_now, cu), worldUp) >= 0.0f ? 1.0f : -1.0f;
        const auto F0 = Column(a_now, cf) * sf, U0 = Column(a_now, cu) * su;
        const float k = ArmPose::Dot(Column(a_now, cr), ArmPose::Cross(F0, U0)) >= 0.0f ? 1.0f : -1.0f;
        const auto f = ArmPose::Unit(a_fwd);
        auto u = worldUp - f * ArmPose::Dot(worldUp, f);
        if (const auto own = a_up - f * ArmPose::Dot(a_up, f); ArmPose::Dot(own, own) > 0.05f) u = own;
        u = ArmPose::Unit(u);
        RE::NiMatrix3 out = a_now;
        SetColumn(out, cf, f * sf);
        SetColumn(out, cu, u * su);
        SetColumn(out, cr, ArmPose::Cross(f, u) * k);
        return out;
    }

    struct StudioCamPlace
    {
        RE::NiTransform beforeRoot{};
        RE::NiFrustum beforeFrustum{}, setFrustum{};
        float beforeWorldFov = 0.0f, setWorldFov = 0.0f, beforeDrawFov = 0.0f, setDrawFov = 0.0f;
        bool moved = false, fovMoved = false;
        RE::NiAVObject* firstPerson = nullptr;
        RE::FormID actorFid = 0;

        bool To(RE::FormID a_fid, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_fwd, const RE::NiPoint3& a_up)
        {
            auto* pc = RE::PlayerCamera::GetSingleton();
            auto* root = pc ? pc->cameraRoot.get() : nullptr;
            auto* cam = RE::Main::WorldRootCamera();
            if (!root || !cam) return false;
            RE::NiPoint3 origin, nowFwd;
            if (!cam->WindowPointToRay(1, 1, origin, nowFwd, 2.0f, 2.0f)) return false;
            const auto rot = LookRotation(root->world.rotate, ArmPose::Unit(nowFwd), a_fwd, a_up);
            if (!rot) return false;

            actorFid = a_fid;
            if (auto* who = a_fid ? RE::TESForm::LookupByID<RE::Actor>(a_fid) : nullptr; who && who->Is3DLoaded()) {
                Slate::Show(who, false);
                Poses::HideProps(who, true);
            }
            if (pc->IsInFirstPerson()) {
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    if (auto* fp = player->Get3D(true); fp && !fp->GetAppCulled()) {
                        fp->SetAppCulled(true);
                        firstPerson = fp;
                    }
                }
            }

            RE::NiTransform world;
            world.rotate = *rot;
            world.translate = a_eye;
            world.scale = root->world.scale;
            beforeRoot = root->local;
            moved = true;
            root->local = root->parent ? root->parent->world.Invert() * world : world;

            auto& f = cam->GetRuntimeData2().viewFrustum;
            const float now = (f.fTop - f.fBottom) * 0.5f;
            if (!f.bOrtho && now > 0.01f && now < 10.0f) {
                const float k = kPicFullTanV / now;
                if (std::abs(k - 1.0f) >= 0.02f) {
                    beforeFrustum = f;
                    f.fLeft *= k;
                    f.fRight *= k;
                    f.fTop *= k;
                    f.fBottom *= k;
                    setFrustum = f;
                    const auto wider = [k](float a_deg) {
                        return a_deg > 1.0f && a_deg < 175.0f ? std::atan(std::tan(a_deg * 0.0087266463f) * k) / 0.0087266463f : a_deg;
                    };
                    auto& data = pc->GetRuntimeData2();
                    auto& drawn = RE::DrawWorld::GetSingleton();
                    beforeWorldFov = data.worldFOV;
                    setWorldFov = data.worldFOV = wider(beforeWorldFov);
                    beforeDrawFov = setDrawFov = drawn.worldFOV;
                    if (std::abs(beforeDrawFov - beforeWorldFov) < 0.5f) setDrawFov = drawn.worldFOV = setWorldFov;
                    else if (std::abs(beforeDrawFov - beforeWorldFov * 0.0174532925f) < 0.02f) setDrawFov = drawn.worldFOV = setWorldFov * 0.0174532925f;
                    fovMoved = true;
                }
            }
            RE::NiUpdateData ud{};
            root->Update(ud);
            return cam->world.translate.GetDistance(a_eye) <= 60.0f;
        }

        void Back()
        {
            if (auto* who = actorFid ? RE::TESForm::LookupByID<RE::Actor>(actorFid) : nullptr; who && who->Is3DLoaded()) {
                Slate::Show(who, true);
            }
            if (firstPerson) {
                firstPerson->SetAppCulled(false);
                firstPerson = nullptr;
            }
            if (fovMoved) {
                fovMoved = false;
                if (auto* cam = RE::Main::WorldRootCamera()) {
                    auto& f = cam->GetRuntimeData2().viewFrustum;
                    if (f.fTop == setFrustum.fTop && f.fRight == setFrustum.fRight) f = beforeFrustum;
                }
                if (auto* pc = RE::PlayerCamera::GetSingleton(); pc && pc->GetRuntimeData2().worldFOV == setWorldFov) {
                    pc->GetRuntimeData2().worldFOV = beforeWorldFov;
                }
                if (auto& drawn = RE::DrawWorld::GetSingleton(); drawn.worldFOV == setDrawFov) {
                    drawn.worldFOV = beforeDrawFov;
                }
            }
            if (moved) {
                moved = false;
                if (auto* pc = RE::PlayerCamera::GetSingleton(); pc && pc->cameraRoot) {
                    pc->cameraRoot->local = beforeRoot;
                    RE::NiUpdateData ud{};
                    pc->cameraRoot->Update(ud);
                }
            }
        }
    };

    // ---- Game-thread helpers ----------------------------------------------------------------------------------------
    void ReleaseHeldActor()
    {
        if (!g_heldActor) return;
        const auto fid = std::exchange(g_heldActor, 0);
        if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid)) {
            Poses::ClearArmAngle(actor);
            Poses::ReleaseArm(actor);
            Slate::Release(actor);
        }
    }

    std::vector<Candidate> GatherCandidates()
    {
        std::vector<Candidate> out;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player) return out;
        RE::FormID crossFid = 0;
        if (auto* cross = RE::CrosshairPickData::GetSingleton()) {
            if (auto ref = cross->GetActiveTarget().get()) {
                if (auto* act = ref->As<RE::Actor>()) crossFid = act->GetFormID();
            }
        }
        const auto here = player->GetPosition();
        if (lists) {
            for (auto& handle : lists->highActorHandles) {
                auto a = handle.get();
                if (Util::Gone(a.get()) || a->IsDead() || !a->Is3DLoaded() || a->IsChild()) continue;
                auto* race = a->GetRace();
                if (!race || !race->HasKeywordString("ActorTypeNPC")) continue;
                const float d = here.GetDistance(a->GetPosition());
                if (d > 2500.0f) continue;
                const char* raw = a->GetDisplayFullName();
                std::string name = raw && *raw ? Util::GameText(raw) : std::format("NPC {:08X}", a->GetFormID());
                out.push_back({ a->GetFormID(), std::move(name), d, a->GetFormID() == crossFid, false });
            }
        }
        std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) {
            if (a.crosshair != b.crosshair) return a.crosshair;
            return a.distance < b.distance;
        });
        if (out.size() > 30) out.resize(30);
        // Also allow selecting the Player when their 3rd-person skeleton is loaded.
        if (auto* pc3d = player->Get3D(false); pc3d && !pc3d->GetAppCulled()) {
            out.push_back({ player->GetFormID(), Util::PlayerName() + " (Player)", 0.0f, false, true });
        }
        return out;
    }

    CameraFrame ReadCameraFrame()
    {
        auto* cam = RE::Main::WorldRootCamera();
        if (!cam) return {};
        RE::NiPoint3 oC, dC, o00, d00, o10, d10, o01, d01;
        if (!cam->WindowPointToRay(1, 1, oC, dC, 2.0f, 2.0f) ||
            !cam->WindowPointToRay(0, 0, o00, d00, 2.0f, 2.0f) ||
            !cam->WindowPointToRay(2, 0, o10, d10, 2.0f, 2.0f) ||
            !cam->WindowPointToRay(0, 2, o01, d01, 2.0f, 2.0f)) {
            return {};
        }
        // Self-verify Y orientation against WorldPtToScreenPt3 (where y=1 is top of screen, y=0 is bottom).
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        if (cam->WorldPtToScreenPt3(oC + d00 * 100.0f, sx, sy, sz, 1e-5f) && sy < 0.5f) {
            RE::NiPoint3 o11, d11;
            if (cam->WindowPointToRay(2, 2, o11, d11, 2.0f, 2.0f)) {
                std::swap(d00, d01);
                d10 = d11;
            }
        }
        return CameraFrame::FromCornerRays(ToV3(oC), ToV3(dC), ToV3(d00), ToV3(d10), ToV3(d01));
    }

    void RequestPreview(RE::Actor* a_actor, const Poses::ArmSnapshot& a_snap, std::uint64_t a_rev)
    {
        if (!a_actor || !a_snap.valid) return;
        if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
            std::scoped_lock lock(g_mx);
            g_previewStatus = "Live preview waits while the game is paused.";
            return;
        }
        if (!Screen::HiddenHere()) {
            std::scoped_lock lock(g_mx);
            g_previewStatus = "Live preview needs the hidden camera (unavailable on this renderer).";
            return;
        }
        if (!Screen::HiddenFree()) return;

        const auto lensEye = a_snap.devAt + a_snap.devNormal * (3.0f * a_snap.scale);
        const auto lensFwd = a_snap.devNormal;
        const auto lensUp = a_snap.devUp;
        const auto fid = a_actor->GetFormID();
        const int slot = (g_previewSlot++ & 1);
        auto place = std::make_shared<StudioCamPlace>();
        const auto serial = Screen::Hidden(false,
            [place, fid, lensEye, lensFwd, lensUp]() { return place->To(fid, lensEye, lensFwd, lensUp); },
            [place]() { place->Back(); },
            [slot, a_rev](std::vector<std::uint8_t> a_rgba, int a_w, int a_h, std::string a_err) {
                if (!a_err.empty() || a_rgba.empty() || a_w < 16 || a_h < 16) {
                    std::scoped_lock lock(g_mx);
                    g_previewStatus = a_err.empty() ? "Preview capture returned no image." : "Preview: " + a_err;
                    g_previewRev = a_rev;
                    Util::RunOnGameThread([] { g_previewSerial = 0; });
                    return;
                }
                const auto [cw, ch] = Pictures::CutOf(a_w, a_h, true, true);
                int ow = 0, oh = 0;
                const auto fit = Screen::Fit(a_rgba, a_w, (a_w - cw) / 2, (a_h - ch) / 2, cw, ch, 480, ow, oh);
                const auto jpg = Pictures::Jpeg(fit.data(), ow, oh, 88);
                const auto fileName = std::format("_studio_preview_{}.jpg", slot);
                const auto fullFs = Pictures::FolderFs() / fileName;
                const bool wrote = !jpg.empty() && Screen::Write(fullFs, jpg);
                const auto relPath = Pictures::FolderPath() + "/" + fileName;
                {
                    std::scoped_lock lock(g_mx);
                    if (wrote) {
                        if (!g_previewPath.empty() && g_previewPath != relPath) g_disposePreviewPath = g_previewPath;
                        g_previewPath = relPath;
                        g_previewW = ow;
                        g_previewH = oh;
                        g_previewRev = a_rev;
                        g_previewStatus.clear();
                    } else {
                        g_previewStatus = "Could not write preview image.";
                    }
                }
                Util::RunOnGameThread([] { g_previewSerial = 0; });
            });
        if (serial != 0) {
            g_previewSerial = serial;
            g_lastPreviewAt = Clock::now();
            g_previewStartedAt = g_lastPreviewAt;
        }
    }

    // ---- 3D Overlay & Handle Interaction (render thread only) -------------------------------------------------------
    enum class HandleKind { None, Move, Yaw, Pitch, Roll, Elbow };

    struct DragState
    {
        HandleKind active = HandleKind::None;
        Angle startAngle{};
        Vec3 startPhoneAt{};
        Vec3 startElbow{};
        Vec3 startHit{};
        Vec3 planeNormal{};
        Vec3 ringAxis{};
        Vec3 startRingVec{};
        bool ringEdgeOn = false;
        ImGuiMCP::ImVec2 startMouse{ 0.0f, 0.0f };
        ImGuiMCP::ImVec2 tangent2D{ 1.0f, 0.0f };
        bool wasShift = false;
        bool wasCtrl = false;
        float startAtDeg = 0.0f;
    };
    DragState g_drag;
    int g_overlayFrame = -1;

    std::optional<ImGuiMCP::ImVec2> ProjectScreen(const CameraFrame& a_cam, const ImGuiMCP::ImVec2& a_vpPos,
        const ImGuiMCP::ImVec2& a_vpSize, const Vec3& a_world)
    {
        const auto uv = a_cam.ProjectUV(a_world);
        if (!uv) return std::nullopt;
        return ImGuiMCP::ImVec2{ a_vpPos.x + uv->first * a_vpSize.x, a_vpPos.y + uv->second * a_vpSize.y };
    }

    float DistPtToSeg(ImGuiMCP::ImVec2 p, ImGuiMCP::ImVec2 a, ImGuiMCP::ImVec2 b)
    {
        const float vx = b.x - a.x, vy = b.y - a.y;
        const float wx = p.x - a.x, wy = p.y - a.y;
        const float vv = vx * vx + vy * vy;
        const float t = vv > 1e-4f ? std::clamp((wx * vx + wy * vy) / vv, 0.0f, 1.0f) : 0.0f;
        const float dx = p.x - (a.x + vx * t), dy = p.y - (a.y + vy * t);
        return std::sqrt(dx * dx + dy * dy);
    }

    // Builds the 3 rotation axes matching ArmPose::TurnDevice(at, face, up, yaw, pitch, roll).
    void TurnAxes(const Poses::ArmSnapshot& a_snap, const Angle& a_ang, Vec3& a_yawAxis, Vec3& a_pitchAxis, Vec3& a_rollAxis)
    {
        const auto at = ToV3(a_snap.devAt);
        const auto aim = ToV3(a_snap.targetPoint);
        const auto upRef = AngleCore::Unit(ToV3(a_snap.up), { 0.0f, 0.0f, 1.0f });
        const auto f0 = AngleCore::Unit(aim - at, { 0.0f, -1.0f, 0.0f });
        auto u0 = upRef - f0 * AngleCore::Dot(upRef, f0);
        if (AngleCore::Dot(u0, u0) < 1e-4f) u0 = { 0.0f, 1.0f, 0.0f };
        u0 = AngleCore::Unit(u0);
        const auto r0 = AngleCore::Unit(AngleCore::Cross(f0, u0));

        const float y = a_ang.yaw * ArmPose::kDegToRad;
        const float cy = std::cos(y), sy = std::sin(y);
        // Rotated around u0 by -y: r1 = r0*cy - f0*sy
        a_yawAxis = u0;
        a_pitchAxis = AngleCore::Unit(r0 * cy - f0 * sy);
        a_rollAxis = AngleCore::Unit(ToV3(a_snap.devNormal), f0);
    }

    void DrawRing3D(ImGuiMCP::ImDrawList* a_dl, const CameraFrame& a_cam, const ImGuiMCP::ImVec2& a_vpPos,
        const ImGuiMCP::ImVec2& a_vpSize, const Vec3& a_center, const Vec3& a_axis, float a_radius,
        ImGuiMCP::ImU32 a_col, float a_thick, const ImGuiMCP::ImVec2& a_mouse, float& a_minDist,
        Vec3& a_closestPt, Vec3& a_closestTangent)
    {
        const auto ax = AngleCore::Unit(a_axis);
        const Vec3 seed = std::abs(ax.z) < 0.9f ? Vec3{ 0.0f, 0.0f, 1.0f } : Vec3{ 1.0f, 0.0f, 0.0f };
        const auto u = AngleCore::Unit(AngleCore::Cross(ax, seed));
        const auto v = AngleCore::Cross(ax, u);
        constexpr int kSegs = 48;
        std::optional<ImGuiMCP::ImVec2> prev;
        Vec3 prevWorld{};
        for (int i = 0; i <= kSegs; ++i) {
            const float a = static_cast<float>(i) * (6.2831853f / static_cast<float>(kSegs));
            const auto radial = u * std::cos(a) + v * std::sin(a);
            const auto pt = a_center + radial * a_radius;
            const auto sc = ProjectScreen(a_cam, a_vpPos, a_vpSize, pt);
            if (prev && sc) {
                ImGuiMCP::ImDrawListManager::AddLine(a_dl, *prev, *sc, a_col, a_thick);
                const float d = DistPtToSeg(a_mouse, *prev, *sc);
                if (d < a_minDist) {
                    a_minDist = d;
                    a_closestPt = (prevWorld + pt) * 0.5f;
                    a_closestTangent = AngleCore::Unit(AngleCore::Cross(ax, a_closestPt - a_center));
                }
            }
            prev = sc;
            prevWorld = pt;
        }
    }

    void RenderOverlay()
    {
        if (!g_openFlag.load()) return;
        const int frame = ImGuiMCP::GetFrameCount();
        if (frame == g_overlayFrame) return;
        g_overlayFrame = frame;

        Poses::ArmSnapshot snap;
        CameraFrame cam;
        Angle draft;
        CheckReport checks;
        {
            std::scoped_lock lock(g_mx);
            snap = g_snap;
            cam = g_cam;
            draft = g_draft;
            checks = g_checks;
        }
        if (!snap.valid || !cam.valid) return;

        auto* dl = ImGuiMCP::GetBackgroundDrawList();
        auto* vp = ImGuiMCP::GetMainViewport();
        auto* io = ImGuiMCP::GetIO();
        if (!dl || !vp || !io || vp->Size.x < 10.0f || vp->Size.y < 10.0f) return;

        const auto vpPos = vp->Pos;
        const auto vpSize = vp->Size;
        const auto mouse = io->MousePos;
        const bool shift = io->KeyShift || (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        const bool ctrl = io->KeyCtrl || (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;

        // Keyboard undo / redo when not typing in a text field
        if (ctrl && !io->WantTextInput) {
            if (ImGuiMCP::IsKeyPressed(ImGuiMCP::ImGuiKey_Z, false)) {
                std::scoped_lock lock(g_mx);
                if (g_history.Undo(g_draft)) BumpDraftLocked();
            } else if (ImGuiMCP::IsKeyPressed(ImGuiMCP::ImGuiKey_Y, false)) {
                std::scoped_lock lock(g_mx);
                if (g_history.Redo(g_draft)) BumpDraftLocked();
            }
        }

        // Hold RMB outside ImGui windows to orbit Skyrim's camera freely
        if (g_studioWin) {
            const bool rmbDown = (::GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            if (!g_orbiting && rmbDown && !io->WantCaptureMouse && g_drag.active == HandleKind::None) {
                g_orbiting = true;
                g_studioWin->BlockUserInput = false;
            } else if (g_orbiting && !rmbDown) {
                g_orbiting = false;
                g_studioWin->BlockUserInput = true;
            }
        }

        // ---- 1. Aim line, head cross, and picture frustum corners (Section 5) ---------------------------------------
        const float s = std::max(0.3f, snap.scale);
        const auto devAt = ToV3(snap.devAt);
        const auto devFwd = AngleCore::Unit(ToV3(snap.devNormal), { 0.0f, -1.0f, 0.0f });
        const auto devUp = AngleCore::Unit(ToV3(snap.devUp) - devFwd * AngleCore::Dot(ToV3(snap.devUp), devFwd), { 0.0f, 0.0f, 1.0f });
        const auto devRight = AngleCore::Unit(AngleCore::Cross(devFwd, devUp));
        const auto aimTarget = ToV3(snap.targetPoint);
        const auto lens = devAt + devFwd * (3.0f * s);
        const float faceDepth = std::max(12.0f * s, AngleCore::Dot(aimTarget - lens, devFwd));
        const auto aimAt = lens + devFwd * faceDepth;
        const auto [tanH, tanV] = SelfieStudio::PicHalfTans(static_cast<int>(vpSize.x), static_cast<int>(vpSize.y));

        const ImGuiMCP::ImU32 colAim = IM_COL32(255, 224, 96, 235);
        const ImGuiMCP::ImU32 colFrame = checks.AllOk() ? IM_COL32(110, 235, 165, 190) : IM_COL32(255, 175, 75, 200);
        const ImGuiMCP::ImU32 colRay = checks.AllOk() ? IM_COL32(110, 235, 165, 110) : IM_COL32(255, 175, 75, 120);
        const ImGuiMCP::ImU32 colMargin = IM_COL32(255, 255, 255, 65);

        const auto pLens = ProjectScreen(cam, vpPos, vpSize, lens);
        const auto pAim = ProjectScreen(cam, vpPos, vpSize, aimAt);
        if (pLens && pAim) {
            ImGuiMCP::ImDrawListManager::AddLine(dl, *pLens, *pAim, colAim, 2.2f);
        }

        // Cross where the aim line passes the head's distance
        const float crossHalf = 4.2f * s;
        if (const auto cL = ProjectScreen(cam, vpPos, vpSize, aimAt - devRight * crossHalf),
            cR = ProjectScreen(cam, vpPos, vpSize, aimAt + devRight * crossHalf);
            cL && cR) {
            ImGuiMCP::ImDrawListManager::AddLine(dl, *cL, *cR, colAim, 2.0f);
        }
        if (const auto cD = ProjectScreen(cam, vpPos, vpSize, aimAt - devUp * crossHalf),
            cU = ProjectScreen(cam, vpPos, vpSize, aimAt + devUp * crossHalf);
            cD && cU) {
            ImGuiMCP::ImDrawListManager::AddLine(dl, *cD, *cU, colAim, 2.0f);
        }

        // Four corner lines + picture frame rectangle at face depth (using the picture's half-angles, not screen FOV)
        const float hw = faceDepth * tanH, hh = faceDepth * tanV;
        const std::array<Vec3, 4> corners{
            aimAt - devRight * hw + devUp * hh,
            aimAt + devRight * hw + devUp * hh,
            aimAt + devRight * hw - devUp * hh,
            aimAt - devRight * hw - devUp * hh,
        };
        std::array<std::optional<ImGuiMCP::ImVec2>, 4> scCorners;
        for (std::size_t i = 0; i < 4; ++i) {
            scCorners[i] = ProjectScreen(cam, vpPos, vpSize, corners[i]);
            if (pLens && scCorners[i]) ImGuiMCP::ImDrawListManager::AddLine(dl, *pLens, *scCorners[i], colRay, 1.0f);
        }
        for (std::size_t i = 0; i < 4; ++i) {
            const auto& a = scCorners[i];
            const auto& b = scCorners[(i + 1) % 4];
            if (a && b) ImGuiMCP::ImDrawListManager::AddLine(dl, *a, *b, colFrame, 1.6f);
        }
        // Subtle 8% safe-margin inner rectangle
        const float mw = hw * 0.84f, mh = hh * 0.84f;
        const std::array<Vec3, 4> marginPts{
            aimAt - devRight * mw + devUp * mh,
            aimAt + devRight * mw + devUp * mh,
            aimAt + devRight * mw - devUp * mh,
            aimAt - devRight * mw - devUp * mh,
        };
        for (std::size_t i = 0; i < 4; ++i) {
            const auto a = ProjectScreen(cam, vpPos, vpSize, marginPts[i]);
            const auto b = ProjectScreen(cam, vpPos, vpSize, marginPts[(i + 1) % 4]);
            if (a && b) ImGuiMCP::ImDrawListManager::AddLine(dl, *a, *b, colMargin, 1.0f);
        }

        // ---- 2. Five interactive handles: phone move, 3 rotation rings, elbow swing (Section 4) ---------------------
        Vec3 yawAx, pitchAx, rollAx;
        TurnAxes(snap, draft, yawAx, pitchAx, rollAx);
        const float ringR = 7.8f * s;

        // First compute hover distance to each handle
        const auto scPhone = ProjectScreen(cam, vpPos, vpSize, devAt);
        const auto scElbow = ProjectScreen(cam, vpPos, vpSize, ToV3(snap.elbow));
        const auto scShoulder = ProjectScreen(cam, vpPos, vpSize, ToV3(snap.shoulder));
        const auto scWrist = ProjectScreen(cam, vpPos, vpSize, ToV3(snap.wrist));

        float dMove = 1e9f, dElbow = 1e9f, dYaw = 1e9f, dPitch = 1e9f, dRoll = 1e9f;
        if (scPhone) dMove = std::hypot(mouse.x - scPhone->x, mouse.y - scPhone->y);
        if (scElbow) dElbow = std::hypot(mouse.x - scElbow->x, mouse.y - scElbow->y);

        Vec3 hitYaw{}, tanYaw{}, hitPitch{}, tanPitch{}, hitRoll{}, tanRoll{};

        // Subtle shoulder-elbow-wrist guide line
        if (scShoulder && scElbow) ImGuiMCP::ImDrawListManager::AddLine(dl, *scShoulder, *scElbow, IM_COL32(255, 165, 65, 95), 1.3f);
        if (scElbow && scWrist) ImGuiMCP::ImDrawListManager::AddLine(dl, *scElbow, *scWrist, IM_COL32(255, 165, 65, 95), 1.3f);

        // Draw rings and measure hover distances
        const auto ringThick = [&](HandleKind k) { return g_drag.active == k ? 3.2f : 1.9f; };
        DrawRing3D(dl, cam, vpPos, vpSize, devAt, yawAx, ringR,
            g_drag.active == HandleKind::Yaw ? IM_COL32(140, 255, 160, 255) : IM_COL32(80, 225, 120, 200),
            ringThick(HandleKind::Yaw), mouse, dYaw, hitYaw, tanYaw);
        DrawRing3D(dl, cam, vpPos, vpSize, devAt, pitchAx, ringR * 0.90f,
            g_drag.active == HandleKind::Pitch ? IM_COL32(255, 130, 130, 255) : IM_COL32(235, 85, 85, 200),
            ringThick(HandleKind::Pitch), mouse, dPitch, hitPitch, tanPitch);
        DrawRing3D(dl, cam, vpPos, vpSize, devAt, rollAx, ringR * 0.80f,
            g_drag.active == HandleKind::Roll ? IM_COL32(130, 195, 255, 255) : IM_COL32(80, 155, 245, 200),
            ringThick(HandleKind::Roll), mouse, dRoll, hitRoll, tanRoll);

        // Determine nearest hovered handle within 12 pixels (center move/elbow slightly favored over overlapping rings)
        HandleKind hovered = HandleKind::None;
        float bestD = kPickRadiusPx;
        if (!io->WantCaptureMouse && !g_orbiting) {
            if (dMove <= bestD) bestD = dMove, hovered = HandleKind::Move;
            if (dElbow <= bestD) bestD = dElbow, hovered = HandleKind::Elbow;
            if (hovered == HandleKind::None) {
                if (dYaw <= bestD) bestD = dYaw, hovered = HandleKind::Yaw;
                if (dPitch <= bestD) bestD = dPitch, hovered = HandleKind::Pitch;
                if (dRoll <= bestD) bestD = dRoll, hovered = HandleKind::Roll;
            }
        }

        // Draw phone move handle & elbow swing handle
        if (scPhone) {
            const bool hi = g_drag.active == HandleKind::Move || hovered == HandleKind::Move;
            ImGuiMCP::ImDrawListManager::AddCircleFilled(dl, *scPhone, hi ? 8.0f : 6.0f,
                hi ? IM_COL32(255, 240, 140, 245) : IM_COL32(240, 205, 85, 220), 20);
            ImGuiMCP::ImDrawListManager::AddCircle(dl, *scPhone, hi ? 9.5f : 7.5f, IM_COL32(20, 20, 24, 220), 20, 1.5f);
        }
        if (scElbow) {
            const bool hi = g_drag.active == HandleKind::Elbow || hovered == HandleKind::Elbow;
            ImGuiMCP::ImDrawListManager::AddCircleFilled(dl, *scElbow, hi ? 7.5f : 5.5f,
                hi ? IM_COL32(255, 190, 95, 245) : IM_COL32(245, 145, 55, 220), 20);
            ImGuiMCP::ImDrawListManager::AddCircle(dl, *scElbow, hi ? 9.0f : 7.0f, IM_COL32(20, 20, 24, 220), 20, 1.5f);
        }

        // Tiny label next to hovered/active handle
        const HandleKind shownKind = g_drag.active != HandleKind::None ? g_drag.active : hovered;
        if (shownKind != HandleKind::None) {
            const char* tag = shownKind == HandleKind::Move ? (shift ? "Move (depth)" : "Move (Shift: depth, Ctrl: fine)") :
                              shownKind == HandleKind::Yaw ? "Yaw" :
                              shownKind == HandleKind::Pitch ? "Pitch" :
                              shownKind == HandleKind::Roll ? "Roll" : "Elbow swing";
            ImGuiMCP::ImDrawListManager::AddText(dl, ImGuiMCP::ImVec2{ mouse.x + 14.0f, mouse.y - 10.0f }, IM_COL32(255, 250, 225, 240), tag);
        }

        // ---- 3. Drag start / update / end ---------------------------------------------------------------------------
        const auto mouseRay = [&](const ImGuiMCP::ImVec2& pt) -> Vec3 {
            const float u = (pt.x - vpPos.x) / vpSize.x;
            const float v = (pt.y - vpPos.y) / vpSize.y;
            return cam.RayDir(u, v);
        };

        const auto initMovePlane = [&](const Vec3& a_anchor, bool a_shift, const ImGuiMCP::ImVec2& a_mouse) {
            g_drag.startPhoneAt = a_anchor;
            g_drag.startMouse = a_mouse;
            g_drag.wasShift = a_shift;
            g_drag.wasCtrl = ctrl;
            if (!a_shift) {
                g_drag.planeNormal = cam.fwd;
            } else {
                // Depth plane containing cam.fwd: pick whichever of cam.Right() / cam.Up() is best aligned with screen drag
                const auto r = cam.Right();
                g_drag.planeNormal = std::abs(AngleCore::Dot(mouseRay(a_mouse), r)) > 0.25f ? r : cam.Up();
            }
            const auto hit = AngleCore::MeetPlane(cam.origin, mouseRay(a_mouse), a_anchor, g_drag.planeNormal);
            g_drag.startHit = hit ? *hit : a_anchor;
        };

        const auto initRingDrag = [&](HandleKind a_kind, const Vec3& a_center, const Vec3& a_axis,
                                      const Vec3& a_grabPt, const Vec3& a_grabTan, float a_startDeg) {
            g_drag.active = a_kind;
            g_drag.ringAxis = AngleCore::Unit(a_axis);
            g_drag.startPhoneAt = a_center;
            g_drag.startMouse = mouse;
            g_drag.startAtDeg = a_startDeg;
            g_drag.wasCtrl = ctrl;
            const auto hit = AngleCore::MeetPlane(cam.origin, mouseRay(mouse), a_center, g_drag.ringAxis);
            g_drag.ringEdgeOn = std::abs(AngleCore::Dot(cam.fwd, g_drag.ringAxis)) < 0.25f || !hit.has_value();
            if (!g_drag.ringEdgeOn) {
                g_drag.startRingVec = AngleCore::Unit(*hit - a_center);
            } else {
                const auto p0 = ProjectScreen(cam, vpPos, vpSize, a_grabPt);
                const auto p1 = ProjectScreen(cam, vpPos, vpSize, a_grabPt + a_grabTan * (2.5f * s));
                if (p0 && p1) {
                    const float dx = p1->x - p0->x, dy = p1->y - p0->y;
                    const float l = std::hypot(dx, dy);
                    g_drag.tangent2D = l > 1e-3f ? ImGuiMCP::ImVec2{ dx / l, dy / l } : ImGuiMCP::ImVec2{ 1.0f, 0.0f };
                } else {
                    g_drag.tangent2D = ImGuiMCP::ImVec2{ 1.0f, 0.0f };
                }
            }
        };

        if (g_drag.active == HandleKind::None) {
            if (!io->WantCaptureMouse && !g_orbiting && hovered != HandleKind::None && io->MouseClicked[0]) {
                {
                    std::scoped_lock lock(g_mx);
                    g_history.Push(g_draft);
                    g_dragging = true;
                }
                g_drag = {};
                g_drag.startAngle = draft;
                if (hovered == HandleKind::Move) {
                    g_drag.active = HandleKind::Move;
                    initMovePlane(devAt, shift, mouse);
                } else if (hovered == HandleKind::Yaw) {
                    initRingDrag(HandleKind::Yaw, devAt, yawAx, hitYaw, tanYaw, draft.yaw);
                } else if (hovered == HandleKind::Pitch) {
                    initRingDrag(HandleKind::Pitch, devAt, pitchAx, hitPitch, tanPitch, draft.pitch);
                } else if (hovered == HandleKind::Roll) {
                    initRingDrag(HandleKind::Roll, devAt, rollAx, hitRoll, tanRoll, draft.roll);
                } else if (hovered == HandleKind::Elbow) {
                    const auto sh = ToV3(snap.shoulder), wr = ToV3(snap.wrist), el = ToV3(snap.elbow);
                    const auto swAxis = AngleCore::Unit(wr - sh, { 0.0f, 1.0f, 0.0f });
                    const auto elRadial = el - sh - swAxis * AngleCore::Dot(el - sh, swAxis);
                    const auto elTan = AngleCore::Unit(AngleCore::Cross(swAxis, elRadial));
                    initRingDrag(HandleKind::Elbow, sh + swAxis * AngleCore::Dot(el - sh, swAxis), swAxis, el, elTan, draft.elbow);
                    g_drag.startElbow = el;
                }
            }
        } else {
            if (!io->MouseDown[0]) {
                const bool wasMove = g_drag.active == HandleKind::Move;
                g_drag.active = HandleKind::None;
                std::scoped_lock lock(g_mx);
                g_dragging = false;
                if (wasMove) g_syncReachedReq = true;   // snap to real arm reach on release
                g_previewNowReq = true;                 // refresh preview on drag end
            } else {
                const float fine = ctrl ? kFineScale : 1.0f;
                Angle updated = g_drag.startAngle;
                bool changed = false;

                if (g_drag.active == HandleKind::Move) {
                    if (shift != g_drag.wasShift || ctrl != g_drag.wasCtrl) {
                        g_drag.startAngle = draft;
                        initMovePlane(devAt, shift, mouse);
                        updated = g_drag.startAngle;
                    }
                    if (const auto hit = AngleCore::MeetPlane(cam.origin, mouseRay(mouse), g_drag.startPhoneAt, g_drag.planeNormal)) {
                        Vec3 delta = (*hit - g_drag.startHit) * fine;
                        if (shift) {
                            // Restrict motion to camera depth axis
                            delta = cam.fwd * AngleCore::Dot(delta, cam.fwd);
                        }
                        const Vec3 newWorld = g_drag.startPhoneAt + delta;
                        const Vec3 rel = (newWorld - ToV3(snap.head)) / s;
                        updated.at[0] = AngleCore::Dot(rel, ToV3(snap.right));
                        updated.at[1] = AngleCore::Dot(rel, ToV3(snap.fwd));
                        updated.at[2] = AngleCore::Dot(rel, ToV3(snap.up));
                        changed = true;
                    }
                } else {
                    float deltaDeg = 0.0f;
                    if (!g_drag.ringEdgeOn) {
                        if (const auto hit = AngleCore::MeetPlane(cam.origin, mouseRay(mouse), g_drag.startPhoneAt, g_drag.ringAxis)) {
                            const auto cur = AngleCore::Unit(*hit - g_drag.startPhoneAt);
                            const float sn = AngleCore::Dot(AngleCore::Cross(g_drag.startRingVec, cur), g_drag.ringAxis);
                            const float cs = AngleCore::Dot(g_drag.startRingVec, cur);
                            deltaDeg = std::atan2(sn, cs) * (180.0f / 3.14159265f) * fine;
                            changed = true;
                        }
                    } else {
                        const float projPx = (mouse.x - g_drag.startMouse.x) * g_drag.tangent2D.x +
                                             (mouse.y - g_drag.startMouse.y) * g_drag.tangent2D.y;
                        deltaDeg = projPx * 0.45f * fine;
                        changed = true;
                    }
                    if (changed) {
                        if (g_drag.active == HandleKind::Yaw) {
                            // Positive yaw turns around -u0 in TurnDevice
                            updated.yaw = g_drag.startAtDeg - deltaDeg;
                        } else if (g_drag.active == HandleKind::Pitch) {
                            updated.pitch = g_drag.startAtDeg + deltaDeg;
                        } else if (g_drag.active == HandleKind::Roll) {
                            updated.roll = g_drag.startAtDeg + deltaDeg;
                        } else if (g_drag.active == HandleKind::Elbow) {
                            // Right arm SwingPole rotates around +axis by +elbow, left arm by -elbow
                            const float sign = (draft.hand == 'l') ? -1.0f : 1.0f;
                            updated.elbow = g_drag.startAtDeg + deltaDeg * sign;
                        }
                    }
                }

                if (changed) {
                    std::scoped_lock lock(g_mx);
                    g_draft = AngleCore::Clamp(std::move(updated));
                    g_draftDirty = true;
                    ++g_draftRev;
                }
            }
        }
    }

    // ---- Floating Studio Window (render thread) ---------------------------------------------------------------------
    void __stdcall RenderHud()
    {
        if (g_openFlag.load()) RenderOverlay();
    }

    void __stdcall RenderStudioWindow()
    {
        if (!g_openFlag.load()) {
            if (g_studioWin) g_studioWin->IsOpen = false;
            return;
        }
        RenderOverlay();

        // Dispose any superseded preview texture on the render thread
        std::string disposePath;
        {
            std::scoped_lock lock(g_mx);
            if (!g_disposePreviewPath.empty()) disposePath = std::exchange(g_disposePreviewPath, {});
        }
        if (!disposePath.empty()) SKSEMenuFramework::DisposeTexture(disposePath);

        auto* vp = ImGuiMCP::GetMainViewport();
        const float winW = 390.0f;
        const float winH = vp ? std::min(vp->Size.y - 40.0f, 820.0f) : 760.0f;
        if (vp) {
            ImGuiMCP::SetNextWindowPos(ImGuiMCP::ImVec2{ vp->Pos.x + vp->Size.x - winW - 20.0f, vp->Pos.y + 20.0f }, ImGuiMCP::ImGuiCond_FirstUseEver, ImGuiMCP::ImVec2{ 0.0f, 0.0f });
        }
        ImGuiMCP::SetNextWindowSize(ImGuiMCP::ImVec2{ winW, winH }, ImGuiMCP::ImGuiCond_FirstUseEver);

        bool keepOpen = true;
        if (!ImGuiMCP::Begin("Oculory Selfie Studio###OculorySelfieStudioWin", &keepOpen, ImGuiMCP::ImGuiWindowFlags_None)) {
            ImGuiMCP::End();
            if (!keepOpen) SelfieStudio::Close();
            return;
        }
        if (!keepOpen) {
            ImGuiMCP::End();
            SelfieStudio::Close();
            return;
        }

        // Snapshot state for UI rendering
        std::vector<Angle> angles;
        std::vector<Candidate> candidates;
        RE::FormID actorFid = 0;
        std::string actorName, fileErr, saveMsg, previewPath, previewStatus;
        int selectedIdx = -1;
        Angle draft{};
        Poses::ArmSnapshot snap{};
        CheckReport checks{};
        bool lastReadOk = true, saveWarn = false, canUndo = false, canRedo = false;
        int previewW = 0, previewH = 0;
        {
            std::scoped_lock lock(g_mx);
            angles = g_angles;
            candidates = g_candidates;
            actorFid = g_actorFid;
            actorName = g_actorName;
            selectedIdx = g_selectedIdx;
            draft = g_draft;
            snap = g_snap;
            checks = g_checks;
            lastReadOk = g_lastReadOk;
            fileErr = g_fileError;
            saveMsg = g_saveMsg;
            saveWarn = g_saveMsgWarn;
            canUndo = g_history.CanUndo();
            canRedo = g_history.CanRedo();
            previewPath = g_previewPath;
            previewW = g_previewW;
            previewH = g_previewH;
            previewStatus = g_previewStatus;
        }

        // Top controls bar
        if (ImGuiMCP::Button("Back to Settings")) {
            SelfieStudio::Close();
            if (auto* mw = SKSEMenuFramework::GetMainWindow()) mw->IsOpen = true;
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::Button("Close Studio")) {
            SelfieStudio::Close();
        }
        ImGuiMCP::SameLine();
        ImGuiMCP::TextDisabled("Hold RMB outside panel to orbit");
        ImGuiMCP::Separator();

        // Target NPC selector
        const std::string actorPreview = actorFid ? actorName : "No nearby actor loaded";
        ImGuiMCP::SetNextItemWidth(-1.0f);
        if (ImGuiMCP::BeginCombo("##studioActor", actorPreview.c_str())) {
            for (const auto& c : candidates) {
                const auto label = c.isPlayer ? c.name : std::format("{} ({:.0f}m){}", c.name, c.distance / 70.0f, c.crosshair ? " [crosshair]" : "");
                if (ImGuiMCP::Selectable((label + std::format("###act_{:08X}", c.fid)).c_str(), c.fid == actorFid)) {
                    std::scoped_lock lock(g_mx);
                    g_reqActor = c.fid;
                    g_switchActorReq = true;
                }
            }
            if (candidates.empty()) ImGuiMCP::TextDisabled("Stand near a loaded NPC or switch to 3rd person.");
            ImGuiMCP::EndCombo();
        }

        if (!lastReadOk) {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, ImGuiMCP::ImVec4{ 1.0f, 0.45f, 0.40f, 1.0f });
            ImGuiMCP::TextWrapped("selfie_angles.json could not be read (%s). Saving is locked so your file is not overwritten. Fix the file and click Reload.", fileErr.c_str());
            ImGuiMCP::PopStyleColor();
            if (ImGuiMCP::SmallButton("Reload file")) {
                std::scoped_lock lock(g_mx);
                ReloadLocked(true);
            }
        }

        // Saved angles list
        ImGuiMCP::SeparatorText("Saved Angles");
        if (ImGuiMCP::SmallButton("+ New")) {
            std::scoped_lock lock(g_mx);
            Angle a = AngleCore::Defaults().front();
            a.title = AngleCore::UniqueTitle("New angle", g_angles);
            g_angles.push_back(a);
            SelectIndexLocked(static_cast<int>(g_angles.size()) - 1);
            g_draftDirty = true;
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::SmallButton("Duplicate")) {
            std::scoped_lock lock(g_mx);
            Angle a = g_draft;
            a.title = AngleCore::UniqueTitle(a.title.empty() ? "Angle" : a.title, g_angles);
            g_angles.push_back(a);
            SelectIndexLocked(static_cast<int>(g_angles.size()) - 1);
            g_draftDirty = true;
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::SmallButton("Mirror")) {
            std::scoped_lock lock(g_mx);
            g_history.Push(g_draft);
            g_draft = AngleCore::Mirror(g_draft);
            BumpDraftLocked();
        }
        ImGuiMCP::SameLine();
        ImGuiMCP::BeginDisabled(selectedIdx < 0 || selectedIdx >= static_cast<int>(angles.size()));
        if (ImGuiMCP::SmallButton("Delete")) {
            std::scoped_lock lock(g_mx);
            if (g_selectedIdx >= 0 && g_selectedIdx < static_cast<int>(g_angles.size())) {
                g_angles.erase(g_angles.begin() + g_selectedIdx);
                SelectIndexLocked(g_angles.empty() ? -1 : std::min(g_selectedIdx, static_cast<int>(g_angles.size()) - 1));
                std::string msg;
                bool warn = false;
                WriteAnglesLocked(msg, warn);
                g_saveMsg = msg;
                g_saveMsgWarn = warn;
            }
        }
        ImGuiMCP::EndDisabled();

        if (ImGuiMCP::BeginChild("##angleList", ImGuiMCP::ImVec2{ 0.0f, 130.0f }, ImGuiMCP::ImGuiChildFlags_Border, ImGuiMCP::ImGuiWindowFlags_None)) {
            for (int i = 0; i < static_cast<int>(angles.size()); ++i) {
                ImGuiMCP::PushID(i);
                bool on = angles[static_cast<std::size_t>(i)].on;
                if (ImGuiMCP::Checkbox("##on", &on)) {
                    std::scoped_lock lock(g_mx);
                    if (i >= 0 && i < static_cast<int>(g_angles.size())) {
                        g_angles[static_cast<std::size_t>(i)].on = on;
                        if (g_selectedIdx == i) g_draft.on = on;
                        std::string msg;
                        bool warn = false;
                        WriteAnglesLocked(msg, warn);
                        g_saveMsg = msg;
                        g_saveMsgWarn = warn;
                    }
                }
                ImGuiMCP::SameLine();
                const auto& a = angles[static_cast<std::size_t>(i)];
                const auto rowLabel = std::format("{}  [{} | {} | w {:.1f}]###row", a.title, a.target, a.hand == 'l' ? "L" : "R", a.weight);
                if (ImGuiMCP::Selectable(rowLabel.c_str(), i == selectedIdx)) {
                    std::scoped_lock lock(g_mx);
                    SelectIndexLocked(i);
                    g_previewNowReq = true;
                }
                ImGuiMCP::PopID();
            }
            if (angles.empty()) ImGuiMCP::TextDisabled("No saved angles yet. Click + New to create one.");
        }
        ImGuiMCP::EndChild();

        // Active angle editor
        ImGuiMCP::SeparatorText("Active Angle");
        char titleBuf[65]{};
        std::strncpy(titleBuf, draft.title.c_str(), sizeof(titleBuf) - 1);
        ImGuiMCP::SetNextItemWidth(220.0f);
        if (ImGuiMCP::InputText("Title##angTitle", titleBuf, sizeof(titleBuf))) {
            std::scoped_lock lock(g_mx);
            g_draft.title = AngleCore::CleanTitle(titleBuf);
            g_draftDirty = true;
        }
        ImGuiMCP::SameLine();
        bool onNow = draft.on;
        if (ImGuiMCP::Checkbox("On##angOn", &onNow)) {
            std::scoped_lock lock(g_mx);
            g_history.Push(g_draft);
            g_draft.on = onNow;
            BumpDraftLocked();
        }

        int handIdx = draft.hand == 'l' ? 1 : 0;
        if (ImGuiMCP::RadioButton("Right hand", &handIdx, 0)) {
            std::scoped_lock lock(g_mx);
            if (g_draft.hand != 'r') {
                g_history.Push(g_draft);
                g_draft.hand = 'r';
                BumpDraftLocked();
            }
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::RadioButton("Left hand", &handIdx, 1)) {
            std::scoped_lock lock(g_mx);
            if (g_draft.hand != 'l') {
                g_history.Push(g_draft);
                g_draft.hand = 'l';
                BumpDraftLocked();
            }
        }
        ImGuiMCP::SameLine();
        float weight = draft.weight;
        ImGuiMCP::SetNextItemWidth(90.0f);
        if (ImGuiMCP::DragFloat("Weight", &weight, 0.05f, 0.0f, 10.0f, "%.2f")) {
            std::scoped_lock lock(g_mx);
            g_draft.weight = AngleCore::ClampFinite(weight, 0.0f, 100.0f, 1.0f);
            g_draftDirty = true;
        }

        {
            static constexpr std::array<std::pair<const char*, const char*>, 4> kTargets{ {
                { "face", "Face" }, { "bust", "Bust / Torso" }, { "groin", "Groin" }, { "butt", "Butt" }
            } };
            const char* curLabel = "Face";
            for (const auto& [k, lbl] : kTargets) {
                if (draft.target == k) curLabel = lbl;
            }
            ImGuiMCP::SetNextItemWidth(160.0f);
            if (ImGuiMCP::BeginCombo("Target##angTarget", curLabel)) {
                for (const auto& [k, lbl] : kTargets) {
                    if (ImGuiMCP::Selectable(lbl, draft.target == k)) {
                        std::scoped_lock lock(g_mx);
                        if (g_draft.target != k) {
                            g_history.Push(g_draft);
                            g_draft.target = k;
                            BumpDraftLocked();
                        }
                    }
                }
                ImGuiMCP::EndCombo();
            }
        }

        auto pushOnActivate = [&]() {
            if (ImGuiMCP::IsItemActivated()) {
                std::scoped_lock lock(g_mx);
                g_history.Push(g_draft);
            }
        };

        float at[3] = { draft.at[0], draft.at[1], draft.at[2] };
        if (ImGuiMCP::DragFloat3("At (R, A, U)", at, 0.25f, -90.0f, 90.0f, "%.1f")) {
            std::scoped_lock lock(g_mx);
            g_draft.at = { at[0], at[1], at[2] };
            BumpDraftLocked();
        }
        pushOnActivate();

        if (snap.valid) {
            const float diff = std::hypot(draft.at[0] - snap.reached.at[0],
                std::hypot(draft.at[1] - snap.reached.at[1], draft.at[2] - snap.reached.at[2]));
            if (diff > 1.2f) {
                ImGuiMCP::TextDisabled("Reached: [%.1f, %.1f, %.1f] (arm limit)", snap.reached.at[0], snap.reached.at[1], snap.reached.at[2]);
                ImGuiMCP::SameLine();
                if (ImGuiMCP::SmallButton("Snap")) {
                    std::scoped_lock lock(g_mx);
                    g_history.Push(g_draft);
                    g_draft.at = snap.reached.at;
                    g_draft.yaw = snap.reached.yaw;
                    g_draft.pitch = snap.reached.pitch;
                    g_draft.roll = snap.reached.roll;
                    BumpDraftLocked();
                }
            }
        }

        float ypr[3] = { draft.yaw, draft.pitch, draft.roll };
        if (ImGuiMCP::DragFloat3("Yaw/Pitch/Roll", ypr, 0.5f, -180.0f, 180.0f, "%.1f")) {
            std::scoped_lock lock(g_mx);
            g_draft.yaw = ypr[0];
            g_draft.pitch = std::clamp(ypr[1], -89.0f, 89.0f);
            g_draft.roll = ypr[2];
            BumpDraftLocked();
        }
        pushOnActivate();

        float elbow = draft.elbow;
        if (ImGuiMCP::SliderFloat("Elbow swing", &elbow, -180.0f, 180.0f, "%.0f deg")) {
            std::scoped_lock lock(g_mx);
            g_draft.elbow = elbow;
            BumpDraftLocked();
        }
        pushOnActivate();

        // Undo / Redo / Save row
        ImGuiMCP::BeginDisabled(!canUndo);
        if (ImGuiMCP::Button("Undo")) {
            std::scoped_lock lock(g_mx);
            if (g_history.Undo(g_draft)) BumpDraftLocked();
        }
        ImGuiMCP::EndDisabled();
        ImGuiMCP::SameLine();
        ImGuiMCP::BeginDisabled(!canRedo);
        if (ImGuiMCP::Button("Redo")) {
            std::scoped_lock lock(g_mx);
            if (g_history.Redo(g_draft)) BumpDraftLocked();
        }
        ImGuiMCP::EndDisabled();
        ImGuiMCP::SameLine();
        ImGuiMCP::BeginDisabled(!lastReadOk);
        if (ImGuiMCP::Button("Save Angle")) {
            std::scoped_lock lock(g_mx);
            // Save where the phone really reached so saved angles remain faithful on other bodies
            Angle toSave = g_draft;
            if (g_snap.valid) {
                toSave.at = g_snap.reached.at;
                toSave.yaw = g_snap.reached.yaw;
                toSave.pitch = g_snap.reached.pitch;
                toSave.roll = g_snap.reached.roll;
            }
            toSave = AngleCore::Clamp(std::move(toSave));
            if (toSave.title.empty()) toSave.title = AngleCore::UniqueTitle("Angle", g_angles, g_selectedIdx);
            g_draft = toSave;
            if (g_selectedIdx >= 0 && g_selectedIdx < static_cast<int>(g_angles.size())) {
                g_angles[static_cast<std::size_t>(g_selectedIdx)] = toSave;
            } else {
                g_angles.push_back(toSave);
                g_selectedIdx = static_cast<int>(g_angles.size()) - 1;
            }
            std::string msg;
            bool warn = false;
            if (WriteAnglesLocked(msg, warn)) {
                g_draftDirty = false;
                if (!g_checks.AllOk()) {
                    msg = "Saved with warnings (will still be used in selfies).";
                    warn = true;
                }
            }
            g_saveMsg = std::move(msg);
            g_saveMsgWarn = warn;
        }
        ImGuiMCP::EndDisabled();

        if (!saveMsg.empty()) {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text,
                saveWarn ? ImGuiMCP::ImVec4{ 1.0f, 0.80f, 0.35f, 1.0f } : ImGuiMCP::ImVec4{ 0.55f, 0.92f, 0.65f, 1.0f });
            ImGuiMCP::TextWrapped("%s", saveMsg.c_str());
            ImGuiMCP::PopStyleColor();
        }

        // Live Checks (Section 7 — warnings on saving, never blocks saving or use)
        ImGuiMCP::SeparatorText("Checks");
        const auto warnings = checks.Warnings();
        if (!snap.valid) {
            ImGuiMCP::TextDisabled("Waiting for actor arm pose...");
        } else if (warnings.empty()) {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, ImGuiMCP::ImVec4{ 0.50f, 0.92f, 0.62f, 1.0f });
            ImGuiMCP::Text("All clear (%.0f units from face).", checks.distance);
            ImGuiMCP::PopStyleColor();
        } else {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, ImGuiMCP::ImVec4{ 1.0f, 0.80f, 0.35f, 1.0f });
            for (const auto& w : warnings) ImGuiMCP::TextWrapped("- %s", w.c_str());
            ImGuiMCP::PopStyleColor();
        }

        // Live hidden-camera preview (Section 5)
        ImGuiMCP::SeparatorText("Lens Preview");
        if (ImGuiMCP::SmallButton("Refresh preview")) {
            std::scoped_lock lock(g_mx);
            g_previewNowReq = true;
        }
        if (!previewStatus.empty()) {
            ImGuiMCP::SameLine();
            ImGuiMCP::TextDisabled("%s", previewStatus.c_str());
        }
        if (!previewPath.empty() && previewW > 0 && previewH > 0) {
            const float availW = std::min(250.0f, std::max(120.0f, ImGuiMCP::GetContentRegionAvail().x));
            const float dispH = availW * static_cast<float>(previewH) / static_cast<float>(previewW);
            const auto tex = SKSEMenuFramework::LoadTexture(previewPath, ImGuiMCP::ImVec2{ availW, dispH });
            if (tex) ImGuiMCP::Image(tex, ImGuiMCP::ImVec2{ availW, dispH });
        } else if (previewStatus.empty()) {
            ImGuiMCP::TextDisabled("Move a handle or click Refresh preview.");
        }

        ImGuiMCP::End();
    }
}

namespace SelfieStudio
{
    void Init()
    {
        {
            std::scoped_lock lock(g_mx);
            ReloadLocked(true);
            if (!g_angles.empty()) SelectIndexLocked(0);
            else SelectIndexLocked(-1);
        }
        if (SKSEMenuFramework::IsInstalled() && !g_smfRegistered) {
            g_smfRegistered = true;
            g_studioWin = SKSEMenuFramework::AddWindow(RenderStudioWindow, true);
            if (g_studioWin) g_studioWin->IsOpen = false;
            SKSEMenuFramework::AddHudElement(RenderHud);
        }
        logger::info("SelfieStudio: initialized ({} angle profile(s) loaded)", EnabledCount());
    }

    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        if (!a_ready) {
            Close();
            Util::RunOnGameThread([] {
                ReleaseHeldActor();
                if (g_previewSerial) {
                    Screen::HiddenCancel(g_previewSerial);
                    g_previewSerial = 0;
                }
            });
            std::scoped_lock lock(g_mx);
            g_lastUsed.clear();
            g_candidates.clear();
            g_snap = {};
            g_cam = {};
        }
    }

    bool Open() { return g_openFlag.load(); }
    RE::FormID EditingActor() { return g_editingFid.load(); }

    void OpenFor(RE::FormID a_actor)
    {
        std::scoped_lock lock(g_mx);
        ReloadLocked(false);
        if (g_selectedIdx < 0 && !g_angles.empty()) SelectIndexLocked(0);
        g_reqActor = a_actor;
        g_openReq = true;
        g_closeReq = false;
        g_previewNowReq = true;
    }

    void Close()
    {
        {
            std::scoped_lock lock(g_mx);
            g_closeReq = true;
            g_openReq = false;
            g_dragging = false;
        }
        g_openFlag = false;
        g_editingFid = 0;
        g_orbiting = false;
        if (g_studioWin) {
            g_studioWin->BlockUserInput = true;
            g_studioWin->IsOpen = false;
        }
    }

    float PicFullTanV() { return kPicFullTanV; }

    std::pair<float, float> PicHalfTans(int a_screenW, int a_screenH)
    {
        int w = a_screenW, h = a_screenH;
        if (w <= 0 || h <= 0) {
            const auto sz = RE::BSGraphics::Renderer::GetScreenSize();
            w = static_cast<int>(sz.width);
            h = static_cast<int>(sz.height);
        }
        if (w < 64 || h < 64) w = 1920, h = 1080;
        const auto [cw, ch] = Pictures::CutOf(w, h, true, true);
        const float tanV = kPicFullTanV * (static_cast<float>(std::max(1, ch)) / static_cast<float>(h));
        const float tanH = kPicFullTanV * (static_cast<float>(std::max(1, cw)) / static_cast<float>(h));
        return { tanH, tanV };
    }

    std::size_t EnabledCount()
    {
        std::scoped_lock lock(g_mx);
        ReloadLocked(false);
        return static_cast<std::size_t>(std::count_if(g_angles.begin(), g_angles.end(), [](const Angle& a) { return a.on; }));
    }

    std::optional<ChosenAngle> PickAngle(RE::FormID a_actor, const std::vector<std::size_t>& a_exclude)
    {
        std::scoped_lock lock(g_mx);
        ReloadLocked(false);
        std::string lastTitle;
        if (const auto it = g_lastUsed.find(a_actor); it != g_lastUsed.end()) lastTitle = it->second;
        static std::mt19937 rng{ std::random_device{}() };
        const double u = std::uniform_real_distribution<double>(0.0, 1.0)(rng);
        const auto idx = AngleCore::Choose(g_angles, u, lastTitle, a_exclude);
        if (!idx) return std::nullopt;
        return ChosenAngle{ *idx, g_angles[*idx] };
    }

    void NoteUsed(RE::FormID a_actor, const std::string& a_title)
    {
        if (!a_actor || a_title.empty()) return;
        std::scoped_lock lock(g_mx);
        g_lastUsed[a_actor] = a_title;
    }

    CheckReport CheckActorAngle(RE::Actor* a_actor, const Poses::ArmSnapshot& a_snap, const std::vector<RE::Actor*>& a_others)
    {
        if (!a_actor || !a_snap.valid) return {};
        const auto lensEye = a_snap.devAt + a_snap.devNormal * (3.0f * a_snap.scale);
        const auto aimPt = a_snap.targetPoint;
        float handBlock = Eyes::FaceHandBlock(a_actor, lensEye, aimPt, a_snap.hand);
        if (!a_others.empty()) {
            const auto toTarget = aimPt - lensEye;
            const float d = toTarget.Length();
            if (d > 12.0f) {
                const auto dir = toTarget / d;
                for (auto* o : a_others) {
                    if (!o || o == a_actor || !o->Is3DLoaded()) continue;
                    for (const auto& p : Poses::BodyPoints(o)) {
                        const auto v = p - lensEye;
                        const float t = ArmPose::Dot(v, dir);
                        if (t < 4.0f || t > d - 7.0f) continue;
                        handBlock = std::max(handBlock, 6.0f * t / d + 4.0f - (v - dir * t).Length());
                    }
                }
            }
        }
        const auto [tanH, tanV] = PicHalfTans();
        AngleCore::CheckInput in;
        in.phoneAt = ToV3(a_snap.devAt);
        in.lensEye = ToV3(lensEye);
        in.lensFwd = ToV3(a_snap.devNormal);
        in.lensUp = ToV3(a_snap.devUp);
        in.face = ToV3(aimPt);
        in.chest = ToV3(a_snap.chest);
        in.chestFwd = ToV3(a_snap.fwd);
        in.chestRight = ToV3(a_snap.right);
        in.bust = a_snap.bust;
        in.scale = a_snap.scale;
        in.picTanH = tanH;
        in.picTanV = tanV;
        in.handBlock = handBlock;
        in.wallBetween = Eyes::RayBlocked(a_actor, lensEye, aimPt);
        return AngleCore::EvaluateChecks(in);
    }

    void Frame()
    {
        if (!g_worldReady.load()) return;

        bool openReq = false, closeReq = false, switchReq = false, syncReached = false, previewNow = false, dragging = false;
        RE::FormID reqActor = 0, actorFid = 0;
        Angle draft{};
        std::uint64_t draftRev = 0, previewRev = 0;
        {
            std::scoped_lock lock(g_mx);
            openReq = std::exchange(g_openReq, false);
            closeReq = std::exchange(g_closeReq, false);
            switchReq = std::exchange(g_switchActorReq, false);
            syncReached = std::exchange(g_syncReachedReq, false);
            previewNow = std::exchange(g_previewNowReq, false);
            reqActor = g_reqActor;
            actorFid = g_actorFid;
            draft = g_draft;
            draftRev = g_draftRev;
            previewRev = g_previewRev;
            dragging = g_dragging;
        }

        if (closeReq) {
            ReleaseHeldActor();
            if (g_previewSerial) {
                Screen::HiddenCancel(g_previewSerial);
                g_previewSerial = 0;
            }
            g_openFlag = false;
            g_editingFid = 0;
            return;
        }

        if (openReq) {
            const auto cands = GatherCandidates();
            RE::FormID pick = reqActor;
            if (!pick && !cands.empty()) pick = cands.front().fid;
            std::string pickName;
            for (const auto& c : cands) {
                if (c.fid == pick) {
                    pickName = c.name;
                    break;
                }
            }
            if (pickName.empty() && pick) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(pick)) {
                    pickName = a->IsPlayerRef() ? Util::PlayerName() + " (Player)" : Util::GameText(a->GetDisplayFullName());
                }
            }
            if (g_heldActor && g_heldActor != pick) ReleaseHeldActor();
            actorFid = pick;
            {
                std::scoped_lock lock(g_mx);
                g_candidates = cands;
                g_actorFid = actorFid;
                g_actorName = pickName;
                g_saveMsg.clear();
            }
            g_openFlag = true;
            g_editingFid = actorFid;
            if (auto* mw = SKSEMenuFramework::GetMainWindow()) mw->IsOpen = false;
            if (g_studioWin) {
                g_studioWin->BlockUserInput = true;
                g_studioWin->IsOpen = true;
            }
            g_lastCandidatesAt = Clock::now();
        }

        if (!g_openFlag.load()) {
            if (g_heldActor) ReleaseHeldActor();
            return;
        }

        if (switchReq) {
            if (g_heldActor && g_heldActor != reqActor) ReleaseHeldActor();
            actorFid = reqActor;
            std::string name;
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(actorFid)) {
                name = a->IsPlayerRef() ? Util::PlayerName() + " (Player)" : Util::GameText(a->GetDisplayFullName());
            }
            {
                std::scoped_lock lock(g_mx);
                g_actorFid = actorFid;
                g_actorName = std::move(name);
                g_previewNowReq = true;
            }
            g_editingFid = actorFid;
            previewNow = true;
        }

        const auto now = Clock::now();
        if (now - g_lastCandidatesAt > 500ms) {
            g_lastCandidatesAt = now;
            auto cands = GatherCandidates();
            std::scoped_lock lock(g_mx);
            g_candidates = std::move(cands);
        }

        auto* actor = actorFid ? RE::TESForm::LookupByID<RE::Actor>(actorFid) : nullptr;
        if (!actor || !actor->Is3DLoaded() || actor->IsDead()) {
            if (g_heldActor) ReleaseHeldActor();
            std::scoped_lock lock(g_mx);
            g_snap = {};
            g_cam = ReadCameraFrame();
            return;
        }

        // Hold NPC still, attach phone in hand without timer expiry, pose arm with instant weight=1
        const char hand = draft.hand == 'l' ? 'l' : 'r';
        if (g_heldActor != actorFid) {
            ReleaseHeldActor();
            g_heldActor = actorFid;
        }
        Slate::StudioHold(actor, hand);
        Poses::HoldArm(actor, Poses::ArmUse::Selfie, hand);
        Poses::SetArmAngle(actor, draft, /*studio=*/true);

        const auto snap = Poses::GetArmSnapshot(actor);
        const auto cam = ReadCameraFrame();
        CheckReport checks{};
        if (snap) {
            const auto lensEye = snap->devAt + snap->devNormal * (3.0f * snap->scale);
            if (!actor->IsPlayerRef()) {
                if (auto* proc = actor->GetActorRuntimeData().currentProcess) {
                    auto at = lensEye;
                    proc->SetHeadtrackTarget(actor, at);
                }
                Poses::GazeAt(actor, lensEye, 0.25f);
            }
            checks = CheckActorAngle(actor, *snap);
        }

        {
            std::scoped_lock lock(g_mx);
            g_snap = snap ? *snap : Poses::ArmSnapshot{};
            g_cam = cam;
            g_checks = checks;
            if (syncReached && snap) {
                g_draft.at = snap->reached.at;
                g_draft.yaw = snap->reached.yaw;
                g_draft.pitch = snap->reached.pitch;
                g_draft.roll = snap->reached.roll;
            }
        }

        // Cancel a stalled preview if it took > 4s
        if (g_previewSerial && now - g_previewStartedAt > 4s) {
            Screen::HiddenCancel(g_previewSerial);
            g_previewSerial = 0;
        }

        // Live preview: on drag-end or at most twice a second (500 ms) when the angle changed
        const bool wantPreview = previewNow || (draftRev != previewRev && !dragging && now - g_lastPreviewAt >= 500ms) ||
                                 (draftRev != previewRev && dragging && now - g_lastPreviewAt >= 500ms);
        if (snap && !g_previewSerial && wantPreview) {
            RequestPreview(actor, *snap, draftRev);
        }
    }

    // Rendered inside SKSE Menu Framework's "Oculory > Selfies and photos > Selfie studio" tab
    void RenderTab()
    {
        std::vector<Angle> angles;
        bool lastReadOk = true;
        std::string fileErr;
        {
            std::scoped_lock lock(g_mx);
            ReloadLocked(false);
            angles = g_angles;
            lastReadOk = g_lastReadOk;
            fileErr = g_fileError;
        }

        ImGuiMCP::TextWrapped("Pose the arm and phone on a real NPC in the world, see where the lens aims, check the framing, "
                              "and save angle profiles to Data/SKSE/Plugins/Oculory/selfie_angles.json. Every selfie and meme picture "
                              "in Oculory picks from the enabled profiles below without restrictions.");
        ImGuiMCP::Spacing();

        if (ImGuiMCP::Button("Open Selfie Studio")) {
            OpenFor(0);
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::Button("Reload selfie_angles.json")) {
            std::scoped_lock lock(g_mx);
            ReloadLocked(true);
        }
        if (!lastReadOk) {
            ImGuiMCP::PushStyleColor(ImGuiMCP::ImGuiCol_Text, ImGuiMCP::ImVec4{ 1.0f, 0.45f, 0.40f, 1.0f });
            ImGuiMCP::TextWrapped("Could not read selfie_angles.json (%s). The file will not be overwritten until fixed.", fileErr.c_str());
            ImGuiMCP::PopStyleColor();
        }

        ImGuiMCP::Spacing();
        const auto enabled = std::count_if(angles.begin(), angles.end(), [](const Angle& a) { return a.on; });
        ImGuiMCP::TextDisabled("%td of %zu angle profile(s) enabled.", enabled, angles.size());

        for (int i = 0; i < static_cast<int>(angles.size()); ++i) {
            ImGuiMCP::PushID(i);
            bool on = angles[static_cast<std::size_t>(i)].on;
            if (ImGuiMCP::Checkbox("##tabOn", &on)) {
                std::scoped_lock lock(g_mx);
                if (i >= 0 && i < static_cast<int>(g_angles.size())) {
                    g_angles[static_cast<std::size_t>(i)].on = on;
                    std::string msg;
                    bool warn = false;
                    WriteAnglesLocked(msg, warn);
                }
            }
            ImGuiMCP::SameLine();
            const auto& a = angles[static_cast<std::size_t>(i)];
            ImGuiMCP::Text("%s  [%s] (%s hand, weight %.1f, at [%.1f, %.1f, %.1f], turn %.0f/%.0f/%.0f, elbow %.0f)",
                a.title.c_str(), a.target.c_str(), a.hand == 'l' ? "left" : "right", a.weight,
                a.at[0], a.at[1], a.at[2], a.yaw, a.pitch, a.roll, a.elbow);
            ImGuiMCP::PopID();
        }
    }
}
