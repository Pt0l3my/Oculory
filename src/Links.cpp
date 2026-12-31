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

            // ---- SkyBook --------------------------------------------------------------------------------------------
            if (low == "skyrim.net/skybook" || low.starts_with("skyrim.net/skybook/")) {
                out["site"] = "SkyBook";
                out["color"] = "#4a8ee8";
                const std::string rest = low.size() > 19 ? low.substr(19) : std::string{};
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
                    out["title"] = "Groups | SkyBook";
                    out["desc"] = "Guilds, courts, factions, and legends on SkyBook.";
                    out["summary"] = "SkyBook Groups directory.";
                    return out;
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
                        if (Slug(nm) != bslug) continue;
                        const auto owner = Util::JStr(f, "owner");
                        const auto place = Util::JStr(f, "place");
                        out["title"] = nm + " | SkyBook";
                        out["meta"] = owner.empty() ? place : (owner + (place.empty() ? "" : " · " + place));
                        out["desc"] = TrimCut(Util::JStr(f, "desc").empty() ? ("Business on SkyBook" + (place.empty() ? "" : " in " + place) + ".") : Util::JStr(f, "desc"), 160);
                        out["summary"] = std::format("SkyBook business \"{}\" (owner: {}, location: {}).", nm, owner.empty() ? "unknown" : owner, place.empty() ? "Skyrim" : place);
                        return out;
                    }
                    out["title"] = "Business | SkyBook";
                    out["desc"] = "A Skyrim business page on SkyBook.";
                    out["summary"] = "A SkyBook business page.";
                    return out;
                }
                // Profile: /skybook/<slug>[/<sec>]
                const auto slash = rest.find('/');
                const auto pslug = slash == std::string::npos ? rest : rest.substr(0, slash);
                const auto sec = slash == std::string::npos ? std::string{} : rest.substr(slash + 1);
                std::string target;
                if (pslug == "me") {
                    target = Util::PlayerName();
                } else {
                    for (const auto& p : WorldChat::People()) {
                        const auto nm = Util::JStr(p, "name");
                        if (Slug(nm) == pslug) { target = nm; break; }
                    }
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
                const auto open = Contests::Open();
                if (!key.empty() && open.is_array()) {
                    for (const auto& q : open) {
                        if (Util::Lower(Util::JStr(q, "key")) != Util::Lower(key)) continue;
                        const auto name = Util::JStr(q, "name");
                        const auto host = Util::JStr(q, "host");
                        const auto what = Util::JStr(q, "what");
                        const auto reward = Util::JStr(q, "reward");
                        out["title"] = name + " | Quests & Challenges";
                        out["meta"] = "Hosted by " + host + (reward.empty() ? "" : " · " + reward);
                        out["desc"] = TrimCut(what, 160);
                        out["summary"] = std::format("Quest/challenge \"{}\" hosted by {}: {} ({}).", name, host, what, reward);
                        return out;
                    }
                }
                const auto st = Contests::Status();
                out["title"] = "Quests and challenges";
                out["desc"] = st.empty() ? "Daily and weekly quests, challenges, and events set by the hosts." : TrimCut(st, 160);
                out["summary"] = st.empty() ? "Quests and challenges page (no active contests)." : "Quests and challenges: " + TrimCut(st, 240);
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
                const std::string sub = low.size() > 17 ? low.substr(17) : std::string{};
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
