#include "Oculory.h"

#include <regex>

// Oculory browser hyperlinks, Discord-style site previews & NPC link access (2.8.2).
// Parses http://skyrim.net/... (and https://, res://, bare skyrim.net/..., http://oculory/...) links from chat,
// resolves rich preview metadata for the chatbox & browser, and produces concise page summaries so NPCs can open
// and check any linked Oculory page in World chat, party chat, faction chat, and whispers.

namespace Links
{
    namespace
    {
        std::string Slug(const std::string& a_name)
        {
            std::string out;
            bool dash = false;
            for (const unsigned char c : a_name) {
                if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '\'') {
                    out += static_cast<char>(c);
                    dash = false;
                } else if (c >= 'A' && c <= 'Z') {
                    out += static_cast<char>(c - 'A' + 'a');
                    dash = false;
                } else if (!out.empty() && !dash) {
                    out += '-';
                    dash = true;
                }
            }
            while (!out.empty() && out.back() == '-') out.pop_back();
            return out;
        }

        std::string Normalize(std::string a_raw)
        {
            a_raw = Util::Trim(a_raw);
            if (a_raw.size() >= 2 && a_raw.front() == '<' && a_raw.back() == '>') a_raw = a_raw.substr(1, a_raw.size() - 2);
            const auto stripPrefix = [&](const char* p) {
                const auto n = std::strlen(p);
                if (a_raw.size() >= n && Util::Lower(a_raw.substr(0, n)) == p) a_raw.erase(0, n);
            };
            stripPrefix("https://");
            stripPrefix("http://");
            stripPrefix("res://");
            stripPrefix("www.");
            while (!a_raw.empty() && (a_raw.back() == '.' || a_raw.back() == ',' || a_raw.back() == '!' || a_raw.back() == '?' || a_raw.back() == ';' || a_raw.back() == ')' || a_raw.back() == ']'))
                a_raw.pop_back();
            while (a_raw.size() > 1 && a_raw.back() == '/') a_raw.pop_back();
            return a_raw;
        }

        std::string TrimCut(const std::string& a_s, std::size_t a_max)
        {
            const auto s = Util::Trim(a_s);
            return s.size() <= a_max ? s : Util::Utf8Prefix(s, a_max) + "...";
        }

        std::string DurText(float a_secs)
        {
            const int n = std::max(1, static_cast<int>(std::lround(a_secs)));
            return std::format("{}:{:02d}", n / 60, n % 60);
        }

        std::string DecodeQuery(std::string a_q)
        {
            std::string out;
            for (std::size_t i = 0; i < a_q.size(); ++i) {
                if (a_q[i] == '+') { out += ' '; continue; }
                if (a_q[i] == '%' && i + 2 < a_q.size()) {
                    const auto hex = [&](char c) -> int {
                        if (c >= '0' && c <= '9') return c - '0';
                        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                        return -1;
                    };
                    const int hi = hex(a_q[i + 1]), lo = hex(a_q[i + 2]);
                    if (hi >= 0 && lo >= 0) { out += static_cast<char>((hi << 4) | lo); i += 2; continue; }
                }
                out += a_q[i];
            }
            return out;
        }

        json ResolveNormalized(const std::string& a_norm)
        {
            const auto low = Util::Lower(a_norm);
            const std::string fullUrl = "http://" + a_norm;
            json out = {
                { "url", fullUrl },
                { "norm", low },
                { "site", "Skyrim.net" },
                { "color", "#4ec9b0" },
                { "title", "Skyrim.net" },
                { "desc", "The resonance network's front page: news, active talks, quests, and SkyTube highlights." },
                { "thumb", "" },
                { "meta", "" },
                { "kind", "page" },
                { "id", "" },
                { "summary", "Skyrim.net front page (news, active talks, quests, and highlights)." }
            };

            if (low == "skyrim.net" || low == "skyrim.net/") return out;

            if (low == "oculory/settings" || low == "oculory/about") {
                const bool about = low == "oculory/about";
                out["site"] = "Oculory";
                out["color"] = "#6fd6ff";
                out["title"] = about ? "About Oculory" : "Oculory Settings";
                out["desc"] = about ? "About the Oculory browser and resonance relay." : "Browser appearance, theme, and text size settings.";
                out["summary"] = out["title"].get<std::string>() + ": " + out["desc"].get<std::string>();
                return out;
            }

            if (low == "skyrim.net/world" || low.starts_with("skyrim.net/world/")) {
                out["site"] = "World chat";
                out["color"] = "#c9a35a";
                out["title"] = "World chat";
                out["desc"] = "Live channel across Skyrim: World, Trade, Faction, and Party talks.";
                out["summary"] = "Skyrim.net World chat channel.";
                return out;
            }

            // ---- SkyTube --------------------------------------------------------------------------------------------
            if (low == "skyrim.net/skytube" || low.starts_with("skyrim.net/skytube/")) {
                out["site"] = "SkyTube";
                out["color"] = "#ff4d4d";
                const std::string rest = low.size() > 19 ? a_norm.substr(19) : std::string{};
                const std::string restLow = Util::Lower(rest);
                if (restLow.empty() || restLow == "trend" || restLow == "friends" || restLow == "liked") {
                    out["title"] = restLow == "trend" ? "Trending on SkyTube" : restLow == "friends" ? "Friends on SkyTube" : restLow == "liked" ? "Liked shorts on SkyTube" : "SkyTube";
                    out["desc"] = "Short videos filmed across Skyrim on people's resonators.";
                    out["summary"] = out["title"].get<std::string>() + " (" + std::to_string(Shorts::Count()) + " short(s) posted).";
                    return out;
                }
                if (restLow == "music") {
                    out["title"] = "SkyTube Music";
                    out["desc"] = "Original bard songs recorded across Skyrim with vinyl covers and synced lyrics.";
                    out["summary"] = std::format("SkyTube Music ({} song(s) released).", Music::Count());
                    return out;
                }
                if (restLow.starts_with("song/")) {
                    const auto sid = rest.substr(5);
                    if (const auto s = Music::Find(sid); s.is_object() && !s.empty()) {
                        const auto title = Util::JStr(s, "title");
                        const auto who = Util::JStr(s, "who");
                        const auto genre = Util::JStr(s, "genre");
                        const auto place = Util::JStr(s, "place");
                        const float rating = s.value("rating", 0.0f);
                        const int plays = s.value("plays", 0);
                        out["title"] = title + " — " + who;
                        out["meta"] = genre + (rating > 0.0f ? std::format(" · ★ {:.1f}", rating) : std::string{});
                        out["thumb"] = Util::JStr(s, "avatar");
                        out["desc"] = std::format("{} · {} plays{}", genre, plays, place.empty() ? std::string{} : (" · Recorded at " + place));
                        out["summary"] = std::format("SkyTube Music track \"{}\" by {} ({}, {} plays, ★ {:.1f}).", title, who, genre, plays, rating);
                        return out;
                    }
                    out["title"] = "SkyTube Music Track";
                    out["desc"] = "A SkyTube Music song.";
                    out["summary"] = "A SkyTube Music song link.";
                    return out;
                }
                if (restLow.starts_with("search?")) {
                    const auto q = DecodeQuery(rest.substr(7));
                    out["title"] = "SkyTube search: " + q;
                    out["desc"] = "Search results for \"" + q + "\" on SkyTube.";
                    out["summary"] = "SkyTube search page for \"" + q + "\".";
                    return out;
                }
                if (restLow.starts_with("tag/")) {
                    const auto tag = rest.substr(4);
                    out["title"] = "#" + tag + " on SkyTube";
                    out["desc"] = "Shorts tagged #" + tag + ".";
                    out["summary"] = "SkyTube tag page for #" + tag + ".";
                    return out;
                }
                if (restLow.starts_with("@")) {
                    const auto whoSlug = restLow.substr(1);
                    const auto list = Shorts::PageList();
                    std::string creator;
                    int count = 0, views = 0;
                    std::string thumb;
                    for (const auto& s : list) {
                        const auto w = Util::JStr(s, "who");
                        if (Slug(w) != whoSlug) continue;
                        if (creator.empty()) creator = w, thumb = Util::JStr(s, "thumb");
                        ++count;
                        views += s.value("views", 0);
                    }
                    if (!creator.empty()) {
                        out["title"] = creator + " | SkyTube";
                        out["desc"] = std::format("{} short(s) · {} views on SkyTube.", count, views);
                        out["thumb"] = thumb;
                        out["meta"] = creator;
                        out["summary"] = std::format("SkyTube channel of {} ({} short(s), {} total views).", creator, count, views);
                    } else {
                        out["title"] = "@" + rest.substr(1) + " | SkyTube";
                        out["desc"] = "SkyTube creator channel.";
                        out["summary"] = "SkyTube channel @" + rest.substr(1) + ".";
                    }
                    return out;
                }
                // Specific short id
                const auto slash = rest.find('/');
                const auto id = slash == std::string::npos ? rest : rest.substr(0, slash);
                if (const auto s = Shorts::Find(id); s.is_object() && !s.empty()) {
                    const auto title = Util::JStr(s, "title");
                    const auto who = Util::JStr(s, "who");
                    const auto place = Util::JStr(s, "place");
                    const auto line = Util::JStr(s, "line");
                    const int views = s.value("views", 0), likes = s.value("likes", 0);
                    const int ccount = s.contains("comments") && s["comments"].is_array() ? static_cast<int>(s["comments"].size()) : 0;
                    out["kind"] = "short";
                    out["id"] = id;
                    out["title"] = title.empty() ? (who + "'s short") : title;
                    out["thumb"] = Util::JStr(s, "thumb");
                    out["meta"] = std::format("{} · {} · {} views · {} likes{}", who, DurText(s.value("secs", 5.0f)), views, likes, ccount ? std::format(" · {} comments", ccount) : "");
                    std::string desc;
                    if (!line.empty()) desc = "\"" + TrimCut(line, 140) + "\"";
                    if (!place.empty()) desc += (desc.empty() ? "" : " — ") + std::string("Filmed at ") + place;
                    if (desc.empty()) desc = "SkyTube short by " + who + ".";
                    out["desc"] = desc;

                    std::string sum = std::format("SkyTube short by {} titled \"{}\" ({}, {} views, {} likes", who, out["title"].get<std::string>(), DurText(s.value("secs", 5.0f)), views, likes);
                    if (!place.empty()) sum += ", filmed at " + place;
                    sum += ")";
                    if (!line.empty()) sum += ": \"" + TrimCut(line, 180) + "\"";
                    if (s.contains("comments") && s["comments"].is_array() && !s["comments"].empty()) {
                        sum += " Comments: ";
                        int shown = 0;
                        for (const auto& c : s["comments"]) {
                            if (shown++ >= 3) break;
                            if (shown > 1) sum += " / ";
                            sum += Util::JStr(c, "who") + ": " + TrimCut(Util::JStr(c, "text"), 80);
                        }
                    }
                    out["summary"] = sum;
                    return out;
                }
                out["title"] = "SkyTube Short";
                out["desc"] = "A SkyTube short (no longer available or removed).";
                out["summary"] = "A SkyTube short link that is no longer available.";
                return out;
            }

            // ---- Oculory Storefronts (2.9.7) ------------------------------------------------------------------------
            if (low == "skyrim.net/store" || low.starts_with("skyrim.net/store/")) {
                out["site"] = "Oculory Store";
                out["color"] = "#e3bd63";
                const std::string restOrig = a_norm.size() > 17 ? a_norm.substr(17) : std::string{};
                const std::string rest = Util::Lower(restOrig);
                if (rest.empty()) {
                    out["kind"] = "store_dir";
                    out["title"] = "Skyrim Storefronts & Delivery";
                    out["desc"] = "Browse real merchant & business inventories across Skyrim, place courier orders (1–3 day delivery), and track official Oculory receipts.";
                    out["summary"] = "Oculory Storefronts directory & order tracker.";
                    return out;
                }
                const auto p = Store::LookupStorePreview(restOrig);
                const auto title = Util::JStr(p, "title", restOrig + " · Store");
                const auto seller = Util::JStr(p, "seller");
                const auto town = Util::JStr(p, "town", "Skyrim");
                const auto role = Util::JStr(p, "sellerRole", "personal");
                const bool isBiz = p.value("isBusiness", false);
                const int eta = p.value("etaDays", 2);
                const int orders = p.value("orders", 0);
                out["kind"] = "store";
                out["id"] = Util::JStr(p, "slug", rest);
                out["cat"] = Util::JStr(p, "category", "market");
                out["town"] = town;
                out["title"] = title;
                out["meta"] = std::format("{} · {} · Delivery {}d{}", isBiz ? "Business Store" : "Personal / Self-Employed", town, eta, orders ? std::format(" · {} orders", orders) : "");
                out["desc"] = std::format("{} — operated by {} ({}). Order directly from live Skyrim stock with automatic Oculory receipts.",
                    Util::JStr(p, "tagline", "Merchant Storefront"), seller, isBiz ? (role == "owner" ? "Owner" : "Employee") : "Self-Employed");
                out["summary"] = std::format("Oculory Storefront '{}' in {} (by {}, {}, ETA {} day(s)).", title, town, seller, isBiz ? "business" : "personal", eta);
                return out;
            }

            // ---- SkyBook --------------------------------------------------------------------------------------------
            if (low == "skyrim.net/skybook" || low.starts_with("skyrim.net/skybook/")) {
                out["site"] = "SkyBook";
                out["color"] = "#4a8ee8";
                const std::string restOrig = a_norm.size() > 19 ? a_norm.substr(19) : std::string{};
                const std::string rest = Util::Lower(restOrig);
                if (rest.empty()) {
                    out["title"] = "SkyBook Feed";
                    out["desc"] = "Posts, pictures, and updates from people across Skyrim.";
                    out["summary"] = "SkyBook main feed.";
                    return out;
                }
                if (rest == "people") {
                    out["title"] = "People | SkyBook";
                    out["desc"] = "Directory of everyone connected to the resonance network.";
                    out["summary"] = "SkyBook People directory.";
                    return out;
                }
                if (rest == "groups") {
                    out["title"] = "Groups & Guild Halls | SkyBook";
                    out["desc"] = "Guilds, courts, factions, and orders on SkyBook.";
                    out["summary"] = "SkyBook Groups & Guild Halls directory.";
                    return out;
                }
                if (rest.starts_with("groups/")) {
                    const auto gkey = rest.substr(7);
                    static const std::unordered_map<std::string, std::pair<std::string, std::string>> kCircles = {
                        { "court", { "Courts & Jarls", "Skyrim's Jarls, stewards, housecarls, and hold courts." } },
                        { "faction", { "Guilds & Orders", "Members of Skyrim's guilds, factions, and martial orders." } },
                        { "legend", { "Legends of Skyrim", "Renowned heroes, champions, and storied figures across the holds." } },
                        { "trader", { "Merchants & Crafters", "Shopkeepers, blacksmiths, alchemists, innkeepers, and traders." } },
                        { "hold", { "Townsfolk & Citizens", "Residents, farmers, miners, and citizens across the nine holds." } },
                        { "follower", { "Companions & Followers", "Sworn allies, sellswords, and travelling companions." } }
                    };
                    const auto it = kCircles.find(gkey);
                    out["kind"] = "groups";
                    out["id"] = gkey;
                    out["title"] = (it != kCircles.end() ? it->second.first : gkey) + std::string(" · SkyBook Group");
                    out["desc"] = it != kCircles.end() ? it->second.second : ("People of the " + gkey + " circle on SkyBook.");
                    out["summary"] = "SkyBook group directory for " + out["title"].get<std::string>() + ".";
                    return out;
                }
                if (rest.starts_with("group/")) {
                    const auto tail = rest.substr(6);
                    const auto sl = tail.find('/');
                    const auto gid = sl == std::string::npos ? tail : tail.substr(0, sl);
                    const auto catalog = Flare::BadgeCatalog();
                    if (catalog.is_object() && catalog.contains(gid)) {
                        const auto& info = catalog[gid];
                        const auto nm = Util::JStr(info, "label", gid);
                        const auto col = Util::JStr(info, "color", "#4a8ee8");
                        const auto page = Factions::Page(gid);
                        const auto hq = Util::JStr(page, "hq");
                        const auto leader = Util::JStr(page, "leader");
                        const auto desc = Util::JStr(page, "desc");
                        const int members = page.value("memberCount", 0);
                        const bool openR = page.value("openRecruit", false);
                        out["color"] = col;
                        out["kind"] = "group";
                        out["id"] = gid;
                        out["badge"] = gid;
                        out["tag"] = Util::JStr(info, "tag", gid);
                        out["hq"] = hq;
                        out["leader"] = leader;
                        out["members"] = members;
                        out["openRecruit"] = openR;
                        out["title"] = nm + " · Guild Hall";
                        out["meta"] = std::format("{} members{}{}{}", members, leader.empty() ? "" : " · Leader: " + leader, hq.empty() ? "" : " · " + hq, openR ? " · Recruiting" : "");
                        out["desc"] = TrimCut(desc.empty() ? ("Guild Hall, roster, recruitment, and shared bank for " + nm + " on SkyBook.") : desc, 160);
                        out["summary"] = std::format("SkyBook Guild Hall for {} ({} members, HQ: {}, {}).", nm, members, hq.empty() ? "Skyrim" : hq, openR ? "open recruitment" : "invite-only");
                        return out;
                    }
                }
                if (rest == "businesses") {
                    out["title"] = "Businesses | SkyBook";
                    out["desc"] = "Merchants, inns, smithies, and enterprises across Skyrim.";
                    out["summary"] = "SkyBook Businesses directory.";
                    return out;
                }
                if (rest.starts_with("business/")) {
                    const auto bslug = rest.substr(9);
                    for (const auto& f : Economy::Businesses()) {
                        const auto nm = Util::JStr(f, "name");
                        if (Slug(nm) != bslug && Util::JStr(f, "slug") != bslug) continue;
                        const auto owner = Util::JStr(f, "owner");
                        const auto town = Util::JStr(f, "town");
                        const auto cat = Util::JStr(f, "category");
                        const auto tag = Util::JStr(f, "tagline", "Skyrim Business");
                        const auto desc = Util::JStr(f, "desc");
                        const int staffN = f.contains("staff") && f["staff"].is_array() ? static_cast<int>(f["staff"].size()) : 0;
                        out["kind"] = "business";
                        out["id"] = bslug;
                        out["cat"] = cat;
                        out["town"] = town;
                        out["owner"] = owner;
                        out["staff"] = staffN;
                        out["tagline"] = tag;
                        out["color"] = cat == "forge" ? "#e09142" : cat == "inn" ? "#d49a4e" : cat == "alchemy" ? "#65c985" : cat == "arcane" ? "#79a8f2" : cat == "court" ? "#c9a35a" : "#4a8ee8";
                        out["title"] = nm + " · " + tag;
                        out["meta"] = std::format("{}{}{}", town.empty() ? "Skyrim" : town, owner.empty() ? "" : " · " + owner, staffN ? std::format(" · {} staff", staffN) : "");
                        out["desc"] = TrimCut(desc.empty() ? ("Business on SkyBook" + (town.empty() ? "" : " in " + town) + ".") : desc, 160);
                        out["summary"] = std::format("SkyBook business \"{}\" ({}, owner: {}, location: {}).", nm, tag, owner.empty() ? "local" : owner, town.empty() ? "Skyrim" : town);
                        return out;
                    }
                    out["title"] = "Business | SkyBook";
                    out["desc"] = "A Skyrim business page on SkyBook.";
                    out["summary"] = "A SkyBook business page.";
                    return out;
                }
                // Direct SkyBook post: /skybook/post/<id>[/<picIdx>]
                if (rest.starts_with("post/")) {
                    const auto tail = rest.substr(5);
                    const auto sl = tail.find('/');
                    const auto idStr = sl == std::string::npos ? tail : tail.substr(0, sl);
                    std::uint32_t postId = 0;
                    try { postId = static_cast<std::uint32_t>(std::stoul(idStr)); } catch (...) {}
                    if (postId) {
                        if (const auto post = WorldChat::PostById(postId)) {
                            const std::string who = post->player ? Util::PlayerName() : (post->who.empty() ? "The Network" : post->who);
                            const std::string typeLbl = post->type.empty() ? "Chat" : post->type;
                            std::string picDesc;
                            if (!post->pic.empty()) {
                                picDesc = Eyes::Describe(post->pic);
                                if (picDesc.empty()) picDesc = Pictures::Describe(post->pic);
                            }
                            out["kind"] = "post";
                            out["id"] = std::to_string(postId);
                            out["title"] = who + " on SkyBook";
                            out["meta"] = std::format("{} · {} likes{}", typeLbl, post->likes, post->boosts ? std::format(" · {} hype", post->boosts) : "");
                            if (!post->text.empty()) out["desc"] = TrimCut(post->text, 160);
                            else if (!picDesc.empty()) out["desc"] = TrimCut(picDesc, 160);
                            else out["desc"] = post->pic.empty() ? ("SkyBook post by " + who + ".") : ("Picture posted by " + who + ".");
                            if (!post->pic.empty()) out["thumb"] = "pictures/" + post->pic;
                            else if (const auto av = Pictures::AvatarOf(who); !av.empty()) out["thumb"] = av;

                            std::string sum = std::format("SkyBook post #{} by {} ({}, {} likes)", postId, who, typeLbl, post->likes);
                            if (!post->text.empty()) sum += ": \"" + TrimCut(post->text, 180) + "\"";
                            if (!picDesc.empty()) sum += " [Picture: " + TrimCut(picDesc, 180) + "]";
                            out["summary"] = sum;
                            return out;
                        }
                    }
                    out["kind"] = "post";
                    out["title"] = "SkyBook Post";
                    out["desc"] = "A post on SkyBook (no longer in the recent log).";
                    out["summary"] = "A SkyBook post link that is no longer in the recent log.";
                    return out;
                }
                // Profile or direct profile photo/upload: /skybook/<slug>[/<sec> | /photo/<idOrFile>]
                const auto slash = rest.find('/');
                const auto pslug = slash == std::string::npos ? rest : rest.substr(0, slash);
                const auto sec = slash == std::string::npos ? std::string{} : rest.substr(slash + 1);
                const auto secOrig = slash == std::string::npos ? std::string{} : restOrig.substr(slash + 1);
                std::string target;
                if (pslug == "me") {
                    target = Util::PlayerName();
                } else {
                    for (const auto& p : WorldChat::People()) {
                        const auto nm = Util::JStr(p, "name");
                        if (Slug(nm) == pslug) { target = nm; break; }
                    }
                }
                // Direct upload/photo: /skybook/<slug>/photo/<idOrFile>
                if (!target.empty() && sec.starts_with("photo/")) {
                    const std::string wantRaw = DecodeQuery(secOrig.substr(6));
                    const std::string wantLow = Util::Lower(wantRaw);
                    auto matchKey = [&](const std::string& id, const std::string& file) {
                        if (!id.empty() && Util::Lower(id) == wantLow) return true;
                        if (!file.empty()) {
                            const auto fl = Util::Lower(file);
                            if (fl == wantLow) return true;
                            const auto slPos = fl.rfind('/');
                            if (slPos != std::string::npos && fl.substr(slPos + 1) == wantLow) return true;
                        }
                        return false;
                    };
                    auto kindNice = [](const std::string& k) -> std::string {
                        if (k == "selfie") return "Selfie";
                        if (k == "photo") return "Photo";
                        if (k == "eye") return "What their eyes caught";
                        if (k == "portrait") return "Portrait";
                        if (k == "meme") return "Meme";
                        if (k == "snip") return "Snip";
                        return "Picture";
                    };
                    std::string mFile, mKind, mDesc, mPlace, mOf, mId;
                    // 1. Eyes (NPC selfies, photos, eye shots)
                    for (const auto& [nm, list] : Eyes::List()) {
                        if (Util::Lower(nm) != Util::Lower(target)) continue;
                        for (const auto& e : list) {
                            if (matchKey(e.id, e.file)) {
                                mFile = e.file;
                                mKind = e.selfie ? "Selfie" : (e.photo ? "Photo" : "What their eyes caught");
                                mDesc = e.description;
                                mPlace = e.place;
                                mOf = e.subject;
                                mId = e.id.empty() ? e.file : e.id;
                                break;
                            }
                        }
                        if (!mFile.empty()) break;
                    }
                    // 2. Pictures (Phantasm portraits, memes)
                    if (mFile.empty()) {
                        for (const auto& p : Pictures::Of(target)) {
                            if (matchKey(p.id, p.file)) {
                                mFile = p.file;
                                mKind = kindNice(p.id);
                                mDesc = p.description;
                                mId = p.id.empty() ? p.file : p.id;
                                break;
                            }
                        }
                    }
                    // 3. Player SkyBook uploads
                    if (mFile.empty() && pslug == "me") {
                        if (const auto mine = Snap::SkyBookUploads(); mine.is_array()) {
                            for (const auto& item : mine) {
                                const auto f = Util::JStr(item, "f"), id = Util::JStr(item, "id");
                                if (matchKey(id, f)) {
                                    mFile = f;
                                    mKind = kindNice(Util::JStr(item, "k"));
                                    mDesc = Util::JStr(item, "d");
                                    mPlace = Util::JStr(item, "at");
                                    mOf = Util::JStr(item, "of");
                                    mId = id.empty() ? f : id;
                                    break;
                                }
                            }
                        }
                    }
                    // 4. Wall pictures
                    if (mFile.empty()) {
                        if (const auto wall = Walls::Page(pslug == "me" ? std::string{} : target); wall.is_array()) {
                            for (const auto& w : wall) {
                                const auto f = Util::JStr(w, "pic");
                                if (!f.empty() && matchKey("", f)) {
                                    mFile = f;
                                    mKind = "Upload";
                                    mDesc = Util::JStr(w, "text");
                                    mId = f;
                                    break;
                                }
                            }
                        }
                    }
                    out["kind"] = "photo";
                    if (!mFile.empty()) {
                        out["id"] = mId;
                        out["title"] = target + " · " + mKind;
                        std::string meta = "SkyBook";
                        if (!mPlace.empty()) meta += " · " + mPlace;
                        if (!mOf.empty()) meta += " · of " + mOf;
                        out["meta"] = meta;
                        out["desc"] = TrimCut(mDesc.empty() ? (target + "'s " + Util::Lower(mKind) + " on SkyBook.") : mDesc, 160);
                        out["thumb"] = "pictures/" + mFile;
                        std::string sum = std::format("SkyBook {} uploaded by {}", Util::Lower(mKind), target);
                        if (!mPlace.empty()) sum += " at " + mPlace;
                        if (!mOf.empty()) sum += " (of " + mOf + ")";
                        if (!mDesc.empty()) sum += ": " + TrimCut(mDesc, 220);
                        else sum += ".";
                        out["summary"] = sum;
                        return out;
                    }
                    out["title"] = target + " · Picture | SkyBook";
                    out["desc"] = "An uploaded picture on " + target + "'s SkyBook page.";
                    out["summary"] = "A SkyBook picture link on " + target + "'s page.";
                    return out;
                }
                if (!target.empty()) {
                    const auto prof = WorldChat::Profile(target);
                    const auto role = Util::JStr(prof, "role");
                    const auto tier = Util::JStr(prof, "tierName");
                    const auto status = Util::JStr(prof, "status");
                    const auto about = Util::JStr(prof, "about");
                    out["kind"] = "profile";
                    out["title"] = target + (sec.empty() || sec == "posts" ? " | SkyBook" : " (" + sec + ") | SkyBook");
                    out["meta"] = tier.empty() ? role : (role.empty() ? tier : role + " · " + tier);
                    std::string desc = !status.empty() ? status : !about.empty() ? about : role;
                    if (desc.empty()) desc = target + "'s profile on SkyBook.";
                    out["desc"] = TrimCut(desc, 160);
                    if (const auto av = Pictures::AvatarOf(target, role); !av.empty()) out["thumb"] = av;

                    std::string sum = std::format("SkyBook profile of {}", target);
                    if (!role.empty()) sum += " (" + role + ")";
                    if (!tier.empty()) sum += ", flare tier: " + tier;
                    if (!status.empty()) sum += ", status: \"" + TrimCut(status, 120) + "\"";
                    if (!about.empty()) sum += ", bio: \"" + TrimCut(about, 120) + "\"";
                    if (prof.contains("posts") && prof["posts"].is_array() && !prof["posts"].empty()) {
                        const auto latest = Util::JStr(prof["posts"][0], "text");
                        if (!latest.empty()) sum += ". Latest post: \"" + TrimCut(latest, 120) + "\"";
                    }
                    out["summary"] = sum;
                    return out;
                }
                out["title"] = "SkyBook Profile";
                out["desc"] = "Profile page on SkyBook.";
                out["summary"] = "A SkyBook profile page.";
                return out;
            }

            // ---- Hall of Echoes -------------------------------------------------------------------------------------
            if (low == "skyrim.net/hall" || low.starts_with("skyrim.net/hall/")) {
                out["site"] = "The Hall of Echoes";
                out["color"] = "#f0c674";
                const std::string rest = low.size() > 16 ? low.substr(16) : std::string{};
                if (!rest.empty()) {
                    std::string digits = rest;
                    if (!digits.empty() && digits.front() == 'h') digits.erase(digits.begin());
                    const auto codes = Hall::Codes();
                    if (codes.is_object() && codes.contains(digits)) {
                        const auto& c = codes[digits];
                        const auto who = Util::JStr(c, "who");
                        const auto name = Util::JStr(c, "name");
                        const auto host = Util::JStr(c, "host");
                        const auto text = Util::JStr(c, "text");
                        const auto pic = Util::JStr(c, "pic");
                        const int likes = c.value("likes", 0);
                        out["kind"] = "hall";
                        out["id"] = digits;
                        out["title"] = "H" + digits + " · " + name;
                        out["meta"] = std::format("Won by {} · Chosen by {} · {} likes", who, host, likes);
                        out["desc"] = text.empty() ? ("Winning entry in the Hall of Echoes by " + who + ".") : ("\"" + TrimCut(text, 150) + "\"");
                        if (!pic.empty()) out["thumb"] = "pictures/" + pic;
                        out["summary"] = std::format("Hall of Echoes entry H{} ({}), won by {} (chosen by {}, {} likes){}.", digits, name, who, host, likes, text.empty() ? "" : ": \"" + TrimCut(text, 150) + "\"");
                        return out;
                    }
                }
                out["title"] = "The Hall of Echoes";
                out["desc"] = "Past challenge and contest winners chosen by Skyrim's hosts.";
                out["summary"] = "The Hall of Echoes (archive of challenge winners).";
                return out;
            }

            // ---- Oculory Jobs, Contracts & Services -----------------------------------------------------------------
            if (low == "skyrim.net/jobs" || low.starts_with("skyrim.net/jobs/")) {
                out["site"] = "Oculory Jobs & Services";
                out["color"] = "#7fe38a";
                const std::string tail = low.size() > 16 ? low.substr(16) : std::string{};
                if (tail.empty()) {
                    out["title"] = "Jobs, Contracts & Services | Skyrim.net";
                    out["desc"] = "Open employment contracts, self-employed freelancers, and custom smithing, alchemy, enchanting, spell & training orders across Skyrim.";
                    out["summary"] = "Oculory Jobs & Services Exchange.";
                    return out;
                }
                if (tail.starts_with("service/")) {
                    const auto sv = Jobs::LookupService(tail.substr(8));
                    if (sv.is_object() && !sv.empty()) {
                        out["kind"] = "service";
                        out["title"] = Util::JStr(sv, "provider") + " · " + Util::JStr(sv, "headline");
                        out["meta"] = std::format("{} · from {}g", Util::JStr(sv, "town", "Skyrim"), sv.value("basePrice", 50));
                        out["desc"] = TrimCut(Util::JStr(sv, "detail"), 160);
                        out["summary"] = std::format("Oculory Service by {} ({}): {}.", Util::JStr(sv, "provider"), Util::JStr(sv, "category"), Util::JStr(sv, "headline"));
                        return out;
                    }
                }
                std::uint32_t vid = 0;
                try { vid = static_cast<std::uint32_t>(std::stoul(tail)); } catch (...) {}
                if (vid) {
                    const auto v = Jobs::LookupVacancy(vid);
                    if (v.is_object() && !v.empty()) {
                        const auto ct = Util::JStr(v, "contractType", "permanent");
                        out["kind"] = "job";
                        out["title"] = Util::JStr(v, "title") + " — " + Util::JStr(v, "employer");
                        out["meta"] = std::format("{} · {}g/day · {}{}", ct, v.value("pay", 50), Util::JStr(v, "town", "Skyrim"), v.value("open", true) ? " · Open" : " · Filled");
                        out["desc"] = TrimCut(Util::JStr(v, "desc"), 160);
                        out["summary"] = std::format("Oculory Job #{} at {}: {} ({}, {}g/day).", vid, Util::JStr(v, "employer"), Util::JStr(v, "title"), ct, v.value("pay", 50));
                        return out;
                    }
                }
                out["title"] = "Job Listing | Oculory Jobs";
                out["desc"] = "Employment contract or service listing on Oculory Jobs.";
                out["summary"] = "Oculory Jobs listing.";
                return out;
            }

            // ---- Lexicon --------------------------------------------------------------------------------------------
            if (low == "skyrim.net/lexicon" || low.starts_with("skyrim.net/lexicon/")) {
                out["site"] = "The Lexicon";
                out["color"] = "#c9a35a";
                const std::string slug = low.size() > 19 ? low.substr(19) : std::string{};
                if (!slug.empty()) {
                    const auto e = Lexicon::Entry(slug);
                    if (e.is_object() && e.contains("title")) {
                        const auto title = Util::JStr(e, "title");
                        const auto text = Util::JStr(e, "text");
                        out["title"] = title + " | The Lexicon";
                        out["meta"] = Util::JStr(e, "chapter");
                        out["desc"] = TrimCut(text, 160);
                        out["summary"] = std::format("Lexicon entry \"{}\": {}", title, TrimCut(text, 220));
                        return out;
                    }
                }
                out["title"] = "The Lexicon";
                out["desc"] = "Oculory's guide to the resonance network, rules, and sites.";
                out["summary"] = "The Lexicon (guide to the resonance network).";
                return out;
            }

            // ---- Quests and challenges ------------------------------------------------------------------------------
            if (low == "skyrim.net/quests" || low.starts_with("skyrim.net/quests/")) {
                out["site"] = "Quests and challenges";
                out["color"] = "#f0c674";
                const std::string key = low.size() > 18 ? a_norm.substr(18) : std::string{};
                if (!key.empty()) {
                    const auto keyLow = Util::Lower(key);
                    const auto open = Contests::Open();
                    if (open.is_array()) {
                        for (const auto& q : open) {
                            if (Util::Lower(Util::JStr(q, "key")) != keyLow) continue;
                            const auto name = Util::JStr(q, "name");
                            const auto host = Util::JStr(q, "host");
                            const auto what = Util::JStr(q, "what");
                            const auto reward = Util::JStr(q, "reward");
                            out["kind"] = "quest";
                            out["title"] = name + " | Quests & Challenges";
                            out["meta"] = "Hosted by " + host + (reward.empty() ? "" : " · " + reward);
                            out["desc"] = TrimCut(what, 160);
                            out["summary"] = std::format("Quest/challenge \"{}\" hosted by {}: {} ({}).", name, host, what, reward);
                            return out;
                        }
                    }
                    // Fallback: check full Page() for rivals/riddle/hidden/most/recently-ended quests & challenges
                    const auto page = Contests::Page();
                    for (const char* arrKey : { "quests", "contests" }) {
                        if (!page.contains(arrKey) || !page[arrKey].is_array()) continue;
                        for (const auto& q : page[arrKey]) {
                            if (Util::Lower(Util::JStr(q, "key")) != keyLow && Util::Lower(Util::JStr(q, "id")) != keyLow) continue;
                            const auto name = Util::JStr(q, "name");
                            const auto host = Util::JStr(q, "host");
                            const auto what = Util::JStr(q, "what");
                            const int pts = q.value("points", 0);
                            out["kind"] = "quest";
                            out["title"] = name + " | Quests & Challenges";
                            out["meta"] = std::format("Hosted by {}{}", host, pts ? std::format(" · +{} Flare pts", pts) : std::string{});
                            out["desc"] = TrimCut(what, 160);
                            out["summary"] = std::format("Quest/challenge \"{}\" hosted by {}: {}.", name, host, what);
                            return out;
                        }
                    }
                }
                const auto st = Contests::Status();
                out["title"] = "Quests and challenges";
                out["desc"] = st.empty() ? "Daily and weekly quests, challenges, and events set by the hosts." : TrimCut(st, 160);
                out["summary"] = st.empty() ? "Quests and challenges page (no active contests)." : "Quests and challenges: " + TrimCut(st, 240);
                return out;
            }

            // ---- Resolution Center (2.9.0) --------------------------------------------------------------------------
            if (low == "skyrim.net/cases" || low.starts_with("skyrim.net/cases/")) {
                out["site"] = "Resolution Center";
                out["color"] = "#e8a856";
                const std::string rest = low.size() > 17 ? low.substr(17) : std::string{};
                if (!rest.empty()) {
                    const auto cid = static_cast<std::uint32_t>(std::strtoul(rest.c_str(), nullptr, 10));
                    if (cid) {
                        if (const auto c = Moderators::CasePreview(cid); c.is_object() && !c.empty()) {
                            const auto title = Util::JStr(c, "title", "Moderation Case");
                            const auto god = Util::JStr(c, "god");
                            const auto status = Util::JStr(c, "status");
                            const auto verdict = Util::JStr(c, "verdict");
                            const auto summary = Util::JStr(c, "summary");
                            const bool sealed = c.value("sealed", false);
                            out["kind"] = "case";
                            out["id"] = std::to_string(cid);
                            out["god"] = god;
                            out["status"] = status;
                            out["verdict"] = verdict;
                            out["sealed"] = sealed;
                            out["title"] = std::format("Case #{} · {}", cid, title);
                            out["meta"] = std::format("Presiding: {} · {}", god, status == "closed" ? ("Closed — " + verdict) : (sealed ? "Private Session" : "Open Session"));
                            out["desc"] = !summary.empty() ? TrimCut(summary, 170) : (sealed ? "Private Resolution Center session in progress (sealed until verdict)." : TrimCut(Util::JStr(c, "deed"), 170));
                            out["summary"] = std::format("Resolution Center Case #{} ({}, presiding: {}): {}", cid, title, god, out["desc"].get<std::string>());
                            return out;
                        }
                    }
                }
                out["title"] = "Resolution Center";
                out["desc"] = "Report misconduct, open disputes, summon witnesses, and review moderator rulings across Skyrim.";
                out["summary"] = "Oculory Resolution Center (skyrim.net/cases): active & resolved moderation disputes.";
                return out;
            }

            // ---- Moderators -----------------------------------------------------------------------------------------
            if (low == "skyrim.net/moderators" || low.starts_with("skyrim.net/moderators/")) {
                out["site"] = "The Moderators";
                out["color"] = "#c39bf5";
                const auto today = Moderators::Today();
                const auto d = Util::JStr(today, "divine"), p = Util::JStr(today, "prince");
                out["title"] = "Today's Hosts & Moderators";
                out["meta"] = !d.empty() && !p.empty() ? (d + " & " + p) : "";
                out["desc"] = !d.empty() && !p.empty() ? ("Today's hosts: " + d + " and " + p + ". Every Divine and Daedric Prince moderates World chat.") : "Every Divine and Daedric Prince moderates World chat.";
                out["summary"] = out["desc"].get<std::string>();
                return out;
            }

            // ---- Flare ----------------------------------------------------------------------------------------------
            if (low == "skyrim.net/flare" || low.starts_with("skyrim.net/flare/")) {
                out["site"] = "Flare";
                out["color"] = "#b078ff";
                const std::string sub = low.size() > 17 ? a_norm.substr(17) : std::string{};
                const std::string subLow = Util::Lower(sub);
                if (!subLow.empty()) {
                    const std::string itemId = subLow.starts_with("item/") ? subLow.substr(5) : subLow;
                    const auto cat = Shop::Catalog();
                    if (cat.is_object() && cat.contains("items") && cat["items"].is_array()) {
                        for (const auto& it : cat["items"]) {
                            if (Util::Lower(Util::JStr(it, "id")) != itemId) continue;
                            const auto nm = Util::JStr(it, "name", itemId);
                            const auto kind = Util::JStr(it, "kind");
                            const auto desc = Util::JStr(it, "desc");
                            const int price = it.value("price", 0);
                            const bool earned = !Util::JStr(it, "unlock").empty();
                            out["kind"] = "flare_item";
                            out["id"] = Util::JStr(it, "id");
                            out["title"] = nm + " · Flare Shop";
                            out["meta"] = std::format("{}{}", kind.empty() ? "Cosmetic" : kind, earned ? " · Earned only" : std::format(" · {} Flare pts", price));
                            out["desc"] = TrimCut(desc.empty() ? ("Flare cosmetic item (" + kind + ") on skyrim.net/flare.") : desc, 160);
                            out["summary"] = std::format("Flare Shop item \"{}\" ({}, {}): {}", nm, kind, earned ? "earned only" : std::to_string(price) + " Flare points", desc);
                            return out;
                        }
                    }
                }
                out["title"] = sub.empty() ? "Flare Points Market" : ("Flare · " + sub);
                out["desc"] = "Spend Flare points on name effects, portrait frames, adornments, badges, and backgrounds.";
                out["summary"] = "Flare points market on skyrim.net/flare" + (sub.empty() ? "" : "/" + sub) + ".";
                return out;
            }

            return out;
        }
    }

    std::vector<Match> Extract(const std::string& a_text)
    {
        std::vector<Match> out;
        if (a_text.find("skyrim.net") == std::string::npos && a_text.find("SKYRIM.NET") == std::string::npos &&
            a_text.find("oculory/") == std::string::npos && a_text.find("OCULORY/") == std::string::npos) {
            const auto low = Util::Lower(a_text);
            if (low.find("skyrim.net") == std::string::npos && low.find("oculory/") == std::string::npos) return out;
        }
        static const std::regex kRe(R"RE((<)?(?:(?:https?|res)://)?(?:www\.)?((?:skyrim\.net(?:/[^\s<>)"']*)?)|(?:oculory/(?:settings|about)))(>)?)RE", std::regex::icase);
        std::set<std::string> seen;
        for (std::sregex_iterator it(a_text.begin(), a_text.end(), kRe), end; it != end; ++it) {
            const bool noPrev = (*it)[1].matched && (*it)[3].matched;
            const auto norm = Normalize((*it)[2].str());
            if (norm.empty()) continue;
            const auto key = Util::Lower(norm);
            if (!seen.insert(key).second) continue;
            out.push_back({ "http://" + norm, norm, noPrev });
        }
        return out;
    }

    json Preview(const std::string& a_url)
    {
        const auto norm = Normalize(a_url);
        if (norm.empty()) return json::object();
        return ResolveNormalized(norm);
    }

    json ForPrompt(const std::string& a_text)
    {
        json out = json::array();
        for (const auto& m : Extract(a_text)) {
            if (out.size() >= 4) break;
            const auto p = ResolveNormalized(m.norm);
            out.push_back({
                { "url", Util::JStr(p, "url") },
                { "site", Util::JStr(p, "site") },
                { "title", Util::JStr(p, "title") },
                { "summary", Util::JStr(p, "summary") }
            });
        }
        return out;
    }
}
