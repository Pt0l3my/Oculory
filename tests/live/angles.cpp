// AngleCore.h: selfie_angles.json loading/saving, defensive clamping, weighted choosing, mirror, undo, checks and rays.
#include "AngleCore.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>

using namespace AngleCore;

static int g_bad = 0;
static void Check(bool a_ok, const char* a_what)
{
    if (!a_ok) {
        ++g_bad;
        std::printf("FAIL  %s\n", a_what);
    } else {
        std::printf("ok    %s\n", a_what);
    }
}

int main()
{
    // 1. Clamping & parsing valid + broken entries
    {
        const json doc = json::parse(R"({
            "angles": [
                {
                    "title": "  High left \n",
                    "on": true,
                    "weight": 250.0,
                    "hand": "r",
                    "at": [500.0, 34.0, -999.0],
                    "yaw": 300.0,
                    "pitch": -120.0,
                    "roll": -250.0,
                    "elbow": 400.0
                },
                { "title": "", "at": [1, 2, 3] },
                { "title": "Bad hand", "hand": "foot", "at": [1, 2, 3] },
                { "title": "Short at", "at": [1, 2] },
                { "title": "Type mismatch", "yaw": "ten", "at": [1, 2, 3] },
                "not an object",
                {
                    "title": "Minimal",
                    "hand": "l",
                    "at": [-10.0, 32.0, 8.0]
                }
            ]
        })");
        const auto loaded = ParseDocument(doc);
        Check(loaded.ok && loaded.angles.size() == 2 && loaded.skipped == 5, "broken entries skipped, valid ones kept");
        const auto& a0 = loaded.angles[0];
        Check(a0.title == "High left" && a0.weight == 100.0f && a0.at[0] == 150.0f && a0.at[1] == 34.0f && a0.at[2] == -150.0f,
            "at and weight clamped");
        Check(a0.yaw == 180.0f && a0.pitch == -89.0f && a0.roll == -180.0f && a0.elbow == 180.0f,
            "yaw, pitch, roll and elbow clamped");
        const auto& a1 = loaded.angles[1];
        Check(a1.title == "Minimal" && a1.hand == 'l' && a1.on && a1.weight == 1.0f && a1.yaw == 0.0f,
            "optional fields default cleanly");

        // Top-level array also works
        const auto arrDoc = json::parse(R"([{"title":"Plain","at":[0,30,5]}])");
        const auto arrLoaded = ParseDocument(arrDoc);
        Check(arrLoaded.ok && arrLoaded.angles.size() == 1 && arrLoaded.angles[0].title == "Plain", "top-level array supported");
    }

    // 2. File safety: never overwrite a broken/unreadable file
    {
        const auto dir = std::filesystem::temp_directory_path() / "oculory_angle_test";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const auto path = dir / "selfie_angles.json";

        // Missing file -> defaults, ok to save
        const auto missing = LoadFile(path);
        Check(missing.ok && missing.missing && missing.angles.size() >= 2, "missing file yields starter angles");
        std::string why;
        Check(SaveFile(path, missing.angles, missing.ok, &why), "saving when missing succeeds");
        const auto roundTrip = LoadFile(path);
        Check(roundTrip.ok && !roundTrip.missing && roundTrip.angles.size() == missing.angles.size(), "saved file reads back");

        // Corrupt file on disk -> LoadFile reports !ok, and SaveFile refuses to overwrite it
        const std::string brokenBytes = "{ broken json // do not lose user edits!";
        {
            std::ofstream bad(path, std::ios::binary | std::ios::trunc);
            bad << brokenBytes;
        }
        const auto broken = LoadFile(path);
        Check(!broken.ok, "corrupt JSON detected");
        Check(!SaveFile(path, Defaults(), broken.ok, &why), "refuses to overwrite when lastReadOk is false");
        Check(!SaveFile(path, Defaults(), true, &why), "refuses to overwrite even if caller passed true while disk file is corrupt");
        {
            std::ifstream verify(path, std::ios::binary);
            const std::string onDisk((std::istreambuf_iterator<char>(verify)), std::istreambuf_iterator<char>());
            Check(onDisk == brokenBytes, "corrupt file bytes preserved untouched");
        }
        std::filesystem::remove_all(dir, ec);
    }

    // 3. Shipped dist/SKSE/Plugins/Oculory/selfie_angles.json loads cleanly with 0 skipped
    {
        const auto shipped = LoadFile("dist/SKSE/Plugins/Oculory/selfie_angles.json");
        if (!shipped.missing) {
            Check(shipped.ok && shipped.skipped == 0 && shipped.angles.size() >= 2, "shipped selfie_angles.json is valid");
        }
    }

    // 4. Mirroring, target normalization & Undo/Redo
    {
        Check(NormalizeTarget("torso") == "bust" && NormalizeTarget("GROIN") == "groin" &&
                  NormalizeTarget("rear") == "butt" && NormalizeTarget("unknown") == "face",
            "target aliases normalize cleanly");
        Angle a{ "High left", true, 1.0f, 'r', "butt", { 12.0f, 34.0f, 11.0f }, 15.0f, -8.0f, 5.0f, 20.0f };
        const auto m = Mirror(a);
        Check(m.hand == 'l' && m.target == "butt" && m.at[0] == -12.0f && m.at[1] == 34.0f && m.at[2] == 11.0f &&
                  m.yaw == -15.0f && m.pitch == -8.0f && m.roll == -5.0f && m.elbow == 20.0f,
            "mirror swaps hand, preserves target, and negates at[0], yaw and roll");
        Check(SameAngle(Mirror(m), a), "double mirror restores original");
        Check(Defaults().size() == 10, "built-in defaults include all 10 starter profiles (face, bust, groin, butt)");

        History hist;
        Angle cur = a;
        hist.Push(cur);
        cur.at[1] = 40.0f;
        hist.Push(cur);
        cur.yaw = -10.0f;
        Check(hist.Undo(cur) && cur.at[1] == 40.0f && cur.yaw == 15.0f, "undo step 1");
        Check(hist.Undo(cur) && SameAngle(cur, a), "undo step 2");
        Check(!hist.Undo(cur), "undo at bottom stops");
        Check(hist.Redo(cur) && cur.at[1] == 40.0f, "redo step 1");
    }

    // 5. Weighted choosing & not repeating last-used
    {
        const std::vector<Angle> list = {
            Angle{ "Off", false, 100.0f, 'r', "face", { 0, 30, 0 } },
            Angle{ "Heavy", true, 3.0f, 'r', "bust", { 10, 34, 8 } },
            Angle{ "Light", true, 1.0f, 'l', "butt", { -10, 34, 8 } },
        };
        int heavy = 0, light = 0;
        for (int i = 0; i < 400; ++i) {
            const auto pick = Choose(list, (i + 0.5) / 400.0);
            if (!pick || *pick == 0) ++g_bad;
            else if (*pick == 1) ++heavy;
            else if (*pick == 2) ++light;
        }
        Check(heavy == 300 && light == 100, "weights 3:1 respected and disabled skipped");
        const auto notLast = Choose(list, 0.1, "Heavy");
        Check(notLast && *notLast == 2, "avoids the angle this NPC used last");
        const auto onlyOne = Choose({ Angle{ "Solo", true, 1.0f, 'r', "groin", { 10, 34, 8 } } }, 0.5, "Solo");
        Check(onlyOne && *onlyOne == 0, "single enabled angle still chosen even if used last");
        const auto excluded = Choose(list, 0.1, {}, { 1, 2 });
        Check(!excluded.has_value(), "all enabled excluded returns nullopt");
    }

    // 6. Section 7 checks & CameraFrame project/unproject round-trip
    {
        CheckInput ci;
        ci.face = { 0.0f, 4.0f, 123.0f };
        ci.phoneAt = { 12.0f, 38.0f, 131.0f };
        ci.lensFwd = Unit(ci.face - ci.phoneAt);
        ci.lensEye = ci.phoneAt + ci.lensFwd * 3.0f;
        ci.lensUp = { 0.0f, 0.0f, 1.0f };
        ci.chest = { 0.0f, 0.0f, 102.0f };
        ci.chestFwd = { 0.0f, 1.0f, 0.0f };
        ci.chestRight = { 1.0f, 0.0f, 0.0f };
        ci.bust = 12.0f;
        Check(EvaluateChecks(ci).AllOk(), "well-framed clear angle passes all 4 checks");

        auto offEdge = ci;
        offEdge.lensFwd = Unit(Vec3{ 1.0f, -0.3f, 0.0f });
        Check(!EvaluateChecks(offEdge).faceInFrame, "aimed away fails 8% frame margin check");

        auto blocked = ci;
        blocked.handBlock = 3.2f;
        blocked.wallBetween = true;
        const auto rep = EvaluateChecks(blocked);
        Check(!rep.clearOfHand && !rep.clearOfWall && rep.Warnings().size() == 2, "hand and wall checks report warnings");

        // CameraFrame exact inverse test
        const Vec3 camO{ -20.0f, -150.0f, 130.0f };
        const Vec3 camF = Unit({ 0.15f, 0.98f, -0.08f });
        const Vec3 camR = Unit(Cross(camF, { 0.0f, 0.0f, 1.0f }));
        const Vec3 camU = Cross(camR, camF);
        const auto frame = CameraFrame::FromCornerRays(
            camO, camF,
            camF - camR * 0.8f + camU * 0.45f,
            camF + camR * 0.8f + camU * 0.45f,
            camF - camR * 0.8f - camU * 0.45f);
        const auto ray = frame.RayDir(0.37f, 0.62f);
        const auto hit = MeetPlane(camO, ray, ci.phoneAt, camF * -1.0f);
        const auto uv = hit ? frame.ProjectUV(*hit) : std::nullopt;
        Check(uv && std::abs(uv->first - 0.37f) < 1e-4f && std::abs(uv->second - 0.62f) < 1e-4f,
            "CameraFrame ProjectUV and RayDir + MeetPlane round-trip");
    }

    std::puts(g_bad ? "angles: FAILED" : "angles: all well");
    return g_bad != 0;
}
