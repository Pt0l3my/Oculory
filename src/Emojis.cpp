#include "Oculory.h"
#include "EmojiCore.h"
#include "ShareCore.h"
#include "stb/stb_image.h"
#include "PublicAPI.h"

#include <cstring>

// Emojis of your own (2.7.1): a picture from your PC, or one copied, made a small one with a name, what it means and a
// kind. The emoji panel's tab "Yours" adds, changes and deletes them (the chatbox's and the browser's, web/emojis.js).
//  - Kept beside the page's pictures (pictures/emojis: the pictures and emojis.json), for every save. The picture is a new
//    PNG of the pixels alone, no larger than 128 by 128: nothing of the file, its name or its folder is kept, and the log
//    says neither names nor meanings.
//  - Wherever posts are drawn, ":name:" is the picture: in the chatbox, on Oculory's pages, on the device's screens, and as
//    a reaction. Who only reads the words (a memory, a SkyrimNet talk) gets what it means in its place.
//  - The people of the channel use them too (wcOwnEmojis): their prompt lists them with what they mean.
//  - What it means may be left out: SkyrimNet's vision row looks at the picture then, or when "Suggest" is clicked.
//  - 2.8.0, many at once: pictures, whole folders, .zip and .7z files, dropped on the game's window, chosen or pasted
//    (Share.cpp reads them). They wait in the tab, to be looked through, named and unticked, and only what is taken then is
//    kept. A drawing you have already is known by its looks (EmojiCore::Same). What they mean is asked in the background, six
//    to a request, on one sheet with numbers.

namespace
{
    using EmojiCore::Own;
    constexpr auto kPrompt = "oculory_describe_emoji";

    // Taken by itself or under WorldChat's lock, and nothing else is called while it is held.
    std::mutex g_mx;
    std::vector<Own> g_all;
    bool g_loaded = false;
    std::uint32_t g_signs = 0;
    std::atomic<std::uint32_t> g_version{ 1 };
    std::string g_draft;                        // the picture just chosen, waiting for its name
    std::vector<std::uint8_t> g_draftLook;      // the same, larger, for the vision model
    std::unordered_set<std::string> g_looking;  // files it is being asked about
    // 2.8.0: many at once. Those read and not yet taken or left, and the vision model's queue: the files whose meaning it is
    // to say, how often each was asked about, those whose kind it says too.
    struct One
    {
        std::string file, code, have;           // have: the name of the one you have that looks the same
        int w = 0, h = 0;
        EmojiCore::Print print;
    };
    std::vector<One> g_many;
    std::atomic<bool> g_reading{ false }, g_stop{ false };
    int g_twice = 0, g_blank = 0, g_over = 0;   // left out while reading: the same drawing again, nothing to be seen, no room
    std::unordered_map<std::string, EmojiCore::Print> g_prints;   // of those you have: the reading thread's alone
    std::chrono::steady_clock::time_point g_told{};
    std::deque<std::string> g_ask;
    std::unordered_map<std::string, int> g_tries;
    std::unordered_set<std::string> g_sort;
    bool g_askingMany = false;
    int g_refused = 0;                          // requests in a row that came to nothing

    std::filesystem::path Folder() { return Pictures::FolderFs() / L"emojis"; }
    std::filesystem::path PathOf(const std::string& a_file) { return Folder() / std::filesystem::path(a_file); }

    void Load()   // g_mx held
    {
        if (g_loaded) return;
        g_loaded = true;
        try {
            std::ifstream in(Folder() / L"emojis.json", std::ios::binary);
            if (!in) return;
            g_all = EmojiCore::Read(json::parse(in));
            std::error_code ec;
            std::erase_if(g_all, [&](const Own& e) { return !std::filesystem::is_regular_file(PathOf(e.file), ec); });
            g_signs = static_cast<std::uint32_t>(g_all.size());
            for (std::uint32_t i = 0; i < g_signs; ++i) g_all[i].sign = i;
            logger::info("Emojis: {} of your own", g_all.size());
        } catch (const std::exception& e) {
            std::error_code ec;
            std::filesystem::copy_file(Folder() / L"emojis.json", Folder() / L"emojis_unread.json", std::filesystem::copy_options::overwrite_existing, ec);
            logger::warn("Emojis: emojis.json can't be read ({}): a new list is begun, the old one is kept as emojis_unread.json", e.what());
        }
    }
    bool Keep()   // g_mx held
    {
        const auto text = EmojiCore::Write(g_all).dump(1, ' ', false, json::error_handler_t::replace);
        ++g_version;
        return Screen::Write(Folder() / L"emojis.json", { text.begin(), text.end() });
    }

    void Send(const char* a_fn, const json& a_what)   // to every page: the one that asked takes it
    {
        if (auto* host = Hosts::Get()) host->Call(a_fn, Util::Dump(a_what));
    }
    void Say(const std::string& a_why) { Send("cbEmojiDraft", { { "why", a_why } }); }

    std::vector<std::uint8_t> LookOf(const std::string& a_file)   // a JPEG for the vision model: one kept already
    {
        std::vector<std::uint8_t> bytes;
        {
            std::ifstream in(PathOf(a_file), std::ios::binary);
            if (!in) return {};
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        int w = 0, h = 0, n = 0;
        auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4);
        if (!px) return {};
        std::vector<std::uint8_t> rgba(px, px + static_cast<std::size_t>(w) * h * 4);
        stbi_image_free(px);
        for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
            for (int c = 0; c < 3; ++c) rgba[i + c] = static_cast<std::uint8_t>((rgba[i + c] * rgba[i + 3] + 127) / 255);
        }
        ShareCore::Ground(rgba);
        // four times as large: models see little in 128 by 128
        std::vector<std::uint8_t> big(static_cast<std::size_t>(w) * h * 16 * 4);
        for (int y = 0; y < h * 4; ++y) {
            for (int x = 0; x < w * 4; ++x) std::memcpy(&big[(static_cast<std::size_t>(y) * w * 4 + x) * 4], &rgba[(static_cast<std::size_t>(y / 4) * w + x / 4) * 4], 4);
        }
        return Pictures::Jpeg(big.data(), w * 4, h * 4, 88);
    }

    // SkyrimNet's vision row says what an emoji's picture shows and stands for. a_done: what it said, or why it did not. Its
    // answer comes on a thread of SkyrimNet's.
    void Look(const std::string& a_file, std::function<void(const EmojiCore::Look&, const std::string&)> a_done)
    {
        const auto fail = [&](const char* a_why) { a_done({}, a_why); };
        if (!SkyNet::Available() || !PublicSendCustomPromptToLLM || !PublicGetVersion || PublicGetVersion() < 8) return fail("SkyrimNet isn't running");
        std::vector<std::uint8_t> jpg;
        {
            std::scoped_lock lock(g_mx);
            if (g_looking.contains(a_file)) return;   // asked already: that answer comes
            if (a_file == g_draft) jpg = g_draftLook;
        }
        if (jpg.empty()) jpg = LookOf(a_file);
        if (jpg.empty()) return fail("the picture is gone");
        {
            std::scoped_lock lock(g_mx);
            g_looking.insert(a_file);
        }
        const auto rowValue = Config::Get("wcVisionRow");
        auto row = rowValue.is_string() ? Util::Trim(rowValue.get<std::string>()) : std::string{};
        if (row.empty()) row = "vision";
        const json ctx = { { "imageDataUrl", "data:image/jpeg;base64," + Screen::Base64Of(jpg) }, { "nsfw", Config::Get("wcNsfw").is_boolean() && Config::Get("wcNsfw").get<bool>() } };
        logger::info("Emojis: asking SkyrimNet's '{}' row what one of yours shows ({} KB)", row, jpg.size() / 1024);
        const bool queued = PublicSendCustomPromptToLLM(kPrompt, row.c_str(), Util::Dump(ctx).c_str(), [a_file, a_done](const char* a_response, int a_success) {
            Util::Safely("Emojis: the vision row's answer", [&] {
                {
                    std::scoped_lock lock(g_mx);
                    g_looking.erase(a_file);
                }
                const auto got = a_success ? EmojiCore::Answer(a_response ? a_response : "") : EmojiCore::Look{};
                if (got.meaning.empty()) logger::warn("Emojis: no answer to use from the vision row");
                a_done(got, got.meaning.empty() ? "the vision model gave no answer" : "");
            });
        });
        if (!queued) {
            {
                std::scoped_lock lock(g_mx);
                g_looking.erase(a_file);
            }
            fail("SkyrimNet would not take the request");
        }
    }

    // One kept without a meaning gets the model's, if it has none by then.
    void FillIn(const std::string& a_file)
    {
        Look(a_file, [a_file](const EmojiCore::Look& a_look, const std::string&) {
            if (a_look.meaning.empty()) return;
            {
                std::scoped_lock lock(g_mx);
                const auto it = std::find_if(g_all.begin(), g_all.end(), [&](const Own& e) { return e.file == a_file; });
                if (it == g_all.end() || !it->meaning.empty()) return;
                it->meaning = a_look.meaning;
                Keep();
            }
            Emojis::Push();
        });
    }

    // 2.8.0: what many mean, six to a request, one request after the other. Any thread.
    std::optional<EmojiCore::Pix> PixOf(const std::string& a_file)
    {
        std::ifstream in(PathOf(a_file), std::ios::binary);
        const std::vector<char> bytes{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        int w = 0, h = 0, n = 0;
        auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(reinterpret_cast<const std::uint8_t*>(bytes.data()), static_cast<int>(bytes.size()), &w, &h, &n, 4);
        if (!px) return std::nullopt;
        EmojiCore::Pix out{ { px, px + static_cast<std::size_t>(w) * h * 4 }, w, h };
        stbi_image_free(px);
        return out;
    }
    void SayAsking(const std::string& a_why = {})
    {
        std::size_t left = 0;
        {
            std::scoped_lock lock(g_mx);
            if (!a_why.empty()) g_ask.clear(), g_tries.clear(), g_sort.clear(), g_askingMany = false;
            left = g_ask.size();
        }
        Send("cbEmojiAsking", { { "left", left }, { "why", a_why } });
    }
    void AskNext()
    {
        std::vector<std::string> files;
        {
            std::scoped_lock lock(g_mx);
            while (!g_ask.empty() && files.size() < static_cast<std::size_t>(EmojiCore::kOnSheet)) {
                const auto file = g_ask.front();
                g_ask.pop_front();
                const auto it = std::find_if(g_all.begin(), g_all.end(), [&](const Own& e) { return e.file == file; });
                if (it != g_all.end() && it->meaning.empty() && !g_looking.contains(file)) files.push_back(file);
            }
            if (files.empty()) g_askingMany = false, g_tries.clear(), g_sort.clear();
        }
        if (files.empty()) return SayAsking();
        if (!SkyNet::Available() || !PublicSendCustomPromptToLLM || !PublicGetVersion || PublicGetVersion() < 8) return SayAsking("SkyrimNet isn't running");
        std::vector<EmojiCore::Pix> pics;
        std::erase_if(files, [&](const std::string& f) {
            auto p = PixOf(f);
            if (p) pics.push_back(std::move(*p));
            return !p;
        });
        if (files.empty()) return AskNext();
        const int n = static_cast<int>(files.size());
        std::vector<std::uint8_t> jpg;
        if (n == 1) jpg = LookOf(files[0]);
        else if (const auto sheet = EmojiCore::Sheet(pics, [](std::vector<std::uint8_t>& a_px) { ShareCore::Ground(a_px); }); !sheet.px.empty()) jpg = Pictures::Jpeg(sheet.px.data(), sheet.w, sheet.h, 88);
        if (jpg.empty()) return SayAsking("the pictures can't be read");
        const auto rowValue = Config::Get("wcVisionRow");
        auto row = rowValue.is_string() ? Util::Trim(rowValue.get<std::string>()) : std::string{};
        if (row.empty()) row = "vision";
        const json ctx = { { "imageDataUrl", "data:image/jpeg;base64," + Screen::Base64Of(jpg) }, { "count", n }, { "nsfw", Config::Get("wcNsfw").is_boolean() && Config::Get("wcNsfw").get<bool>() } };
        logger::info("Emojis: asking SkyrimNet's '{}' row what {} of yours show ({} KB)", row, n, jpg.size() / 1024);
        const bool queued = PublicSendCustomPromptToLLM(kPrompt, row.c_str(), Util::Dump(ctx).c_str(), [files, n](const char* a_response, int a_success) {
            Util::Safely("Emojis: the vision row's answer for several", [&] {
                const auto said = a_success ? EmojiCore::Answers(a_response ? a_response : "", n) : std::vector<EmojiCore::Look>(static_cast<std::size_t>(n));
                int good = 0;
                bool enough = false;
                {
                    std::scoped_lock lock(g_mx);
                    for (std::size_t i = 0; i < files.size() && i < said.size(); ++i) {
                        const auto it = std::find_if(g_all.begin(), g_all.end(), [&](const Own& e) { return e.file == files[i]; });
                        if (it == g_all.end()) continue;
                        if (said[i].meaning.empty()) {
                            if (++g_tries[files[i]] < 2) g_ask.push_back(files[i]);   // once more, with others
                            continue;
                        }
                        ++good;
                        if (it->meaning.empty()) it->meaning = said[i].meaning;
                        if (g_sort.erase(files[i]) && !said[i].kind.empty()) it->kind = said[i].kind;
                    }
                    if (good) Keep();
                    g_refused = good ? 0 : g_refused + 1;
                    enough = g_refused >= 3;
                }
                if (good < n) logger::info("Emojis: the vision row said something of {} of {}", good, n);
                if (good) Emojis::Push();
                if (enough) return SayAsking("the vision model gives no answer: their names stand in for now");
                SayAsking();
                Util::Spawn("Emojis: the next to be looked at", [] { AskNext(); });
            });
        });
        if (!queued) SayAsking("SkyrimNet would not take the request");
    }
    void AskMany(const std::vector<std::string>& a_files)
    {
        {
            std::scoped_lock lock(g_mx);
            for (const auto& f : a_files) if (std::find(g_ask.begin(), g_ask.end(), f) == g_ask.end()) g_ask.push_back(f);
            g_refused = 0;
            if (g_ask.empty() || std::exchange(g_askingMany, true)) return;
        }
        SayAsking();
        Util::Spawn("Emojis: what many of them mean", [] { AskNext(); });
    }

    // Pictures read for an import and not kept: gone. (g_mx not held)
    void Sweep(const wchar_t* a_with, const std::wstring& a_but = {})
    {
        std::error_code ec;
        std::vector<std::filesystem::path> old;
        for (const auto& e : std::filesystem::directory_iterator(Folder(), ec)) {
            const auto name = e.path().filename().wstring();   // (whatever else lies there may have any name)
            if (name.starts_with(a_with) && name != a_but) old.push_back(e.path());
        }
        for (const auto& p : old) std::filesystem::remove(p, ec);
    }

    // {items: [{f, code}], kind ("" as the vision model sees it), react, look}: those of the import that are taken.
    std::string SaveMany(const json& a_j, int& a_kept, std::vector<std::string>& a_ask)
    {
        const auto items = a_j.find("items");
        if (items == a_j.end() || !items->is_array()) return "Nothing was chosen.";
        const auto kindWanted = Util::JStr(a_j, "kind");
        const auto react = a_j.find("react");
        const int counts = react != a_j.end() && react->is_number_integer() && std::abs(react->get<int>()) <= 1 ? react->get<int>() : EmojiCore::kNoReact;
        const bool look = Util::JBool(a_j, "look");
        int full = 0, failed = 0;
        std::scoped_lock lock(g_mx);
        Load();
        std::set<std::string> names;
        for (const auto& e : g_all) names.insert(e.code);
        std::uint32_t n = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() - 1'700'000'000);
        for (const auto& o : g_all) n = std::max(n, o.n + 1);
        for (const auto& j : *items) {
            const auto file = Util::JStr(j, "f");
            const auto it = std::find_if(g_many.begin(), g_many.end(), [&](const One& o) { return o.file == file; });
            if (it == g_many.end()) continue;
            if (g_all.size() >= EmojiCore::kMost) { ++full; continue; }
            Own e;
            e.code = EmojiCore::FreeName(EmojiCore::Code(Util::JStr(j, "code")), [&](const std::string& c) { return names.contains(c) || WorldChat::EmojiTaken(c); });
            e.file = std::format("{}_{}.png", e.code, n);
            std::error_code ec;
            std::filesystem::rename(PathOf(file), PathOf(e.file), ec);
            if (ec) { ++failed; continue; }
            e.n = n++, e.sign = g_signs++;
            e.kind = EmojiCore::Kind(kindWanted);
            e.react = counts;
            names.insert(e.code);
            for (auto& o : g_all) std::erase(o.was, e.code);
            if (look) {
                a_ask.push_back(e.file);
                if (kindWanted.empty()) g_sort.insert(e.file);
            }
            g_all.push_back(std::move(e));
            ++a_kept;
        }
        g_many.clear();
        if (!Keep()) return "They are there for now, but the list couldn't be written to its folder.";
        logger::info("Emojis: {} added at once ({} in all)", a_kept, g_all.size());
        if (full) return std::format("{} didn't fit: {} is the most there can be.", full, EmojiCore::kMost);
        if (failed) return std::format("{} couldn't be kept (the folder can't be written to).", failed);
        return {};
    }

    // {f the picture (a draft, or the one it has), code, meaning, kind, react, was the name of the one changed ("" a new one)}
    std::string Save(const json& a_j, std::string& a_code, std::string& a_fill)
    {
        const auto code = EmojiCore::Code(Util::JStr(a_j, "code")), was = EmojiCore::Code(Util::JStr(a_j, "was"));
        const auto file = Util::JStr(a_j, "f");
        if (code.empty()) return "Give it a name: 3 to 20 letters or digits, a letter first.";
        if (WorldChat::EmojiTaken(code)) return "Oculory has a :" + code + ": of its own. Another name?";
        std::string old;
        {
            std::scoped_lock lock(g_mx);
            Load();
            const auto exact = [](const std::string& a_name) {
                return a_name.empty() ? g_all.end() : std::find_if(g_all.begin(), g_all.end(), [&](const Own& e) { return e.code == a_name; });
            };
            auto it = exact(was);
            if (!was.empty() && it == g_all.end()) return "That emoji is gone.";
            if (code != was && exact(code) != g_all.end()) return "You have a :" + code + ": already. Another name?";
            const bool draft = !file.empty() && file == g_draft;
            if (!draft && (it == g_all.end() || it->file != file)) return "Choose a picture first.";
            if (it == g_all.end() && g_all.size() >= EmojiCore::kMost) return std::format("That would be more than {} emojis: delete one first.", EmojiCore::kMost);
            Own e = it == g_all.end() ? Own{} : *it;
            if (draft) {
                std::uint32_t n = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() - 1'700'000'000);
                for (const auto& o : g_all) n = std::max(n, o.n + 1);
                const auto name = std::format("{}_{}.png", code, n);
                std::error_code ec;
                std::filesystem::rename(PathOf(g_draft), PathOf(name), ec);
                if (ec) return "Its picture couldn't be kept (the folder can't be written to).";
                old = e.file;
                e.file = name, e.n = n, e.sign = g_signs++;
                g_draft.clear(), g_draftLook.clear();
            }
            if (!was.empty() && was != code) e.was.push_back(was);
            std::erase(e.was, code);
            for (auto& o : g_all) std::erase(o.was, code);
            e.code = code;
            e.meaning = EmojiCore::Meaning(Util::JStr(a_j, "meaning"));
            e.kind = EmojiCore::Kind(Util::JStr(a_j, "kind"));
            const auto react = a_j.find("react");
            e.react = react != a_j.end() && react->is_number_integer() && std::abs(react->get<int>()) <= 1 ? react->get<int>() : EmojiCore::kNoReact;
            if (it == g_all.end()) g_all.push_back(e);
            else *it = e;
            if (!Keep()) return "It is there for now, but the list couldn't be written to its folder.";
            if (e.meaning.empty()) a_fill = e.file;
            logger::info("Emojis: one {} ({} in all)", was.empty() ? "added" : "changed", g_all.size());
        }
        if (!old.empty()) {
            std::error_code ec;
            std::filesystem::remove(PathOf(old), ec);
        }
        a_code = code;
        return {};
    }

    void Delete(const std::vector<std::string>& a_codes)
    {
        std::vector<Own> gone;
        {
            std::scoped_lock lock(g_mx);
            Load();
            const std::set<std::string> which(a_codes.begin(), a_codes.end());
            std::erase_if(g_all, [&](const Own& e) {
                if (!which.contains(e.code)) return false;
                gone.push_back(e);
                return true;
            });
            if (gone.empty()) return;
            Keep();
            logger::info("Emojis: {} deleted ({} left)", gone.size(), g_all.size());
        }
        std::error_code ec;
        for (const auto& e : gone) {
            std::filesystem::remove(PathOf(e.file), ec);
            WorldChat::EmojiGone(e.code);
            for (const auto& w : e.was) WorldChat::EmojiGone(w);
        }
        Emojis::Push();
    }
}

namespace Emojis
{
    // The drafts' form asks: emojipick, emojipaste, emojisave, emojidel (one name, or 2.8.0 a list of them), emojilook; and for
    // many at once emojimany (files, folder, paste; drop: the tab is open, so the window takes what is dropped on it; stop,
    // leave), emojibatch (those taken) and emojimeanings (of all that have none). False: not one of them.
    bool Page(const std::string& a_command, const std::string& a_arg)
    {
        if (a_command == "emojipick") Share::Pick(true);
        else if (a_command == "emojipaste") Share::Paste(true, true);
        else if (a_command == "emojidel") {
            std::vector<std::string> codes;
            if (a_arg.starts_with('[')) {
                try {
                    for (const auto& c : json::parse(a_arg)) if (c.is_string()) codes.push_back(EmojiCore::Code(c.get<std::string>()));
                } catch (...) { return true; }
            } else codes.push_back(EmojiCore::Code(a_arg));
            Delete(codes);
        } else if (a_command == "emojimany") {
            if (a_arg == "stop") g_stop = true;
            else if (a_arg == "leave") {
                {
                    std::scoped_lock lock(g_mx);
                    g_many.clear();
                }
                if (!g_reading.load()) Sweep(L"many_");
            } else Share::Many(a_arg);
        } else if (a_command == "emojibatch") {
            json j;
            try { j = json::parse(a_arg); } catch (...) { return true; }
            if (!j.is_object()) return true;
            int kept = 0;
            std::vector<std::string> ask;
            const auto why = SaveMany(j, kept, ask);
            Sweep(L"many_");
            Push();
            Send("cbEmojiMany", { { "state", "saved" }, { "n", kept }, { "why", why } });
            if (!ask.empty()) AskMany(ask);
        } else if (a_command == "emojimeanings") {
            std::vector<std::string> files;
            {
                std::scoped_lock lock(g_mx);
                Load();
                for (const auto& e : g_all) if (e.meaning.empty()) files.push_back(e.file);
            }
            AskMany(files);
        }
        else if (a_command == "emojilook") {
            if (!EmojiCore::IsFile(a_arg)) return true;
            Look(a_arg, [file = a_arg](const EmojiCore::Look& a_look, const std::string& a_why) {
                Send("cbEmojiLook", { { "f", file }, { "code", a_look.name }, { "meaning", a_look.meaning }, { "kind", a_look.kind }, { "why", a_why } });
            });
        } else if (a_command == "emojisave") {
            json j;
            try { j = json::parse(a_arg); } catch (...) { return true; }
            if (!j.is_object()) return true;
            std::string code, fill;
            const auto why = Save(j, code, fill);
            Push();
            Send("cbEmojiSaved", { { "ok", why.empty() }, { "why", why }, { "code", code } });
            if (!fill.empty()) FillIn(fill);
        } else return false;
        return true;
    }

    void Draft(std::vector<std::uint8_t> a_px, int a_w, int a_h, const std::string& a_name)
    {
        const auto pic = EmojiCore::Fit(a_px, a_w, a_h);
        if (pic.px.empty()) return Say("There is nothing to be seen in that picture: it is see-through all over.");
        const auto file = std::format("draft_{}.png", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        const auto png = Pictures::Png(pic.px.data(), pic.w, pic.h);
        std::error_code ec;
        std::filesystem::create_directories(Folder(), ec);
        if (png.empty() || !Screen::Write(PathOf(file), png)) return Say("The picture couldn't be kept (the folder can't be written to).");
        ShareCore::Ground(a_px);
        auto look = Screen::VisionJpeg(a_px, a_w, a_h, 512);
        {
            std::scoped_lock lock(g_mx);
            Load();
            g_draft = file;
            g_draftLook = std::move(look);
        }
        Sweep(L"draft_", std::filesystem::path(file).wstring());   // those chosen before and not kept
        logger::info("Emojis: a picture for one, {}x{} made {}x{}", a_w, a_h, pic.w, pic.h);
        Send("cbEmojiDraft", { { "f", file }, { "w", pic.w }, { "h", pic.h }, { "code", EmojiCore::Code(a_name) } });
    }
    void Fail(const std::string& a_why) { Say(a_why); }

    // Many at once (2.8.0), on one thread of Share's: Begin, Add for each picture, Reading now and then, Done.
    bool ManyBegin()
    {
        if (g_reading.exchange(true)) return false;
        g_stop = false;
        g_twice = g_blank = g_over = 0;
        std::error_code ec;
        std::filesystem::create_directories(Folder(), ec);
        std::vector<Own> all;
        {
            std::scoped_lock lock(g_mx);
            Load();
            g_many.clear();
            all = g_all;
        }
        Sweep(L"many_");
        std::erase_if(g_prints, [&](const auto& p) { return std::none_of(all.begin(), all.end(), [&](const Own& e) { return e.file == p.first; }); });
        for (const auto& e : all) {
            if (g_prints.contains(e.file)) continue;
            if (const auto pic = PixOf(e.file)) g_prints.emplace(e.file, EmojiCore::PrintOf(*pic));
        }
        g_told = {};
        return true;
    }
    bool ManyAdd(const std::vector<std::uint8_t>& a_px, int a_w, int a_h, const std::string& a_name)
    {
        const auto pic = EmojiCore::Fit(a_px, a_w, a_h);
        if (pic.px.empty()) return ++g_blank, !g_stop.load();
        One o;
        o.print = EmojiCore::PrintOf(pic), o.w = pic.w, o.h = pic.h;
        std::set<std::string> names;
        std::size_t i = 0;
        {
            std::scoped_lock lock(g_mx);
            if (std::any_of(g_many.begin(), g_many.end(), [&](const One& a) { return EmojiCore::Same(a.print, o.print); })) return ++g_twice, !g_stop.load();
            if (g_many.size() >= EmojiCore::kMost) return ++g_over, !g_stop.load();
            for (const auto& e : g_all) {
                names.insert(e.code);
                if (const auto p = g_prints.find(e.file); o.have.empty() && p != g_prints.end() && EmojiCore::Same(p->second, o.print)) o.have = e.code;
            }
            for (const auto& a : g_many) names.insert(a.code);
            i = g_many.size();
        }
        o.code = EmojiCore::FreeName(EmojiCore::Code(a_name), [&](const std::string& c) { return names.contains(c) || WorldChat::EmojiTaken(c); });
        o.file = std::format("many_{}_{}.png", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(), i);
        const auto png = Pictures::Png(pic.px.data(), pic.w, pic.h);
        if (png.empty() || !Screen::Write(PathOf(o.file), png)) return false;
        std::scoped_lock lock(g_mx);
        g_many.push_back(std::move(o));
        return !g_stop.load();
    }
    void ManyReading(int a_done, int a_of)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - g_told < 200ms) return;
        g_told = now;
        Send("cbEmojiMany", { { "state", "reading" }, { "done", a_done }, { "of", a_of } });
    }
    void ManyDone(const std::string& a_left)
    {
        json items = json::array();
        std::size_t have = 0;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& o : g_many) items.push_back({ { "f", o.file }, { "code", o.code }, { "have", o.have } });
            have = g_all.size();
        }
        std::string left = a_left;
        const auto add = [&](int a_n, const std::string& a_what) { if (a_n) left += (left.empty() ? "" : ", ") + std::to_string(a_n) + " " + a_what; };
        add(g_twice, "there twice"), add(g_blank, "see-through all over"), add(g_over, "over the limit");
        logger::info("Emojis: {} pictures read for an import{}{}", items.size(), g_stop.load() ? ", stopped" : "", left.empty() ? "" : "; left out: " + left);
        const bool none = items.empty();
        Send("cbEmojiMany", { { "state", none ? "none" : "check" }, { "items", std::move(items) }, { "left", left }, { "room", EmojiCore::kMost > have ? EmojiCore::kMost - have : 0 } });
        g_reading = false;
    }

    json Catalog()
    {
        json out = json::array();
        std::scoped_lock lock(g_mx);
        Load();
        for (const auto& e : g_all) out.push_back({ { "c", e.code }, { "f", e.file }, { "m", e.meaning }, { "k", e.kind }, { "r", e.react }, { "was", e.was } });
        return out;
    }
    void Push() { Send("cbEmojis", Catalog()); }

    std::size_t Count()
    {
        std::scoped_lock lock(g_mx);
        Load();
        return g_all.size();
    }
    bool Knows(const std::string& a_code)
    {
        std::scoped_lock lock(g_mx);
        Load();
        return EmojiCore::IndexOf(g_all, a_code) >= 0;
    }
    std::optional<Kind> Of(const std::string& a_emoji)
    {
        if (a_emoji.size() < 5 || a_emoji.front() != ':' || a_emoji.back() != ':') return std::nullopt;
        const auto code = EmojiCore::Code(a_emoji);
        std::scoped_lock lock(g_mx);
        Load();
        const int i = EmojiCore::IndexOf(g_all, code);
        if (i < 0) return std::nullopt;
        const auto& e = g_all[static_cast<std::size_t>(i)];
        Kind out{ ":" + e.code + ":", e.kind == "faces" || e.kind == "hands" || e.kind == "memes", {}, std::nullopt };
        if (!out.feeling) out.names = EmojiCore::Names(e);
        if (e.react != EmojiCore::kNoReact) out.react = e.react;
        return out;
    }

    std::string InWords(const std::string& a_text)
    {
        if (a_text.find(':') == std::string::npos) return a_text;
        std::scoped_lock lock(g_mx);
        Load();
        return EmojiCore::InWords(a_text, g_all);
    }
    std::string Signs(const std::string& a_text)
    {
        if (a_text.find(':') == std::string::npos) return a_text;
        std::scoped_lock lock(g_mx);
        Load();
        return EmojiCore::Signs(a_text, g_all);
    }
    std::uint32_t Version() { return g_version.load(); }
    std::vector<std::pair<std::uint32_t, std::filesystem::path>> AllSigns()
    {
        std::vector<std::pair<std::uint32_t, std::filesystem::path>> out;
        std::scoped_lock lock(g_mx);
        Load();
        for (const auto& e : g_all) out.emplace_back(EmojiCore::SignOf(e), PathOf(e.file));
        return out;
    }

    json ForPrompt(const std::string& a_read, std::size_t a_most, bool a_reactions)
    {
        std::vector<Own> some;
        {
            std::scoped_lock lock(g_mx);
            Load();
            some = g_all;
        }
        if (a_reactions) std::erase_if(some, [](const Own& e) { return e.react == EmojiCore::kNoReact; });
        // others every quarter of an hour, so all of them get used
        const auto quarter = std::chrono::duration_cast<std::chrono::minutes>(std::chrono::system_clock::now().time_since_epoch()).count() / 15;
        json out = json::array();
        for (const auto& e : EmojiCore::Choose(some, a_read, a_most, static_cast<std::uint32_t>(quarter))) {
            json j = { { "code", e.code }, { "meaning", e.meaning.empty() ? "what its name says" : e.meaning } };
            if (a_reactions) j["counts"] = e.react > 0 ? "a like" : e.react < 0 ? "a dislike" : "neither";
            else j["kind"] = e.kind == "faces" ? "a face" : e.kind == "hands" ? "a gesture" : e.kind == "memes" ? "a meme" : "a thing";
            out.push_back(std::move(j));
        }
        return out;
    }
}
