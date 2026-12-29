#include "Oculory.h"

// Media (2.1.0): Skyrim's own sound, recorded while an NPC films a short, and the short's files: a WAV, and an MP4
// (H.264 video and AAC sound in one file, which any player outside the game plays).
//  - The sound: Windows' process loopback (an audio client on "VAD\Process_Loopback" for this process and what it
//    starts), so only Skyrim is heard, never Discord or a music player. It needs Windows 11 (the per-process capture
//    came with build 20348); on Windows 10 it is refused and a short has no sound but the captions.
//  - The MP4: Media Foundation's sink writer, which comes with Windows (the "N" editions only with the Media Feature
//    Pack). Its DLLs, and Mmdevapi.dll's ActivateAudioInterfaceAsync, are looked up when first used, so Oculory.dll
//    loads on a Windows without them and only shorts lose their MP4 (the frames and the WAV are written anyway).

#include <audioclient.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propidl.h>

#include <future>

// Since Windows 7 (AUTOCONVERTPCM and SRC_DEFAULT_QUALITY are in later SDK headers only)
#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#    define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#    define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif

#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
    // ---- Windows' process loopback, as audioclientactivationparams.h declares it (kept here: older SDKs lack it) ----
    struct LoopbackParams
    {
        DWORD targetProcessId;
        int mode;   // PROCESS_LOOPBACK_MODE: 0 include the target process tree, 1 exclude it
    };
    struct ActivationParams
    {
        int type;   // AUDIOCLIENT_ACTIVATION_TYPE: 1 process loopback
        LoopbackParams loopback;
    };
    constexpr wchar_t kProcessLoopback[] = L"VAD\\Process_Loopback";

    // mmdeviceapi.h's IActivateAudioInterfaceAsyncOperation and IActivateAudioInterfaceCompletionHandler (Windows 8 and
    // later; CommonLib builds for Windows 7, which hides them), declared here with their own ids
    struct __declspec(uuid("72A22D78-CDE4-431D-B8CC-843A71199B6D")) ActivateOp : IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE GetActivateResult(HRESULT* a_result, IUnknown** a_interface) = 0;
    };
    struct __declspec(uuid("41D949AB-9862-444A-80F6-C261334DA5EB")) ActivateHandler : IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE ActivateCompleted(ActivateOp* a_op) = 0;
    };
    using ActivateFn = HRESULT(WINAPI*)(LPCWSTR, REFIID, PROPVARIANT*, ActivateHandler*, ActivateOp**);

    // IAgileObject, so the completion arrives on any thread
    struct __declspec(uuid("94ea2b94-e9cc-49e0-c0ff-ee64ca8f5b90")) IAgile : IUnknown
    {};

    class Completion : public ActivateHandler, public IAgile
    {
    public:
        Completion() { _done = ::CreateEventW(nullptr, TRUE, FALSE, nullptr); }
        ~Completion()
        {
            if (_client) _client->Release();
            if (_done) ::CloseHandle(_done);
        }
        STDMETHODIMP QueryInterface(REFIID a_iid, void** a_out) override
        {
            if (!a_out) return E_POINTER;
            if (a_iid == __uuidof(IUnknown) || a_iid == __uuidof(ActivateHandler)) {
                *a_out = static_cast<ActivateHandler*>(this);
            } else if (a_iid == __uuidof(IAgile)) {
                *a_out = static_cast<IAgile*>(this);
            } else {
                *a_out = nullptr;
                return E_NOINTERFACE;
            }
            AddRef();
            return S_OK;
        }
        STDMETHODIMP_(ULONG) AddRef() override { return ++_refs; }
        STDMETHODIMP_(ULONG) Release() override
        {
            const ULONG n = --_refs;
            if (n == 0) delete this;
            return n;
        }
        STDMETHODIMP ActivateCompleted(ActivateOp* a_op) override
        {
            HRESULT hr = E_FAIL;
            IUnknown* unk = nullptr;
            if (a_op && SUCCEEDED(a_op->GetActivateResult(&hr, &unk)) && SUCCEEDED(hr) && unk) {
                unk->QueryInterface(__uuidof(IAudioClient), reinterpret_cast<void**>(&_client));
            }
            if (unk) unk->Release();
            _hr = hr;
            ::SetEvent(_done);
            return S_OK;
        }
        HANDLE Done() const { return _done; }
        HRESULT Result() const { return _hr; }
        IAudioClient* Take()
        {
            auto* c = _client;
            _client = nullptr;
            return c;
        }

    private:
        std::atomic<ULONG> _refs{ 1 };
        HANDLE _done = nullptr;
        HRESULT _hr = E_PENDING;
        IAudioClient* _client = nullptr;
    };

    constexpr int kRate = 48000, kChannels = 2;
    constexpr std::size_t kMaxFrames = static_cast<std::size_t>(kRate) * 240;   // four minutes at most (2.5.0: several shorts may overlap; a minute before)

    std::mutex g_mx;                    // g_pcm
    std::vector<std::int16_t> g_pcm;    // interleaved, from g_startQpc
    std::int64_t g_startQpc = 0;        // 100 ns
    std::atomic<bool> g_running{ false };
    std::thread g_thread;

    void Capture(std::promise<std::string> a_started)
    {
        bool told = false;
        const auto fail = [&](std::string a_why) {
            if (!told) a_started.set_value(std::move(a_why));
            told = true;
        };
        if (FAILED(::CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            fail("COM would not start on the capture thread");
            return;
        }
        auto* mmdev = ::LoadLibraryW(L"Mmdevapi.dll");
        auto activate = mmdev ? reinterpret_cast<ActivateFn>(::GetProcAddress(mmdev, "ActivateAudioInterfaceAsync")) : nullptr;
        IAudioClient* client = nullptr;
        IAudioCaptureClient* capture = nullptr;
        HANDLE ready = nullptr;
        do {
            if (!activate) {
                fail("this Windows has no ActivateAudioInterfaceAsync");
                break;
            }
            ActivationParams params{ 1, { ::GetCurrentProcessId(), 0 } };
            PROPVARIANT pv{};
            pv.vt = VT_BLOB;
            pv.blob.cbSize = sizeof(params);
            pv.blob.pBlobData = reinterpret_cast<BYTE*>(&params);
            auto* completion = new Completion();
            ActivateOp* op = nullptr;
            const HRESULT hr = activate(kProcessLoopback, __uuidof(IAudioClient), &pv, completion, &op);
            if (SUCCEEDED(hr)) ::WaitForSingleObject(completion->Done(), 3000);
            client = SUCCEEDED(hr) ? completion->Take() : nullptr;
            const HRESULT result = completion->Result();
            if (op) op->Release();
            completion->Release();
            if (!client) {
                fail(std::format("Windows refused the per-process capture (0x{:08X}; it needs Windows 11)", static_cast<std::uint32_t>(FAILED(hr) ? hr : result)));
                break;
            }
            WAVEFORMATEX wfx{};
            wfx.wFormatTag = WAVE_FORMAT_PCM;
            wfx.nChannels = kChannels;
            wfx.nSamplesPerSec = kRate;
            wfx.wBitsPerSample = 16;
            wfx.nBlockAlign = static_cast<WORD>(kChannels * 2);
            wfx.nAvgBytesPerSec = kRate * wfx.nBlockAlign;
            const DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
            if (const HRESULT ih = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 2000000, 0, &wfx, nullptr); FAILED(ih)) {
                fail(std::format("the capture would not start (0x{:08X})", static_cast<std::uint32_t>(ih)));
                break;
            }
            if (FAILED(client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&capture))) || !capture) {
                fail("no capture service");
                break;
            }
            ready = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (!ready || FAILED(client->SetEventHandle(ready)) || FAILED(client->Start())) {
                fail("the capture would not run");
                break;
            }
            fail("");   // started
            std::size_t cursor = 0;   // frames written
            while (g_running.load()) {
                ::WaitForSingleObject(ready, 100);
                UINT32 next = 0;
                while (SUCCEEDED(capture->GetNextPacketSize(&next)) && next > 0) {
                    BYTE* data = nullptr;
                    UINT32 frames = 0;
                    DWORD bflags = 0;
                    UINT64 devPos = 0, qpc = 0;
                    if (FAILED(capture->GetBuffer(&data, &frames, &bflags, &devPos, &qpc))) break;
                    std::scoped_lock lock(g_mx);
                    // where on the timeline the packet starts (nothing comes while Skyrim is silent: the gap stays silent)
                    const auto at = qpc > static_cast<UINT64>(g_startQpc) ? static_cast<std::size_t>((qpc - g_startQpc) * kRate / 10000000ull) : 0;
                    if (at > cursor + kRate / 1000 && at < kMaxFrames) {
                        g_pcm.resize(at * kChannels, 0);
                        cursor = at;
                    }
                    if (cursor + frames <= kMaxFrames) {
                        if ((bflags & AUDCLNT_BUFFERFLAGS_SILENT) || !data) {
                            g_pcm.resize((cursor + frames) * kChannels, 0);
                        } else {
                            const auto* s = reinterpret_cast<const std::int16_t*>(data);
                            g_pcm.insert(g_pcm.end(), s, s + static_cast<std::size_t>(frames) * kChannels);
                        }
                        cursor += frames;
                    }
                    capture->ReleaseBuffer(frames);
                }
            }
            client->Stop();
        } while (false);
        if (capture) capture->Release();
        if (client) client->Release();
        if (ready) ::CloseHandle(ready);
        ::CoUninitialize();
        if (!told) a_started.set_value("stopped");
    }

    // ---- Media Foundation, looked up when first used ---------------------------------------------------------------
    struct Mf
    {
        HRESULT(WINAPI* startup)(ULONG, DWORD) = nullptr;
        HRESULT(WINAPI* shutdown)() = nullptr;
        HRESULT(WINAPI* createAttributes)(IMFAttributes**, UINT32) = nullptr;
        HRESULT(WINAPI* createMediaType)(IMFMediaType**) = nullptr;
        HRESULT(WINAPI* createSample)(IMFSample**) = nullptr;
        HRESULT(WINAPI* createMemoryBuffer)(DWORD, IMFMediaBuffer**) = nullptr;
        HRESULT(WINAPI* createSinkWriter)(LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**) = nullptr;
        bool ok = false;
    };
    const Mf& MfFunctions()
    {
        static Mf mf = [] {
            Mf m;
            auto* plat = ::LoadLibraryW(L"mfplat.dll");
            auto* rw = ::LoadLibraryW(L"mfreadwrite.dll");
            if (!plat || !rw) return m;
            m.startup = reinterpret_cast<decltype(m.startup)>(::GetProcAddress(plat, "MFStartup"));
            m.shutdown = reinterpret_cast<decltype(m.shutdown)>(::GetProcAddress(plat, "MFShutdown"));
            m.createAttributes = reinterpret_cast<decltype(m.createAttributes)>(::GetProcAddress(plat, "MFCreateAttributes"));
            m.createMediaType = reinterpret_cast<decltype(m.createMediaType)>(::GetProcAddress(plat, "MFCreateMediaType"));
            m.createSample = reinterpret_cast<decltype(m.createSample)>(::GetProcAddress(plat, "MFCreateSample"));
            m.createMemoryBuffer = reinterpret_cast<decltype(m.createMemoryBuffer)>(::GetProcAddress(plat, "MFCreateMemoryBuffer"));
            m.createSinkWriter = reinterpret_cast<decltype(m.createSinkWriter)>(::GetProcAddress(rw, "MFCreateSinkWriterFromURL"));
            m.ok = m.startup && m.shutdown && m.createAttributes && m.createMediaType && m.createSample && m.createMemoryBuffer && m.createSinkWriter;
            return m;
        }();
        return mf;
    }

    template <class T>
    struct Com
    {
        T* p = nullptr;
        Com() = default;
        Com(const Com&) = delete;
        Com& operator=(const Com&) = delete;
        ~Com()
        {
            if (p) p->Release();
        }
        T** operator&() { return &p; }
        T* operator->() const { return p; }
        explicit operator bool() const { return p != nullptr; }
    };

    HRESULT SetSize(IMFMediaType* a_t, const GUID& a_key, UINT32 a_hi, UINT32 a_lo) { return a_t->SetUINT64(a_key, (static_cast<UINT64>(a_hi) << 32) | a_lo); }

    // One try at writing it, with the hardware encoder (a_hardware) or Windows' own.
    bool TryMp4(const Mf& mf, const std::filesystem::path& a_path, int a_w, int a_h, int a_fps, int a_frames, const Media::FrameFn& a_frame,
        const Media::Pcm* a_audio, bool a_hardware, std::string& a_why)
    {
        Com<IMFAttributes> attrs;
        if (FAILED(mf.createAttributes(&attrs, 2)) || !attrs) return a_why = "no attributes", false;
        attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, a_hardware ? TRUE : FALSE);
        attrs->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        std::error_code ec;
        std::filesystem::remove(a_path, ec);
        Com<IMFSinkWriter> writer;
        if (HRESULT hr = mf.createSinkWriter(a_path.wstring().c_str(), nullptr, attrs.p, &writer); FAILED(hr) || !writer) {
            a_why = std::format("the MP4 could not be made (0x{:08X})", static_cast<std::uint32_t>(hr));
            return false;
        }
        DWORD video = 0, audio = 0;
        {   // video: H.264 out, RGB32 (top-down) in
            Com<IMFMediaType> out, in;
            mf.createMediaType(&out);
            mf.createMediaType(&in);
            if (!out || !in) return a_why = "no media type", false;
            out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
            out->SetUINT32(MF_MT_AVG_BITRATE, 8000000);
            out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            SetSize(out.p, MF_MT_FRAME_SIZE, a_w, a_h);
            SetSize(out.p, MF_MT_FRAME_RATE, a_fps, 1);
            SetSize(out.p, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            if (HRESULT hr = writer->AddStream(out.p, &video); FAILED(hr)) return a_why = std::format("no H.264 stream (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
            in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
            in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            in->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(a_w * 4));
            SetSize(in.p, MF_MT_FRAME_SIZE, a_w, a_h);
            SetSize(in.p, MF_MT_FRAME_RATE, a_fps, 1);
            SetSize(in.p, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            if (HRESULT hr = writer->SetInputMediaType(video, in.p, nullptr); FAILED(hr)) return a_why = std::format("the H.264 encoder took no frames (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
        }
        const bool sound = a_audio && !a_audio->samples.empty();
        if (sound) {   // sound: AAC out, 16-bit PCM in
            Com<IMFMediaType> out, in;
            mf.createMediaType(&out);
            mf.createMediaType(&in);
            if (!out || !in) return a_why = "no media type", false;
            out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            out->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
            out->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            out->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(a_audio->rate));
            out->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(a_audio->channels));
            out->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);   // 192 kbit/s
            if (HRESULT hr = writer->AddStream(out.p, &audio); FAILED(hr)) return a_why = std::format("no AAC stream (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
            in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            in->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            in->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            in->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(a_audio->rate));
            in->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(a_audio->channels));
            in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, static_cast<UINT32>(a_audio->channels * 2));
            in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, static_cast<UINT32>(a_audio->rate * a_audio->channels * 2));
            if (HRESULT hr = writer->SetInputMediaType(audio, in.p, nullptr); FAILED(hr)) return a_why = std::format("the AAC encoder took no sound (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
        }
        if (HRESULT hr = writer->BeginWriting(); FAILED(hr)) return a_why = std::format("the MP4 would not start (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
        const LONGLONG frameLen = 10000000LL / a_fps;
        const std::size_t audioFrames = sound ? a_audio->samples.size() / static_cast<std::size_t>(a_audio->channels) : 0;
        std::size_t audioAt = 0;
        std::vector<std::uint8_t> bgra;
        const auto writeAudioTo = [&](LONGLONG a_until) -> bool {   // the sound up to a_until (100 ns), in tenth-second pieces
            while (sound && audioAt < audioFrames) {
                const LONGLONG t = static_cast<LONGLONG>(audioAt) * 10000000LL / a_audio->rate;
                if (t >= a_until) break;
                const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(a_audio->rate / 10), audioFrames - audioAt);
                const DWORD bytes = static_cast<DWORD>(n * a_audio->channels * 2);
                Com<IMFMediaBuffer> buf;
                Com<IMFSample> sample;
                if (FAILED(mf.createMemoryBuffer(bytes, &buf)) || !buf || FAILED(mf.createSample(&sample)) || !sample) return false;
                BYTE* p = nullptr;
                if (FAILED(buf->Lock(&p, nullptr, nullptr))) return false;
                std::memcpy(p, a_audio->samples.data() + audioAt * a_audio->channels, bytes);
                buf->Unlock();
                buf->SetCurrentLength(bytes);
                sample->AddBuffer(buf.p);
                sample->SetSampleTime(t);
                sample->SetSampleDuration(static_cast<LONGLONG>(n) * 10000000LL / a_audio->rate);
                if (FAILED(writer->WriteSample(audio, sample.p))) return false;
                audioAt += n;
            }
            return true;
        };
        for (int i = 0; i < a_frames; ++i) {
            if (!a_frame(i, bgra) || bgra.size() != static_cast<std::size_t>(a_w) * a_h * 4) return a_why = "a frame was missing", false;
            const DWORD bytes = static_cast<DWORD>(bgra.size());
            Com<IMFMediaBuffer> buf;
            Com<IMFSample> sample;
            if (FAILED(mf.createMemoryBuffer(bytes, &buf)) || !buf || FAILED(mf.createSample(&sample)) || !sample) return a_why = "out of memory", false;
            BYTE* p = nullptr;
            if (FAILED(buf->Lock(&p, nullptr, nullptr))) return a_why = "a buffer would not lock", false;
            std::memcpy(p, bgra.data(), bytes);
            buf->Unlock();
            buf->SetCurrentLength(bytes);
            sample->AddBuffer(buf.p);
            sample->SetSampleTime(frameLen * i);
            sample->SetSampleDuration(frameLen);
            if (HRESULT hr = writer->WriteSample(video, sample.p); FAILED(hr)) return a_why = std::format("a frame was refused (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
            if (!writeAudioTo(frameLen * (i + 1))) return a_why = "the sound was refused", false;
        }
        if (!writeAudioTo(frameLen * a_frames)) return a_why = "the sound was refused", false;
        if (HRESULT hr = writer->Finalize(); FAILED(hr)) return a_why = std::format("the MP4 would not finish (0x{:08X})", static_cast<std::uint32_t>(hr)), false;
        return true;
    }
}

namespace Media
{
    static std::mutex g_usersMx;
    static int g_users = 0;   // g_usersMx: how many shorts need the recording
    std::int64_t Now100ns()
    {
        LARGE_INTEGER c{}, f{};
        ::QueryPerformanceCounter(&c);
        ::QueryPerformanceFrequency(&f);
        return f.QuadPart ? static_cast<std::int64_t>(static_cast<long double>(c.QuadPart) * 10000000.0L / static_cast<long double>(f.QuadPart)) : 0;
    }

    bool RecordStart(std::string& a_why)
    {
        // 2.5.0: several shorts at once: one recording for all, each knows its own part by the clock
        std::scoped_lock users(g_usersMx);
        if (g_running.load() && g_users > 0) return ++g_users, true;
        if (g_running.load()) return a_why = "already recording", false;
        if (g_thread.joinable()) g_thread.join();
        {
            std::scoped_lock lock(g_mx);
            g_pcm.clear();
            g_pcm.reserve(static_cast<std::size_t>(kRate) * kChannels * 35);
            g_startQpc = Now100ns();
        }
        g_running = true;
        std::promise<std::string> started;
        auto said = started.get_future();
        g_thread = std::thread([p = std::move(started)]() mutable { Util::Safely("Shorts' sound capture", [&] { Capture(std::move(p)); }); });
        if (said.wait_for(std::chrono::seconds(4)) != std::future_status::ready) {
            a_why = "the capture did not answer";
            g_running = false;
            return false;
        }
        a_why = said.get();
        if (!a_why.empty()) {
            g_running = false;
            if (g_thread.joinable()) g_thread.join();
            return false;
        }
        g_users = 1;
        return true;
    }

    bool Recording() { return g_running.load(); }

    Pcm RecordStop(std::int64_t& a_startQpc)
    {
        std::scoped_lock users(g_usersMx);
        Pcm out;
        out.rate = kRate;
        out.channels = kChannels;
        if (--g_users > 0) {   // others still need it: a copy of what there is so far
            std::scoped_lock lock(g_mx);
            out.samples = g_pcm;
            a_startQpc = g_startQpc;
            return out;
        }
        g_users = 0;
        g_running = false;
        if (g_thread.joinable()) g_thread.join();
        std::scoped_lock lock(g_mx);
        out.samples = std::move(g_pcm);
        g_pcm = {};
        a_startQpc = g_startQpc;
        return out;
    }

    bool WriteWav(const std::filesystem::path& a_path, const Pcm& a_pcm)
    {
        std::error_code ec;
        std::filesystem::create_directories(a_path.parent_path(), ec);
        std::ofstream out(a_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::uint32_t data = static_cast<std::uint32_t>(a_pcm.samples.size() * 2);
        const auto u32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
        const auto u16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
        out.write("RIFF", 4);
        u32(36 + data);
        out.write("WAVEfmt ", 8);
        u32(16);
        u16(1);
        u16(static_cast<std::uint16_t>(a_pcm.channels));
        u32(static_cast<std::uint32_t>(a_pcm.rate));
        u32(static_cast<std::uint32_t>(a_pcm.rate * a_pcm.channels * 2));
        u16(static_cast<std::uint16_t>(a_pcm.channels * 2));
        u16(16);
        out.write("data", 4);
        u32(data);
        out.write(reinterpret_cast<const char*>(a_pcm.samples.data()), data);
        return static_cast<bool>(out);
    }

    bool WriteMp4(const std::filesystem::path& a_path, int a_w, int a_h, int a_fps, int a_frames, const FrameFn& a_frame, const Pcm* a_audio, std::string& a_why)
    {
        const auto& mf = MfFunctions();
        if (!mf.ok) return a_why = "Media Foundation is not on this Windows (an N edition needs the Media Feature Pack)", false;
        if (a_w <= 0 || a_h <= 0 || (a_w % 2) || (a_h % 2) || a_fps <= 0 || a_frames <= 0) return a_why = "a bad size", false;
        const bool com = SUCCEEDED(::CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        bool ok = false;
        if (SUCCEEDED(mf.startup(0x00020070, 1))) {   // MF_VERSION, MFSTARTUP_LITE
            std::error_code ec;
            std::filesystem::create_directories(a_path.parent_path(), ec);
            std::string first;
            ok = TryMp4(mf, a_path, a_w, a_h, a_fps, a_frames, a_frame, a_audio, true, first);
            if (!ok) {   // the hardware encoder may refuse a size or a stream: Windows' own then
                ok = TryMp4(mf, a_path, a_w, a_h, a_fps, a_frames, a_frame, a_audio, false, a_why);
                if (!ok) a_why = first + "; " + a_why;
            }
            mf.shutdown();
        } else {
            a_why = "Media Foundation would not start";
        }
        if (com) ::CoUninitialize();
        if (!ok) {
            std::error_code ec;
            std::filesystem::remove(a_path, ec);
        }
        return ok;
    }
}
