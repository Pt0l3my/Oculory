#include "Oculory.h"

#include <shellapi.h>

// The menu's "Open the folder" buttons (2.2.0): Windows Explorer on the pictures or the shorts, the newest one picked out.
// Under Mod Organizer the Data folder the game sees is made up of the mods' folders and Overwrite, and Explorer does not
// see it so: the file is opened from here and Windows asked where it really is.

namespace
{
    std::wstring Real(const std::filesystem::path& a_path)   // of a file that is there; "" when it cannot be told
    {
        const HANDLE h = ::CreateFileW(a_path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return {};
        std::wstring out(1024, L'\0');
        const DWORD n = ::GetFinalPathNameByHandleW(h, out.data(), static_cast<DWORD>(out.size()), 0);
        ::CloseHandle(h);
        if (n == 0 || n >= out.size()) return {};
        out.resize(n);
        if (out.starts_with(L"\\\\?\\UNC\\")) return L"\\\\" + out.substr(8);
        if (out.starts_with(L"\\\\?\\")) return out.substr(4);
        return out;
    }
    std::filesystem::path Newest(const std::filesystem::path& a_folder, const std::string& a_begins, bool a_shorts)
    {
        std::filesystem::path best;
        std::filesystem::file_time_type when{};
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(a_folder, ec)) {
            auto file = e.path();
            if (a_shorts) {   // each short in a folder of its own: its MP4, else its still
                if (!e.is_directory(ec)) continue;
                file /= L"short.mp4";
                if (!std::filesystem::exists(file, ec)) file.replace_filename(L"frames") /= L"thumb.jpg";
            } else if (!file.filename().string().starts_with(a_begins)) continue;
            const auto t = std::filesystem::last_write_time(file, ec);
            if (ec) {
                ec.clear();
                continue;
            }
            if (best.empty() || t > when) best = file, when = t;
        }
        return best;
    }
}

namespace Folders
{
    std::string Open(const std::string& a_kind)
    {
        const bool shorts = a_kind == "shorts";
        const bool nsfw = a_kind == "nsfw" || a_kind == "emojis";   // 2.6.1: a folder of their own (2.7.1: your emojis too)
        const auto folder = shorts ? Shorts::Folder() : nsfw ? Pictures::FolderFs() / std::filesystem::path(a_kind) : Pictures::FolderFs();
        try {
            const auto file = Newest(folder, a_kind == "yours" ? "player_snap_" : nsfw ? "" : a_kind + "_", shorts);
            if (file.empty()) return "None yet.";
            const auto real = Real(file);
            if (real.empty()) return "Its folder could not be found.";
            Util::Spawn("Open a folder", [real] {
                const std::wstring args = L"/select,\"" + real + L"\"";
                const auto r = reinterpret_cast<std::intptr_t>(::ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL));
                if (r <= 32) logger::warn("Folders: Explorer could not be opened ({})", r);
            });
            return "Opened in Windows Explorer, behind the game if it fills the screen.";
        } catch (...) {
            return "Its folder could not be read.";
        }
    }
}
