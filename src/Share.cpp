#include "Oculory.h"
#include "ShareCore.h"
#include "ArchiveCore.h"
#include "stb/stb_image.h"

// Pictures from your own PC in World chat (2.6.6): "Share an Image..." and "Paste an Image" behind the + of the line you
// type in, and Ctrl+V. One is chosen in Windows' own window (or is in the clipboard: a screenshot, a picture copied in a
// browser, a file copied in Explorer), read with the picture reader that comes with Windows, turned upright, made no
// larger than 2560 pixels, and put in the same slot your photos go to: SkyrimNet's vision looks at it, and it waits there
// for your words.
//  - What is kept is a new JPEG of the pixels alone: nothing of the file's own notes (where a photo was taken, with what)
//    and nothing of its name or folder, in the log neither.
//  - Windows' window runs on a thread of its own: the game goes on, or waits, as it does whenever another window is in front.
//  - 2.7.1: the same for an emoji of yours (Emojis.cpp makes it from the picture; what is see-through stays so).
//  - 2.8.0: many of them at once: several files, folders with all in them, .zip and .7z files (ArchiveCore.h: unpacked in
//    memory), chosen, pasted or dropped on the game's window. The window takes files only while the emojis' tab was open a
//    moment ago: a hook on its messages picks up what Explorer puts there, the game's own window procedure is not touched.

#include <shellapi.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace
{
    using Microsoft::WRL::ComPtr;
    constexpr UINT kMax = 2560;                       // as the pictures you take
    constexpr std::uintmax_t kMaxFile = 80u << 20;
    // so that Windows remembers the folder for this window, apart from any other of the game's
    constexpr GUID kWindow{ 0x7c1d0a52, 0x3b0e, 0x4d5f, { 0x9a, 0x61, 0x2e, 0x0c, 0x5b, 0x8f, 0x44, 0x17 } };
    constexpr GUID kEmojiWindow{ 0x7c1d0a52, 0x3b0e, 0x4d5f, { 0x9a, 0x61, 0x2e, 0x0c, 0x5b, 0x8f, 0x44, 0x18 } };   // (emojis lie elsewhere)
    std::atomic<bool> g_asking{ false }, g_reading{ false };

    void Tell(const std::string& a_text)
    {
        Util::RunOnGameThread([a_text] {
            Chat::System(a_text);
            if (auto* host = Hosts::Get()) host->CallBrowser("obNote", Util::Dump(json(a_text)));
        });
    }

    struct Com   // for the thread it stands on
    {
        explicit Com(DWORD a_kind) { ok = SUCCEEDED(::CoInitializeEx(nullptr, a_kind)); }
        ~Com() { if (ok) ::CoUninitialize(); }
        bool ok = false;
    };
    struct Read
    {
        std::vector<std::uint8_t> px;   // RGBA8
        int w = 0, h = 0;
        std::string why;                // not read: in words
    };

    // The first picture in a file's bytes. a_ground: see-through parts filled (a JPEG has none).
    Read Decode(std::vector<std::uint8_t>& a_bytes, bool a_ground = true, UINT a_max = kMax)
    {
        Read out;
        ComPtr<IWICImagingFactory> make;
        ComPtr<IWICStream> bytes;
        ComPtr<IWICBitmapDecoder> file;
        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&make))) ||
            FAILED(make->CreateStream(&bytes)) || FAILED(bytes->InitializeFromMemory(a_bytes.data(), static_cast<DWORD>(a_bytes.size())))) {
            out.why = "Windows' picture reader did not start";
            return out;
        }
        UINT w = 0, h = 0;
        if (FAILED(make->CreateDecoderFromStream(bytes.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &file)) || FAILED(file->GetFrame(0, &frame)) ||
            FAILED(frame->GetSize(&w, &h)) || w < 1 || h < 1) {
            out.why = "Windows can't read this kind of picture";   // a .webp without Windows' extension for it, or no picture at all
            return out;
        }
        if (w < 16 || h < 16) {
            out.why = "it is too small to make anything out";
            return out;
        }
        int turn = 1;
        if (ComPtr<IWICMetadataQueryReader> notes; SUCCEEDED(frame->GetMetadataQueryReader(&notes)) && notes) {
            for (const wchar_t* at : { L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}" }) {
                PROPVARIANT v;
                ::PropVariantInit(&v);
                if (SUCCEEDED(notes->GetMetadataByName(at, &v)) && v.vt == VT_UI2) turn = v.uiVal;
                ::PropVariantClear(&v);
            }
        }
        ComPtr<IWICFormatConverter> rgba;
        if (FAILED(make->CreateFormatConverter(&rgba)) ||
            FAILED(rgba->Initialize(frame.Get(), GUID_WICPixelFormat32bppPRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
            out.why = "its colours can't be read";
            return out;
        }
        ComPtr<IWICBitmapSource> from = rgba;
        const double f = std::min(1.0, static_cast<double>(a_max) / std::max(w, h));
        if (f < 1.0) {
            const UINT nw = std::max<UINT>(1, static_cast<UINT>(std::lround(w * f))), nh = std::max<UINT>(1, static_cast<UINT>(std::lround(h * f)));
            ComPtr<IWICBitmapScaler> scale;
            if (FAILED(make->CreateBitmapScaler(&scale)) || FAILED(scale->Initialize(rgba.Get(), nw, nh, WICBitmapInterpolationModeFant))) {
                out.why = "it is too large";
                return out;
            }
            from = scale;
            w = nw, h = nh;
        }
        out.px.resize(static_cast<std::size_t>(w) * h * 4);
        if (FAILED(from->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.px.size()), out.px.data()))) {
            out.px.clear();
            out.why = "the file is damaged";
            return out;
        }
        out.w = static_cast<int>(w), out.h = static_cast<int>(h);
        ShareCore::Upright(out.px, out.w, out.h, turn);
        if (a_ground) ShareCore::Ground(out.px);
        return out;
    }

    bool IsPicture(const std::filesystem::path& a_file)
    {
        std::string end = "x";
        for (const wchar_t c : a_file.extension().wstring()) end += c < 128 ? static_cast<char>(c) : '?';
        return ShareCore::IsPicture(end);
    }

    std::vector<std::uint8_t> Bytes(const std::filesystem::path& a_file)
    {
        std::error_code ec;
        const auto size = std::filesystem::file_size(a_file, ec);
        if (ec || size < 16 || size > kMaxFile) return {};
        std::ifstream in(a_file, std::ios::binary);
        return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    }

    // On a worker: read, then into the slot, and the box open for your words (Oculory's own window keeps the keyboard).
    void Take(std::vector<std::uint8_t> a_bytes, const char* a_how)
    {
        if (a_bytes.empty()) return Tell("Couldn't share the picture: it can't be opened, or is larger than 80 MB.");
        auto got = Decode(a_bytes);
        if (got.px.empty()) {
            logger::info("Share: a picture ({}) was not read: {}", a_how, got.why);
            return Tell("Couldn't share the picture: " + got.why + ".");
        }
        logger::info("Share: a picture ({}), {}x{}", a_how, got.w, got.h);
        Util::RunOnGameThread([got = std::move(got)]() mutable {
            if (!Snap::Attach(std::move(got.px), got.w, got.h, "image")) return Tell("Couldn't share the picture: you are taking one just now.");
            if (!Browser::IsOpen() && !UIState::IsOpen()) UIState::TryOpen();
        });
    }

    // 2.7.1: the same for an emoji: to its form, which waits for it.
    void TakeEmoji(std::vector<std::uint8_t> a_bytes, const std::string& a_name)
    {
        if (a_bytes.empty()) return Emojis::Fail("That picture can't be opened, or is larger than 80 MB.");
        auto got = Decode(a_bytes, false);
        if (got.px.empty()) {
            logger::info("Share: a picture for an emoji was not read: {}", got.why);
            return Emojis::Fail("That picture can't be used: " + got.why + ".");
        }
        Emojis::Draft(std::move(got.px), got.w, got.h, a_name);
        Util::RunOnGameThread([] {
            if (!Browser::IsOpen() && !UIState::IsOpen()) UIState::TryOpen();
        });
    }
    // 2.7.2: and for somebody's portrait, yours first of all.
    std::mutex g_faceMx;
    std::string g_face;   // whose
    void TakeFace(std::vector<std::uint8_t> a_bytes)
    {
        std::string who;
        {
            std::scoped_lock lock(g_faceMx);
            who = g_face;
        }
        if (a_bytes.empty()) return Tell("That picture can't be opened, or is larger than 80 MB.");
        auto got = Decode(a_bytes, false);
        if (got.px.empty()) return Tell("That picture can't be used: " + got.why + ".");
        Pictures::OwnFace(who, got.px, got.w, got.h);
    }
    std::string NameOf(const std::filesystem::path& a_file)   // its letters and digits: for a first guess, shown to you alone
    {
        std::string out;
        for (const wchar_t c : a_file.stem().wstring()) if (c < 128) out += static_cast<char>(c);
        return out;
    }

    // Windows' window: in front of the game, which may keep itself on top, and the pointer free to go there.
    void BringUp(DWORD a_thread)
    {
        for (int i = 0; i < 60 && g_asking.load(); ++i) {
            HWND found = nullptr;
            ::EnumThreadWindows(a_thread, [](HWND a_h, LPARAM a_p) -> BOOL {
                if (!::IsWindowVisible(a_h)) return TRUE;
                *reinterpret_cast<HWND*>(a_p) = a_h;
                return FALSE;
            }, reinterpret_cast<LPARAM>(&found));
            if (found) {
                ::SetWindowPos(found, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
                ::SetForegroundWindow(found);
                ::ClipCursor(nullptr);
                return;
            }
            std::this_thread::sleep_for(50ms);
        }
    }

    // a_for: 0 a picture to share, 1 an emoji's, 2 a portrait's; 3 many for emojis, 4 a folder of them
    std::vector<std::filesystem::path> Ask(int a_for)
    {
        ComPtr<IFileOpenDialog> ask;
        if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ask)))) {
            Tell("Windows' window for choosing a file did not open.");
            return {};
        }
        std::wstring all;
        for (const char* k : ShareCore::kKinds) all += (all.empty() ? L"*" : L";*") + std::wstring(k, k + std::strlen(k));
        if (a_for == 3) all += L";*.zip;*.7z";
        const COMDLG_FILTERSPEC kinds[] = { { a_for == 3 ? L"Pictures, .zip and .7z files" : L"Pictures", all.c_str() } };
        ask->SetClientGuid(a_for == 1 || a_for >= 3 ? kEmojiWindow : kWindow);
        if (a_for != 4) ask->SetFileTypes(1, kinds);
        ask->SetTitle(a_for == 1 ? L"A picture for your emoji" : a_for == 2 ? L"A picture for this portrait" : a_for == 3 ? L"Pictures for your emojis" : a_for == 4 ? L"A folder of pictures for your emojis" : L"Share an image in World chat");
        ask->SetOkButtonLabel(a_for ? L"Choose" : L"Share");
        if (FILEOPENDIALOGOPTIONS o = 0; SUCCEEDED(ask->GetOptions(&o))) {   // (the game's own folder stays the one it works in)
            ask->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR | FOS_DONTADDTORECENT |
                            (a_for == 3 ? FOS_ALLOWMULTISELECT : a_for == 4 ? FOS_PICKFOLDERS | FOS_ALLOWMULTISELECT : 0));
        }
        Util::Spawn("Share: Windows' window", [id = ::GetCurrentThreadId()] { BringUp(id); });
        if (FAILED(ask->Show(nullptr))) return {};   // given up
        ComPtr<IShellItemArray> items;
        DWORD n = 0;
        if (FAILED(ask->GetResults(&items)) || FAILED(items->GetCount(&n))) return {};
        std::vector<std::filesystem::path> out;
        for (DWORD i = 0; i < n; ++i) {
            ComPtr<IShellItem> item;
            PWSTR name = nullptr;
            if (FAILED(items->GetItemAt(i, &item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)) || !name) continue;
            out.emplace_back(name);
            ::CoTaskMemFree(name);
        }
        return out;
    }

    HWND GameWindow()
    {
        auto* main = RE::Main::GetSingleton();
        return main ? reinterpret_cast<HWND>(main->wnd) : nullptr;
    }

    std::vector<std::uint8_t> OfClipboard(UINT a_kind, bool a_bitmap)
    {
        std::vector<std::uint8_t> out;
        if (HANDLE h = ::GetClipboardData(a_kind)) {
            const auto size = ::GlobalSize(h);
            if (const auto* p = static_cast<const std::uint8_t*>(::GlobalLock(h))) {
                if (size && size <= (a_bitmap ? kMaxFile * 4 : kMaxFile)) out = a_bitmap ? ShareCore::BmpOf(p, size) : std::vector<std::uint8_t>(p, p + size);
                ::GlobalUnlock(h);
            }
        }
        return out;
    }

    std::vector<std::filesystem::path> Names(HDROP a_drop)   // files copied or dropped
    {
        std::vector<std::filesystem::path> out;
        const UINT n = std::min<UINT>(::DragQueryFileW(a_drop, 0xFFFFFFFF, nullptr, 0), 5000);
        std::wstring name;
        for (UINT i = 0; i < n; ++i) {
            const UINT size = ::DragQueryFileW(a_drop, i, nullptr, 0);
            if (!size || size > 32767) continue;
            name.assign(size + 1, L'\0');
            if (::DragQueryFileW(a_drop, i, name.data(), size + 1)) out.emplace_back(name.c_str());
        }
        return out;
    }

    // ---- 2.8.0: many for emojis ---------------------------------------------------------------------------------------------
    std::string EndOf(const std::filesystem::path& a_file)   // ".zip", in small letters
    {
        std::string out;
        for (const wchar_t c : a_file.extension().wstring()) out += c < 128 ? static_cast<char>(std::tolower(static_cast<int>(c))) : '?';
        return out;
    }
    // On a worker with COM: everything in them, in the order it comes. No name of a file or folder goes to the log.
    void TakeMany(const std::vector<std::filesystem::path>& a_from, const char* a_how)
    {
        if (!Emojis::ManyBegin()) return Emojis::Fail("The last ones are still being read.");
        struct End   // whatever happens, the tab hears that it is over
        {
            std::string left;
            void Add(int a_n, const std::string& a_what) { if (a_n) left += (left.empty() ? "" : ", ") + std::to_string(a_n) + " " + a_what; }
            ~End() { Util::Safely("Share: the end of an import", [&] { Emojis::ManyDone(left); }); }
        } end;
        std::vector<std::filesystem::path> pictures, archives;
        int others = 0, packed = 0, looked = 0;
        const auto sort = [&](const std::filesystem::path& a_file, bool a_named) {
            const auto kind = EndOf(a_file);
            if (IsPicture(a_file)) pictures.push_back(a_file);
            else if (kind == ".zip" || kind == ".7z") archives.push_back(a_file);
            else if (kind == ".rar" || kind == ".tar" || kind == ".gz" || kind == ".tgz" || kind == ".xz" || kind == ".bz2") ++packed;
            else if (a_named) ++others;   // (what else lies in a folder is no news)
        };
        bool all = true;
        for (const auto& from : a_from) {
            std::error_code ec;
            if (!std::filesystem::is_directory(from, ec)) {
                sort(from, true);
                continue;
            }
            for (std::filesystem::recursive_directory_iterator it(from, std::filesystem::directory_options::skip_permission_denied, ec), stop; !ec && it != stop; it.increment(ec)) {
                if (++looked > 20000) { all = false; break; }
                if (it.depth() > 8) it.disable_recursion_pending();
                std::error_code e2;
                if (it->is_regular_file(e2)) sort(it->path(), false);
            }
        }
        int done = 0, of = static_cast<int>(pictures.size() + archives.size()), unread = 0;
        bool go = true;
        const auto take = [&](std::vector<std::uint8_t> a_bytes, const std::string& a_name) {
            Emojis::ManyReading(++done, of);
            auto got = a_bytes.empty() ? Read{} : Decode(a_bytes, false, 512);
            if (got.px.empty()) ++unread;
            else go = Emojis::ManyAdd(got.px, got.w, got.h, a_name);
        };
        for (const auto& p : pictures) {
            if (!go) break;
            take(Bytes(p), NameOf(p));
        }
        int locked = 0, strange = 0, broken = 0, large = 0, more = 0;
        for (const auto& p : archives) {
            if (!go) break;
            Emojis::ManyReading(++done, of);
            std::error_code ec;
            const auto size = std::filesystem::file_size(p, ec);
            if (ec || size > (400u << 20)) { ++large; continue; }
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
            if (std::ifstream in(p, std::ios::binary); !in || !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) { ++broken; continue; }
            const ArchiveCore::Want want = [](const std::string& a_name) { return ShareCore::IsPicture(a_name); };
            const ArchiveCore::Inflate inflate = [](const std::uint8_t* a_in, std::size_t a_size, std::uint8_t* a_out, std::size_t a_want) {
                return stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(a_out), static_cast<int>(a_want), reinterpret_cast<const char*>(a_in), static_cast<int>(a_size)) == static_cast<int>(a_want);
            };
            auto got = ArchiveCore::IsZip(bytes.data(), bytes.size()) ? ArchiveCore::Zip(bytes.data(), bytes.size(), want, inflate) :
                       ArchiveCore::Is7z(bytes.data(), bytes.size()) ? ArchiveCore::Seven(bytes.data(), bytes.size(), want) : ArchiveCore::Result{ {}, 0, 0, 0, 0, 0, "it is neither a .zip nor a .7z" };
            bytes = {};
            if (!got.why.empty()) end.left += (end.left.empty() ? "" : ", ") + std::string("an archive (") + got.why + ")";
            locked += got.locked, strange += got.other, broken += got.broken, large += got.large, more += got.more;
            of += static_cast<int>(got.files.size());
            for (auto& f : got.files) {
                if (!go) break;
                const auto dot = f.name.rfind('.');
                take(std::move(f.bytes), f.name.substr(0, dot));
                f.bytes = {};
            }
        }
        logger::info("Share: {} for emojis ({}): {} pictures, {} archives", a_from.size() == 1 ? "one file or folder" : "several files or folders", a_how, pictures.size(), archives.size());
        end.Add(unread, "Windows can't read"), end.Add(locked, "locked with a password"), end.Add(strange, "packed in a way Oculory can't read (or locked with a password)");
        end.Add(broken, "damaged"), end.Add(large, "too large"), end.Add(more, "too many for one archive"), end.Add(packed, "in another kind of archive (unpack those first)"), end.Add(others, "no pictures");
        if (!all) end.left += (end.left.empty() ? "" : ", ") + std::string("what comes after the first 20000 files of a folder");
        Util::RunOnGameThread([] {
            if (!Browser::IsOpen() && !UIState::IsOpen()) UIState::TryOpen();
        });
    }
    void StartMany(std::vector<std::filesystem::path> a_from, const char* a_how)
    {
        if (a_from.empty()) return;
        Util::Spawn("Share: pictures for emojis", [from = std::move(a_from), a_how] {
            Util::Safely("Share: pictures for emojis", [&] {
                const Com com(COINIT_MULTITHREADED);
                TakeMany(from, a_how);
            });
        });
    }

    // The game's window takes files: what Explorer puts among its messages is picked up before the game sees it.
    HHOOK g_fetched = nullptr, g_sent = nullptr;       // game thread
    HWND g_window = nullptr;
    std::atomic<std::int64_t> g_until{ 0 };            // steady seconds
    std::int64_t Now() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void Dropped(HDROP a_drop, bool a_ours)
    {
        auto from = Names(a_drop);
        if (a_ours) ::DragFinish(a_drop);
        StartMany(std::move(from), "dropped");
    }
    LRESULT CALLBACK Fetched(int a_code, WPARAM a_w, LPARAM a_l)
    {
        if (a_code == HC_ACTION && a_w == PM_REMOVE && a_l) {
            if (auto& m = *reinterpret_cast<MSG*>(a_l); m.message == WM_DROPFILES && m.wParam) {
                Util::Safely("Share: files dropped", [&] { Dropped(reinterpret_cast<HDROP>(m.wParam), true); });
                m.message = WM_NULL, m.wParam = 0, m.lParam = 0;
            }
        }
        return ::CallNextHookEx(nullptr, a_code, a_w, a_l);
    }
    LRESULT CALLBACK Sent(int a_code, WPARAM a_w, LPARAM a_l)   // the same, sent rather than put in the queue: the window gets it after this
    {
        if (a_code == HC_ACTION && a_l) {
            if (const auto& m = *reinterpret_cast<const CWPSTRUCT*>(a_l); m.message == WM_DROPFILES && m.wParam) {
                Util::Safely("Share: files dropped", [&] { Dropped(reinterpret_cast<HDROP>(m.wParam), false); });
            }
        }
        return ::CallNextHookEx(nullptr, a_code, a_w, a_l);
    }
    constexpr UINT kCopyData = 0x0049;                 // WM_COPYGLOBALDATA: how the files' names come from another program
    void DropsOn()   // game thread
    {
        g_until = Now() + 15 * 60;
        if (g_fetched) return;
        g_window = GameWindow();
        const DWORD thread = g_window ? ::GetWindowThreadProcessId(g_window, nullptr) : 0;
        if (!thread) return;
        g_fetched = ::SetWindowsHookExW(WH_GETMESSAGE, &Fetched, nullptr, thread);
        g_sent = ::SetWindowsHookExW(WH_CALLWNDPROC, &Sent, nullptr, thread);
        for (const UINT m : { static_cast<UINT>(WM_DROPFILES), kCopyData }) ::ChangeWindowMessageFilterEx(g_window, m, MSGFLT_ALLOW, nullptr);   // a game run as administrator: Explorer is not
        ::DragAcceptFiles(g_window, TRUE);
        static bool s_told = false;
        if (!std::exchange(s_told, true)) logger::info("Share: the game's window {}", g_fetched ? "takes files dropped on it while the emojis' tab is open" : std::format("can't take files (error {})", ::GetLastError()));
    }
    void DropsOff()   // game thread
    {
        if (!g_fetched && !g_sent) return;
        if (g_window) {
            ::DragAcceptFiles(g_window, FALSE);
            for (const UINT m : { static_cast<UINT>(WM_DROPFILES), kCopyData }) ::ChangeWindowMessageFilterEx(g_window, m, MSGFLT_RESET, nullptr);
        }
        if (g_fetched) ::UnhookWindowsHookEx(std::exchange(g_fetched, nullptr));
        if (g_sent) ::UnhookWindowsHookEx(std::exchange(g_sent, nullptr));
    }

    bool Off()
    {
        if (WorldChat::Enabled()) return false;
        Tell("Pictures go to World chat, which is off (SKSE Menu Framework: Oculory > World chat).");
        return true;
    }
}

namespace Share
{
    void Choose(int a_for)
    {
        if ((a_for != 2 && Off()) || g_asking.exchange(true)) return;
        Util::Spawn("Share: a picture of yours", [a_for] {
            Util::Safely("Share: a picture of yours", [a_for] {
                const Com com(COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                const auto files = Ask(a_for);
                g_asking = false;
                if (HWND game = GameWindow()) ::SetForegroundWindow(game);
                if (files.empty()) return;
                if (a_for >= 3) return TakeMany(files, a_for == 4 ? "a folder" : "chosen");
                const auto& file = files.front();
                if (!IsPicture(file)) return a_for == 1 ? Emojis::Fail("That is not a picture (JPG, PNG, BMP, GIF, TIFF or WebP).") : Tell("That is not a picture (JPG, PNG, BMP, GIF, TIFF or WebP).");
                a_for == 1 ? TakeEmoji(Bytes(file), NameOf(file)) : a_for == 2 ? TakeFace(Bytes(file)) : Take(Bytes(file), "a file");
            });
            g_asking = false;
        });
    }

    void Many(const std::string& a_how)
    {
        if (a_how == "files" || a_how == "folder") Choose(a_how == "folder" ? 4 : 3);
        else if (a_how == "drop") Util::RunOnGameThread(DropsOn);
        else if (a_how == "paste") {
            std::vector<std::filesystem::path> from;
            if (::OpenClipboard(nullptr)) {
                if (HANDLE h = ::GetClipboardData(CF_HDROP)) from = Names(static_cast<HDROP>(h));
                ::CloseClipboard();
            }
            if (!from.empty()) StartMany(std::move(from), "pasted");
            else Emojis::Fail("There are no files in the clipboard: copy some in Explorer first (Ctrl+C on pictures, folders, a .zip or a .7z).");
        }
    }
    void Tick()
    {
        if (g_fetched && Now() > g_until.load()) DropsOff();
    }

    void Pick(bool a_emoji) { Choose(a_emoji ? 1 : 0); }
    void PasteFor(bool a_asked, int a_for);
    void Paste(bool a_asked, bool a_emoji) { PasteFor(a_asked, a_emoji ? 1 : 0); }
    void Face(bool a_paste, const std::string& a_who)
    {
        {
            std::scoped_lock lock(g_faceMx);
            g_face = a_who;
        }
        a_paste ? PasteFor(true, 2) : Choose(2);
    }

    bool InClipboard()
    {
        static const UINT s_png = ::RegisterClipboardFormatW(L"PNG");
        return ::IsClipboardFormatAvailable(s_png) || ::IsClipboardFormatAvailable(CF_DIB) || ::IsClipboardFormatAvailable(CF_HDROP);
    }

    void PasteFor(bool a_asked, int a_for)
    {
        const auto tell = [a_for](const char* a_why) { a_for == 1 ? Emojis::Fail(a_why) : Tell(a_why); };
        const bool words = ::IsClipboardFormatAvailable(CF_UNICODETEXT) != 0;
        if (!InClipboard() || (!a_asked && words)) {   // Ctrl+V with words in it: those go in the line
            if (a_asked) tell("There is no picture in the clipboard: copy one first (Windows+Shift+S takes a part of the screen).");
            return;
        }
        if ((a_for != 2 && Off()) || g_reading.exchange(true)) return;
        Util::Spawn("Share: a pasted picture", [a_for, tell] {
            Util::Safely("Share: a pasted picture", [a_for, tell] {
                const Com com(COINIT_MULTITHREADED);
                std::vector<std::uint8_t> bytes;
                std::filesystem::path file;
                std::vector<std::filesystem::path> files;
                if (::OpenClipboard(nullptr)) {
                    if (HANDLE h = ::GetClipboardData(CF_HDROP)) files = Names(static_cast<HDROP>(h));
                    if (!files.empty()) file = files.front();
                    if (file.empty()) bytes = OfClipboard(::RegisterClipboardFormatW(L"PNG"), false);
                    if (file.empty() && bytes.empty()) bytes = OfClipboard(CF_DIB, true);
                    ::CloseClipboard();
                }
                if (std::error_code ec; a_for == 1 && !file.empty() && (files.size() > 1 || EndOf(file) == ".zip" || EndOf(file) == ".7z" || std::filesystem::is_directory(file, ec))) return TakeMany(files, "pasted");
                if (!file.empty()) {
                    if (!IsPicture(file)) return tell("What you copied is not a picture (JPG, PNG, BMP, GIF, TIFF or WebP).");
                    bytes = Bytes(file);
                }
                a_for == 1 ? TakeEmoji(std::move(bytes), NameOf(file)) : a_for == 2 ? TakeFace(std::move(bytes)) : Take(std::move(bytes), "pasted");
            });
            g_reading = false;
        });
    }
}
