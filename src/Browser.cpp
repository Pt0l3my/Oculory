// Oculory, the browser (2.0.0): Skyrim.net in a window of its own, on its own Magelight view and page (browser.html).
//
// The page draws its window (moved, sized, full screen, its own text size, dark or light) and its sites: Home (the
// network's news and what people talk about), World chat (the channel itself, to read and write in), SkyBook (the
// people of the channel: their posts with pictures, their profiles, selfies and photos, their groups) and SkyTube
// (their shorts). What it shows comes from what the plugin already has: the chat lines and the roster reach it as they
// reach the chatbox (Host::Call), and this file answers what only the browser asks for (profiles, the people and their
// pictures, its own saved state) and, since 2.1.0, SkyTube's shorts (Shorts.cpp) and their sound. It opens on the chatbox's open key with a modifier (Shift by default) or the box's
// button, and closes on Escape, its own close button or the same key.

#include "Oculory.h"

namespace Browser
{
    namespace
    {
        std::atomic<bool> g_open{ false };
        std::atomic<bool> g_pending{ false };
        std::atomic<bool> g_ready{ false };
        std::chrono::steady_clock::time_point g_lastClose{};
        std::chrono::steady_clock::time_point g_lastOpen{};
        std::chrono::steady_clock::time_point g_pendingSince{};

        // The page's own state (window place and size, text size, theme, the tabs it had open), kept as it gives it.
        json PageState()
        {
            auto v = Config::Get("obPage");
            return v.is_object() ? v : json::object();
        }
        // 2.0.4: a reply's quote as the chatbox shows it (its gear page): lines of the post, the name in its flare
        json QuoteStyle()
        {
            const auto page = Config::Get("page");
            const auto style = page.is_object() && page.contains("style") && page["style"].is_object() ? page["style"] : json::object();
            const auto rows = style.contains("quoteRows") && style["quoteRows"].is_number() ? std::clamp(style["quoteRows"].get<int>(), 1, 6) : 2;
            const bool flare = !(style.contains("quoteFlare") && style["quoteFlare"].is_boolean()) || style["quoteFlare"].get<bool>();
            // 2.6.6: over the name on one line, or as a block; and the typing box's buttons folded into one
            const auto box = page.is_object() && page.contains("typeBox") && page["typeBox"].is_object() ? page["typeBox"] : json::object();
            const bool fold = box.contains("fold") && box["fold"].is_boolean() && box["fold"].get<bool>();
            return { { "rows", rows }, { "flare", flare }, { "style", Util::JStr(style, "quoteStyle") == "block" ? "block" : "discord" }, { "fold", fold } };
        }

        // Everyone's pictures the browser can show, by name: the pictures Phantasm took of them (pictures/), and the
        // selfies, photos and eye pictures they took themselves. Files only, under the page's pictures/ folder.
        json Pictures()
        {
            json out = json::object();
            for (const auto& [name, pics] : Pictures::All()) {
                auto& p = out[name];
                for (const auto& pic : pics) {
                    p.push_back({ { "f", pic.file }, { "k", "portrait" }, { "d", pic.description }, { "id", pic.id } });
                }
            }
            for (const auto& [name, entries] : Eyes::List()) {
                auto& p = out[name];
                for (const auto& e : entries) {
                    if (e.nsfw && !Eyes::ShowsNsfw("wcNsfwBook")) continue;   // 2.6.1
                    const bool selfie = e.id.starts_with("selfie");
                    p.push_back({ { "f", e.file }, { "k", e.photo ? "photo" : selfie ? "selfie" : "eye" }, { "d", e.description },
                        { "at", e.place }, { "of", e.subject }, { "id", e.id } });
                }
            }
            if (const auto mine = Snap::SkyBookUploads(); mine.is_array() && !mine.empty()) {
                auto& p = out[Util::PlayerName()];
                for (const auto& item : mine) p.push_back(item);
            }
            return out;
        }

        json InitPayload()
        {
            json backlog = json::array();
            for (auto& l : Chat::Backlog()) {
                const auto cat = l.value("cat", std::string{});
                if (cat == Chat::kWorld || cat == "party" || cat == "faction") backlog.push_back(std::move(l));
            }
            const auto openKey = Config::OpenKey();
            return { { "player", Util::PlayerName() }, { "version", std::format("{}.{}.{}", PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH) },
                { "page", PageState() }, { "backlog", backlog }, { "emojis", Emojis::Catalog() }, { "world", WorldChat::Enabled() }, { "history", Config::HistoryLines() }, { "sn", SkyNet::Available() },
                { "people", WorldChat::People() }, { "pictures", Pictures() }, { "shorts", Shorts::PageList() }, { "songs", Music::PageList() },
                { "key", { { "mod", KeyModifier() }, { "code", openKey }, { "own", Config::Get("obKey").is_number_integer() ? Config::Get("obKey").get<int>() : 0 } } }, { "pause", Config::Get("obPause").is_boolean() && Config::Get("obPause").get<bool>() },
                { "quote", QuoteStyle() }, { "closed", !g_open.load() } };
        }

        // A merchant's shop: their best wares, each with its picture once Phantasm has drawn it (sent again as each
        // one comes in).
        void SendShop(const std::string& a_name)
        {
            auto* host = Hosts::Get();
            if (!host) return;
            auto items = WorldChat::Stock(a_name);
            for (auto& i : items) i["f"] = Pictures::ItemPicture(i.value("id", 0u));
            host->CallBrowser("obShop", Util::Dump(json{ { "name", a_name }, { "items", items } }));
        }

        bool Refused(const char* why)
        {
            logger::debug("Oculory: not opening ({})", why);
            return false;
        }

        // 2.3.0: a place in Oculory asked for from elsewhere ("lex:spam", the page's own link words), gone to once it is open.
        std::mutex g_atLock;
        std::string g_at;
        std::chrono::steady_clock::time_point g_atWhen{};
        void GoAt()
        {
            std::string at;
            {
                std::scoped_lock lock(g_atLock);
                std::swap(at, g_at);
                if (std::chrono::steady_clock::now() - g_atWhen > std::chrono::seconds(6)) at.clear();   // it did not open then
            }
            if (auto* host = Hosts::Get(); host && !at.empty()) host->CallBrowser("obGo", Util::Dump(json{ { "at", at } }));
        }
    }

    int KeyModifier()
    {
        const auto v = Config::Get("obKeyMod");
        const auto s = v.is_string() ? Util::Lower(v.get<std::string>()) : std::string("shift");
        return s == "off" ? 0 : s == "ctrl" ? 2 : s == "alt" ? 3 : 1;
    }

    bool IsOpen() { return g_open.load(); }

    void ProfileAgain(const std::string& a_name)
    {
        auto* host = Hosts::Get();
        if (!host || !g_open.load() || a_name.empty()) return;
        json p = WorldChat::Profile(a_name);
        const auto pics = Pictures();
        p["pictures"] = pics.contains(a_name) ? pics[a_name] : json::array();
        host->CallBrowser("obProfile", Util::Dump(p));
    }
    void RefreshPlayerPictures()
    {
        auto* host = Hosts::Get();
        if (!host) return;
        const auto pics = Pictures();
        host->CallBrowser("obPeople", Util::Dump(json{ { "people", WorldChat::People() }, { "pictures", pics } }));
        ProfileAgain(Util::PlayerName());
    }
    void ModsAgain()
    {
        if (auto* host = Hosts::Get(); host && g_open.load()) host->CallBrowser("obMods", Util::Dump(Moderators::Page()));
    }
    void CasesAgain()
    {
        if (auto* host = Hosts::Get(); host && g_open.load()) host->CallBrowser("obCases", Util::Dump(Moderators::CasesPage()));
    }
    void PushFirms()
    {
        if (auto* host = Hosts::Get()) host->CallBrowser("obFirms", Util::Dump(json{ { "firms", Economy::Businesses() } }));
    }

    bool Open(const std::string& a_at)
    {
        if (!a_at.empty()) {
            {
                std::scoped_lock lock(g_atLock);
                g_at = a_at;
                g_atWhen = std::chrono::steady_clock::now();
            }
            if (g_open.load()) {
                GoAt();
                return true;
            }
        }
        Probe::Start("the browser asks for the keyboard");   // 2.0.7: the probe (Oculory_probe.log)
        auto* host = Hosts::Get();
        if (!host || !host->HasBrowser()) return Refused("no browser page");
        if (!g_ready.load()) return Refused("the page has not loaded yet");
        const auto now = std::chrono::steady_clock::now();
        if (g_open.load()) return Refused("already open");
        if (g_pending.load() && now - g_pendingSince < std::chrono::seconds(3)) return Refused("already opening");
        if (UIState::TypingInGame()) UIState::Close();   // 2.1.4: the box typed into in the game gives the keys back first
        if (now - g_lastClose < std::chrono::milliseconds(250)) return Refused("just closed");
        if (auto* ui = RE::UI::GetSingleton(); ui && (ui->GameIsPaused() && !UIState::IsOpen())) return Refused("a menu has the game paused");
        if (host->OtherUIActive()) return Refused("another page has input");
        g_pending = true;
        g_pendingSince = now;
        const auto pause = Config::Get("obPause");
        host->BrowserFocus(pause.is_boolean() && pause.get<bool>());
        return true;
    }

    void Close()
    {
        auto* host = Hosts::Get();
        if (!host || (!g_open.load() && !g_pending.load())) return;
        host->BrowserUnfocus();
    }

    bool Toggle()
    {
        if (g_open.load()) {
            Close();
            return true;
        }
        return Open();
    }

    void OnFocused()
    {
        g_pending = false;
        if (g_open.exchange(true)) return;
        g_lastOpen = std::chrono::steady_clock::now();
        logger::info("Oculory open");
        Probe::Start("the browser has the keyboard");
        UIState::HoldIdle(true, "browser");
        if (auto* host = Hosts::Get()) {
            host->CallBrowser("obShow", Util::Dump(json{ { "world", WorldChat::Enabled() }, { "pictures", Pictures() }, { "people", WorldChat::People() },
                { "shorts", Shorts::PageList() }, { "songs", Music::PageList() }, { "quote", QuoteStyle() }, { "outside", host->CanBeside() && !host->BesideClicks() }, { "chat", host->CanBeside() && Config::Get("obChat") != json(false) } }));
            GoAt();
        }
        UIState::BesideStart();   // 2.7.2: the chatbox beside it
    }

    void OnUnfocused()
    {
        g_pending = false;
        const bool was = g_open.exchange(false);
        UIState::BesideEnd();   // 2.7.2
        if (!was) return;
        logger::info("Oculory closed");
        Probe::Start("the browser let go of the keyboard");
        g_lastClose = std::chrono::steady_clock::now();
        UIState::HoldIdle(false, "browser");
        Util::RunOnGameThread([]() { Shorts::Stop(); Music::Stop(); });   // 2.1.0 / 2.10.0: sound stops with the window
        if (auto* host = Hosts::Get()) host->CallBrowser("obHide", "");
    }

    void OnPage(const std::string& a_command, const std::string& a_arg)
    {
        auto* host = Hosts::Get();
        if (!host) return;
        if (a_command == "ready") {
            g_ready = true;
            logger::info("Oculory page loaded");
            host->CallBrowser("obInit", Util::Dump(InitPayload()));
            WorldChat::PushPageAll();   // the roster, badges, reactions and you (cbWorld reaches the browser too)
            Offers::PushAll();       // 2.3.0
            Friends::PushPage();     // 2.1.4: your SkyBook friends and requests (cbFriends)
            Notices::Push(true);     // 2.1.6
            Pictures::PushRewritten();   // 2.2.1
            return;
        }
        if (a_command == "log") {
            logger::warn("Oculory page: {}", a_arg);
            return;
        }
        if (a_command == "worldFull") {   // 2.6.1: it missed a part of the channel's list
            WorldChat::PushPageAll();
            return;
        }
        if (!g_open.load()) return;   // nothing below comes from a closed page
        if (a_command == "close") {
            // 2.8.3: ignore hotkey bleed immediately after opening (the same keypress that opened view 26)
            if (a_arg == "key" && std::chrono::steady_clock::now() - g_lastOpen < std::chrono::milliseconds(350)) {
                logger::debug("Oculory: ignored hotkey close right after opening");
                return;
            }
            Close();
        } else if (a_command == "save") {   // the page's own state, as an object
            try {
                auto j = json::parse(a_arg);
                if (j.is_object() && a_arg.size() < 16384) Config::Set("obPage", j);
            } catch (...) {}
        } else if (a_command == "noticesSeen") {   // 2.1.6: your Notifications on SkyBook are open
            Notices::Seen(a_arg);
        } else if (a_command == "face") {   // 2.7.2: {act, name}
            try {
                const auto j = json::parse(a_arg);
                Pictures::Face(Util::JStr(j, "act"), Util::JStr(j, "name"));
            } catch (...) {}
        } else if (a_command == "profile") {
            ProfileAgain(a_arg);
        } else if (a_command == "deeds") {   // 2.3.0: the Achievements page, yours ("") or someone's
            host->CallBrowser("obDeeds", Util::Dump(Ledger::Page(a_arg.size() > 80 ? std::string{} : a_arg)));
        } else if (a_command == "deal") {   // 2.3.0: a button on an offer card
            try {
                Util::RunOnGameThread([j = json::parse(a_arg)]() { Offers::Act(j); });
            } catch (...) {}
        } else if (a_command == "games") {   // 2.5.0: quests, challenges and the Hall of Echoes
            host->CallBrowser("obGames", Util::Dump(Contests::Page()));
        } else if (a_command == "hallSay" || a_command == "hallVote") {
            try {
                const auto j = json::parse(a_arg);
                const int n = j.value("n", 0);
                if (a_command == "hallVote") Hall::Vote(n, std::clamp(j.value("v", 0), -1, 1));
                else if (const auto why = Hall::Comment(n, Util::JStr(j, "text")); !why.empty()) host->CallBrowser("obTold", Util::Dump(json{ { "text", why } }));
                host->CallBrowser("obGames", Util::Dump(Contests::Page()));
            } catch (...) {}
        } else if (a_command == "wall") {   // 2.5.0: {to, text, id?}: you, on a friend's page, or under a post there
            try {
                const auto j = json::parse(a_arg);
                const auto to = Util::JStr(j, "to");
                const int id = j.value("id", 0);
                if (const auto why = id ? Walls::Answer(to, id, Util::JStr(j, "text")) : Walls::Write(to, Util::JStr(j, "text")); !why.empty()) host->CallBrowser("obTold", Util::Dump(json{ { "text", why } }));
                ProfileAgain(to);
            } catch (...) {}
        } else if (a_command == "mods") {   // 2.4.0: the moderators' page
            host->CallBrowser("obMods", Util::Dump(Moderators::Page()));
        } else if (a_command == "cases") {   // 2.9.0: Resolution Center full docket
            host->CallBrowser("obCases", Util::Dump(Moderators::CasesPage()));
        } else if (a_command == "caseFile") {   // 2.9.0: {accused, category, why, god?}
            try {
                const auto j = json::parse(a_arg);
                const auto res = Moderators::FileCase(Util::JStr(j, "accused"), Util::JStr(j, "category", "dispute"), Util::JStr(j, "why"), Util::JStr(j, "god"));
                if (res.starts_with("ok:")) {
                    const auto cid = static_cast<std::uint32_t>(std::strtoul(res.c_str() + 3, nullptr, 10));
                    host->CallBrowser("obCases", Util::Dump(Moderators::CasesPage()));
                    host->CallBrowser("obCaseOpened", Util::Dump(json{ { "id", cid } }));
                } else {
                    host->CallBrowser("obTold", Util::Dump(json{ { "text", res } }));
                }
            } catch (...) {}
        } else if (a_command == "caseSay") {   // 2.9.0: {id, text}
            try {
                const auto j = json::parse(a_arg);
                Moderators::CaseSayId(j.value("id", 0u), Util::JStr(j, "text"));
            } catch (...) {}
        } else if (a_command == "caseWitness") {   // 2.9.0: {id, witness}
            try {
                const auto j = json::parse(a_arg);
                const auto msg = Moderators::CaseWitness(j.value("id", 0u), Util::JStr(j, "witness"));
                host->CallBrowser("obTold", Util::Dump(json{ { "text", msg } }));
            } catch (...) {}
        } else if (a_command == "caseOffer") {   // 2.9.0: {id, kind, gold?}
            try {
                const auto j = json::parse(a_arg);
                const auto msg = Moderators::CaseOffer(j.value("id", 0u), Util::JStr(j, "kind", "apology"), j.value("gold", 0));
                host->CallBrowser("obTold", Util::Dump(json{ { "text", msg } }));
            } catch (...) {}
        } else if (a_command == "caseAppeal") {   // 2.9.0: {id, reason}
            try {
                const auto j = json::parse(a_arg);
                const auto res = Moderators::AppealCase(j.value("id", 0u), Util::JStr(j, "reason"));
                if (res.starts_with("ok:")) {
                    const auto cid = static_cast<std::uint32_t>(std::strtoul(res.c_str() + 3, nullptr, 10));
                    host->CallBrowser("obCases", Util::Dump(Moderators::CasesPage()));
                    host->CallBrowser("obCaseOpened", Util::Dump(json{ { "id", cid } }));
                } else {
                    host->CallBrowser("obTold", Util::Dump(json{ { "text", res } }));
                }
            } catch (...) {}
        } else if (a_command == "report") {
            try {
                const auto j = json::parse(a_arg);
                host->CallBrowser("obTold", Util::Dump(json{ { "text", Moderators::Report(Util::JStr(j, "name"), Util::JStr(j, "why")) } }));
            } catch (...) {}
        } else if (a_command == "meet") {   // 2.8.5: {who, place, when}
            try {
                const auto j = json::parse(a_arg);
                const auto who = Util::JStr(j, "who"), place = Util::JStr(j, "place", "outside"), when = Util::JStr(j, "when", "now");
                Util::RunOnGameThread([who, place, when]() {
                    const auto msg = Meetings::Schedule(who, place, when, true);
                    if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obNote", Util::Dump(json(msg)));
                });
            } catch (...) {}
        } else if (a_command == "cancelMeet") {   // 2.8.5: id or name
            Util::RunOnGameThread([arg = a_arg]() {
                const auto msg = Meetings::Cancel(arg);
                if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obNote", Util::Dump(json(msg)));
            });
        } else if (a_command == "place") {   // 2.3.0: who may see where you are
            Whereabouts::SetYours(a_arg);
            WorldChat::PushPage();
            auto p = WorldChat::Profile(Util::PlayerName());
            const auto pics = Pictures();
            p["pictures"] = pics.contains(Util::PlayerName()) ? pics[Util::PlayerName()] : json::array();
            host->CallBrowser("obProfile", Util::Dump(p));
        } else if (a_command == "lexEntry") {   // 2.3.0: the window of an entry quoted in chat
            host->CallBrowser("cbLexEntry", Util::Dump(Lexicon::Entry(a_arg)));
        } else if (a_command == "lexicon") {   // 2.3.0
            host->CallBrowser("obLexicon", Util::Dump(Lexicon::Page()));
        } else if (a_command == "firms") {   // 2.3.0: SkyBook's businesses
            PushFirms();
        } else if (a_command == "jobs") {   // 2.9.3: Oculory Jobs, Contracts & Craft/Service Exchange
            Util::RunOnGameThread([]() {
                if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obJobs", Util::Dump(Jobs::Page()));
            });
        } else if (a_command == "store") {   // 2.9.7: Oculory Storefronts directory, orders & official receipts
            Util::RunOnGameThread([]() {
                if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obStore", Util::Dump(Store::DirectoryPage()));
            });
        } else if (a_command == "storeDetail") {   // 2.9.7: Single merchant storefront live Skyrim inventory & receipts
            if (a_arg.empty() || a_arg.size() > 140) return;
            Util::RunOnGameThread([slug = a_arg]() {
                const auto detail = Store::StoreDetail(slug);
                if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obStoreDetail", Util::Dump(detail));
                if (detail.contains("items") && detail["items"].is_array()) {
                    for (const auto& it : detail["items"]) {
                        const auto fid = it.value("form", 0u);
                        if (fid && Pictures::ItemPicture(fid).empty()) {
                            Pictures::Item(fid, [slug]() {
                                if (!g_open.load()) return;
                                Util::RunOnGameThread([slug]() {
                                    if (auto* h2 = Hosts::Get(); h2 && g_open.load()) h2->CallBrowser("obStoreDetail", Util::Dump(Store::StoreDetail(slug)));
                                });
                            });
                        }
                    }
                }
            });
        } else if (a_command == "storeAct") {   // 2.9.7: order / refund_request / refund_approve / refund_reject / dispute
            try {
                const auto j = json::parse(a_arg);
                Util::RunOnGameThread([j]() {
                    const auto res = Store::Act(j);
                    const auto slug = Util::JStr(j, "slug");
                    const auto act = Util::JStr(j, "act");
                    if (auto* h = Hosts::Get(); h && g_open.load()) {
                        if (act == "dispute" && res.starts_with("ok:")) {
                            const auto cid = static_cast<std::uint32_t>(std::strtoul(res.c_str() + 3, nullptr, 10));
                            h->CallBrowser("obCases", Util::Dump(Moderators::CasesPage()));
                            h->CallBrowser("obCaseOpened", Util::Dump(json{ { "id", cid } }));
                        } else if (res.starts_with("ok:")) {
                            h->CallBrowser("obTold", Util::Dump(json{ { "text", "Order placed! Track delivery & receipt under My Orders." } }));
                        } else if (res == "ok") {
                            h->CallBrowser("obTold", Util::Dump(json{ { "text", "Updated successfully." } }));
                        } else if (!res.empty()) {
                            h->CallBrowser("obTold", Util::Dump(json{ { "text", res } }));
                        }
                        h->CallBrowser("obStore", Util::Dump(Store::DirectoryPage()));
                        if (!slug.empty()) h->CallBrowser("obStoreDetail", Util::Dump(Store::StoreDetail(slug)));
                    }
                });
            } catch (...) {}
        } else if (a_command == "jobAct") {   // 2.9.3: accept/resign/postvacancy/hireapp/order/collect/savefreelance/fulfillreq
            try {
                const auto j = json::parse(a_arg);
                Util::RunOnGameThread([j]() {
                    const auto msg = Jobs::Act(j);
                    if (auto* h = Hosts::Get(); h && g_open.load()) {
                        if (!msg.empty()) h->CallBrowser("obNote", Util::Dump(json(msg)));
                        h->CallBrowser("obJobs", Util::Dump(Jobs::Page()));
                    }
                });
            } catch (...) {}
        } else if (a_command == "groups") {   // 2.8.4: SkyBook's Guild Halls directory
            Util::RunOnGameThread([]() {
                if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obGroups", Util::Dump(Factions::Directory()));
            });
        } else if (a_command == "guild") {   // 2.8.4: full Guild Hall page data for one faction id
            if (a_arg.empty() || a_arg.size() > 64) return;
            Util::RunOnGameThread([id = Util::Lower(a_arg)]() {
                if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obGuild", Util::Dump(Factions::Page(id)));
            });
        } else if (a_command == "guildAct") {   // 2.8.4: join/apply/leave/promote/demote/kick/invite/bank/motd/notice/postad
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::Lower(Util::JStr(j, "id"));
                if (id.empty() || id.size() > 64) return;
                Util::RunOnGameThread([j, id]() {
                    const auto msg = Factions::Act(j);
                    if (auto* h = Hosts::Get(); h && g_open.load()) {
                        if (!msg.empty()) h->CallBrowser("obNote", Util::Dump(json(msg)));
                        h->CallBrowser("obGuild", Util::Dump(Factions::Page(id)));
                        h->CallBrowser("obGroups", Util::Dump(Factions::Directory()));
                    }
                });
            } catch (...) {}
        } else if (a_command == "firmSuggest") {   // the model makes one up
            Economy::NameIt("e:you");
            PushFirms();
        } else if (a_command == "firmName") {
            Economy::SetBrand(a_arg);
            PushFirms();
        } else if (a_command == "mind") {   // 2.7.0: {kind: status | about, text}: your own line on your page
            json j;
            try { j = json::parse(a_arg); } catch (...) { return; }
            Minds::Write(Util::JStr(j, "kind"), Util::JStr(j, "text"));
        } else if (a_command == "friend") {   // 2.1.4: SkyBook friends: {act: add | remove | accept | decline, name}
            json j;
            try { j = json::parse(a_arg); } catch (...) { return; }
            const auto act = j.value("act", std::string{}), name = j.value("name", std::string{});
            if (name.empty() || name.size() > 120) return;
            if (act == "add") Friends::Request(name);
            else if (act == "remove") Friends::Remove(name);
            else if (act == "accept" || act == "decline") Friends::Answer(name, act == "accept");
            else return;
            json p = WorldChat::Profile(name);   // the page shows the change at once
            const auto pics = Pictures();
            p["pictures"] = pics.contains(name) ? pics[name] : json::array();
            host->CallBrowser("obProfile", Util::Dump(p));
            Friends::PushPage();
        } else if (a_command == "shop") {
            if (a_arg.empty() || a_arg.size() > 120) return;
            SendShop(a_arg);
            for (const auto& i : WorldChat::Stock(a_arg)) {
                const RE::FormID id = i.value("id", 0u);
                if (Pictures::ItemPicture(id).empty()) Pictures::Item(id, [name = a_arg]() { if (g_open.load()) SendShop(name); });
            }
        } else if (a_command == "people") {
            host->CallBrowser("obPeople", Util::Dump(json{ { "people", WorldChat::People() }, { "pictures", Pictures() } }));
        } else if (a_command == "react") {
            WorldChat::PlayerReacts(a_arg);
        } else if (a_command == "tubePlay") {   // 2.1.0: SkyTube plays a short: its sound, from the start
            if (a_arg.empty() || a_arg.size() > 120) return;
            Util::RunOnGameThread([id = a_arg]() { Shorts::Play(id); });
        } else if (a_command == "tubeStop") {
            Util::RunOnGameThread([]() { Shorts::Stop(); });
        } else if (a_command == "tubeVote") {   // {id, v}: your vote on a short (its rating keeps it on SkyTube)
            try {
                const auto j = json::parse(a_arg);
                const auto id = j.value("id", std::string{});
                const int v = j.value("v", 0);
                if (!id.empty() && id.size() <= 120) Util::RunOnGameThread([id, v]() { Shorts::Vote(id, v); });
            } catch (...) {}
        } else if (a_command == "tubeComment") {   // 2.8.2: {id, text}: comment on a SkyTube short
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id"), text = Util::JStr(j, "text");
                if (!id.empty() && id.size() <= 120) {
                    if (const auto why = Shorts::Comment(id, Util::PlayerName(), text); !why.empty()) host->CallBrowser("obTold", Util::Dump(json{ { "text", why } }));
                }
            } catch (...) {}
        } else if (a_command == "tubeReact") {   // 2.8.2: {id, emoji}: toggle emoji reaction on a SkyTube short
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id"), emoji = Util::JStr(j, "emoji");
                if (!id.empty() && id.size() <= 120 && !emoji.empty() && emoji.size() <= 64) Shorts::React(id, emoji);
            } catch (...) {}
        } else if (a_command == "tubeRate") {   // 2.10.0: {id, stars}: 1.0-5.0 partial-decimal star rating on a short
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id");
                const float stars = j.value("stars", 0.0f);
                if (!id.empty() && id.size() <= 120 && stars >= 1.0f && stars <= 5.0f) {
                    Util::RunOnGameThread([id, stars]() { Shorts::Rate(id, stars); });
                }
            } catch (...) {}
        } else if (a_command == "musicPlay") {   // 2.10.0: SkyTube Music playback
            if (!a_arg.empty() && a_arg.size() <= 120) Util::RunOnGameThread([id = a_arg]() { Shorts::Stop(); Music::Play(id); });
        } else if (a_command == "musicStop") {
            Util::RunOnGameThread([]() { Music::Stop(); });
        } else if (a_command == "musicRate") {
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id");
                const float stars = j.value("stars", 0.0f);
                if (!id.empty() && id.size() <= 120 && stars >= 1.0f && stars <= 5.0f) {
                    Util::RunOnGameThread([id, stars]() { Music::Rate(id, stars); });
                }
            } catch (...) {}
        } else if (a_command == "musicComment") {
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id"), text = Util::JStr(j, "text");
                if (!id.empty() && id.size() <= 120) {
                    if (const auto why = Music::Comment(id, Util::PlayerName(), text); !why.empty()) host->CallBrowser("obTold", Util::Dump(json{ { "text", why } }));
                }
            } catch (...) {}
        } else if (a_command == "musicReact") {
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id"), emoji = Util::JStr(j, "emoji");
                if (!id.empty() && id.size() <= 120 && !emoji.empty() && emoji.size() <= 64) Music::React(id, emoji);
            } catch (...) {}
        } else if (a_command == "musicDrop") {
            Util::RunOnGameThread([host]() {
                const auto msg = Music::DropNow();
                if (host && g_open.load()) host->CallBrowser("obNote", Util::Dump(json(msg)));
            });
        } else if (a_command == "shopMarketList") {   // 2.10.0: list owned Flare cosmetic for swap or undercut Flare-point resale (NO gold!)
            try {
                const auto j = json::parse(a_arg);
                const auto itemId = Util::JStr(j, "itemId"), mode = Util::JStr(j, "mode"), wantId = Util::JStr(j, "wantItemId");
                const int ask = j.value("askPoints", 0);
                Util::RunOnGameThread([itemId, mode, ask, wantId]() {
                    std::string why;
                    const bool ok = Shop::ListMarket({}, itemId, mode, ask, wantId, why);
                    if (auto* h = Hosts::Get(); h && g_open.load()) {
                        h->CallBrowser("obNote", Util::Dump(json(ok ? ("Listed " + why + " on the Flare Market.") : why)));
                    }
                });
            } catch (...) {}
        } else if (a_command == "shopMarketCancel") {
            try {
                const auto j = json::parse(a_arg);
                const auto id = j.value("id", 0u);
                Util::RunOnGameThread([id]() {
                    std::string why;
                    const bool ok = Shop::CancelListing(id, {}, why);
                    if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obNote", Util::Dump(json(ok ? "Listing cancelled." : why)));
                });
            } catch (...) {}
        } else if (a_command == "shopMarketBuy") {
            try {
                const auto j = json::parse(a_arg);
                const auto id = j.value("id", 0u);
                Util::RunOnGameThread([id]() {
                    std::string why;
                    const bool ok = Shop::BuyResale(id, {}, why);
                    if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obNote", Util::Dump(json(ok ? ("Bought " + why + " on the Flare Market!") : why)));
                });
            } catch (...) {}
        } else if (a_command == "shopMarketSwap") {
            try {
                const auto j = json::parse(a_arg);
                const auto id = j.value("id", 0u);
                const auto offerId = Util::JStr(j, "offerItemId");
                Util::RunOnGameThread([id, offerId]() {
                    std::string why;
                    const bool ok = Shop::AcceptSwap(id, {}, offerId, why);
                    if (auto* h = Hosts::Get(); h && g_open.load()) h->CallBrowser("obNote", Util::Dump(json(ok ? ("Swapped! You received " + why + ".") : why)));
                });
            } catch (...) {}
        } else if (a_command == "tubeShare") {   // 2.8.2: {id, type?, text?}: share a SkyTube short directly to chat
            try {
                const auto j = json::parse(a_arg);
                const auto id = Util::JStr(j, "id");
                const auto extra = Util::Trim(Util::JStr(j, "text"));
                if (!id.empty() && id.size() <= 120 && WorldChat::Enabled()) {
                    const std::string link = "http://skyrim.net/skytube/" + id;
                    const std::string msg = extra.empty() ? link : (extra + " " + link);
                    static const std::unordered_set<std::string> kTypes{ "chat", "trade", "lfm", "lfg", "defense", "guild" };
                    auto type = Util::Lower(Util::JStr(j, "type"));
                    if (!kTypes.contains(type)) type = "chat";
                    WorldChat::PlayerSays(Util::Utf8Prefix(msg, 1000), type, {}, 0);
                    host->CallBrowser("obNote", Util::Dump(json("Shared short to World chat.")));
                }
            } catch (...) {}
        } else if (a_command == "share") {   // 2.8.4: {target, url, title?, text?}: share any SkyBook/SkyTube item to chat channels or SkyBook
            try {
                const auto j = json::parse(a_arg);
                const auto target = Util::Lower(Util::JStr(j, "target"));
                const auto url = Util::Trim(Util::JStr(j, "url"));
                const auto title = Util::Trim(Util::JStr(j, "title"));
                const auto extra = Util::Trim(Util::JStr(j, "text"));
                if (url.empty() || url.size() > 360) return;
                const auto urlLow = Util::Lower(url);
                if (!urlLow.starts_with("http://skyrim.net") && !urlLow.starts_with("https://skyrim.net") && !urlLow.starts_with("http://oculory/")) return;
                const std::string chatMsg = extra.empty() ? url : (extra + " " + url);
                if (target == "skybook") {
                    const std::string wallMsg = !extra.empty() ? (extra + " " + url) : (!title.empty() ? ("Shared " + title + " " + url) : ("Shared " + url));
                    Walls::PostOwn(Util::Utf8Prefix(wallMsg, 600));
                    host->CallBrowser("obNote", Util::Dump(json("Shared to your SkyBook page.")));
                } else if (target == "party" || target == "faction") {
                    if (const auto why = Party::Say(target, Util::Utf8Prefix(chatMsg, 1000), {}); !why.empty()) {
                        host->CallBrowser("obNote", Util::Dump(json(why)));
                    } else {
                        host->CallBrowser("obNote", Util::Dump(json(target == "party" ? "Shared to Party chat." : "Shared to Faction chat.")));
                    }
                } else if (target == "draft") {
                    if (UIState::ToBox() || UIState::TryOpen()) host->Call("cbDraft", Util::Dump(json{ { "text", url + " " } }));
                } else {
                    if (!WorldChat::Enabled()) {
                        host->CallBrowser("obNote", Util::Dump(json("World chat is off (Oculory > World chat in the SKSE menu).")));
                        return;
                    }
                    static const std::unordered_set<std::string> kTypes{ "chat", "trade", "lfm", "lfg", "defense", "guild" };
                    const std::string normTarget = (target == "recruit" || target == "recruitment") ? std::string("guild") : target;
                    const std::string type = kTypes.contains(normTarget) ? normTarget : std::string("chat");
                    WorldChat::PlayerSays(Util::Utf8Prefix(chatMsg, 1000), type, {}, 0);
                    const std::string label = type == "chat" ? "World chat" : type == "trade" ? "Trade chat" : type == "lfm" ? "LFM chat" : type == "lfg" ? "LFG chat" : type == "defense" ? "Defense chat" : "Recruitment chat";
                    host->CallBrowser("obNote", Util::Dump(json("Shared to " + label + ".")));
                }
            } catch (...) {}
        } else if (a_command == "linkPreview") {   // 2.8.2: Discord-style site preview inside Oculory browser
            const auto p = Links::Preview(a_arg);
            if (p.is_object() && !p.empty()) host->CallBrowser("obLinkPreview", Util::Dump(p));
        } else if (a_command == "world") {   // {type, text, re, pic?, pics?}: a post or a comment in World
            json j;
            try { j = json::parse(a_arg); } catch (...) { return; }
            if (!WorldChat::Enabled()) {
                host->CallBrowser("obNote", Util::Dump(json("World chat is off (Oculory > World chat in the SKSE menu).")));
                return;
            }
            auto text = Util::Trim(j.value("text", std::string{}));
            const auto validPic = [](const std::string& f) {
                return !f.empty() && (Snap::Owns(f) || Pictures::HasMeme(f) || Eyes::Has(f));
            };
            std::vector<std::string> pics;
            if (const auto arr = j.find("pics"); arr != j.end() && arr->is_array()) {
                for (const auto& it : *arr) {
                    if (pics.size() >= 8) break;
                    if (it.is_string()) {
                        const auto f = it.get<std::string>();
                        if (validPic(f) && std::find(pics.begin(), pics.end(), f) == pics.end()) pics.push_back(f);
                    }
                }
            }
            if (const auto single = Util::JStr(j, "pic"); validPic(single) && std::find(pics.begin(), pics.end(), single) == pics.end()) {
                pics.insert(pics.begin(), single);
            }
            if (text.empty() && pics.empty()) return;
            text = Util::Utf8Prefix(text, 1000);
            static const std::unordered_set<std::string> kTypes{ "chat", "trade", "lfm", "lfg", "defense", "guild" };
            auto type = Util::Lower(j.value("type", std::string("chat")));
            if (type == "recruit" || type == "recruitment") type = "guild";
            if (!kTypes.contains(type)) type = "chat";
            std::uint32_t re = 0;
            if (const auto r = j.find("re"); r != j.end() && r->is_number_unsigned()) re = r->get<std::uint32_t>();
            const std::string firstPic = pics.empty() ? std::string{} : pics.front();
            std::vector<std::string> morePics;
            if (pics.size() > 1) morePics.assign(pics.begin() + 1, pics.end());
            WorldChat::PlayerSays(text, type, firstPic, re, morePics);
            for (const auto& f : pics) Snap::Posted(f);
        } else if (Emojis::Page(a_command, a_arg)) {   // 2.7.1: emojis of your own
        } else if (a_command == "shareimg") {   // 2.6.6: a picture from your PC
            Share::Pick();
        } else if (a_command == "pasteimg") {
            Share::Paste(a_arg == "asked");
        } else if (a_command == "snapdrop") {
            Snap::Drop(a_arg);
        } else if (a_command == "clip") {   // 2.6.6: words selected in the posts, copied
            Typing::Copy(a_arg);
        } else if (a_command == "wcedit") {   // {id, text}
            if (WorldChat::Enabled()) WorldChat::PlayerEdits(a_arg);
        } else if (a_command == "wcdel") {
            WorldChat::PlayerDeletes(a_arg);
        } else if (a_command == "memes") {   // the panel's tabs (cbMemes, cbPhotos)
            Pictures::SendMemes();
        } else if (a_command == "photos") {
            Snap::SendMine();
        } else if (a_command == "selfie" || a_command == "snapquick" || a_command == "snap" || a_command == "filmshort") {
            // The camera sees the game, not this window: it closes first. The picture waits in the chatbox, as always.
            Close();
            Util::Spawn("Oculory camera", [cmd = a_command]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(450));
                Util::RunOnGameThread([cmd]() {
                    if (g_open.load()) return;
                    if (cmd == "selfie") PlayerSelfie::Take();
                    else if (cmd == "snapquick") Snap::Quick();
                    else if (cmd == "snap") Snap::Begin();
                    else Shorts::FilmYours();
                });
            });
        } else if (a_command == "party" || a_command == "faction") {   // {text}: party and faction chat (2.0.0)
            try {
                const auto j = json::parse(a_arg);
                if (const auto why = Party::Say(a_command, j.value("text", std::string{}), j.value("faction", std::string{})); !why.empty()) host->CallBrowser("obNote", Util::Dump(json(why)));   // 2.6.4
            } catch (...) {}
        } else if (a_command == "partycmd") {
            if (!Friends::Command(a_arg) && !Minds::Command(a_arg) && !Party::Command(a_arg)) Chat::System("Unknown party command.");   // 2.6.4: /friend too
        } else if (a_command == "flare") {   // the Flare site (2.0.0): the catalogue, the player's points and items
            const auto you = WorldChat::FlareStatus();
            host->CallBrowser("obFlare", Util::Dump(json{ { "catalog", Shop::Catalog() }, { "state", Shop::State() },
                { "you", { { "tier", you.value("tier", 0) }, { "badges", Flare::PlayerBadges() } } } }));
        } else if (a_command == "flareBuy") {
            if (a_arg.empty() || a_arg.size() > 80) return;
            std::string why;
            const bool ok = Shop::Buy(a_arg, why);
            host->CallBrowser("obNote", Util::Dump(json(ok ? "Bought: " + why + ". You are wearing it now." : why)));
        } else if (a_command == "flareEquip") {   // {kind, id}; id "" takes it off
            try {
                const auto j = json::parse(a_arg);
                Shop::Equip(j.value("kind", std::string{}), j.value("id", std::string{}));
            } catch (...) {}
        } else if (a_command == "draft") {   // 2.5.0: input goes to the box, with a post to answer or a code to write about
            if (UIState::ToBox() || UIState::TryOpen()) host->Call("cbDraft", a_arg);
        } else if (a_command == "chatbox") {   // a profile's Whisper button, 2.7.2: the open key: input goes to the box
            if (!UIState::ToBox() && a_arg != "key") UIState::TryOpen();
        } else if (a_command == "set") {   // its own settings page: {key, value}, these two only
            json j;
            try { j = json::parse(a_arg); } catch (...) { return; }
            const auto key = j.value("key", std::string{});
            if (key == "obKeyMod" && j["value"].is_string()) {
                static const std::unordered_set<std::string> kMods{ "off", "shift", "ctrl", "alt" };
                if (kMods.contains(j["value"].get<std::string>())) Config::Set(key, j["value"]);
            } else if (key == "obPause" && j["value"].is_boolean()) {
                Config::Set(key, j["value"]);
            }
        }
    }
}
