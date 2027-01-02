#include "Oculory.h"

// SNC:PHANTASM-NR: Phantasm's NR library and loader, vendored in vendor/phantasm-nr (VENDORED.md).
// 2.0.8: Oculory's own DLSS NR (NVIDIA's neural rendering, NGX feature 18, what NVIDIA calls DLSS 5's neural rendering)
// for the pictures Oculory takes itself. Phantasm runs NR over the pictures it draws (portraits, cutouts, its live
// views), but not over a Figure still, an item, or a picture another mod read from the screen, and its NR library may
// only be called from Phantasm's own worker. So Oculory runs one of its own:
//   - OculoryNR.dll in SKSE/Plugins/Oculory is Phantasm's NR library (nr/PhantasmNR.cpp, MIT, vendor/phantasm-nr)
//     built under Oculory's name: a module of its own, beside Phantasm's PhantasmNRInProc.dll;
//   - it runs from a private copy of the player's nvngx_dlssnr.dll (under %LOCALAPPDATA%\Oculory\NR), found and
//     ordered by Phantasm's rules (NeuralSource), so it never shares a loaded module with Phantasm's NR or the
//     upscaler's;
//   - one worker thread of Oculory's starts it and runs every picture (PhantasmNR's functions all come from one
//     thread), started as the game loads to its main menu, where the seconds NR's start can hold the game are
//     loading time (NeuralInProc watches the loader lock and logs a library that held it);
//   - a picture waits for its turn; NR's memory for the last size goes back after half a minute without one.
// Off by default (nrEnabled): it costs several hundred MB of the game's memory for the session, a second start of
// NVIDIA's NGX in the process, and a fault in NVIDIA's code is the game's crash.

#include "../vendor/phantasm-nr/src/NeuralInProc.h"
#include "../vendor/phantasm-nr/src/NeuralSource.h"

#include "stb_image.h"   // 2.1.1: a saved picture read back for NR in a quiet moment (its implementation is PhotoMode.cpp's)
#include <condition_variable>
#include <fstream>
#include <deque>
#include <dxgi.h>
#include <future>
#include <wrl/client.h>

namespace
{
    namespace NS = Phantasm::NeuralSource;
    namespace NIP = Phantasm::NeuralInProc;
    namespace Src = Phantasm::NeuralSourceCore;
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    constexpr auto kIdleTrim = 30s;        // NR's buffers for the last size go back after this long without a picture
    constexpr auto kWaitStart = 20s;       // a picture taken while NR is starting waits at most this long for it
    constexpr auto kWaitPicture = 15s;     // and for its own turn and passes

    enum class State
    {
        Off,        // not asked for (nrEnabled off), or not started yet
        Starting,
        Running,
        Failed,     // tried and could not: not tried again this session
    };

    // A picture's own copy: a caller that stops waiting leaves it to the worker, which drops it when done.
    struct Job
    {
        std::vector<std::uint8_t> in, out;
        int w = 0, h = 0;
        std::string what;
        std::promise<bool> done;
    };

    std::mutex g_mx;
    std::condition_variable g_cv;
    std::deque<std::shared_ptr<Job>> g_jobs;
    // Saved pictures waiting for NR: their files, written over. In a quiet moment (2.1.1: the game paused or loading;
    // g_quiet, set by Tick on the game thread) one after another. 2.2.1: in play too (nrAsap), the newest first, with
    // nrCooldown seconds between two and none during a fight: each takes the graphics card for a second or so.
    struct LaterJob
    {
        std::filesystem::path file;
        int quality = 92;
        std::string what;
    };
    std::deque<LaterJob> g_later;   // under g_mx
    std::atomic<bool> g_quiet{ false };
    std::atomic<bool> g_fight{ false };
    Clock::time_point g_lastRun{};   // the worker's: when NR last finished a picture
    constexpr std::size_t kLaterMax = 400;
    bool g_startWanted = false;
    bool g_threadUp = false;
    std::atomic<State> g_state{ State::Off };
    std::string g_status = "Off.";            // under g_mx
    std::thread::id g_gameThread;

    bool Enabled() { return Config::Get("nrEnabled").is_boolean() && Config::Get("nrEnabled").get<bool>(); }

    int Int(const char* a_key, int a_default, int a_min, int a_max)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_default, a_min, a_max);
    }

    bool Asap()
    {
        const auto v = Config::Get("nrAsap");
        return !v.is_boolean() || v.get<bool>();
    }
    // A saved picture may be worked on now. Worker, g_mx held.
    bool LaterNow()
    {
        if (g_later.empty() || g_state.load() != State::Running) return false;
        if (g_quiet.load()) return true;
        return Asap() && !g_fight.load() && Clock::now() - g_lastRun >= std::chrono::seconds(Int("nrCooldown", 10, 0, 60));
    }

    void SetStatus(std::string a_text)
    {
        std::scoped_lock lock(g_mx);
        g_status = std::move(a_text);
    }

    PhantasmNR_Settings Settings()
    {
        PhantasmNR_Settings s{};
        s.size = sizeof(s);
        s.model = Int("nrModel", 1, 0, 2);
        s.intensity = Int("nrIntensity", 100, 0, 100) / 100.0f;
        s.tone = Int("nrTone", 100, 0, 100) / 100.0f;
        s.structure = Int("nrStructure", 100, 0, 100) / 100.0f;
        s.skin = Int("nrSkin", 100, 0, 100) / 100.0f;
        s.passes = Int("nrRuns", 2, 1, 8);
        return s;
    }

    // 2.6.3: each pass is a run of its own over the picture the last one made. NR's own loop (passes in its settings) shows it
    // the same picture every time and only lets it settle on its answer, which for a still it has after the first: eight looked
    // like one. a_out may be a_in. a_told: how far each pass is from the picture as it was, in % (mean over the pixels).
    bool Passes(const std::uint8_t* a_in, std::uint8_t* a_out, int a_w, int a_h, PhantasmNR_Settings a_s, std::string& a_told, char* a_why, std::uint32_t a_cap)
    {
        const int passes = std::clamp(a_s.passes, 1, 8);
        a_s.passes = 1;
        const auto n = static_cast<std::size_t>(a_w) * static_cast<std::size_t>(a_h);
        const std::size_t step = std::max<std::size_t>(1, n / 40000) | 1;   // (odd: not one column of an even width)
        std::vector<std::uint8_t> was;
        for (std::size_t i = 0; i < n; i += step) was.insert(was.end(), { a_in[i * 4], a_in[i * 4 + 1], a_in[i * 4 + 2] });
        const std::uint8_t* from = a_in;
        for (int p = 0; p < passes; ++p) {
            if (!NIP::Process(from, nullptr, static_cast<std::uint32_t>(a_w), static_cast<std::uint32_t>(a_h), &a_s, a_out, a_why, a_cap)) {
                if (p == 0) return false;
                logger::warn("Neural rendering: pass {} of {} failed ({}): the picture keeps the ones before it", p + 1, passes, a_why);
                return true;   // (nothing is written to a_out by a run that fails)
            }
            std::uint64_t sum = 0;
            std::size_t k = 0;
            for (std::size_t i = 0; i < n; i += step) {
                for (int c = 0; c < 3; ++c) sum += static_cast<std::uint64_t>(std::abs(static_cast<int>(a_out[i * 4 + c]) - static_cast<int>(was[k++])));
            }
            a_told += std::format("{}{:.1f}", a_told.empty() ? "" : ", ", static_cast<double>(sum) / (static_cast<double>(std::max<std::size_t>(1, k)) * 2.55));
            from = a_out;
        }
        return true;
    }

    void NrLog(const char* a_line) { logger::info("Neural rendering: {}", a_line ? a_line : ""); }

    // The adapter the game renders on, and its name (for the GPU's generation: which library builds suit it).
    LUID GameAdapter(std::string& a_name)
    {
        LUID luid{};
        auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
        auto* device = renderer ? reinterpret_cast<ID3D11Device*>(renderer->GetRuntimeData().forwarder) : nullptr;
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC desc{};
        if (device && SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) && SUCCEEDED(dxgi->GetAdapter(&adapter)) &&
            SUCCEEDED(adapter->GetDesc(&desc))) {
            luid = desc.AdapterLuid;
            a_name = NS::Narrow(desc.Description);
        }
        return luid;
    }

    std::filesystem::path OwnFolder()
    {
        HMODULE self = nullptr;
        ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&OwnFolder), &self);
        return self ? NS::ModuleFile(self).parent_path() : std::filesystem::path{};
    }

    // The worker thread: NR's start, then one picture at a time. Every PhantasmNR call is made here.
    bool Start()
    {
        g_state = State::Starting;
        SetStatus("Starting...");
        const auto t0 = Clock::now();
        const auto fail = [](const std::string& a_why) {
            logger::warn("Neural rendering: off for this session: {}", a_why);
            SetStatus("Off for this session: " + a_why);
            g_state = State::Failed;
            return false;
        };

        // OculoryNR.dll, in SKSE/Plugins/Oculory (or fallback beside Oculory.dll in SKSE/Plugins).
        auto realOwn = NS::RealPath(OwnFolder() / L"Oculory" / L"OculoryNR.dll");
        if (realOwn.empty()) realOwn = NS::RealPath(OwnFolder() / L"OculoryNR.dll");
        if (realOwn.empty()) return fail("OculoryNR.dll is not installed (it belongs in SKSE/Plugins/Oculory)");
        std::string notLoaded;
        if (!NIP::Load(realOwn, &NrLog, notLoaded)) return fail("OculoryNR.dll could not be loaded: " + notLoaded);

        // The player's NR library: the one named in nrLibrary, or the copies a neural rendering mod installed.
        std::string gpu;
        const LUID luid = GameAdapter(gpu);
        const int series = Src::GpuSeries(gpu);
        std::vector<std::filesystem::path> files;
        const auto libValue = Config::Get("nrLibrary");
        const auto choice = Src::ParseFolder(libValue.is_string() ? libValue.get<std::string>() : std::string("auto"));
        if (choice.mode == Src::Mode::Off) return fail("nrLibrary names no library");
        if (choice.mode == Src::Mode::Folder) {
            auto file = std::filesystem::path(NS::Widen(choice.folder)) / NS::Widen(choice.file);
            std::error_code ec;
            if (std::filesystem::exists(file, ec)) files.push_back(std::move(file));
        } else {
            auto found = NS::Discover(NS::ModuleFile(nullptr).parent_path());
            Src::Hints hints;
            hints.series = series;
            Src::Rank(found, hints);
            for (const auto& f : found) {
                const bool suits = Src::Suits(Src::FileName(f.file), series);
                logger::info("Neural rendering: found '{}'{}{}", f.file, f.place == Src::Place::Loaded ? " (a mod has it loaded)" : "",
                    suits ? "" : " (not for this GPU as it is on disk: left out)");
                if (suits) files.push_back(std::filesystem::path(NS::Widen(f.file)));
            }
            if (files.size() > Src::kMaxTries) files.resize(Src::kMaxTries);
        }
        if (files.empty()) return fail(std::format("no {} was found (a neural rendering mod installs one)", Src::kLibrary));

        std::filesystem::path data;
        if (const auto logs = SKSE::log::log_directory()) data = *logs / "Oculory";
        std::error_code ec;
        std::filesystem::create_directories(data, ec);
        const std::uint32_t flags = Config::Get("nrUnsigned").is_boolean() && !Config::Get("nrUnsigned").get<bool>() ? 0u : std::uint32_t(PhantasmNR_FlagUnsigned);
        for (const auto& file : files) {
            const auto shown = NS::Narrow(file.wstring());
            std::string noCopy, note;
            const auto real = NS::PrivateCopy(file, data, noCopy, note);   // a module of its own, never Phantasm's or the upscaler's
            if (real.empty()) {
                logger::warn("Neural rendering: not started from '{}': {}", shown, noCopy);
                continue;
            }
            if (!note.empty()) logger::info("Neural rendering: {}", note);
            char why[512]{};
            std::uint32_t how = 0;
            if (!NIP::Start(real.c_str(), data.c_str(), luid.LowPart, luid.HighPart, flags, &how, why, sizeof(why))) {
                logger::warn("Neural rendering: not started from '{}': {}", shown, why);
                continue;
            }
            NS::PruneCopies(data, real.parent_path());
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
            const char* kind = how == PhantasmNR_HowDirect ? "an unsigned copy, loaded directly" :
                               how == PhantasmNR_HowDirectSigned ? "NVIDIA-signed, loaded directly" : "NVIDIA-signed, through NVIDIA's loader";
            logger::info("Neural rendering: started from '{}' ({}) in {} ms on {}", shown, kind, ms, gpu.empty() ? std::string("the game's GPU") : gpu);
            SetStatus(std::format("Running, from {} ({}).", file.filename().string(), kind));
            g_state = State::Running;
            return true;
        }
        NIP::Stop();
        NS::PruneCopies(data, {});
        return fail(std::format("no copy of {} could be started (Oculory.log says why)", Src::kLibrary));
    }

    // Worker thread: a saved picture through NR, written over (a temporary file, then renamed onto it).
    void RunLater(const LaterJob& a_job)
    {
        std::vector<std::uint8_t> bytes;
        {
            std::ifstream in(a_job.file, std::ios::binary);
            if (!in) return;   // deleted meanwhile
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        int w = 0, h = 0, n = 0;
        auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4);
        if (!px) return;
        std::vector<std::uint8_t> in(px, px + static_cast<std::size_t>(w) * h * 4), out(in.size());
        stbi_image_free(px);
        const auto settings = Settings();
        char why[512]{};
        const auto t0 = Clock::now();
        std::string told;
        if (!Passes(in.data(), out.data(), w, h, settings, told, why, sizeof(why))) {
            logger::warn("Neural rendering: {} ({}x{}, later) not processed: {}", a_job.what, w, h, why);
            return;
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
        const auto jpg = Pictures::Jpeg(out.data(), w, h, a_job.quality);
        if (jpg.empty()) return;
        std::error_code ec;
        if (!std::filesystem::exists(a_job.file, ec)) return;   // deleted while it was worked on
        auto tmp = a_job.file;
        tmp += L".nr";
        {
            std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
            o.write(reinterpret_cast<const char*>(jpg.data()), static_cast<std::streamsize>(jpg.size()));
            if (!o) return;
        }
        std::filesystem::rename(tmp, a_job.file, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec);
            return;
        }
        logger::info("Neural rendering: {} ({}x{}) in {} ms, {} pass(es) (changed by {} %), {} ({})", a_job.what, w, h, ms, settings.passes, told,
            g_quiet.load() ? "in a quiet moment" : "in play", a_job.file.filename().string());
        const auto rel = (a_job.file.parent_path().filename() == L"nsfw" ? "nsfw/" : "") + a_job.file.filename().string();
        Pictures::KeepSmall(rel, out, w, h);   // 2.8.0
        Pictures::Rewritten((a_job.file.parent_path().filename() == L"nsfw" ? "nsfw/" : "") + a_job.file.filename().string());   // 2.2.1
    }

    void Worker()
    {
        auto lastJob = Clock::now();
        bool holding = false;   // NR keeps buffers for the last size
        LaterJob later;
        bool hasLater = false;
        while (true) {
            std::shared_ptr<Job> job;
            bool start = false;
            {
                std::unique_lock lock(g_mx);
                // (2.1.8: a saved picture wakes it only when NR runs: with NR failed it was never taken, and this went round and round)
                g_cv.wait_for(lock, 1s, [] { return g_startWanted || !g_jobs.empty() || LaterNow(); });
                if (g_startWanted) {
                    g_startWanted = false;
                    start = true;
                } else if (!g_jobs.empty()) {
                    job = std::move(g_jobs.front());
                    g_jobs.pop_front();
                } else if (LaterNow()) {
                    later = std::move(g_later.back());   // the newest first: it is the one people are looking at
                    g_later.pop_back();
                    hasLater = true;
                }
            }
            if (hasLater) {   // 2.1.1: a saved picture, read, through NR and written over
                hasLater = false;
                if (Enabled()) RunLater(later);
                holding = true;
                lastJob = g_lastRun = Clock::now();
            }
            if (start && g_state.load() == State::Off) Start();
            if (job) {
                bool ok = false;
                if (g_state.load() == State::Running && Enabled()) {
                    const auto settings = Settings();
                    job->out.resize(job->in.size());
                    char why[512]{};
                    const auto t0 = Clock::now();
                    std::string told;
                    ok = Passes(job->in.data(), job->out.data(), job->w, job->h, settings, told, why, sizeof(why));
                    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
                    if (ok) {
                        logger::info("Neural rendering: {} ({}x{}) in {} ms, {} pass(es) (changed by {} %)", job->what, job->w, job->h, ms, settings.passes, told);
                    } else {
                        logger::warn("Neural rendering: {} ({}x{}) not processed: {}", job->what, job->w, job->h, why);
                    }
                    holding = true;
                    lastJob = Clock::now();
                }
                job->done.set_value(ok);
            }
            if (holding && g_state.load() == State::Running && Clock::now() - lastJob >= kIdleTrim) {
                NIP::Trim();
                holding = false;
            }
        }
    }

    // Under g_mx.
    void EnsureThread()
    {
        if (g_threadUp) return;
        g_threadUp = true;
        std::thread(Worker).detach();
    }

    void WantStart()
    {
        if (g_state.load() != State::Off) return;
        std::scoped_lock lock(g_mx);
        EnsureThread();
        g_startWanted = true;
        g_cv.notify_one();
    }
}

namespace Neural
{
    void Init()
    {
        g_gameThread = std::this_thread::get_id();
        if (Enabled()) {
            logger::info("Neural rendering: on (nrEnabled); starting while the game loads");
            WantStart();
        }
    }

    void OnSetting()
    {
        if (Enabled()) WantStart();
        else if (g_state.load() == State::Running) SetStatus("Turned off: pictures are kept as taken (NR stays loaded until the game closes).");
    }

    bool Process(std::vector<std::uint8_t>& a_rgba, int a_w, int a_h, const char* a_what)
    {
        if (!Enabled() || a_w < 16 || a_h < 16 || a_rgba.size() < static_cast<std::size_t>(a_w) * a_h * 4) return false;
        if (std::this_thread::get_id() == g_gameThread) {   // a picture blocks for its passes: never on the game thread
            logger::warn("Neural rendering: {} came from the game thread; kept as taken", a_what ? a_what : "a picture");
            return false;
        }
        WantStart();   // turned on in play: it starts now, and this picture waits for it
        const auto since = Clock::now();
        while (g_state.load() == State::Starting || g_state.load() == State::Off) {
            if (Clock::now() - since > kWaitStart) return false;
            std::this_thread::sleep_for(100ms);
        }
        if (g_state.load() != State::Running) return false;
        auto job = std::make_shared<Job>();
        job->in.assign(a_rgba.begin(), a_rgba.begin() + static_cast<std::ptrdiff_t>(a_w) * a_h * 4);
        job->w = a_w;
        job->h = a_h;
        job->what = a_what ? a_what : "a picture";
        auto done = job->done.get_future();
        {
            std::scoped_lock lock(g_mx);
            EnsureThread();
            g_jobs.push_back(job);
        }
        g_cv.notify_one();
        if (done.wait_for(kWaitPicture) != std::future_status::ready) {   // kept as taken; the worker drops its copy when done
            logger::warn("Neural rendering: {} waited too long; kept as taken", job->what);
            return false;
        }
        if (!done.get()) return false;
        std::copy(job->out.begin(), job->out.end(), a_rgba.begin());
        return true;
    }

    std::string Status()
    {
        if (!Enabled() && g_state.load() != State::Running) return "Off.";
        std::scoped_lock lock(g_mx);
        if (!g_later.empty()) return g_status + std::format(" {} picture(s) wait for {}.", g_later.size(), Asap() ? "their turn" : "a quiet moment");
        return g_status;
    }

    bool Deferred() { return Enabled(); }

    void Later(const std::filesystem::path& a_jpg, int a_quality, const char* a_what)
    {
        if (!Enabled() || g_state.load() == State::Failed) return;
        WantStart();
        {
            std::scoped_lock lock(g_mx);
            EnsureThread();
            if (g_later.size() >= kLaterMax) g_later.pop_front();   // the oldest stays as taken
            g_later.push_back({ a_jpg, a_quality, a_what ? a_what : "a picture" });
        }
        g_cv.notify_one();
    }

    void Tick()
    {
        auto* ui = RE::UI::GetSingleton();
        const bool quiet = ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || Menu::WindowOpen());
        if (quiet != g_quiet.exchange(quiet) && quiet) g_cv.notify_one();
        auto* player = RE::PlayerCharacter::GetSingleton();
        g_fight = player && player->IsInCombat();
    }
}
