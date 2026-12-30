#include "Oculory.h"
#include "ShareCore.h"

// Pictures from your own PC in World chat (2.6.6): "Share an Image..." and "Paste an Image" behind the + of the line you
// type in, and Ctrl+V. One is chosen in Windows' own window (or is in the clipboard: a screenshot, a picture copied in a
// browser, a file copied in Explorer), read with the picture reader that comes with Windows, turned upright, made no
// larger than 2560 pixels, and put in the same slot your photos go to: SkyrimNet's vision looks at it, and it waits there
// for your words.
//  - What is kept is a new JPEG of the pixels alone: nothing of the file's own notes (where a photo was taken, with what)
//    and nothing of its name or folder, in the log neither.
//  - Windows' window runs on a thread of its own: the game goes on, or waits, as it does whenever another window is in front.
//  - 2.7.1: the same for an emoji of yours (Emojis.cpp makes it from the picture; what is see-through stays so).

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
    Read Decode(std::vector<std::uint8_t>& a_bytes, bool a_ground = true)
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
        const double f = std::min(1.0, static_cast<double>(kMax) / std::max(w, h));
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

    std::filesystem::path Ask(int a_for)
    {
        ComPtr<IFileOpenDialog> ask;
        if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ask)))) {
            Tell("Windows' window for choosing a file did not open.");
            return {};
        }
        std::wstring all;
        for (const char* k : ShareCore::kKinds) all += (all.empty() ? L"*" : L";*") + std::wstring(k, k + std::strlen(k));
        const COMDLG_FILTERSPEC kinds[] = { { L"Pictures", all.c_str() } };
        ask->SetClientGuid(a_for == 1 ? kEmojiWindow : kWindow);
        ask->SetFileTypes(1, kinds);
        ask->SetTitle(a_for == 1 ? L"A picture for your emoji" : a_for == 2 ? L"A picture for this portrait" : L"Share an image in World chat");
        ask->SetOkButtonLabel(a_for ? L"Choose" : L"Share");
        if (FILEOPENDIALOGOPTIONS o = 0; SUCCEEDED(ask->GetOptions(&o))) {   // (the game's own folder stays the one it works in)
            ask->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR | FOS_DONTADDTORECENT);
        }
        Util::Spawn("Share: Windows' window", [id = ::GetCurrentThreadId()] { BringUp(id); });
        if (FAILED(ask->Show(nullptr))) return {};   // given up
        ComPtr<IShellItem> item;
        PWSTR name = nullptr;
        if (FAILED(ask->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)) || !name) return {};
        std::filesystem::path out(name);
        ::CoTaskMemFree(name);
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
                const auto file = Ask(a_for);
                g_asking = false;
                if (HWND game = GameWindow()) ::SetForegroundWindow(game);
                if (file.empty()) return;
                if (!IsPicture(file)) return a_for == 1 ? Emojis::Fail("That is not a picture (JPG, PNG, BMP, GIF, TIFF or WebP).") : Tell("That is not a picture (JPG, PNG, BMP, GIF, TIFF or WebP).");
                a_for == 1 ? TakeEmoji(Bytes(file), NameOf(file)) : a_for == 2 ? TakeFace(Bytes(file)) : Take(Bytes(file), "a file");
            });
            g_asking = false;
        });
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
                if (::OpenClipboard(nullptr)) {
                    if (HANDLE h = ::GetClipboardData(CF_HDROP)) {
                        wchar_t name[2048]{};
                        if (::DragQueryFileW(static_cast<HDROP>(h), 0, name, 2047)) file = name;
                    }
                    if (file.empty()) bytes = OfClipboard(::RegisterClipboardFormatW(L"PNG"), false);
                    if (file.empty() && bytes.empty()) bytes = OfClipboard(CF_DIB, true);
                    ::CloseClipboard();
                }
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
