#pragma once
// The moderators (2.4.0), the part without the game: what counts as going too far in World chat, whose turn it is, and how
// a god's verdict is read. Light on purpose: quarrels and insults are what the channel is for. Tested on its own
// (tests/live/moderators.cpp).
#include "CurseCore.h"

#include <cstring>
#include <deque>
#include <optional>

namespace ModCore
{
    struct Post { std::string who, text, to; double at = 0; std::string chan = "chat"; bool reply = false; };   // names in small letters ("" you); to: whom it answers or calls; at: seconds; chan: chat|trade|lfm|guild
    struct Found { std::string kind, who, about; std::vector<std::string> lines; };   // kind: spam, cruelty, offtopic

    inline bool HasTopicWord(const std::string& a_low, std::initializer_list<const char*> a_words)
    {
        for (const char* w : a_words) {
            const std::size_t n = std::strlen(w);
            for (std::size_t at = a_low.find(w); at != std::string::npos; at = a_low.find(w, at + 1)) {
                const bool leftOk = at == 0 || !std::isalnum(static_cast<unsigned char>(a_low[at - 1]));
                const bool rightOk = at + n >= a_low.size() || !std::isalnum(static_cast<unsigned char>(a_low[at + n])) || a_low[at + n] == 's';
                if (leftOk && rightOk) return true;
            }
        }
        return false;
    }
    inline bool HasGoldAmount(const std::string& a_low)
    {
        for (std::size_t i = 0; i + 1 < a_low.size(); ++i) {
            if (std::isdigit(static_cast<unsigned char>(a_low[i])) && a_low[i + 1] == 'g' &&
                (i + 2 >= a_low.size() || !std::isalnum(static_cast<unsigned char>(a_low[i + 2])))) return true;
        }
        return false;
    }
    // 2.8.4: Whether a top-level message in a dedicated topic channel (trade, lfm, guild/recruit) is clearly off-topic.
    inline bool OffTopic(const std::string& a_chan, const std::string& a_text, bool a_reply)
    {
        if (a_reply) return false;
        if (a_chan != "trade" && a_chan != "lfm" && a_chan != "guild") return false;
        int words = 0;
        for (const auto& b : CurseCore::Bits(a_text)) if (b.word) ++words;
        if (words < 6) return false;   // short acknowledgements or quick questions never trip off-topic
        const auto low = CurseCore::Low(a_text);
        if (low.find("skyrim.net/") != std::string::npos) return false;   // shared links can be on-topic
        if (a_chan == "trade") {
            if (HasGoldAmount(low)) return false;
            for (const char* ph : { "how much", "for sale", "in stock", "out of stock", "looking to buy", "looking to sell", "looking for", "anyone have", "anyone got", "anyone selling", "anyone buying", "price check", "going rate", "fair price", "good price", "half price", "bulk order" }) {
                if (low.find(ph) != std::string::npos) return false;
            }
            return !HasTopicWord(low, {
                "wts", "wtb", "wtt", "lf", "lfb", "lfs", "sell", "selling", "sold", "seller", "buy", "buying", "bought", "buyer",
                "gold", "septim", "coin", "price", "pricing", "cost", "worth", "value", "quote", "rate", "fee", "offer", "haggle", "barter", "swap", "exchange", "deal", "bid", "pay", "paying", "paid", "cheap", "discount", "bulk", "quantity",
                "shop", "store", "storefront", "stall", "market", "stock", "ware", "goods", "merchandise", "supply", "supplies", "provision", "trade", "trading", "trader", "merchant", "vendor", "receipt", "refund", "order", "commission", "craft", "crafting", "crafted", "repair", "temper", "sharpen", "smelt", "flare", "each", "dozen", "bundle", "crate", "barrel", "sack", "shipment", "caravan", "courier", "deliver", "delivery", "chest", "loan",
                "train", "training", "trainer", "teach", "teaching", "lesson", "tutor", "heal", "healing", "cure", "blessing", "room", "bed", "inn", "tavern", "forge", "smith", "smithing", "blacksmith", "enchant", "enchanting", "enchanted", "enchanter", "alchemy", "alchemist", "apothecary", "brew", "brewing", "distill", "cook", "cooking", "hire", "hireling", "sellsword", "mercenary", "escort", "carriage", "ride", "ferry", "passage",
                "steel", "iron", "silver", "ebony", "glass", "elven", "dwarven", "dwemer", "orcish", "daedric", "dragonbone", "dragonscale", "stalhrim", "chitin", "bonemold", "leather", "fur", "hide", "pelt", "corundum", "moonstone", "malachite", "orichalcum", "quicksilver", "ore", "ingot", "lumber", "wood", "timber", "firewood", "linen", "silk", "cloth", "velvet", "wool",
                "suit", "set", "kit", "gear", "equipment", "armor", "armour", "cuirass", "plate", "mail", "helm", "helmet", "hood", "circlet", "crown", "gauntlet", "glove", "bracer", "boot", "greave", "shield", "weapon", "sword", "greatsword", "katana", "blade", "bow", "crossbow", "arrow", "bolt", "quiver", "dagger", "axe", "battleaxe", "warhammer", "mace", "hammer", "staff", "stave", "ring", "amulet", "necklace", "gem", "jewel", "ruby", "sapphire", "emerald", "diamond", "amethyst", "garnet", "soul", "robe", "cloak", "cape", "tunic", "dress", "outfit",
                "potion", "elixir", "philter", "draught", "tonic", "poison", "venom", "herb", "ingredient", "reagent", "mushroom", "flower", "root", "salt", "spice", "grain", "wheat", "flour", "bread", "meat", "venison", "beef", "pork", "fish", "salmon", "cheese", "sweetroll", "apple", "cabbage", "potato", "leek", "garlic", "honey", "mead", "ale", "wine", "skooma", "tea", "food", "ration", "book", "tome", "spell", "grimoire", "scroll", "recipe", "ink", "inkwell", "quill", "paper", "parchment", "solvent", "soap", "oil", "candle", "torch", "lantern", "lockpick", "bandage", "salve", "horse", "steed", "mount", "house", "property"
            });
        }
        if (a_chan == "lfm") {
            if (HasGoldAmount(low)) return false;
            return !HasTopicWord(low, { "lfm", "lfg", "help", "quest", "bounty", "contract", "hunt", "hunting", "slay", "clear", "clearing", "kill", "need", "needed", "looking", "seeking", "wanted", "deliver", "delivery", "bring", "find", "photo", "pic", "picture", "shot", "selfie", "evidence", "proof", "scout", "scouting", "short", "skytube", "meme", "skybook", "wall", "reward", "gold", "septim", "coin", "pay", "paying", "task", "job", "work", "favor", "favour", "errand", "dungeon", "ruin", "cave", "fort", "lair", "camp", "bandit", "dragon", "draugr", "giant", "troll", "vampire", "forsworn", "wolf", "wolves", "bear", "spider", "sabre", "skeleton", "group", "party", "join", "interested", "count", "omw", "taken", "done" });
        }
        // guild / Recruitment channel
        return !HasTopicWord(low, { "recruit", "recruiting", "recruitment", "join", "joining", "apply", "applying", "application", "member", "members", "membership", "guild", "faction", "order", "clan", "house", "rank", "ranks", "initiate", "apprentice", "novice", "officer", "leader", "roster", "looking", "seeking", "open", "spot", "slot", "whisper", "dm", "pst", "companion", "jorrvaskr", "college", "winterhold", "bard", "solitude", "dawnguard", "volkihar", "legion", "imperial", "stormcloak", "blade", "vigilant", "thieves", "brotherhood", "telvanni", "redoran", "synod", "mage", "warrior", "soldier", "fighter", "archer", "healer", "shield", "brother", "sister", "banner", "oath", "trial", "hall", "headquarters", "fort" });
    }

    inline std::string Bare(const std::string& a_text)   // the words alone, small: the same thing said twice
    {
        std::string out;
        for (const auto& b : CurseCore::Bits(a_text)) {
            if (b.word) out += (out.empty() ? "" : " ") + CurseCore::Low(b.text);
        }
        return out;
    }
    inline bool Same(const std::string& a, const std::string& b)   // word for word, or nearly
    {
        if (a.empty() || b.empty()) return false;
        if (a == b) return true;
        const auto words = [](const std::string& s) { std::vector<std::string> w; std::string x; for (const char c : s + " ") { if (c == ' ') { if (!x.empty()) w.push_back(x); x.clear(); } else x += c; } std::sort(w.begin(), w.end()); return w; };
        const auto x = words(a), y = words(b);
        if (x.size() < 4 || y.size() < 4) return false;
        std::vector<std::string> both;
        std::set_intersection(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(both));
        return both.size() * 100 >= std::max(x.size(), y.size()) * 80;
    }

    class Watch   // one post after another
    {
    public:
        std::optional<Found> Read(const Post& a_p, bool a_strict)
        {
            _posts.push_back(a_p);
            while (_posts.size() > 120) _posts.pop_front();
            const auto bare = Bare(a_p.text);
            Found spam{ "spam", a_p.who, "", {} }, cruel{ "cruelty", a_p.who, a_p.to, {} }, off{ "offtopic", a_p.who, a_p.chan, {} };
            int all = 0, back = 0;
            const bool isOff = OffTopic(a_p.chan, a_p.text, a_p.reply);
            for (const auto& p : _posts) {
                if (p.who == a_p.who && a_p.at - p.at < 900) {
                    if (bare.size() > 7 && Same(bare, Bare(p.text))) spam.lines.push_back(p.text);
                    all += a_p.at - p.at < 60;
                    if (!a_p.to.empty() && p.to == a_p.to && CurseCore::HarshIn(p.text)) cruel.lines.push_back(p.text);
                    if (isOff && p.chan == a_p.chan && OffTopic(p.chan, p.text, p.reply)) off.lines.push_back(p.text);
                }
                if (!a_p.to.empty() && p.who == a_p.to && p.to == a_p.who && a_p.at - p.at < 1200 && CurseCore::HarshIn(p.text)) ++back;
            }
            const std::size_t spamAt = a_strict ? 3 : 4, cruelAt = a_strict ? 4 : 5;
            if (spam.lines.size() >= spamAt || all >= (a_strict ? 10 : 14)) {
                if (spam.lines.empty()) spam.lines.push_back(a_p.text);
                return Forget(spam);
            }
            // one person, again and again, who does not give as good as they get; and this one is part of it
            if (CurseCore::HarshIn(a_p.text) && cruel.lines.size() >= cruelAt && back * 2 < static_cast<int>(cruel.lines.size())) return Forget(cruel);
            // 2.8.4 / 2.10.2: off-topic chatter in Trade, LFM, or Recruitment (repeated, or a glaring long story;
            // normal mode requires 2+ off-topic posts or 24+ words so a single casual Trade/LFM question isn't penalized)
            if (isOff) {
                int wc = 0;
                for (const auto& b : CurseCore::Bits(a_p.text)) if (b.word) ++wc;
                if (off.lines.size() >= (a_strict ? 1u : 2u) || wc >= (a_strict ? 16 : 24)) return Forget(off);
            }
            return std::nullopt;
        }
        std::vector<std::string> Lately(const std::string& a_who, std::size_t a_n) const
        {
            std::vector<std::string> out;
            for (auto it = _posts.rbegin(); it != _posts.rend() && out.size() < a_n; ++it) {
                if (it->who == a_who) out.insert(out.begin(), it->text);
            }
            return out;
        }
        void Clear() { _posts.clear(); }

    private:
        std::optional<Found> Forget(const Found& a_f)   // the slate is clean after it was taken up
        {
            std::erase_if(_posts, [&](const Post& p) { return p.who == a_f.who; });
            return a_f;
        }
        std::deque<Post> _posts;
    };

    struct Verdict
    {
        std::string what;       // nothing, warning, curse, silence, fine, renown, restrict, apology, redact, truce, probation
        std::string curse;      // curse id when what == "curse"
        std::string target;     // channel/media for restrict ("trade", "lfm", "guild", "media")
        int amount = 0;         // gold for fine, points for renown, hours for restrict/probation
    };
    // Reads a god's verdict line: e.g. "VERDICT: warning", "VERDICT: curse cheese-speech", "VERDICT: fine 150",
    // "VERDICT: renown 25", "VERDICT: restrict trade", "VERDICT: restrict media", "VERDICT: apology",
    // "VERDICT: redact", "VERDICT: truce", "VERDICT: probation", "VERDICT: silence", "VERDICT: nothing".
    inline int FirstNumber(const std::string& a_s, int a_def)
    {
        int val = 0;
        bool in = false;
        for (const unsigned char c : a_s) {
            if (std::isdigit(c)) { val = val * 10 + (c - '0'); in = true; if (val > 10000) break; }
            else if (in) break;
        }
        return in ? val : a_def;
    }
    inline Verdict Read(std::string& a_text, const std::vector<std::string>& a_can)
    {
        Verdict v;
        const auto low = CurseCore::Low(a_text);
        const auto at = low.rfind("verdict");
        if (at == std::string::npos) return v;
        const auto line = low.substr(at, low.find('\n', at) == std::string::npos ? std::string::npos : low.find('\n', at) - at);
        auto from = at;
        while (from && a_text[from - 1] != '\n') --from;
        if (std::any_of(a_text.begin() + static_cast<std::ptrdiff_t>(from), a_text.begin() + static_cast<std::ptrdiff_t>(at), [](char c) { return std::isalnum(static_cast<unsigned char>(c)); })) from = at;   // on the message's own line
        a_text = CurseCore::Trim(a_text.substr(0, from));
        for (const auto& c : a_can) {
            const auto* book = CurseCore::Find(c);
            if (line.find(c) != std::string::npos || (book && line.find(CurseCore::Low(book->name)) != std::string::npos)) v.what = "curse", v.curse = c;
        }
        if (!v.what.empty()) return v;
        if (line.find("silence") != std::string::npos) v.what = "silence";
        else if (line.find("fine") != std::string::npos || line.find("restitution") != std::string::npos) {
            v.what = "fine";
            v.amount = std::clamp(FirstNumber(line, 100), 25, 500);
        } else if (line.find("restrict") != std::string::npos || line.find("suspend") != std::string::npos || line.find("ban") != std::string::npos) {
            v.what = "restrict";
            if (line.find("media") != std::string::npos || line.find("photo") != std::string::npos || line.find("picture") != std::string::npos || line.find("camera") != std::string::npos) v.target = "media";
            else if (line.find("lfm") != std::string::npos) v.target = "lfm";
            else if (line.find("recruit") != std::string::npos || line.find("guild") != std::string::npos) v.target = "guild";
            else v.target = "trade";
            v.amount = std::clamp(FirstNumber(line, 6), 2, 24);
        } else if (line.find("renown") != std::string::npos || line.find("flare") != std::string::npos) {
            v.what = "renown";
            v.amount = std::clamp(FirstNumber(line, 20), 10, 50);
        } else if (line.find("apolog") != std::string::npos) {
            v.what = "apology";
        } else if (line.find("redact") != std::string::npos || line.find("delete post") != std::string::npos || line.find("remove post") != std::string::npos) {
            v.what = "redact";
        } else if (line.find("truce") != std::string::npos || line.find("settle") != std::string::npos || line.find("mediat") != std::string::npos) {
            v.what = "truce";
        } else if (line.find("probation") != std::string::npos || line.find("watchlist") != std::string::npos) {
            v.what = "probation";
            v.amount = std::clamp(FirstNumber(line, 24), 6, 72);
        } else if (line.find("warn") != std::string::npos) v.what = "warning";
        else if (line.find("nothing") != std::string::npos || line.find("none") != std::string::npos || line.find("innocent") != std::string::npos || line.find("dismiss") != std::string::npos) v.what = "nothing";
        else if (line.find("curse") != std::string::npos) v.what = "curse";
        return v;
    }
    // How far a god may go: a first time ends with a warning or targeted sanction (fine/apology/redact/truce/restrict/renown/probation;
    // grave cases allow curse immediately); silence only from the third time within a week. a_v: what the god said, "" nothing readable.
    inline std::string Ladder(const std::string& a_v, int a_before, bool a_grave, bool a_curses, bool a_expanded = true)
    {
        const std::string by = a_before <= 0 && !a_grave ? "warning" : a_curses ? "curse" : a_before >= 2 ? "silence" : "warning";
        if (a_v.empty()) return by;
        if (a_v == "nothing" || a_v == "warning") return a_v;
        if (a_expanded && (a_v == "fine" || a_v == "renown" || a_v == "restrict" || a_v == "apology" || a_v == "redact" || a_v == "truce" || a_v == "probation")) return a_v;
        if (a_v == "silence") return a_before >= 2 ? "silence" : by;
        return a_curses && (a_before >= 1 || a_grave) ? "curse" : by;
    }

    // 2.7.2: a verdict is not the last word. Whether words (to the god, or naming them) object to one, and whether they say
    // that the one who was given away does not mind.
    inline bool HasAny(const std::string& a_low, std::initializer_list<const char*> a_of)
    {
        return std::any_of(a_of.begin(), a_of.end(), [&](const char* w) { return a_low.find(w) != std::string::npos; });
    }
    inline std::string Plain(const std::string& a_text)   // small, with the straight apostrophe
    {
        auto low = CurseCore::Low(a_text);
        for (std::size_t i; (i = low.find("\xE2\x80\x99")) != std::string::npos;) low.replace(i, 3, "'");
        return low;
    }
    inline bool Minds(const std::string& a_text)   // "it is fine by me"
    {
        const auto low = Plain(a_text);
        return !HasAny(low, { "don't mind", "dont mind", "do not mind", "doesn't bother me", "does not bother me", "fine by me", "fine with me", "ok with me", "okay with me", "i don't care", "i told her to", "i told him to", "i told them to", "i allowed", "i said she could", "i said he could", "no harm done", "i'm not hiding", "im not hiding" });
    }
    inline bool Objects(const std::string& a_text)
    {
        const auto low = Plain(a_text);
        // 2.9.1: Never treat an apology or self-admission ("I apologize... I was wrong") as a verdict appeal/objection!
        if (HasAny(low, { "i apologize", "i'm sorry", "im sorry", "i am sorry", "i was wrong", "my fault", "my mistake", "point clear", "won't happen again", "wont happen again" })) {
            return false;
        }
        return !Minds(a_text) || HasAny(low, { "unfair", "not fair", "wrong", "mistake", "mistaken", "innocent", "nonsense", "ridiculous", "overreact", "didn't", "didnt", "did not", "wasn't", "wasnt", "was not", "isn't", "isnt", "it's not", "its not", "that's not", "thats not", "is not", "she only", "he only", "they only",
                                                 "only said", "just said", "never said", "own location", "own place", "what do you mean", "take it back", "lift it", "lift the", "let her", "let him", "look again", "read it again", "appeal", "how is that", "since when", "come on", "harsh", "too much", "undeserved", "not doxxing", "no doxxing" });
    }
    // The last line of the second look: "VERDICT: lifted" or "VERDICT: stands", taken off a_text. "" neither.
    inline std::string ReadAgain(std::string& a_text)
    {
        const auto low = CurseCore::Low(a_text);
        const auto at = low.rfind("verdict");
        if (at == std::string::npos) return {};
        const auto line = low.substr(at, low.find('\n', at) == std::string::npos ? std::string::npos : low.find('\n', at) - at);
        std::vector<std::string> none;
        Read(a_text, none);
        auto word = line.substr(7);   // what comes right after it counts
        word.erase(0, word.find_first_not_of(" :*-<\"'"));
        if (word.starts_with("stand") || word.starts_with("not") || word.starts_with("stay") || word.starts_with("upheld")) return "stands";
        if (HasAny(line, { "lift", "taken back", "take it back", "mistake", "nothing", "innocent", "forgiven" })) return "lifted";
        return HasAny(line, { "stand", "stay", "remain", "upheld" }) ? "stands" : std::string{};
    }

    inline constexpr std::array<const char*, 17> kPrinces{ "Azura", "Boethiah", "Clavicus Vile", "Hermaeus Mora", "Hircine", "Jyggalag", "Malacath", "Mehrunes Dagon", "Mephala", "Meridia", "Molag Bal", "Namira", "Nocturnal", "Peryite", "Sanguine", "Sheogorath", "Vaermina" };
    inline constexpr std::array<const char*, 9> kDivines{ "Akatosh", "Arkay", "Dibella", "Julianos", "Kynareth", "Mara", "Stendarr", "Talos", "Zenithar" };
    // Who is on duty that day: a Divine and a Prince, everyone in turn before anyone comes again.
    inline std::pair<std::string, std::string> Duty(int a_day)
    {
        const auto turn = [&](int n, std::uint32_t salt) {
            const int d = std::max(0, a_day), round = d / n;
            std::vector<int> order(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) order[static_cast<std::size_t>(i)] = i;
            CurseCore::Rng rng(static_cast<std::uint32_t>(round) * 2654435761u + salt);
            for (std::size_t i = order.size() - 1; i > 0; --i) std::swap(order[i], order[rng() % (i + 1)]);
            return order[static_cast<std::size_t>(d % n)];
        };
        return { kDivines[static_cast<std::size_t>(turn(9, 7))], kPrinces[static_cast<std::size_t>(turn(17, 11))] };
    }
}
