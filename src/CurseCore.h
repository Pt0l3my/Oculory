#pragma once
// The gods' curses (2.4.0), the part without the game: the book of them, and what the ones on somebody's words do to a
// message. Plain code, tested on its own with thousands of messages (tests/live/curses.cpp). Everything is UTF-8 in and
// UTF-8 out, never empty, never longer than kMost bytes, and names after an @ and :emoji: codes stay as they are, so
// answers still find whom they are for.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace CurseCore
{
    enum class Kind { Chat, Page, Looks, Sound, Body, Animal };
    inline const char* KindName(Kind a_k)
    {
        constexpr std::array<const char*, 6> kNames{ "Chat", "Page", "Looks", "Sound", "Body", "Animal" };
        return kNames[static_cast<std::size_t>(a_k)];
    }
    struct Curse
    {
        const char* id;
        const char* god;
        const char* name;
        Kind kind;
        const char* what;    // for the book and for a god who chooses: a sentence about "them"
        const char* worse;   // the form for somebody who offends again while cursed, "" none
    };
    using enum Kind;
    inline constexpr std::array<Curse, 80> kBook{ {
        { "dusk-and-dawn", "Azura", "Dusk and Dawn", Chat, "Their posts are held back and all arrive at once at sunset, long after anyone cares", "" },
        { "petty-prophet", "Azura", "Petty Prophet", Chat, "Every post opens with a solemn prophecy about something trivial", "" },
        { "night-light", "Azura", "Night Light", Looks, "They glow purple from dusk till dawn", "" },
        { "open-conspiracy", "Boethiah", "Open Conspiracy", Chat, "Every whisper they send is also posted in World, marked SECRET", "" },
        { "rival-to-all", "Boethiah", "Rival to All", Chat, "Each post ends by challenging someone or something to a duel", "" },
        { "backstabbed", "Boethiah", "Backstabbed", Looks, "A dagger hilt sticks out of their back all day, and everyone can see it but them", "Another dagger every hour: by evening they look like a hedgehog" },
        { "fine-print", "Clavicus Vile", "Fine Print", Chat, "Small print follows every post and takes it back", "" },
        { "haggles-against-themselves", "Clavicus Vile", "Haggles Against Themselves", Chat, "What they have for sale gets a septim cheaper every minute until somebody takes pity", "" },
        { "barbas-knows", "Clavicus Vile", "Barbas Knows", Chat, "A dog comments under everything they post", "" },
        { "footnotes", "Hermaeus Mora", "Footnotes", Chat, "Every claim gets three footnotes, each pointing to another footnote", "" },
        { "it-looks-back", "Hermaeus Mora", "It Looks Back", Page, "An eye opens on their avatar and follows whoever looks at it", "" },
        { "overdue", "Hermaeus Mora", "Overdue", Looks, "A book floats behind them, and World hears about the library fine", "" },
        { "bad-dog", "Hircine", "Bad Dog", Sound, "Dogs bark wherever they go, and their posts end in a howl", "" },
        { "open-season", "Hircine", "Open Season", Page, "A target is painted over their avatar, with another arrow in it for every post", "" },
        { "the-hunted", "Hircine", "The Hunted", Animal, "A single chicken stalks them all day, staring, and pecks them when they least expect it", "Two more chickens join in, and they take turns" },
        { "alphabetical", "Jyggalag", "Alphabetical", Chat, "The words of every post are put in alphabetical order", "" },
        { "citizen", "Jyggalag", "Citizen 4,417", Page, "Their name, avatar and flare turn grey, and the name becomes a number", "" },
        { "inspection", "Jyggalag", "Inspection", Body, "Once an hour they stop and stand to attention", "" },
        { "honest-orc", "Malacath", "Honest Orc", Chat, "Compliments come out as insults, and insults as compliments", "" },
        { "tusks", "Malacath", "Tusks", Page, "Somebody without talent has drawn tusks on every picture of their face", "" },
        { "friend-of-nobody", "Malacath", "Friend of Nobody", Page, "SkyBook lists their friends as none who would admit it", "" },
        { "all-shall-burn", "Mehrunes Dagon", "All Shall Burn", Chat, "Everything they say is announced as the end of the world", "" },
        { "smouldering", "Mehrunes Dagon", "Smouldering", Looks, "Smoke rises from them, thicker with every post", "" },
        { "heavy-sitter", "Mehrunes Dagon", "Heavy Sitter", Sound, "The ground rumbles whenever they sit down", "They bounce off every chair they try and land on the floor" },
        { "wrong-recipient", "Mephala", "Wrong Recipient", Chat, "Every whisper goes to the wrong person", "" },
        { "a-friend-heard", "Mephala", "A Friend Heard", Chat, "Each post is followed by a harmless rumour about them", "" },
        { "web-admirer", "Mephala", "Web Admirer", Looks, "A clutch of spider eggs sits on their head, and nobody will say when it hatches", "The eggs stir now and then, and they stagger about" },
        { "daylight-only", "Meridia", "Daylight Only", Chat, "Dark words become bright ones", "" },
        { "spotlight", "Meridia", "Spotlight", Looks, "A beam of light shines down on them, indoors as well", "" },
        { "loud-beacon", "Meridia", "Loud Beacon", Sound, "A chime rings out whenever they pick up their resonator", "" },
        { "by-permission", "Molag Bal", "By Permission", Chat, "Every post ends with who owns them until tomorrow", "" },
        { "grovel", "Molag Bal", "Grovel", Body, "They kneel to whoever has more renown", "" },
        { "clank", "Molag Bal", "Clank", Sound, "Chains nobody can see rattle at every step", "Running pulls them off their feet, as if a ball were on that chain" },
        { "local-produce", "Namira", "Local Produce", Chat, "Every food they mention turns into something from under a log", "" },
        { "going-off", "Namira", "Going Off", Page, "Their avatar spoils a little more every hour", "" },
        { "flies", "Namira", "Flies", Looks, "A cloud of flies goes where they go", "" },
        { "stolen-letters", "Nocturnal", "Stolen Letters", Chat, "Every two hours another letter of the alphabet is stolen from their posts", "" },
        { "somebody", "Nocturnal", "Somebody", Page, "Their avatar is a black outline and their name is Somebody", "" },
        { "butterfeet", "Nocturnal", "Butterfeet", Body, "Every so often they fall over nothing at all", "Every fall costs them a coin, which rolls away" },
        { "achoo", "Peryite", "Achoo", Chat, "Sneezes land in the middle of their words", "They really sneeze, hard enough to be knocked back a step" },
        { "catching", "Peryite", "Catching", Chat, "They sneeze, and whoever replies to them sneezes too, for an hour", "" },
        { "off-colour", "Peryite", "Off Colour", Looks, "A sickly green shimmer that gets brighter when they say they are fine", "" },
        { "one-too-many", "Sanguine", "One Too Many", Chat, "Every post comes out slurred, and they love you all", "" },
        { "engaged-again", "Sanguine", "Engaged Again", Page, "SkyBook announces their engagement to a goat, a barrel or a hagraven", "" },
        { "last-dance", "Sanguine", "Last Dance", Body, "Every so often they have to dance, wherever they are", "Whoever stands near has to dance too" },
        { "cheese-speech", "Sheogorath", "Cheese Speech", Chat, "Whatever they write becomes cheese", "" },
        { "cheese-head", "Sheogorath", "Cheese Head", Looks, "Their head is a wheel of cheese", "The wheel gets smaller every hour, and chickens come for the crumbs" },
        { "other-words", "Sheogorath", "Other Words", Chat, "Every post is swapped with what somebody else said before them", "" },
        { "backwards-day", "Sheogorath", "Backwards Day", Chat, "Everything they post is backwards", "" },
        { "crab-rave", "Sheogorath", "Crab Rave", Chat, "A mudcrab writes along in every post, clicks and all, and has opinions", "" },
        { "nodding-off", "Vaermina", "Nodding Off", Chat, "They fall asleep in the middle of a sentence", "They drop where they stand, sleep a few seconds and get up as if nothing happened" },
        { "dream-diary", "Vaermina", "Dream Diary", Chat, "Instead of what they wrote, World reads what they dreamt last night", "" },
        { "not-my-face", "Vaermina", "Not My Face", Page, "Their avatar is somebody else every time one looks", "" },
        { "late", "Akatosh", "Late", Chat, "Every post arrives an hour late, in a talk that is long over", "" },
        { "again", "Akatosh", "Again", Chat, "Their last post is repeated every hour, word for word, and they deny it", "" },
        { "slow-time", "Akatosh", "Slow Time", Body, "They move at half speed and are sure everyone else is rushing", "" },
        { "early-obituary", "Arkay", "Early Obituary", Page, "SkyBook announces their funeral, and mourners sign", "" },
        { "half-departed", "Arkay", "Half Departed", Looks, "They turn pale and see-through", "" },
        { "it-tolls", "Arkay", "For Whom It Tolls", Sound, "A funeral bell rings whenever they post", "" },
        { "only-compliments", "Dibella", "Only Compliments", Chat, "Every insult comes out as heartfelt praise", "" },
        { "that-picture", "Dibella", "That Picture", Page, "Their worst picture becomes their avatar and cannot be changed", "" },
        { "too-radiant", "Dibella", "Too Radiant", Looks, "A pink glow and drifting petals that they cannot switch off", "" },
        { "marked-work", "Julianos", "Marked Work", Chat, "Posts come back corrected, with a mark out of ten", "" },
        { "sums-first", "Julianos", "Sums First", Chat, "They have to do a sum before every post, and get it wrong in public", "" },
        { "dunce-cap", "Julianos", "Dunce Cap", Looks, "A tall pointed hat", "" },
        { "gust", "Kynareth", "Gust", Chat, "The wind blows their words into another order", "" },
        { "own-weather", "Kynareth", "Own Weather", Looks, "It rains on them, and only on them, indoors too", "The rain cloud learns lightning: a small harmless zap that makes them jump" },
        { "nesting-season", "Kynareth", "Nesting Season", Looks, "A nest on their head, with eggs they feel responsible for", "" },
        { "with-love", "Mara", "With Love", Chat, "Everything they answer anyone is signed with hearts and kisses", "" },
        { "matchmaker", "Mara", "Matchmaker", Page, "SkyBook shows them in a relationship with whoever they quarrel with most", "" },
        { "warm-feeling", "Mara", "Warm Feeling", Looks, "A heart floats over their head and grows when they are cross", "" },
        { "sorry-sorry", "Stendarr", "Sorry, Sorry", Chat, "Every post starts with an apology and ends with an apology for the first one", "" },
        { "swear-jar", "Stendarr", "Swear Jar", Chat, "Every harsh word costs a septim for the beggars, and it is announced", "" },
        { "crooked-halo", "Stendarr", "Crooked Halo", Looks, "A halo that slips a little with every post", "" },
        { "thalmor", "Talos", "Removed by the Thalmor", Chat, "Random words are blacked out, with a note that this never happened", "" },
        { "unasked-sermon", "Talos", "Unasked Sermon", Chat, "A line of street preaching is added to every post", "" },
        { "big-voice", "Talos", "Big Voice", Body, "They post in capitals, and their own voice knocks them over", "Their voice staggers everyone around them as well" },
        { "invoice", "Zenithar", "Invoice", Chat, "Every post ends with a bill for having read it", "" },
        { "price-tag", "Zenithar", "Price Tag", Looks, "A paper with a price on it hangs from their ear, and the price drops all day", "" },
        { "honest-work", "Zenithar", "Honest Work", Body, "Every so often they have to sweep the floor", "The broom sweeps them off their feet" },
    } };
    inline const Curse* Find(std::string_view a_id)
    {
        for (const auto& c : kBook) {
            if (a_id == c.id) return &c;
        }
        return nullptr;
    }

    // ---- words --------------------------------------------------------------------------------------------------------
    inline constexpr std::size_t kMost = 480;
    using Rng = std::mt19937;
    inline std::size_t Pick(Rng& a_rng, std::size_t a_n) { return a_n ? static_cast<std::size_t>(a_rng() % a_n) : 0; }
    template <std::size_t N>
    std::string One(Rng& a_rng, const std::array<const char*, N>& a_of) { return a_of[Pick(a_rng, N)]; }

    struct Bit { std::string text; bool word = false; };   // a word, or whatever stands between two (kept as it is)
    inline bool Letter(char a_c) { return std::isalnum(static_cast<unsigned char>(a_c)) || static_cast<unsigned char>(a_c) >= 0x80; }
    // Emoji, arrows and signs are bytes above 0x7F too: only two-byte letters (up to U+024F: \u00e9, \u00f6, \u0142) belong to a word.
    inline std::size_t WordByte(const std::string& a_s, std::size_t a_i)   // bytes of the letter there, 0 if it is none
    {
        const auto c = static_cast<unsigned char>(a_s[a_i]);
        if (std::isalnum(c)) return 1;
        if (c >= 0xC3 && c <= 0xC9 && a_i + 1 < a_s.size()) return 2;
        if (c == '\'' && a_i && a_i + 1 < a_s.size() && std::isalpha(static_cast<unsigned char>(a_s[a_i - 1])) && std::isalpha(static_cast<unsigned char>(a_s[a_i + 1]))) return 1;
        return 0;
    }
    inline std::vector<Bit> Bits(const std::string& a_s)
    {
        std::vector<Bit> out;
        const auto put = [&](std::string t, bool w) {
            if (t.empty()) return;
            if (!w && !out.empty() && !out.back().word) out.back().text += t;
            else out.push_back({ std::move(t), w });
        };
        std::size_t i = 0;
        while (i < a_s.size()) {
            if (a_s[i] == '@') {   // "@Ulfric Stormcloak": the words that start with a capital behind it, three at most
                std::size_t e = i + 1;
                for (int k = 0; k < 3; ++k) {
                    std::size_t j = e;
                    if (k && j < a_s.size() && a_s[j] == ' ') ++j;
                    else if (k) break;
                    if (j >= a_s.size() || !std::isupper(static_cast<unsigned char>(a_s[j]))) break;
                    while (j < a_s.size() && WordByte(a_s, j)) j += WordByte(a_s, j);
                    e = j;
                }
                put(a_s.substr(i, e - i), false);
                i = e;
                continue;
            }
            if (a_s[i] == ':') {   // ":arrow_knee:"
                std::size_t e = i + 1;
                while (e < a_s.size() && (std::isalpha(static_cast<unsigned char>(a_s[e])) || a_s[e] == '_' || a_s[e] == '-')) ++e;
                if (e < a_s.size() && a_s[e] == ':' && e - i > 3 && e - i < 23) {
                    put(a_s.substr(i, e + 1 - i), false);
                    i = e + 1;
                    continue;
                }
            }
            std::size_t e = i;
            while (e < a_s.size() && WordByte(a_s, e)) e += WordByte(a_s, e);
            if (e > i) put(a_s.substr(i, e - i), true), i = e;
            else put(a_s.substr(i, 1), false), ++i;
        }
        return out;
    }
    inline std::string Join(const std::vector<Bit>& a_b)
    {
        std::string s;
        for (const auto& b : a_b) s += b.text;
        return s;
    }
    inline std::string Low(std::string a_s)
    {
        for (auto& c : a_s) c = static_cast<char>(static_cast<unsigned char>(c) < 0x80 ? std::tolower(static_cast<unsigned char>(c)) : c);
        return a_s;
    }
    inline std::string Up(std::string a_s)
    {
        for (auto& c : a_s) c = static_cast<char>(static_cast<unsigned char>(c) < 0x80 ? std::toupper(static_cast<unsigned char>(c)) : c);
        return a_s;
    }
    inline std::string LikeCase(const std::string& a_new, const std::string& a_old)   // CAPS, Capital or small as before
    {
        const auto letters = std::count_if(a_old.begin(), a_old.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)); });
        const bool all = letters > 1 && std::none_of(a_old.begin(), a_old.end(), [](char c) { return std::islower(static_cast<unsigned char>(c)); });
        if (all) return Up(a_new);
        if (!a_old.empty() && std::isupper(static_cast<unsigned char>(a_old[0])) && !a_new.empty()) return Up(a_new.substr(0, 1)) + a_new.substr(1);
        return a_new;
    }
    inline std::string Cut(std::string a_s, std::size_t a_most)   // whole signs, and with "..." when something is gone
    {
        if (a_s.size() <= a_most) return a_s;
        std::size_t n = a_most - 3;
        while (n && (static_cast<unsigned char>(a_s[n]) & 0xC0) == 0x80) --n;
        a_s.resize(n);
        return a_s + "...";
    }
    using Words = std::vector<std::pair<const char*, const char*>>;
    inline int Swap(std::vector<Bit>& a_b, const Words& a_w, bool a_both)   // small-letter words, whole; how many changed
    {
        int n = 0;
        for (auto& b : a_b) {
            if (!b.word) continue;
            const auto low = Low(b.text);
            for (const auto& [x, y] : a_w) {
                const char* to = low == x ? y : a_both && low == y ? x : nullptr;
                if (!to) continue;
                b.text = LikeCase(to, b.text), ++n;
                break;
            }
        }
        return n;
    }
    inline const Words& Harsh()   // harsh word -> what Dibella makes of it
    {
        static const Words k = { { "stupid", "brilliant" }, { "idiot", "darling" }, { "idiots", "darlings" }, { "fool", "treasure" }, { "fools", "treasures" }, { "ugly", "gorgeous" }, { "coward", "hero" }, { "cowards", "heroes" },
            { "liar", "poet" }, { "liars", "poets" }, { "thief", "benefactor" }, { "worthless", "priceless" }, { "useless", "wonderful" }, { "pathetic", "magnificent" }, { "hate", "adore" }, { "hates", "adores" }, { "disgusting", "delightful" },
            { "terrible", "terrific" }, { "horrible", "heavenly" }, { "awful", "awe-inspiring" }, { "rubbish", "art" }, { "trash", "treasure" }, { "garbage", "poetry" }, { "smells", "sparkles" }, { "stinks", "shines" }, { "smelly", "fragrant" },
            { "milk-drinker", "champion" }, { "drunk", "charming" }, { "boring", "fascinating" }, { "worst", "best" }, { "bad", "lovely" }, { "wrong", "right" }, { "moron", "genius" }, { "scum", "royalty" }, { "swine", "swan" }, { "pig", "peacock" },
            { "dumb", "wise" }, { "lazy", "graceful" }, { "loser", "winner" }, { "damn", "blessed" }, { "bastard", "sweetheart" }, { "shit", "roses" }, { "fuck", "bless" }, { "fucking", "blessed" }, { "ass", "smile" }, { "bitch", "queen" }, { "crap", "honey" }, { "hell", "heaven" } };
        return k;
    }
    inline int HarshIn(const std::string& a_text)
    {
        int n = 0;
        for (const auto& b : Bits(a_text)) {
            if (!b.word) continue;
            const auto low = Low(b.text);
            n += std::any_of(Harsh().begin(), Harsh().end(), [&](const auto& w) { return low == w.first; });
        }
        return n;
    }

    struct Speaker
    {
        std::string name;        // who writes
        std::string before;      // what somebody else said last (Other Words), "" nothing
        int hours = 0;           // since the curse began, by the game's clock
        std::uint32_t seed = 1;  // the person's own: what is theirs stays theirs (which letters go first)
        bool reply = false;      // it answers somebody
    };
    inline std::string Shorten(const std::string& a_s, std::size_t a_words)   // its first words, for one that needs room behind
    {
        const auto b = Bits(a_s);
        std::string out;
        std::size_t n = 0;
        for (const auto& x : b) {
            if (x.word && n++ >= a_words) return out + "...";
            out += x.text;
        }
        return out;
    }
    inline std::string Trim(const std::string& a_s)
    {
        const auto a = a_s.find_first_not_of(" \t\r\n");
        return a == std::string::npos ? std::string{} : a_s.substr(a, a_s.find_last_not_of(" \t\r\n") - a + 1);
    }
    inline std::string Ended(std::string a_s)   // with a full stop, when it has no end of its own
    {
        a_s = Trim(a_s);
        return !a_s.empty() && WordByte(a_s, a_s.size() - 1) ? a_s + "." : a_s;
    }

    // What becomes of a message under a curse. The text as it is for a curse that does nothing to words.
    inline std::string Speak(const std::string& a_id, const std::string& a_text, const Speaker& a_who, Rng& a_rng)
    {
        const auto text = Trim(a_text);
        if (text.empty()) return a_text;
        const auto is = [&](const char* i) { return a_id == i; };
        const auto done = [&](std::string s) {
            s = Trim(s);
            return s.empty() ? text : Cut(std::move(s), kMost);
        };
        const auto lead = [&](std::vector<Bit>& a_b) {   // "@Hulda ": stays in front whatever happens to the rest
            std::string l;
            if (!a_b.empty() && !a_b[0].word && !a_b[0].text.empty() && a_b[0].text[0] == '@') l = a_b[0].text, a_b.erase(a_b.begin());
            return l;
        };
        auto bits = Bits(text);
        if (is("cheese-speech")) {
            static const std::array<const char*, 10> kNouns{ "cheese", "Eidar", "goat cheese", "cheese wheel", "sliced Eidar", "cheddar", "rind", "curd", "fondue", "whey" };
            static const std::array<const char*, 4> kShort{ "brie", "curd", "whey", "rind" };
            std::string last;
            for (auto& b : bits) {
                if (!b.word) continue;
                std::string c;
                do c = b.text.size() <= 3 ? One(a_rng, kShort) : One(a_rng, kNouns);
                while (c == last);
                last = c;
                b.text = LikeCase(c, b.text);
            }
            return done(Cut(Join(bits), 300));
        }
        if (is("crab-rave")) {
            static const std::array<const char*, 5> kClick{ "click", "clack", "clickity", "snip", "scuttle" };
            static const std::array<const char*, 12> k{ "I walk sideways now. It is faster.", "The tide is late again.", "My claws are bigger than yours.", "Who took my rock?", "This beach is mine.", "Butter is a crime.", "All arguments are won sideways.",
                "I have eyes on stalks and they saw that.", "Horkers think they are so large.", "Shells are clothes. Discuss.", "I pinch because I care.", "Do not speak to me of soup." };
            static const std::array<const char*, 8> kMood{ ":crabrage:", ":crabsmug:", ":crabparty:", ":crabhappy:", ":crabthink:", ":crablol:", ":crabclap:", ":crabshock:" };
            std::size_t n = 0;
            for (auto& b : bits) {
                if (b.word && b.text.size() > 3 && ++n % 4 == 3) b.text = LikeCase(One(a_rng, kClick), b.text);
            }
            return done(Cut(Ended(Join(bits)), 380) + " " + One(a_rng, k) + " " + One(a_rng, kMood));
        }
        if (is("petty-prophet")) {
            static const std::array<const char*, 14> k{ "I foresee soup.", "It is written: somebody will stub a toe.", "The stars speak of mild weather.", "Before the moons set, a door will be left open.", "I have seen it: the bread will be dry.", "A stranger will come. He will ask for directions.",
                "Dusk whispers of a missing sock.", "A great sneeze is coming.", "The prophecy is clear: there will be stairs.", "Someone here will soon say \"what?\"", "A cat will look at you, and know.", "I see a dark figure. No, that is the coat stand.", "One of you will run out of candles.", "Beware the third potato." };
            return done(One(a_rng, k) + " " + text);
        }
        if (is("rival-to-all")) {
            static const std::array<const char*, 12> k{ "Also, I challenge this chair to a duel.", "Whoever reads this: dawn, behind the stables, bring a sword.", "And you, cabbage. You know what you did. Swords at noon.", "I will fight the moon. Either of them.", "To the goose by the well: name your second.",
                "Prepare yourself, whoever is reading this over their shoulder.", "I also declare war on Tuesday. All of them.", "The staircase and I have unfinished business. At dawn.", "Fight me, soup.", "My left boot has insulted my right. They duel at sunset.", "I challenge the wind. It started it.", "The mirror looked at me first. Blades at noon." };
            return done(Ended(text) + " " + One(a_rng, k));
        }
        if (is("fine-print")) {
            static const std::array<const char*, 10> k{ "Offer void in Whiterun, and on days.", "The above is not a promise, a fact or my opinion.", "Terms apply. The terms are secret.", "Valid until you finish reading this.", "Any resemblance to the truth is unintended.", "By reading this you owe Clavicus Vile a small favour.",
                "Actual meaning may be the opposite.", "Not responsible for words said, implied or meant.", "Batteries of soul gems not included.", "Sincerity sold separately." };
            return done(text + " *" + One(a_rng, k));
        }
        if (is("footnotes")) {
            int n = 0;
            for (auto& b : bits) {
                if (b.word && b.text.size() > 3 && n < 3 && (n == 0 || Pick(a_rng, 3) == 0)) b.text += "[" + std::to_string(++n) + "]";
            }
            return done(Join(bits) + " [1] See note 2. [2] See note 3. [3] Disputed in note 1.");
        }
        if (is("bad-dog")) {
            static const std::array<const char*, 5> k{ "Awoooo!", "Awoo. Woof.", "Arf.", "Awooooooo...", "Grrr. Woof!" };
            return done(Ended(text) + " " + One(a_rng, k));
        }
        if (is("alphabetical")) {
            auto front = lead(bits);
            std::vector<std::string> w;
            for (const auto& b : bits) {
                if (b.word) w.push_back(b.text);
            }
            std::stable_sort(w.begin(), w.end(), [](const auto& a, const auto& b) { return Low(a) < Low(b); });
            for (const auto& x : w) front += (front.empty() || front.back() == ' ' ? "" : " ") + x;
            const char end = text.back();
            return done(front + (end == '!' || end == '?' ? std::string(1, end) : "."));
        }
        if (is("honest-orc")) {
            static const Words k = { { "good", "bad" }, { "great", "terrible" }, { "love", "hate" }, { "loves", "hates" }, { "best", "worst" }, { "beautiful", "ugly" }, { "brave", "cowardly" }, { "wise", "stupid" }, { "friend", "enemy" }, { "friends", "enemies" }, { "nice", "nasty" }, { "wonderful", "awful" },
                { "genius", "idiot" }, { "hero", "coward" }, { "clever", "daft" }, { "strong", "weak" }, { "thanks", "curses" }, { "welcome", "unwelcome" }, { "honest", "crooked" }, { "sweet", "sour" }, { "like", "loathe" }, { "happy", "furious" }, { "lovely", "vile" }, { "blessed", "damned" }, { "bless", "damn" }, { "handsome", "hideous" }, { "delicious", "disgusting" } };
            if (Swap(bits, k, true)) return done(Join(bits));
            static const std::array<const char*, 5> kNone{ "And your boots are ugly.", "I say that because I dislike you.", "Your mother would agree, sadly.", "You have the face of a turnip, and I mean that warmly.", "No offence taken, plenty meant." };
            return done(Ended(text) + " " + One(a_rng, kNone));
        }
        if (is("all-shall-burn")) {
            static const std::array<const char*, 6> k{ "ALL SHALL BURN.", "THE END IS HERE.", "NOTHING WILL REMAIN.", "TREMBLE.", "THUS IT ENDS.", "FLEE, OR DO NOT. IT IS THE SAME." };
            for (auto& b : bits) {
                if (b.word) b.text = Up(b.text);
            }
            return done(Ended(Join(bits)) + " " + One(a_rng, k));
        }
        if (is("daylight-only")) {
            static const Words k = { { "night", "day" }, { "nights", "days" }, { "tonight", "today" }, { "midnight", "noon" }, { "dark", "bright" }, { "darkness", "light" }, { "black", "white" }, { "shadow", "sunbeam" }, { "shadows", "sunbeams" }, { "death", "life" }, { "dead", "lively" }, { "die", "bloom" }, { "died", "bloomed" }, { "kill", "brighten" }, { "killed", "brightened" },
                { "vampire", "sun priest" }, { "vampires", "sun priests" }, { "draugr", "sunbathers" }, { "undead", "well-rested" }, { "necromancer", "gardener" }, { "grave", "flowerbed" }, { "tomb", "conservatory" }, { "crypt", "sunroom" }, { "evil", "radiant" }, { "sad", "sunny" }, { "cold", "warm" }, { "evening", "morning" }, { "cave", "meadow" }, { "blood", "lemonade" }, { "ghost", "butterfly" }, { "gloomy", "glowing" }, { "sleep", "sunbathe" }, { "moon", "sun" }, { "moons", "suns" } };
            Swap(bits, k, false);
            static const std::array<const char*, 5> kEnd{ "What a bright day!", "Let there be light, and plenty of it!", "Shine on!", "Everything is so well lit!", "The sun agrees!" };
            return done(Ended(Join(bits)) + " " + One(a_rng, kEnd));
        }
        if (is("by-permission")) return done(Ended(text) + " Said by permission of Molag Bal, who owns me until tomorrow.");
        if (is("local-produce")) {
            static const std::array<const char*, 12> kFood{ "slug", "woodlouse", "fresh mould", "damp moss", "skeever tail", "grave dirt", "centipede", "warm puddle", "toadstool", "bog beetle", "old sock", "worm" };
            static const std::array<const char*, 44> kEat{ "bread", "mead", "ale", "wine", "cheese", "apple", "apples", "stew", "soup", "pie", "pies", "meat", "beef", "venison", "fish", "salmon", "food", "dinner", "breakfast", "lunch", "supper", "meal", "milk", "honey", "potato", "potatoes", "cabbage", "cabbages", "leek", "leeks", "carrot", "carrots", "chicken", "egg", "eggs", "roll", "sweetroll", "sweetrolls", "beer", "drink", "drinks", "butter", "salt", "cake" };
            int n = 0;
            for (auto& b : bits) {
                if (!b.word) continue;
                const auto low = Low(b.text);
                if (std::none_of(kEat.begin(), kEat.end(), [&](const char* e) { return low == e; })) continue;
                b.text = LikeCase(One(a_rng, kFood), b.text), ++n;
            }
            return n ? done(Join(bits)) : done(Ended(text) + " Anyone for " + One(a_rng, kFood) + "?");
        }
        if (is("stolen-letters")) {   // one more every two hours, in an order of their own; three to begin with is no fun
            std::string order = "etaoinshrdlucmfwypvbgkjqxz";
            Rng own(a_who.seed);
            for (std::size_t i = 0; i < 12; ++i) std::swap(order[i], order[i + own() % (12 - i)]);
            const auto gone = order.substr(0, static_cast<std::size_t>(std::clamp(1 + a_who.hours / 2, 1, 9)));
            for (auto& b : bits) {
                if (b.word) std::erase_if(b.text, [&](char c) { return gone.find(static_cast<char>(std::tolower(static_cast<unsigned char>(c)))) != std::string::npos && static_cast<unsigned char>(c) < 0x80; });
            }
            const auto out = Trim(Join(bits));
            return std::any_of(out.begin(), out.end(), Letter) ? done(out) : done("... " + out);
        }
        if (is("achoo") || is("catching")) {
            static const std::array<const char*, 5> k{ "ACHOO", "aah... ACHOO", "tschoo!", "ACHOO! excuse me", "hnnk-CHOO" };
            std::string out;
            std::size_t words = 0, next = 1 + Pick(a_rng, 3);
            for (const auto& b : bits) {
                if (b.word && ++words == next && b.text.size() > 2) {
                    std::size_t mid = b.text.size() / 2;
                    while (mid && (static_cast<unsigned char>(b.text[mid]) & 0xC0) == 0x80) --mid;
                    out += b.text.substr(0, mid) + "- " + One(a_rng, k) + " -" + b.text.substr(mid);
                    next = words + 4 + Pick(a_rng, 5);
                    continue;
                }
                if (b.word && words == next) ++next;
                out += b.text;
            }
            return done(out.find("OO") == std::string::npos && out.find("oo!") == std::string::npos ? text + " ACHOO!" : out);
        }
        if (is("one-too-many")) {
            for (auto& b : bits) {
                if (!b.word) continue;
                std::string w;
                for (std::size_t i = 0; i < b.text.size(); ++i) {
                    const char c = b.text[i];
                    const bool h = i + 1 < b.text.size() && (b.text[i + 1] == 'h' || b.text[i + 1] == 'H');
                    if ((c == 's' || c == 'S') && !h) w += c == 's' ? "sh" : "Sh";
                    else w += c;
                }
                if (w.size() > 3 && Pick(a_rng, 6) == 0) {
                    const auto v = w.find_last_of("aeiou");
                    if (v != std::string::npos) w.insert(v, std::string(2, w[v]));
                }
                b.text = w;
                if (Pick(a_rng, 9) == 0) b.text += "... *hic*";
            }
            static const std::array<const char*, 6> k{ "I love you all.", "You're my besht friend.", "Who moved the floor?", "Anozzer one!", "Shhh. Don't tell the jarl.", "I'm fine. I'm FINE." };
            return done(Join(bits) + " " + One(a_rng, k));
        }
        if (is("other-words")) {
            static const std::array<const char*, 6> k{ "What they said.", "I said nothing. Or did I?", "These are not my words.", "Has anyone seen my words?", "I agree with whoever this was.", "My mouth is somewhere else today." };
            return done(a_who.before.empty() || Low(Trim(a_who.before)) == Low(text) ? One(a_rng, k) : a_who.before);
        }
        if (is("backwards-day")) {   // sign by sign, so letters of two bytes and emoji stay whole
            auto front = lead(bits);
            const auto rest = Trim(Join(bits));
            std::vector<std::string> signs;
            for (std::size_t i = 0; i < rest.size();) {
                std::size_t n = 1;
                while (i + n < rest.size() && (static_cast<unsigned char>(rest[i + n]) & 0xC0) == 0x80) ++n;
                auto one = rest.substr(i, n);
                if ((one == "\xEF\xB8\x8F" || one == "\xE2\x80\x8D") && !signs.empty()) signs.back() += one;   // belongs to the emoji before it
                else signs.push_back(std::move(one));
                i += n;
            }
            std::string out;
            for (auto it = signs.rbegin(); it != signs.rend(); ++it) out += *it == "(" ? ")" : *it == ")" ? "(" : *it;
            return done(front + (front.empty() || front.back() == ' ' ? "" : " ") + out);
        }
        if (is("nodding-off")) {
            std::size_t words = 0;
            for (const auto& b : bits) words += b.word;
            const auto stop = std::max<std::size_t>(1, words / 2 + Pick(a_rng, std::max<std::size_t>(1, words / 3)));
            std::string out;
            std::size_t n = 0;
            for (const auto& b : bits) {
                if (b.word && ++n >= stop) {
                    std::size_t half = std::max<std::size_t>(1, b.text.size() * 2 / 3);
                    while (half && half < b.text.size() && (static_cast<unsigned char>(b.text[half]) & 0xC0) == 0x80) --half;
                    out += b.text.substr(0, half);
                    break;
                }
                out += b.text;
            }
            return done(out + "zzz" + std::string(Pick(a_rng, 8), 'z'));
        }
        if (is("dream-diary")) {
            static const std::array<const char*, 22> k{ "Last night I dreamt I was a door, and everyone kept knocking.", "I dreamt the jarl was three goats in a coat. Nobody else noticed.", "In my dream I had to give a speech, and I only knew the word \"turnip\".", "I dreamt my teeth were septims and I paid for a horse with them.", "I was late for something all night, and it was a cabbage.",
                "I dreamt I could fly, but only an inch off the ground, and only sideways.", "In the dream my mother was a mudcrab, and she was disappointed in me.", "I dreamt I had married the staircase. It was a good marriage.", "All night I looked for the privy in a house made of bread.", "I dreamt a dragon asked me for directions, and I sent him the wrong way.",
                "In my dream everybody wore my hat.", "I dreamt I was at court without my trousers, and the court applauded.", "I dreamt the moon came down and wanted to borrow a cup of flour.", "I was a horse in my dream, and nobody was surprised.", "I dreamt I ate the whole of Winterhold. It was dry.", "In the dream I spoke fluent chicken, and they had nothing kind to say.",
                "I dreamt my boots left me for someone with better feet.", "I dreamt I was falling, and then somebody handed me a bill for it.", "Last night I was a statue, and a pigeon explained the war to me.", "I dreamt I owed a skeever an apology, and I think I still do.", "In my dream the bard knew only one song, and it was about me.", "I dreamt I found a door behind the wardrobe, and behind it another wardrobe." };
            return done(One(a_rng, k));
        }
        if (is("only-compliments")) {
            if (Swap(bits, Harsh(), false)) return done(Join(bits));
            static const std::array<const char*, 7> kNice{ "You look radiant today, all of you.", "And what lovely hair.", "I mean that with my whole heart.", "You deserve flowers.", "What a joy you are.", "Your smile could melt Winterhold.", "I am so proud of everyone." };
            return done(Ended(text) + " " + One(a_rng, kNice));
        }
        if (is("marked-work")) {
            static const std::array<const char*, 9> k{ "Untidy. See me.", "You were not listening again.", "An improvement on nothing.", "Show your reasoning.", "Too many words, too little said.", "Did you do this on the cart?", "Copied from your neighbour, who was wrong.", "Spelling! Again!", "Your sources are \"someone at the inn\"." };
            return done(text + " [" + std::to_string(1 + Pick(a_rng, 5)) + "/10. " + One(a_rng, k) + "]");
        }
        if (is("sums-first")) {
            const int a = 3 + static_cast<int>(Pick(a_rng, 7)), b = 4 + static_cast<int>(Pick(a_rng, 6));
            int off = static_cast<int>(Pick(a_rng, 9)) - 4;
            if (!off) off = 7;
            return done(std::to_string(a) + " times " + std::to_string(b) + " is " + std::to_string(std::max(1, a * b + off)) + ". Right? " + text);
        }
        if (is("gust")) {
            auto front = lead(bits);
            std::vector<std::string> w, was;
            for (const auto& b : bits) {
                if (b.word) w.push_back(b.text);
            }
            was = w;
            for (int k = 0; k < 6 && w == was; ++k) std::shuffle(w.begin(), w.end(), a_rng);
            std::size_t n = 0;
            for (auto& b : bits) {
                if (b.word) b.text = w[n++];
            }
            return done(front + (front.empty() || front.back() == ' ' ? "" : " ") + Join(bits) + (w.size() < 3 ? " *whoosh*" : ""));
        }
        if (is("with-love")) {
            static const std::array<const char*, 6> k{ "xoxo \U0001F495", "with all my love \U0001F496", "kisses, always yours \U0001F48B", "hugs and kisses \u2764\uFE0F", "forever your admirer \U0001F498", "thinking of you \U0001F497 xx" };
            return done(Ended(text) + " " + One(a_rng, k));
        }
        if (is("sorry-sorry")) {
            static const std::array<const char*, 5> kA{ "Sorry, everyone.", "Forgive me for speaking.", "I am so sorry to bother you.", "Sorry, sorry.", "I apologise in advance." };
            static const std::array<const char*, 5> kB{ "Sorry about the first sorry.", "And sorry for apologising.", "Sorry that was so long.", "Again, sorry for the sorry.", "I am sorry I was sorry." };
            return done(One(a_rng, kA) + " " + Ended(text) + " " + One(a_rng, kB));
        }
        if (is("swear-jar")) {
            const int n = HarshIn(text);
            return n ? done(Ended(text) + " [" + std::to_string(n) + (n > 1 ? " septims" : " septim") + " for the beggars. Stendarr thanks you.]") : done(text);
        }
        if (is("thalmor")) {
            static const std::array<const char*, 5> k{ "[This never happened. - The Thalmor]", "[Removed for your safety. - The Thalmor]", "[There is no such word. - The Thalmor]", "[You read nothing. - The Thalmor]", "[Corrected by the Embassy.]" };
            std::size_t words = 0, hit = 0;
            for (const auto& b : bits) words += b.word && b.text.size() > 2;
            const auto sure = Pick(a_rng, std::max<std::size_t>(1, words));
            std::size_t n = 0;
            for (auto& b : bits) {
                if (!b.word || b.text.size() <= 2) continue;
                if (n++ != sure && Pick(a_rng, 4)) continue;
                std::string bar;
                for (std::size_t i = 0; i < std::min<std::size_t>(b.text.size(), 9); ++i) bar += "\u2588";
                b.text = bar, ++hit;
            }
            return done(Join(bits) + " " + One(a_rng, k));
        }
        if (is("unasked-sermon")) {
            static const std::array<const char*, 9> k{ "And who raised you from the mud? Think on it, brothers and sisters.", "The faithless will read this and weep. The faithful will also read it.", "He was a man, and he became a god, and what have you done this week?", "Repent! Or at least sit up straight.", "Do not walk past me! I have a pamphlet!", "Your sins are many, and I have them in a list.",
                "Kneel, or stand, but do it with conviction!", "They tell us not to say His name. I say it louder. In the rain. Every day.", "Oh, you laugh now." };
            return done(Ended(text) + " " + One(a_rng, k));
        }
        if (is("big-voice")) {
            for (auto& b : bits) {
                if (b.word) b.text = Up(b.text);
            }
            auto s = Ended(Join(bits));
            while (!s.empty() && s.back() == '.') s.pop_back();
            return done(s + "!!!");
        }
        if (is("invoice")) {
            std::size_t words = 0;
            for (const auto& b : bits) words += b.word;
            return done(text + " [Reading: " + std::to_string(words) + (words == 1 ? " word" : " words") + ", " + std::to_string(std::max<std::size_t>(1, words / 3)) + " septims. Thank you for your custom.]");
        }
        return text;
    }

    // A dog, a friend, the library: the line that follows a post of theirs, and whose it is. {"", ""}: none.
    inline std::pair<std::string, std::string> After(const std::string& a_id, const std::string& a_name, Rng& a_rng)
    {
        if (a_id == "barbas-knows") {
            static const std::array<const char*, 10> k{ "Woof. That's a lie.", "Woof. I was there. It did not go like that.", "Woof. He owes the innkeeper money. Whoever 'he' is.", "Woof. Ask them about the goat.", "Woof. I can smell the truth, and it is not here.", "Woof. They practised that in front of a mirror.", "Woof. Half of that is true. I will not say which.", "Woof. They buried something behind the mill.", "Woof. That is my master's sort of promise.", "Woof. No further comment." };
            return { "Barbas", One(a_rng, k) };
        }
        if (a_id == "a-friend-heard") {
            static const std::array<const char*, 14> k{ "irons their boots.", "is afraid of geese.", "waves back at people who were waving at somebody else.", "has a favourite spoon, and it has a name.", "says \"you too\" when the innkeeper says \"enjoy your meal\".", "talks to cabbages, and pauses for the answer.", "once held a door open for an hour.", "practises their laugh.", "wears two left socks on purpose.", "cried at a puppet show. It was a comedy.", "has never understood the rules of tag.", "claps when the cart arrives.", "sleeps with a candle lit, because of the wardrobe.", "sings to their horse, badly." };
            return { "A Friend", "I heard that " + a_name + " " + One(a_rng, k) };
        }
        if (a_id == "overdue") {
            static const std::array<const char*, 7> k{ "is overdue. The fine now stands at %n septims.", "is overdue. It has noticed.", "is overdue. Mould on page 40 will be charged separately.", "is overdue. The Librarian does not sleep.", "is overdue. The fine now stands at %n septims and a memory.", "is overdue. It has begun reading them.", "is overdue. Kindly return it, or yourself." };
            auto s = "The book borrowed by " + a_name + " " + One(a_rng, k);
            if (const auto at = s.find("%n"); at != std::string::npos) s.replace(at, 2, std::to_string(7 + Pick(a_rng, 400)));
            return { "The Apocrypha Lending Desk", s };
        }
        return {};
    }
}
