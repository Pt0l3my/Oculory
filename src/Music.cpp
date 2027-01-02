#include "Oculory.h"
#include "PublicAPI.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <vector>

// 2.10.0: SkyTube Music (Music.cpp) — AI Bard Song Generation via SkyrimNet, real procedural Lute/Flute/Drum .wav
// tracks with synced karaoke lyrics, 50x50 auto vinyl cover studio (Phantasm/portrait + 50 backgrounds + 50 vinyl
// typography styles), event-stack deduplication (1 song per event stack, zero player bias), strict Skyrim Bard-faction
// pool, SKSE Menu cadence caps (default max 5/week, max 2/day), and 1.0-5.0 partial-decimal star ratings!

namespace
{
    using Clock = std::chrono::steady_clock;

    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(std::lround(v.get<double>())) : a_default, a_lo, a_hi);
    }
    std::int64_t UnixNow()
    {
        return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }
    double GameDaysNow()
    {
        if (auto* cal = RE::Calendar::GetSingleton()) return static_cast<double>(cal->GetDaysPassed());
        return 0.0;
    }

    std::filesystem::path DataDir()
    {
        wchar_t buf[MAX_PATH]{};
        const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        std::filesystem::path p(std::wstring(buf, n));
        return p.parent_path() / L"Data";
    }
    std::filesystem::path MusicRoot() { return Pictures::FolderFs() / L"music"; }
    std::filesystem::path SoundOf(const std::string& a_id)
    {
        return DataDir() / L"Sound" / L"FX" / L"Oculory" / L"music" / std::filesystem::path(a_id + ".wav");
    }
    std::string SoundGamePath(const std::string& a_id) { return "Sound\\FX\\Oculory\\music\\" + a_id + ".wav"; }

    struct LyricLine
    {
        float t0 = 0.0f, t1 = 0.0f;
        std::string text;
    };
    struct CommentRec
    {
        std::string who, text;
        std::int64_t at = 0;
    };
    struct SongRec
    {
        std::string id, who, title, genre, instrument, mood, place, hold, comment;
        int bpm = 108;
        float secs = 42.0f;
        bool explicitLyrics = false;
        bool audio = false;
        int bgStyle = 0;       // 0..49 procedural vinyl background style
        int textStyle = 0;     // 0..49 vinyl typography/album cover style
        int poseStyle = 0;     // 0..11 album meme pose + instrument overlay
        std::string avatar;    // composer portrait/Phantasm cutout path
        std::vector<LyricLine> lyrics;
        std::vector<std::string> eventKeys;   // consumed event-stack fingerprints
        std::string eventSummary;
        std::int64_t made = 0;
        double madeDay = 0.0;
        int plays = 0, basePlays = 0;
        std::map<std::string, float> ratings; // lower-case rater ("player" or NPC) -> 1.0..5.0 (0.1 step)
        std::vector<CommentRec> comments;
        std::map<std::string, int> reacts;
        std::set<std::string> myReacts;
    };

    std::mutex g_mx;
    std::vector<SongRec> g_songs;
    std::set<std::string> g_usedEvents;   // persisted consumed event fingerprints (zero duplication!)
    bool g_loaded = false;
    std::atomic<bool> g_worldReady{ false };
    std::atomic<bool> g_generating{ false };
    Clock::time_point g_nextCheck{};
    RE::BSSoundHandle g_play;
    std::string g_playingId;

    std::pair<float, int> RatingStats(const SongRec& s)
    {
        if (s.ratings.empty()) return { 0.0f, 0 };
        double sum = 0.0;
        for (const auto& [k, v] : s.ratings) sum += v;
        const float avg = static_cast<float>(std::round((sum / static_cast<double>(s.ratings.size())) * 10.0) / 10.0);
        return { avg, static_cast<int>(s.ratings.size()) };
    }

    int PlaysOf(const SongRec& s, std::int64_t nowUnix)
    {
        const double mins = std::max(0.0, static_cast<double>(nowUnix - s.made) / 60.0);
        return s.basePlays + s.plays + static_cast<int>(std::sqrt(mins) * (2.5 + s.basePlays * 0.14));
    }

    json SongToJson(const SongRec& s, bool a_forPage = false, std::int64_t a_nowUnix = 0)
    {
        json lyr = json::array();
        for (const auto& l : s.lyrics) lyr.push_back({ { "t0", l.t0 }, { "t1", l.t1 }, { "text", l.text } });
        json cmts = json::array();
        for (const auto& c : s.comments) cmts.push_back({ { "who", c.who }, { "text", c.text }, { "at", c.at } });
        json rx = json::object();
        for (const auto& [k, v] : s.reacts) if (v > 0) rx[k] = v;
        json myRx = json::array();
        for (const auto& k : s.myReacts) myRx.push_back(k);
        const auto [avg, cnt] = RatingStats(s);
        float myR = 0.0f;
        if (auto it = s.ratings.find("player"); it != s.ratings.end()) myR = it->second;

        json j = {
            { "id", s.id }, { "who", s.who }, { "title", s.title }, { "genre", s.genre },
            { "instrument", s.instrument }, { "mood", s.mood }, { "place", s.place }, { "hold", s.hold },
            { "comment", s.comment }, { "bpm", s.bpm }, { "secs", s.secs }, { "explicit", s.explicitLyrics },
            { "audio", s.audio }, { "bgStyle", s.bgStyle }, { "textStyle", s.textStyle }, { "poseStyle", s.poseStyle },
            { "avatar", s.avatar }, { "lyrics", lyr }, { "eventSummary", s.eventSummary },
            { "made", s.made }, { "madeDay", s.madeDay },
            { "plays", a_forPage ? PlaysOf(s, a_nowUnix) : s.plays }, { "basePlays", s.basePlays },
            { "rating", avg }, { "ratingCount", cnt }, { "myRating", myR },
            { "comments", cmts }, { "reacts", rx }, { "myReacts", myRx }
        };
        if (!a_forPage) {
            j["eventKeys"] = s.eventKeys;
            json rMap = json::object();
            for (const auto& [k, v] : s.ratings) rMap[k] = v;
            j["ratings"] = rMap;
        }
        return j;
    }

    SongRec SongFromJson(const json& j)
    {
        SongRec s;
        s.id = Util::JStr(j, "id");
        s.who = Util::JStr(j, "who");
        s.title = Util::JStr(j, "title");
        s.genre = Util::JStr(j, "genre");
        s.instrument = Util::JStr(j, "instrument");
        s.mood = Util::JStr(j, "mood");
        s.place = Util::JStr(j, "place");
        s.hold = Util::JStr(j, "hold");
        s.comment = Util::JStr(j, "comment");
        s.bpm = std::clamp(j.value("bpm", 108), 64, 185);
        s.secs = std::clamp(j.value("secs", 42.0f), 12.0f, 180.0f);
        s.explicitLyrics = j.value("explicit", false);
        s.audio = j.value("audio", false);
        s.bgStyle = std::clamp(j.value("bgStyle", 0), 0, 49);
        s.textStyle = std::clamp(j.value("textStyle", 0), 0, 49);
        s.poseStyle = std::clamp(j.value("poseStyle", 0), 0, 11);
        s.avatar = Util::JStr(j, "avatar");
        s.eventSummary = Util::JStr(j, "eventSummary");
        s.made = j.value("made", std::int64_t{ 0 });
        s.madeDay = j.value("madeDay", 0.0);
        s.plays = j.value("plays", 0);
        s.basePlays = j.value("basePlays", 18);
        if (j.contains("lyrics") && j["lyrics"].is_array()) {
            for (const auto& l : j["lyrics"]) {
                if (!l.is_object()) continue;
                LyricLine ll{ l.value("t0", 0.0f), l.value("t1", 3.0f), Util::JStr(l, "text") };
                if (!ll.text.empty()) s.lyrics.push_back(std::move(ll));
            }
        }
        if (j.contains("eventKeys") && j["eventKeys"].is_array()) {
            for (const auto& ek : j["eventKeys"]) if (ek.is_string()) s.eventKeys.push_back(ek.get<std::string>());
        }
        if (j.contains("ratings") && j["ratings"].is_object()) {
            for (const auto& [k, v] : j["ratings"].items()) {
                if (v.is_number()) s.ratings[k] = std::clamp(static_cast<float>(std::round(v.get<double>() * 10.0) / 10.0), 1.0f, 5.0f);
            }
        }
        if (j.contains("comments") && j["comments"].is_array()) {
            for (const auto& c : j["comments"]) {
                if (!c.is_object()) continue;
                CommentRec cr{ Util::JStr(c, "who"), Util::JStr(c, "text"), c.value("at", std::int64_t{ 0 }) };
                if (!cr.text.empty()) s.comments.push_back(std::move(cr));
            }
        }
        if (j.contains("reacts") && j["reacts"].is_object()) {
            for (const auto& [k, v] : j["reacts"].items()) if (v.is_number_integer() && v.get<int>() > 0) s.reacts[k] = v.get<int>();
        }
        if (j.contains("myReacts") && j["myReacts"].is_array()) {
            for (const auto& e : j["myReacts"]) if (e.is_string()) s.myReacts.insert(e.get<std::string>());
        }
        return s;
    }

    void LoadIndex()   // g_mx held
    {
        if (g_loaded) return;
        g_loaded = true;
        try {
            std::ifstream in(MusicRoot() / L"index.json", std::ios::binary);
            if (!in) return;
            const auto j = json::parse(in, nullptr, false);
            if (!j.is_object()) return;
            for (const auto& ek : j.value("usedEvents", json::array())) {
                if (ek.is_string()) g_usedEvents.insert(ek.get<std::string>());
            }
            for (const auto& sj : j.value("songs", json::array())) {
                auto s = SongFromJson(sj);
                if (s.id.empty() || !Util::IsLeafName(s.id)) continue;
                for (const auto& ek : s.eventKeys) g_usedEvents.insert(ek);
                g_songs.push_back(std::move(s));
            }
        } catch (...) {}
    }

    void SaveIndex()   // g_mx held
    {
        json songs = json::array(), used = json::array();
        for (const auto& s : g_songs) songs.push_back(SongToJson(s, false, 0));
        for (const auto& k : g_usedEvents) used.push_back(k);
        const json root = { { "songs", songs }, { "usedEvents", used } };
        std::error_code ec;
        std::filesystem::create_directories(MusicRoot(), ec);
        const auto path = MusicRoot() / L"index.json", tmp = MusicRoot() / L"index.json.tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return;
            out << Util::Dump(root);
        }
        std::filesystem::rename(tmp, path, ec);
    }

    void PushBrowser()
    {
        if (auto* host = Hosts::Get()) host->CallBrowser("obMusic", Util::Dump(json{ { "songs", Music::PageList() } }));
    }

    // ---- Procedural Stereo Bard Music Synthesizer (Lute / Flute / Drum + Bass Drone -> 44.1 kHz WAV) ----------------
    bool SynthesizeSongWav(const std::string& a_id, const std::string& a_instrument, const std::string& a_genre, int a_bpm, float a_secs, std::uint32_t a_seed)
    {
        constexpr int kRate = 44100;
        const int totalFrames = std::clamp(static_cast<int>(a_secs * kRate), kRate * 12, kRate * 95);
        Media::Pcm pcm;
        pcm.rate = kRate;
        pcm.channels = 2;
        pcm.samples.assign(static_cast<std::size_t>(totalFrames) * 2, 0);

        std::vector<float> bufL(static_cast<std::size_t>(totalFrames), 0.0f);
        std::vector<float> bufR(static_cast<std::size_t>(totalFrames), 0.0f);
        std::mt19937 rng(a_seed);

        const auto gLow = Util::Lower(a_genre);
        const auto inst = Util::Lower(a_instrument);
        const bool metal = gLow.find("metal") != std::string::npos || gLow.find("punk") != std::string::npos || gLow.find("rock") != std::string::npos;
        const bool synth = gLow.find("synth") != std::string::npos || gLow.find("lo-fi") != std::string::npos;
        const bool minor = metal || gLow.find("melanchol") != std::string::npos || gLow.find("ballad") != std::string::npos ||
                           gLow.find("eerie") != std::string::npos || gLow.find("rap") != std::string::npos || (a_seed % 3 != 0);

        // Musical scales (semitone offsets from root): Dorian (classic Skyrim bard), Aeolian, or Mixolydian
        const int scaleMinor[7] = { 0, 2, 3, 5, 7, 9, 10 };   // D Dorian (authentic Skyrim tavern feel)
        const int scaleMajor[7] = { 0, 2, 4, 5, 7, 9, 10 };   // Mixolydian / folk
        const int* sc = minor ? scaleMinor : scaleMajor;
        static constexpr float kRoots[5] = { 146.83f, 164.81f, 130.81f, 174.61f, 196.00f }; // D3, E3, C3, F3, G3
        const float rootHz = kRoots[a_seed % 5];
        auto noteHz = [&](int deg, int octShift) -> float {
            int d = ((deg % 7) + 7) % 7;
            int oct = octShift + (deg >= 0 ? deg / 7 : -((6 - deg) / 7));
            return rootHz * std::pow(2.0f, (sc[d] + oct * 12) / 12.0f);
        };

        // 4-bar chord progressions
        static constexpr int kProgs[4][4] = {
            { 0, 5, 2, 6 }, // i - VI - III - VII (epic Nordic)
            { 0, 3, 4, 0 }, // i - iv - v - i (tavern folk)
            { 0, 6, 5, 4 }, // Andalusian / dramatic bardic
            { 0, 2, 3, 6 }  // bright wandering shanty
        };
        const int* prog = kProgs[(a_seed >> 3) % 4];
        const float beatSec = 60.0f / static_cast<float>(std::clamp(a_bpm, 72, 168));
        const int beatSamples = std::max(4000, static_cast<int>(beatSec * kRate));
        const int totalBeats = std::max(16, totalFrames / beatSamples);

        auto addPluck = [&](int startS, int lenS, float hz, float amp, float pan, bool dist) {
            if (startS >= totalFrames || hz < 45.0f) return;
            const int endS = std::min(totalFrames, startS + lenS);
            const int period = std::max(8, static_cast<int>(std::lround(kRate / hz)));
            std::vector<float> dl(static_cast<std::size_t>(period), 0.0f);
            for (int k = 0; k < period; ++k) {
                const float ph = static_cast<float>(k) / static_cast<float>(period);
                dl[static_cast<std::size_t>(k)] = 0.65f * std::sin(ph * 6.283185f) + 0.35f * (std::uniform_real_distribution<float>(-1.0f, 1.0f)(rng));
            }
            const float gL = amp * (1.0f - std::clamp(pan, 0.0f, 1.0f) * 0.45f);
            const float gR = amp * (0.55f + std::clamp(pan, 0.0f, 1.0f) * 0.45f);
            const float decay = dist ? 0.9965f : 0.9942f;
            int idx = 0;
            for (int i = startS; i < endS; ++i) {
                const int nxt = (idx + 1) % period;
                float s = dl[static_cast<std::size_t>(idx)];
                dl[static_cast<std::size_t>(idx)] = 0.5f * (s + dl[static_cast<std::size_t>(nxt)]) * decay;
                idx = nxt;
                if (dist) s = std::tanh(s * 2.8f) * 0.7f;
                const float env = (i - startS < 120) ? static_cast<float>(i - startS) / 120.0f : 1.0f;
                bufL[static_cast<std::size_t>(i)] += s * env * gL;
                bufR[static_cast<std::size_t>(i)] += s * env * gR;
            }
        };

        auto addFlute = [&](int startS, int lenS, float hz, float amp, float pan) {
            if (startS >= totalFrames || hz < 90.0f) return;
            const int endS = std::min(totalFrames, startS + lenS);
            const float gL = amp * (1.0f - pan * 0.4f), gR = amp * (0.6f + pan * 0.4f);
            float phase = 0.0f;
            for (int i = startS; i < endS; ++i) {
                const float t = static_cast<float>(i - startS) / static_cast<float>(kRate);
                const float u = static_cast<float>(i - startS) / static_cast<float>(std::max(1, endS - startS));
                const float env = std::min(1.0f, u * 10.0f) * std::min(1.0f, (1.0f - u) * 5.0f);
                const float vib = 1.0f + 0.008f * std::sin(t * 34.0f);
                phase += (6.283185f * hz * vib) / static_cast<float>(kRate);
                const float breath = std::uniform_real_distribution<float>(-0.04f, 0.04f)(rng);
                const float s = (std::sin(phase) * 0.78f + std::sin(phase * 2.0f) * 0.18f + std::sin(phase * 3.0f) * 0.06f + breath) * env;
                bufL[static_cast<std::size_t>(i)] += s * gL;
                bufR[static_cast<std::size_t>(i)] += s * gR;
            }
        };

        auto addDrum = [&](int startS, float pitchHz, float amp, bool snare) {
            const int lenS = std::min(totalFrames - startS, static_cast<int>(kRate * (snare ? 0.16f : 0.24f)));
            if (lenS <= 0) return;
            float ph = 0.0f;
            for (int k = 0; k < lenS; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(kRate);
                const float env = std::exp(-t * (snare ? 22.0f : 14.0f));
                const float f = pitchHz * (0.45f + 0.55f * std::exp(-t * 28.0f));
                ph += 6.283185f * f / static_cast<float>(kRate);
                const float noise = snare ? std::uniform_real_distribution<float>(-0.6f, 0.6f)(rng) : 0.0f;
                const float s = (std::sin(ph) * (snare ? 0.35f : 0.92f) + noise) * env * amp;
                bufL[static_cast<std::size_t>(startS + k)] += s;
                bufR[static_cast<std::size_t>(startS + k)] += s;
            }
        };

        // Compose structured repeating motif (verse + chorus phrasing)
        int motif[8];
        for (int k = 0; k < 8; ++k) motif[k] = std::uniform_int_distribution<int>(0, 6)(rng);

        for (int b = 0; b < totalBeats; ++b) {
            const int bar = b / 4;
            const int inBar = b % 4;
            const int chordDeg = prog[bar % 4];
            const int s0 = b * beatSamples;
            const bool isChorus = ((bar / 4) % 2) == 1;

            // Bass / power root on beat 0 & 2
            if (inBar == 0 || (inBar == 2 && (isChorus || metal))) {
                addPluck(s0, beatSamples * 2, noteHz(chordDeg, -1), metal ? 0.34f : 0.28f, 0.5f, metal);
            }
            // Lute / synth chord arpeggio on eighth notes
            const int arpNotes[4] = { chordDeg, chordDeg + 2, chordDeg + 4, chordDeg + (isChorus ? 7 : 2) };
            for (int sub = 0; sub < 2; ++sub) {
                const int st = s0 + sub * (beatSamples / 2);
                const int deg = arpNotes[(inBar * 2 + sub) % 4];
                addPluck(st, static_cast<int>(beatSamples * 1.4f), noteHz(deg, 0),
                    (inst == "lute" ? 0.26f : 0.18f) * (isChorus ? 1.15f : 0.92f), sub == 0 ? 0.28f : 0.72f, metal || synth);
            }
            // Lead melody (flute or high lute)
            if (inst == "flute" || isChorus || (b % 2 == 0)) {
                const int melDeg = chordDeg + motif[(b % 8)] % 5;
                const float hz = noteHz(melDeg, 1);
                if (inst == "flute" || (!metal && isChorus && (b % 2 == 0))) {
                    addFlute(s0, static_cast<int>(beatSamples * (inBar == 3 ? 1.4f : 0.92f)), hz, inst == "flute" ? 0.25f : 0.16f, 0.55f);
                } else {
                    addPluck(s0, static_cast<int>(beatSamples * 1.2f), hz, 0.22f, 0.62f, metal);
                }
            }
            // Tavern drum / metal percussion
            if (inBar == 0 || (inBar == 2 && (isChorus || inst == "drum" || metal))) {
                addDrum(s0, metal ? 62.0f : 78.0f, inst == "drum" ? 0.42f : 0.28f, false);
            }
            if (inBar == 1 || inBar == 3) {
                addDrum(s0, 185.0f, (isChorus || inst == "drum" || metal) ? 0.24f : 0.14f, true);
            }
        }

        // Gentle fade-in / fade-out & soft-clip normalization to 16-bit stereo PCM
        const int fadeIn = std::min(totalFrames / 8, kRate / 2);
        const int fadeOut = std::min(totalFrames / 6, kRate * 2);
        for (int i = 0; i < totalFrames; ++i) {
            float env = 1.0f;
            if (i < fadeIn) env *= static_cast<float>(i) / static_cast<float>(std::max(1, fadeIn));
            if (i > totalFrames - fadeOut) env *= static_cast<float>(totalFrames - i) / static_cast<float>(std::max(1, fadeOut));
            const float l = std::tanh(bufL[static_cast<std::size_t>(i)] * env * 0.92f);
            const float r = std::tanh(bufR[static_cast<std::size_t>(i)] * env * 0.92f);
            pcm.samples[static_cast<std::size_t>(i) * 2] = static_cast<std::int16_t>(std::clamp(static_cast<int>(std::lround(l * 30000.0f)), -32767, 32767));
            pcm.samples[static_cast<std::size_t>(i) * 2 + 1] = static_cast<std::int16_t>(std::clamp(static_cast<int>(std::lround(r * 30000.0f)), -32767, 32767));
        }

        std::error_code ec;
        std::filesystem::create_directories(SoundOf(a_id).parent_path(), ec);
        return Media::WriteWav(SoundOf(a_id), pcm);
    }

    // ---- Strict Skyrim Bard Pool (Bard Faction + Known Skyrim NPCs ONLY; zero outside-Skyrim NPCs!) ----------------
    struct BardCand
    {
        std::string name, role, place, hold;
        RE::FormID fid = 0;
    };

    bool IsSkyrimHoldOrPlace(const std::string& a_where)
    {
        const auto lo = Util::Lower(a_where);
        if (lo.empty()) return true;
        static constexpr const char* kOutside[] = {
            "solstheim", "raven rock", "tel mithryn", "skaal", "apocrypha", "soul cairn",
            "sovngarde", "coldharbour", "skuldafn", "forgotten vale", "blackreach", "wyrmstooth",
            "cyrodiil", "bruma", "elsweyr", "high rock", "morrowind", "summerset", "hammerfell"
        };
        for (const char* o : kOutside) if (lo.find(o) != std::string::npos) return false;
        return true;
    }

    bool IsSkyrimBardRosterRow(const WorldChat::RosterRow& r)
    {
        if (r.group == "divine" || r.name.empty()) return false;
        const auto place = Whereabouts::PlaceOf(r.name);
        if (!IsSkyrimHoldOrPlace(place)) return false;
        const auto roleLo = Util::Lower(r.role);
        const auto badgeLo = Util::Lower(r.badge);
        const auto nameLo = Util::Lower(r.name);
        if (badgeLo.find("bard") != std::string::npos || roleLo.find("bard") != std::string::npos ||
            roleLo.find("minstrel") != std::string::npos || roleLo.find("lute") != std::string::npos ||
            roleLo.find("singer") != std::string::npos || roleLo.find("song") != std::string::npos) {
            return true;
        }
        static const std::set<std::string> kSkyrimBards = {
            "mikael", "sven", "lisette", "lurbuk", "ogmund", "pantea ateia", "viarmo", "giraud gemane",
            "inge six fingers", "karita", "lynly star-sung", "luaffyn", "talsgar the wanderer",
            "illdi", "jorn", "ataf", "bendt", "ange the song-bearer", "llewellyn the nightingale",
            "sonir", "oriella"
        };
        if (kSkyrimBards.contains(nameLo)) return true;
        // Also verify live Skyrim Bard factions (JobBardFaction 0x000330B5, BardsCollegeFaction 0x00029DB0)
        if (r.base) {
            if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(r.base)) {
                static auto* fJobBard = RE::TESForm::LookupByID<RE::TESFaction>(0x000330B5);
                static auto* fBardsCol = RE::TESForm::LookupByID<RE::TESFaction>(0x00029DB0);
                for (const auto& fr : npc->factions) {
                    if ((fJobBard && fr.faction == fJobBard) || (fBardsCol && fr.faction == fBardsCol)) {
                        if (fr.rank >= 0) return true;
                    }
                }
            }
        }
        return false;
    }

    std::vector<BardCand> EligibleSkyrimBards()
    {
        std::vector<BardCand> out;
        for (const auto& r : WorldChat::Roster()) {
            if (!IsSkyrimBardRosterRow(r)) continue;
            const auto wp = Whereabouts::PlaceOf(r.name);
            std::string place = wp.empty() ? (r.role.empty() ? std::string("Bards College, Solitude") : r.role) : wp;
            std::string hold = "Skyrim";
            const auto pl = Util::Lower(place);
            if (pl.find("whiterun") != std::string::npos || pl.find("bannered") != std::string::npos || pl.find("riverwood") != std::string::npos) hold = "Whiterun Hold";
            else if (pl.find("solitude") != std::string::npos || pl.find("winking") != std::string::npos || pl.find("bards") != std::string::npos) hold = "Haafingar";
            else if (pl.find("riften") != std::string::npos || pl.find("bee and barb") != std::string::npos || pl.find("ivarstead") != std::string::npos) hold = "The Rift";
            else if (pl.find("windhelm") != std::string::npos || pl.find("candlehearth") != std::string::npos) hold = "Eastmarch";
            else if (pl.find("markarth") != std::string::npos || pl.find("silver-blood") != std::string::npos) hold = "The Reach";
            else if (pl.find("falkreath") != std::string::npos || pl.find("dead man") != std::string::npos) hold = "Falkreath Hold";
            else if (pl.find("morthal") != std::string::npos || pl.find("moorside") != std::string::npos) hold = "Hjaalmarch";
            else if (pl.find("dawnstar") != std::string::npos || pl.find("windpeak") != std::string::npos) hold = "The Pale";
            else if (pl.find("winterhold") != std::string::npos || pl.find("frozen hearth") != std::string::npos) hold = "Winterhold";
            out.push_back({ r.name, r.role.empty() ? std::string("Skyrim Bard") : r.role, place, hold, r.base });
        }
        return out;
    }

    // ---- Fresh Notable Event Stack Collector (Zero Player Bias + Strict Event-Stack Deduplication!) ----------------
    struct EventItem
    {
        std::string key;
        std::string text;
        int score = 0;
    };

    std::string FingerprintEvent(const std::string& a_src, const std::string& a_txt)
    {
        std::string norm;
        norm.reserve(80);
        for (char c : a_txt) {
            if (std::isalnum(static_cast<unsigned char>(c))) {
                norm.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
                if (norm.size() >= 64) break;
            }
        }
        std::uint64_t h = 14695981039346656037ull;
        for (char c : a_src) { h ^= static_cast<unsigned char>(c); h *= 1099511628211ull; }
        for (char c : norm) { h ^= static_cast<unsigned char>(c); h *= 1099511628211ull; }
        return std::format("{}:{:016x}", a_src, h);
    }

    std::vector<EventItem> CollectFreshEvents(bool a_allowFallback)
    {
        std::set<std::string> used;
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            used = g_usedEvents;
        }
        std::vector<EventItem> cands;
        std::set<std::string> seen;

        // 1. Oculory World Chat notable news, rulings, contest wins & viral posts (ZERO player preference!)
        for (const auto& p : WorldChat::Recent(80)) {
            if (p.text.size() < 24) continue;
            int sc = 0;
            if (p.type == "news") sc = 90;
            else if (p.type == "system" || p.who == "the Network") sc = 78;
            else if (p.likes + p.dislikes >= 4) sc = 65 + (p.likes + p.dislikes) * 4;
            else if (p.type == "chat" && p.text.size() > 55) sc = 35;
            if (sc <= 0) continue;
            const std::string line = (p.who.empty() ? std::string("Skyrim News: ") : (p.who + ": ")) + Util::Utf8Prefix(p.text, 180);
            const auto key = FingerprintEvent("wc", line);
            if (used.contains(key) || !seen.insert(key).second) continue;
            cands.push_back({ key, line, sc });
        }

        // 2. SkyrimNet recent game events (dragon kills, hold happenings, public drama — neutral across all actors)
        if (PublicGetRecentEvents && SkyNet::Available()) {
            const std::string raw = PublicGetRecentEvents(0, 40, "");
            if (!raw.empty()) {
                try {
                    const auto j = json::parse(raw, nullptr, false);
                    if (j.is_array()) {
                        for (const auto& ev : j) {
                            if (!ev.is_object()) continue;
                            const auto type = Util::Lower(Util::JStr(ev, "type"));
                            if (type == "npc_thoughts" || type == "player_thoughts" || type == "heartbeat") continue;
                            const auto content = Util::Trim(Util::JStr(ev, "content"));
                            if (content.size() < 25) continue;
                            int sc = (type.find("death") != std::string::npos || type.find("kill") != std::string::npos ||
                                      type.find("dragon") != std::string::npos || type.find("crime") != std::string::npos ||
                                      type.find("quest") != std::string::npos || type.find("news") != std::string::npos) ? 85 : 42;
                            const auto line = Util::Utf8Prefix(content, 190);
                            const auto key = FingerprintEvent("sn", line);
                            if (used.contains(key) || !seen.insert(key).second) continue;
                            cands.push_back({ key, line, sc });
                        }
                    }
                } catch (...) {}
            }
        }

        std::sort(cands.begin(), cands.end(), [](const EventItem& a, const EventItem& b) { return a.score > b.score; });
        if (cands.size() > 4) cands.resize(4);

        // Only for explicit manual menu test button if literally zero fresh events exist yet
        if (cands.empty() && a_allowFallback) {
            const auto day = static_cast<int>(std::floor(GameDaysNow()));
            const auto key = std::format("tavern_ballad_day_{}_{}", day, UnixNow());
            cands.push_back({ key, std::format("Life across Skyrim's taverns and holds on day {} — rumors, rivalries, and fresh gossip around the hearth.", day), 30 });
        }
        return cands;
    }

    void SeedNpcRatings(SongRec& s, std::mt19937& rng)
    {
        const auto roster = WorldChat::Roster();
        std::vector<std::string> voters;
        for (const auto& r : roster) {
            if (r.group == "divine" || Util::Lower(r.name) == Util::Lower(s.who)) continue;
            voters.push_back(r.name);
        }
        std::shuffle(voters.begin(), voters.end(), rng);
        const int n = std::min<int>(static_cast<int>(voters.size()), std::uniform_int_distribution<int>(4, 11)(rng));
        const float baseQuality = std::uniform_real_distribution<float>(3.1f, 4.7f)(rng);
        for (int i = 0; i < n; ++i) {
            const float jitter = std::uniform_real_distribution<float>(-1.1f, 0.9f)(rng);
            const float raw = std::clamp(baseQuality + jitter, 1.0f, 5.0f);
            s.ratings[Util::Lower(voters[static_cast<std::size_t>(i)])] = static_cast<float>(std::round(raw * 10.0f) / 10.0f);
        }
    }

    void FinalizeSong(BardCand a_bard, std::vector<EventItem> a_events, const json& a_plan)
    {
        static std::mt19937 rng{ std::random_device{}() };
        SongRec s;
        s.id = std::format("m{:x}_{:04x}", static_cast<std::uint64_t>(UnixNow()), std::uniform_int_distribution<int>(0, 0xFFFF)(rng));
        s.who = a_bard.name;
        s.place = a_bard.place;
        s.hold = a_bard.hold;
        s.title = Util::Trim(Util::JStr(a_plan, "title"));
        if (s.title.empty()) s.title = "Ballad of " + a_bard.hold;
        if (s.title.size() > 72) s.title = Util::Utf8Prefix(s.title, 72);
        s.genre = Util::Trim(Util::JStr(a_plan, "genre"));
        if (s.genre.empty()) s.genre = "Nordic Tavern Folk";
        const auto inst = Util::Lower(Util::Trim(Util::JStr(a_plan, "instrument")));
        s.instrument = (inst == "flute" || inst == "drum") ? inst : std::string("lute");
        s.mood = Util::Trim(Util::JStr(a_plan, "mood"));
        if (s.mood.empty()) s.mood = "rowdy";
        s.bpm = std::clamp(a_plan.value("bpm", 108), 72, 168);
        s.explicitLyrics = a_plan.value("explicit", false);
        s.comment = Util::Trim(Util::JStr(a_plan, "comment"));

        std::vector<std::string> rawLines;
        if (a_plan.contains("lyrics") && a_plan["lyrics"].is_array()) {
            for (const auto& ln : a_plan["lyrics"]) {
                if (ln.is_string()) {
                    const auto t = Util::Trim(ln.get<std::string>());
                    if (!t.empty()) rawLines.push_back(Util::Utf8Prefix(t, 120));
                }
            }
        }
        if (rawLines.size() < 4) {
            rawLines = {
                "Raise a horn across " + a_bard.hold + " tonight,",
                "Words fly faster than the northern light,",
                "From tavern rafters to the mountain stone,",
                "Every tale in Skyrim makes itself known!"
            };
        }
        // Time each lyric line smoothly to the song's BPM (intro 2.5s + ~2.8-3.6s per line + 3s outro)
        const float secPerLine = std::clamp(60.0f / static_cast<float>(s.bpm) * 5.0f, 2.2f, 4.2f);
        float cursor = 2.4f;
        for (const auto& line : rawLines) {
            s.lyrics.push_back({ cursor, cursor + secPerLine * 0.94f, line });
            cursor += secPerLine;
        }
        s.secs = std::clamp(cursor + 2.8f, 18.0f, 92.0f);

        // Pick one of 50 vinyl backgrounds + 50 vinyl typography styles + 12 album poses
        s.bgStyle = std::uniform_int_distribution<int>(0, 49)(rng);
        s.textStyle = std::uniform_int_distribution<int>(0, 49)(rng);
        s.poseStyle = std::uniform_int_distribution<int>(0, 11)(rng);
        s.avatar = Pictures::AvatarOf(a_bard.name);
        s.made = UnixNow();
        s.madeDay = GameDaysNow();
        s.basePlays = std::uniform_int_distribution<int>(14, 95)(rng);
        for (const auto& ev : a_events) {
            s.eventKeys.push_back(ev.key);
            if (!s.eventSummary.empty()) s.eventSummary += " | ";
            s.eventSummary += Util::Utf8Prefix(ev.text, 90);
        }

        const std::uint32_t seed = static_cast<std::uint32_t>(std::hash<std::string>{}(s.id + s.title));
        s.audio = SynthesizeSongWav(s.id, s.instrument, s.genre, s.bpm, s.secs, seed);
        SeedNpcRatings(s, rng);

        const std::string link = "http://skyrim.net/skytube/song/" + s.id;
        const std::string chatMsg = (!s.comment.empty() ? s.comment : std::format("Just dropped my new {} track \"{}\"! Give it a spin:", s.genre, s.title)) + " " + link;
        const std::string bardWho = s.who;
        const std::string songTitle = s.title;

        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            for (const auto& ek : s.eventKeys) g_usedEvents.insert(ek);
            g_songs.push_back(std::move(s));
            const std::size_t maxKept = static_cast<std::size_t>(Num("wcMusicKept", 80, 10, 200));
            while (g_songs.size() > maxKept) {
                std::error_code ec;
                std::filesystem::remove(SoundOf(g_songs.front().id), ec);
                g_songs.erase(g_songs.begin());
            }
            SaveIndex();
        }
        g_generating = false;

        logger::info("SkyTube Music: {} released '{}' ({}, {}, {} BPM, {:.0f}s)", bardWho, songTitle, a_plan.value("genre", std::string("Folk")), a_plan.value("instrument", std::string("lute")), a_plan.value("bpm", 108), cursor + 2.8f);
        Activity::Note(bardWho, std::format("released a new song '{}' on SkyTube Music ({})", songTitle, link));

        Util::RunOnGameThread([bardWho, chatMsg, link]() {
            PushBrowser();
            if (WorldChat::Enabled()) WorldChat::SaysNow(bardWho, chatMsg);
        });
    }

    bool StartBardGeneration(bool a_manual)
    {
        if (g_generating.exchange(true)) return false;
        if (!SkyNet::Available() || !PublicSendCustomPromptToLLM) {
            g_generating = false;
            return false;
        }
        auto bards = EligibleSkyrimBards();
        if (bards.empty()) {
            g_generating = false;
            return false;
        }
        auto events = CollectFreshEvents(a_manual);
        if (events.empty()) {
            g_generating = false;
            return false;
        }

        static std::mt19937 rng{ std::random_device{}() };
        const auto bard = bards[std::uniform_int_distribution<std::size_t>(0, bards.size() - 1)(rng)];

        json evArr = json::array(), covArr = json::array();
        for (const auto& e : events) evArr.push_back(e.text);
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            const std::size_t start = g_songs.size() > 14 ? g_songs.size() - 14 : 0;
            for (std::size_t i = start; i < g_songs.size(); ++i) {
                covArr.push_back(g_songs[i].title + " — " + Util::Utf8Prefix(g_songs[i].eventSummary, 80));
            }
        }

        const json ctx = {
            { "bard_name", bard.name },
            { "bard_role", bard.role },
            { "place", bard.place },
            { "hold", bard.hold },
            { "events", evArr },
            { "covered_titles", covArr }
        };
        const bool queued = PublicSendCustomPromptToLLM("oculory_song", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
            [bard, events](const char* a_resp, int a_ok) {
                if (!a_ok || !a_resp) {
                    g_generating = false;
                    return;
                }
                const std::string raw = a_resp;
                const auto o = raw.find('{'), c = raw.rfind('}');
                if (o == std::string::npos || c == std::string::npos || c <= o) {
                    g_generating = false;
                    return;
                }
                json plan;
                try { plan = json::parse(raw.substr(o, c - o + 1)); }
                catch (...) { g_generating = false; return; }
                Util::Spawn("SkyTube Music: synthesize song", [bard, events, plan = std::move(plan)]() {
                    Util::Safely("SkyTube Music: finalize", [&] { FinalizeSong(bard, events, plan); });
                });
            });
        if (!queued) g_generating = false;
        return queued;
    }
}

namespace Music
{
    void Init()
    {
        std::scoped_lock lock(g_mx);
        LoadIndex();
    }

    void SetWorldReady(bool a_ready) { g_worldReady = a_ready; }

    void Tick()
    {
        if (!g_worldReady.load() || !Flag("wcMusic", true) || g_generating.load() || Util::GameHalted()) return;
        const auto now = Clock::now();
        if (g_nextCheck != Clock::time_point{} && now < g_nextCheck) return;

        // Randomized organic check cadence (~4-9 real minutes between checks; strict game-day & game-week caps!)
        static std::mt19937 rng{ std::random_device{}() };
        g_nextCheck = now + std::chrono::seconds(std::uniform_int_distribution<int>(240, 540)(rng));

        const double curDay = GameDaysNow();
        const int maxDay = Num("wcMusicPerDay", 2, 1, 10);
        const int maxWeek = Num("wcMusicPerWeek", 5, 1, 20);
        int countDay = 0, countWeek = 0;
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            for (const auto& s : g_songs) {
                const double age = curDay - s.madeDay;
                if (age >= -0.05 && age < 1.0) ++countDay;
                if (age >= -0.05 && age < 7.0) ++countWeek;
            }
        }
        if (countDay >= maxDay || countWeek >= maxWeek) return;
        StartBardGeneration(false);
    }

    std::string DropNow()
    {
        if (!Flag("wcMusic", true)) return "SkyTube Music is switched off.";
        if (g_generating.load()) return "A Skyrim bard is already recording a track.";
        if (!StartBardGeneration(true)) return "Could not start song generation (SkyrimNet or Skyrim bards unavailable).";
        return "A Skyrim bard is composing and recording a new track now!";
    }

    json PageList()
    {
        json out = json::array();
        std::scoped_lock lock(g_mx);
        LoadIndex();
        const auto nowUnix = UnixNow();
        for (auto it = g_songs.rbegin(); it != g_songs.rend(); ++it) out.push_back(SongToJson(*it, true, nowUnix));
        return out;
    }

    json Find(const std::string& a_id)
    {
        std::scoped_lock lock(g_mx);
        LoadIndex();
        const auto nowUnix = UnixNow();
        for (const auto& s : g_songs) {
            if (s.id == a_id) return SongToJson(s, true, nowUnix);
        }
        return json();
    }

    void Play(const std::string& a_id)
    {
        if (g_play.IsValid()) g_play.Stop();
        g_playingId.clear();
        if (!Util::IsLeafName(a_id)) return;
        bool hasAudio = false;
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            for (auto& s : g_songs) {
                if (s.id != a_id) continue;
                hasAudio = s.audio;
                ++s.plays;
                break;
            }
            SaveIndex();
        }
        if (!hasAudio) return;
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!pc) return;
        if (!Util::SoundFromFile(g_play, SoundGamePath(a_id))) {
            logger::info("SkyTube Music: sound for {} could not play", a_id);
            return;
        }
        if (auto* root = pc->Get3D(false)) {
            auto* head = root->GetObjectByName("NPC Head [Head]");
            g_play.SetObjectToFollow(head ? head : root);
        }
        g_play.SetVolume(std::clamp(static_cast<float>(Num("wcMusicVolume", 80, 10, 100)) / 100.0f, 0.0f, 1.0f));
        g_play.Play();
        g_playingId = a_id;
    }

    void Stop()
    {
        if (g_play.IsValid()) g_play.Stop();
        g_playingId.clear();
    }

    void Rate(const std::string& a_id, float a_stars, const std::string& a_rater)
    {
        if (!Util::IsLeafName(a_id)) return;
        const float clamped = std::clamp(static_cast<float>(std::round(a_stars * 10.0f) / 10.0f), 1.0f, 5.0f);
        const std::string key = a_rater.empty() || Util::Lower(a_rater) == Util::Lower(Util::PlayerName()) ? std::string("player") : Util::Lower(a_rater);
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            for (auto& s : g_songs) {
                if (s.id != a_id) continue;
                s.ratings[key] = clamped;
                changed = true;
                break;
            }
            if (changed) SaveIndex();
        }
        if (changed) {
            if (key == "player") Ledger::Count("", "tube_engage");
            PushBrowser();
        }
    }

    std::string Comment(const std::string& a_id, const std::string& a_who, const std::string& a_text)
    {
        const auto txt = Util::Trim(a_text);
        if (!Util::IsLeafName(a_id) || txt.empty()) return "Write a comment first.";
        const std::string who = a_who.empty() ? Util::PlayerName() : a_who;
        bool ok = false;
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            for (auto& s : g_songs) {
                if (s.id != a_id) continue;
                s.comments.push_back({ who, Util::Utf8Prefix(txt, 400), UnixNow() });
                if (s.comments.size() > 80) s.comments.erase(s.comments.begin());
                ok = true;
                break;
            }
            if (ok) SaveIndex();
        }
        if (!ok) return "Song not found.";
        if (Util::Lower(who) == Util::Lower(Util::PlayerName())) Ledger::Count("", "tube_engage");
        PushBrowser();
        return {};
    }

    void React(const std::string& a_id, const std::string& a_emoji)
    {
        if (!Util::IsLeafName(a_id) || a_emoji.empty()) return;
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            LoadIndex();
            for (auto& s : g_songs) {
                if (s.id != a_id) continue;
                if (s.myReacts.contains(a_emoji)) {
                    s.myReacts.erase(a_emoji);
                    if (auto it = s.reacts.find(a_emoji); it != s.reacts.end() && --it->second <= 0) s.reacts.erase(it);
                } else {
                    s.myReacts.insert(a_emoji);
                    ++s.reacts[a_emoji];
                }
                changed = true;
                break;
            }
            if (changed) SaveIndex();
        }
        if (changed) {
            Ledger::Count("", "tube_engage");
            PushBrowser();
        }
    }

    int Count()
    {
        std::scoped_lock lock(g_mx);
        LoadIndex();
        return static_cast<int>(g_songs.size());
    }

    std::string Status()
    {
        std::scoped_lock lock(g_mx);
        LoadIndex();
        if (g_generating.load()) return "A Skyrim bard is composing and recording a new track...";
        const double curDay = GameDaysNow();
        int d = 0, w = 0;
        for (const auto& s : g_songs) {
            const double age = curDay - s.madeDay;
            if (age >= -0.05 && age < 1.0) ++d;
            if (age >= -0.05 && age < 7.0) ++w;
        }
        return std::format("{} song(s) on SkyTube Music ({}/{} today, {}/{} this week, {} event stack(s) covered).",
            g_songs.size(), d, Num("wcMusicPerDay", 2, 1, 10), w, Num("wcMusicPerWeek", 5, 1, 20), g_usedEvents.size());
    }
}
