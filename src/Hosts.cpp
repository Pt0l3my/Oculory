// Oculory: the UI host in use (Magelight UI or, since 2.0.5, PrismaUI) and where the page is.

#include "Oculory.h"

namespace Hosts
{
    namespace
    {
        Host* g_host = nullptr;

        std::filesystem::path Data()
        {
            wchar_t buf[MAX_PATH]{};
            GetModuleFileNameW(nullptr, buf, MAX_PATH);
            return std::filesystem::path(buf).parent_path() / L"Data";
        }
        std::filesystem::path MagelightRoot() { return Data() / L"Magelight" / L"Oculory"; }
        std::filesystem::path PrismaRoot() { return Data() / L"PrismaUI" / L"views" / L"Oculory"; }
    }

    Host* Get() { return g_host; }

    // 2.6.1: what was sent to a page still loading waited in the UI framework's queue, 256 calls a page. A save with more
    // posts reacted to than that filled it as the pages loaded, and what came next was dropped: among it the call that
    // starts the page and shows the box. It stayed invisible for the whole game, though it could be typed into.
    namespace
    {
        std::atomic<bool> g_readyFeed{ false }, g_readyInput{ false }, g_readyBrowser{ false };
        std::atomic<bool>* Flag(std::string_view a_role)
        {
            return a_role == "feed" ? &g_readyFeed : a_role == "input" ? &g_readyInput : a_role == "browser" ? &g_readyBrowser : nullptr;
        }
    }
    bool Ready(std::string_view a_role)
    {
        const auto* f = Flag(a_role);
        return f && f->load();
    }
    void SetReady(std::string_view a_role)
    {
        if (auto* f = Flag(a_role)) f->store(true);
    }
    void Set(Host* host) { g_host = host; }

    // 2.0.5: uiHost "prismaui" or "magelight" chooses; "auto" (the default) takes the one whose page is installed (the
    // Magelight download puts it in Data/Magelight/Oculory, the PrismaUI download in Data/PrismaUI/views/Oculory), and
    // Magelight when both are. Decided once, before the first picture is saved, so the pictures and the page that
    // shows them stay in one folder.
    bool UsePrisma()
    {
        static const bool use = [] {
            const auto v = Config::Get("uiHost");
            const auto pref = Util::Lower(v.is_string() ? v.get<std::string>() : std::string("auto"));
            std::error_code ec;
            const bool prismaPage = std::filesystem::exists(PrismaRoot() / L"index.html", ec);
            const bool magelightPage = std::filesystem::exists(MagelightRoot() / L"index.html", ec);
            bool prisma = false;
            if (pref == "prismaui") prisma = true;
            else if (pref == "magelight") prisma = false;
            else prisma = prismaPage && !magelightPage;
            logger::info("UI host: {} (setting '{}'; page installed for {})", prisma ? "PrismaUI" : "Magelight UI", pref,
                prismaPage && magelightPage ? "both" : prismaPage ? "PrismaUI" : magelightPage ? "Magelight UI" : "neither");
            return prisma;
        }();
        return use;
    }

    std::filesystem::path Root() { return UsePrisma() ? PrismaRoot() : MagelightRoot(); }

    std::string PagePathAbsolute()
    {
        const auto u8 = (Root() / L"index.html").u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
}
