#include "Oculory.h"

// Oculory was SNChatbox until 2.0.0. On its first start it copies what the old version kept (settings, the people and
// picture data, pictures, avatars, NPC shots) into its own folders. Nothing is moved or deleted: the old folders stay as
// they were, and a file that already exists in the new place is never overwritten. A marker file says it is done, so it
// runs once. Under MO2 both the old files and the copies live in the overwrite folder (or wherever the old mod wrote).

namespace
{
    std::filesystem::path Game()
    {
        wchar_t buf[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path();
    }

    // Copies a file or a folder's contents (recursive) into place, keeping what is there. Returns how many files came.
    int CopyKeeping(const std::filesystem::path& a_from, const std::filesystem::path& a_to)
    {
        std::error_code ec;
        if (!std::filesystem::exists(a_from, ec)) return 0;
        int n = 0;
        if (std::filesystem::is_regular_file(a_from, ec)) {
            if (std::filesystem::exists(a_to, ec)) return 0;
            std::filesystem::create_directories(a_to.parent_path(), ec);
            if (std::filesystem::copy_file(a_from, a_to, std::filesystem::copy_options::skip_existing, ec) && !ec) ++n;
            return n;
        }
        for (auto it = std::filesystem::recursive_directory_iterator(a_from, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const auto rel = std::filesystem::relative(it->path(), a_from, ec);
            if (ec) break;
            const auto to = a_to / rel;
            if (std::filesystem::exists(to, ec)) continue;
            std::filesystem::create_directories(to.parent_path(), ec);
            if (std::filesystem::copy_file(it->path(), to, std::filesystem::copy_options::skip_existing, ec) && !ec) ++n;
        }
        return n;
    }
}

namespace Migrate
{
    void Run()
    {
        const auto data = Game() / L"Data";
        const auto marker = data / L"SKSE" / L"Plugins" / L"Oculory" / L"migrated.json";
        std::error_code ec;
        if (std::filesystem::exists(marker, ec)) return;

        struct Item
        {
            std::filesystem::path from, to;
            const char* what;
        };
        const Item items[] = {
            { data / L"SKSE" / L"Plugins" / L"SNChatbox_Settings.json", data / L"SKSE" / L"Plugins" / L"Oculory_Settings.json", "settings" },
            { data / L"SKSE" / L"Plugins" / L"SNChatbox.json", data / L"SKSE" / L"Plugins" / L"Oculory_Settings.json", "settings (before 1.2.3)" },
            { data / L"SKSE" / L"Plugins" / L"SNChatbox", data / L"SKSE" / L"Plugins" / L"Oculory", "people, selfie and picture data" },
            { data / L"Magelight" / L"SNChatbox" / L"pictures", data / L"Magelight" / L"Oculory" / L"pictures", "pictures" },
            { data / L"Magelight" / L"SNChatbox" / L"avatars", data / L"Magelight" / L"Oculory" / L"avatars", "avatars" },
            { data / L"PrismaUI" / L"views" / L"SNChatbox" / L"pictures", data / L"Magelight" / L"Oculory" / L"pictures", "pictures (before 1.10.0)" },
            { data / L"Textures" / L"SNChatbox" / L"shots", data / L"Textures" / L"Oculory" / L"shots", "NPC shots" },
        };
        int total = 0;
        for (const auto& it : items) {
            const int n = CopyKeeping(it.from, it.to);
            if (n) logger::info("Migrate: {} file(s) of SNChatbox's {} copied to Oculory's folders", n, it.what);
            total += n;
        }
        std::filesystem::create_directories(marker.parent_path(), ec);
        std::ofstream out(marker, std::ios::binary | std::ios::trunc);
        out << Util::Dump(json{ { "from", "SNChatbox" }, { "files", total }, { "version", PLUGIN_VERSION } }, 2);
        logger::info("Migrate: {}", total ? std::format("{} file(s) carried over from SNChatbox; the old folders were left as they were", total) :
                                            std::string("nothing from SNChatbox to carry over"));
    }

    // 2.0.5: Oculory drawn through PrismaUI (its page in Data/PrismaUI/views/Oculory): the pictures and avatars taken
    // while it was drawn through Magelight (Data/Magelight/Oculory, under MO2 in overwrite) are copied beside the
    // PrismaUI page, the one place its pages can show them from. Once (a marker in SKSE/Plugins/Oculory); a file
    // already there is kept, and Magelight's folder is left as it was, so going back to the Magelight download finds
    // everything taken before the switch.
    void ToPrisma()
    {
        if (!Hosts::UsePrisma()) return;
        const auto data = Game() / L"Data";
        const auto marker = data / L"SKSE" / L"Plugins" / L"Oculory" / L"prismaui_copied.json";
        std::error_code ec;
        if (std::filesystem::exists(marker, ec)) return;
        const auto from = data / L"Magelight" / L"Oculory", to = Hosts::Root();
        int total = 0;
        for (const wchar_t* sub : { L"pictures", L"avatars" }) total += CopyKeeping(from / sub, to / sub);
        std::filesystem::create_directories(marker.parent_path(), ec);
        std::ofstream out(marker, std::ios::binary | std::ios::trunc);
        out << Util::Dump(json{ { "from", "Magelight" }, { "files", total }, { "version", PLUGIN_VERSION } }, 2);
        logger::info("Migrate: {}", total ? std::format("{} picture and avatar file(s) copied from Magelight's folder beside the PrismaUI page", total) :
                                            std::string("no pictures or avatars in Magelight's folder to copy beside the PrismaUI page"));
    }

    // The old mod still enabled beside Oculory: both would open on Enter and both would run World chat.
    bool OldModLoaded()
    {
        return ::GetModuleHandleW(L"SNChatbox.dll") != nullptr;
    }
}
