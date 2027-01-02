#pragma once
#include "AngleCore.h"
// Module interfaces for Oculory. One header keeps the moving parts visible:
//
//   GameCapture --+
//   SkyNet -------+--> Chat (history, dedupe) --> Host (Magelight UI views) --> page
//   Input (Enter) ----> UIState (open/close) ---> Host focus
//   page messages ----> UIState::OnPage (game thread) --> SkyNet::HandleInput / Config::SavePage

namespace Util
{
    // A bare file name: no folder part, drive or stream, and not "." or "..", so joined to a folder it stays in that
    // folder. File names read back from the co-save or the plugin's own index files are checked with it (a shared or
    // edited save must not point a delete or a texture at a file elsewhere: folder / "C:\\x" is "C:\\x").
    inline bool IsLeafName(std::string_view a_name)
    {
        if (a_name.empty() || a_name == "." || a_name == ".." || a_name.size() > 200) return false;
        for (const char c : a_name) {
            if (c == '/' || c == '\\' || c == ':' || static_cast<unsigned char>(c) < 0x20) return false;
        }
        return true;
    }
    // 2.6.1: a picture's file under pictures/: a bare name, or one in the NSFW folder ("nsfw/selfie_x.jpg").
    inline bool IsPictureFile(std::string_view a_name)
    {
        if (a_name.starts_with("nsfw/")) a_name.remove_prefix(5);
        return IsLeafName(a_name);
    }
    // Game strings are not always UTF-8 (localized installs): replace bad bytes instead of throwing.
    inline std::string Dump(const json& j, int indent = -1)
    {
        return j.dump(indent, ' ', false, json::error_handler_t::replace);
    }
    bool OnMainThread();
    // Runs a task, a worker's body or a callback with every exception caught and logged: an uncaught one in an SKSE task
    // or a detached thread ends the game (1.12.0's whisper crash was a json type_error thrown in the world chat's tick).
    template <class F>
    void Safely(const char* a_what, F&& a_fn) noexcept
    {
        try {
            a_fn();
        } catch (const std::exception& e) {
            logger::error("{} failed: {}", a_what, e.what());
        } catch (...) {
            logger::error("{} failed: unknown error", a_what);
        }
    }
    // A detached worker thread whose body runs through Safely.
    template <class F>
    void Spawn(const char* a_what, F&& a_fn)
    {
        std::thread([a_what, fn = std::forward<F>(a_fn)]() mutable { Safely(a_what, fn); }).detach();
    }
    // 2.6.1: work on the game's thread that took long enough to be felt goes to the log by name, so a stutter can be traced.
    struct Took
    {
        const char* what;
        double over;
        std::chrono::steady_clock::time_point at = std::chrono::steady_clock::now();
        explicit Took(const char* a_what, double a_over = 12.0) : what(a_what), over(a_over) {}
        Took(const Took&) = delete;
        ~Took()
        {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count();
            if (ms >= over) logger::debug("Slow: {} held the game for {:.0f} ms", what, ms);
        }
    };
    // An SKSE task whose body runs through Safely.
    template <class F>
    void Task(const char* a_what, F&& a_fn)
    {
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([a_what, fn = std::forward<F>(a_fn)]() mutable {
                Took took(a_what);
                Safely(a_what, fn);
            });
        }
    }
    // Reads a field of a json object without throwing: the fallback when j is not an object (null included), the key
    // is missing or the value has another type.
    std::string JStr(const json& j, const char* key, std::string fallback = {});
    bool JBool(const json& j, const char* key, bool fallback = false);
    // Runs fn on the game thread: inline when already there, else as an SKSE task. Never call from inside a
    // Magelight render-thread callback (use the host's own poster there).
    void RunOnGameThread(std::function<void()> fn);
    std::string Trim(std::string_view s);
    std::string Lower(std::string_view s);
    // Text from game data (names, items, places, subtitles) as UTF-8: kept when it already is, else read as
    // Windows-1252, the code page of English and most Western plugins ("Arcadia's Cauldron" with a curly apostrophe).
    std::string GameText(std::string_view s);
    // 2.0.2: an actor no scan of nearby people should touch: deleted, disabled, or a studio copy.
    bool Gone(const RE::Actor* a);
    // 2.1.4: why someone can't be on Oculory now (they don't post, react, whisper back, take the device out or take
    // pictures): asleep, unconscious, held captive, down and bleeding out, paralysed, in a kill move, dead, or (near you)
    // in a fight. Someone far off is asleep when the game has them on a sleep package. nullptr: free. Game thread.
    const char* Unavailable(RE::Actor* actor);
    const char* UnavailableBase(RE::FormID base);   // a unique NPC by their base form (0 or not unique: nullptr)
    // 2.0.3: the game is paused (the pause menu, the inventory, the map...), at the main menu or loading: nothing
    // that sends a model request on its own starts then. Game thread.
    bool GameHalted();
    // 2.1.6: a clock that stands still while the game is paused (a menu, a load), for what NPCs do on their device and
    // for pictures: by the wall clock a menu left open used up their time, and a shot was given up as lost. Ticked once
    // a drawn frame (Eyes' camera update). Its time points are steady_clock's, behind it by the time spent paused.
    struct PlayClock
    {
        using duration = std::chrono::steady_clock::duration;
        using rep = duration::rep;
        using period = duration::period;
        using time_point = std::chrono::steady_clock::time_point;
        static constexpr bool is_steady = true;
        static inline std::atomic<rep> s_now{ 0 };
        static time_point now()
        {
            const auto v = s_now.load();
            return v ? time_point(duration(v)) : std::chrono::steady_clock::now();
        }
        static void Tick(bool a_running)   // game thread
        {
            static time_point last{};
            const auto real = std::chrono::steady_clock::now();
            if (!s_now.load()) s_now = real.time_since_epoch().count();
            else if (a_running) s_now += std::min<duration>(real - last, std::chrono::milliseconds(250)).count();
            last = real;
        }
        static duration Behind() { return std::chrono::steady_clock::now() - now(); }
        static time_point FromWall(time_point a_t) { return a_t - Behind(); }
        static time_point ToWall(time_point a_t) { return a_t + Behind(); }
    };
    // 2.1.1: a loose sound file to play (a_path under Data, "Sound\\FX\\Oculory\\x.wav"): data-relative as the
    // engine's resource IDs are, at priority 128 (2.1.0 and before asked for "Data\\Sound\\..." at priority 0, a handle
    // that came back valid but never sounded). Game thread.
    bool SoundFromFile(RE::BSSoundHandle& handle, const std::string& path);
    // 2.1.1: at most a_bytes of a UTF-8 text, cut at the last whole sign (substr(0, 400) could split one)
    std::string Utf8Prefix(const std::string& text, std::size_t bytes);
    // 2.1.1: the sound placed in the world at a_node and following it, through one of the game's own 3D output models
    // (mono, HRTF, fading with distance), so it is heard where it is, with spatial audio. A sound built from a file has
    // no output model of its own and played at your head. Call before Play. Game thread.
    bool Spatial(RE::BSSoundHandle& handle, RE::NiAVObject* node);   // false: no 3D output model (placed, not faded)
    float SpatialReach();                                             // how far a placed sound is heard (units)
    std::string PlayerName();
    float DistanceToPlayer(RE::TESObjectREFR* ref);
    // The instance of a Papyrus script attached to a form (a quest), or null. Game thread.
    RE::BSTSmartPointer<RE::BSScript::Object> BoundScript(RE::TESForm* form, const char* script);
}

// 2.0.7: Oculory_probe.log, what happens to the camera, the player, the menus and the input when a page takes the
// keyboard or an NPC takes a picture (setting: probe).
namespace Probe
{
    void Init();                           // kDataLoaded
    void OnLoad();                         // kPostLoadGame / kNewGame
    void BeforeUpdate();                   // game thread: the camera's update, before the game's
    void Frame();                          // game thread: after the game's camera update
    void Start(const std::string& why);    // game thread: a moment to record (or to mark in the record running)
    void Note(const std::string& what);    // any thread (2.1.4): a line in the record running (Oculory's views, the hold)
    void WritePose(const std::string& block);   // 2.10.0: append NPC body/mesh/pose snapshot to Oculory_pose_probe.log
}

// 2.0.8: Oculory's own DLSS NR (NVIDIA's neural rendering, "DLSS 5"), for the pictures it takes itself: eye pictures,
// selfies, photos, your picture button and meme pictures. OculoryNR.dll (SKSE/Plugins/Oculory) is Phantasm's NR library
// (PhantasmNRInProc.dll, MIT) built under Oculory's name, run from a worker thread of its own on a private copy of the
// player's nvngx_dlssnr.dll: an NR of its own beside Phantasm's, which covers only the pictures Phantasm draws.
// 2.8.8: Optional OGaze (Nexus #196580) SKSE Messaging API v2 bridge (zero hard dependency).
namespace OGazeLink
{
    void Init();                                                      // SKSEPluginLoad: listen for "OGaze"
    bool Available();                                                 // any thread
    void SetHandHeld(RE::Actor* actor, bool rightHand, bool held);    // game thread: notify OGaze a hand is held by Oculory
    void ReleaseHands(RE::Actor* actor);                              // game thread: release both hands
    bool HandsBusy(RE::Actor* actor);                                 // game thread: OGaze scene hands-busy flag
    bool Ignored(RE::Actor* actor);                                   // game thread: OGaze ignored-animation flag
    void HoldPlayerGaze(RE::Actor* actor, bool on);                   // game thread: hold/release OGaze player gaze
    bool IsDriving(RE::Actor* actor);                                 // game thread: true when OGaze owns actor's eyes
    void RegisterEyeCallback(void (*cb)(float));                      // 2.9.1: register post-OGaze frame callback so phone eye gaze is never overwritten
    void Clear();                                                     // game thread: load/revert cleanup
    std::string Status();                                             // any thread: for SKSE menu
}

// 2.0.9: OStim scenes (Scenes.cpp): who is in one, from OStim's mod events, and the selfies people take in them.
namespace Scenes
{
    void Init();                          // kDataLoaded: OStim's events (without OStim none come)
    void Revert();                        // a load: the scenes known are gone
    bool In(RE::Actor* actor);            // any thread
    std::vector<RE::FormID> With(RE::Actor* actor);   // any thread: the others in their scene
    // 2.6.1: the device used in a scene (wcSceneArm, with NSFW on; never in one with a child in it).
    bool MayHold(RE::Actor* actor);       // any thread
    struct Grip
    {
        char hand = 'r';
        RE::NiPoint3 at, ahead, up, right;   // where the device goes, and the way their face looks
    };
    std::optional<Grip> Hold(RE::Actor* actor, bool selfie);   // game thread, each frame: none: no hand of theirs is free ("free")
    // 2.6.3: a selfie's: the hand is kept to until it is let go, and the arm has come to where it is going.
    void Keep(RE::Actor* actor, char hand);   // game thread; 0: let go
    bool Settled(RE::Actor* actor);           // game thread
    bool ChildNear(RE::Actor* actor);     // game thread
    // An NPC asked for one in a talk (the TakeSelfie action): false with why.
    bool SelfieNow(RE::Actor* actor, std::string* why, std::uint32_t session = 0);   // game thread; session: Selfies' number for its picture (2.6.3)
    void Tick();                          // game thread, once a second: now and then a selfie in a scene (wcSceneShots)
    std::string Status();
}

// 2.1.0: Media (Media.cpp): Skyrim's own sound recorded (Windows 11's per-process loopback), and a short's WAV and MP4
// (H.264 and AAC through Media Foundation, looked up when first used).
namespace Media
{
    struct Pcm
    {
        std::vector<std::int16_t> samples;   // interleaved
        int rate = 48000, channels = 2;
    };
    std::int64_t Now100ns();                                    // QueryPerformanceCounter in 100 ns (the capture's clock)
    bool RecordStart(std::string& why);                         // any thread; false: refused (why)
    bool Recording();
    Pcm RecordStop(std::int64_t& startQpc100ns);                // the sound since RecordStart, silences filled in
    bool WriteWav(const std::filesystem::path& path, const Pcm& pcm);
    using FrameFn = std::function<bool(int index, std::vector<std::uint8_t>& bgra)>;   // frame `index`, BGRA top-down
    bool WriteMp4(const std::filesystem::path& path, int w, int h, int fps, int frames, const FrameFn& frame, const Pcm* audio, std::string& why);   // a worker
}

// 2.1.0: SkyTube shorts (Shorts.cpp): an NPC films a short on their device, selfie style (Phantasm's live view over a
// frame from their lens, their words in SkyrimNet speech with Skyrim's sound recorded); the page plays them.
namespace Shorts
{
    void CountViews();   // 2.3.0: for the ledger; game thread
    void Init();                                     // kDataLoaded: Phantasm's client
    void RegisterCue();                              // with World chat's SkyrimNet registrations
    void SetWorldReady(bool ready);
    bool Filming();                                  // any thread: recording now (no camera hop meanwhile)
    bool Busy();                                     // one being planned, filmed or made
    bool Available();                                // Phantasm there and shorts on
    bool Ready();                                    // available, none under way, and the wait since the last one is over
    bool Film(RE::Actor* actor);                     // game thread: this NPC films one (the sandbox)
    bool MayFilm(RE::Actor* actor);                  // game thread: one of World chat in the groups and factions ticked (no guards)
    void Vote(const std::string& id, int vote);      // your vote on SkyTube: 1, -1, 0
    std::string Comment(const std::string& id, const std::string& who, const std::string& text);   // 2.8.2: comment on a short; "" on success
    void React(const std::string& id, const std::string& emoji);   // 2.8.2: toggle an emoji reaction on a short
    void Rate(const std::string& id, float stars, const std::string& rater = {});   // 2.10.0: 1.0-5.0 partial-decimal star rating
    json Find(const std::string& id);                // 2.8.2: full short info for link previews & prompts, or null
    std::filesystem::path Folder();                  // 2.2.0: the shorts' own
    std::string FilmNow();                           // game thread: the nearest free NPC of World chat films one (the menu)
    void FilmYours();                                // 2.6.3, game thread: your own: what you see, filmed; again: stop
    bool FilmingYours();                             // any thread
    void Titled(const std::string& pic, const std::string& words);   // your post with a picture: the words are its short's title
    void FinalizeYours(const std::string& id, const std::string& stillFile, const std::string& dest, const std::string& title,
        const std::string& onScreen, const std::string& filter, const std::vector<std::string>& effects, float trimStart, float trimEnd, bool mute);   // 2.8.4: post-capture studio edits & routing
    void DiscardYours(const std::string& id);                                                                                                          // 2.8.4: discard unposted player short
    void Heard(RE::FormID speaker, const std::string& text);   // any thread: SkyrimNet dialogue
    void Frame();                                    // game thread, every frame
    json PageList();                                 // the shorts for SkyTube, newest first
    void Play(const std::string& id);                // game thread: SkyTube plays one: its sound
    void Stop();
    int Count();
    void Forget();                                   // deletes every short
    std::string Status();
}

// 2.10.0: SkyTube Music (Music.cpp): AI Bard Song generation via SkyrimNet, procedural Lute/Flute/Drum .wav playback,
// synced karaoke lyrics, 50x50 auto vinyl cover studio, event-stack deduplication, and 1.0-5.0 partial star ratings.
namespace Music
{
    void Init();
    void SetWorldReady(bool ready);
    void Tick();                                     // game thread: autonomous Skyrim bard cadence (default <=5/wk, <=2/day)
    std::string DropNow();                           // game thread: immediately trigger a Skyrim bard song drop
    json PageList();
    json Find(const std::string& id);
    void Play(const std::string& id);
    void Stop();
    void Rate(const std::string& id, float stars, const std::string& rater = {});
    std::string Comment(const std::string& id, const std::string& who, const std::string& text);
    void React(const std::string& id, const std::string& emoji);
    int Count();
    std::string Status();
}

// 2.0.9: Oculory Sandbox (Sandbox.cpp): free NPCs near the player spend a while on their device; in a jarl's hall the
// jarl or the housecarl may tell them off for it.
namespace Sandbox
{
    void Tick(const std::unordered_set<std::string>& wanted);   // game thread, once a second
    void Frame();                                               // game thread, every drawn frame
    void Revert();                                              // ends every session
    void Clear();                                               // a load: everything forgotten
    // 2.1.6 (wcPhysical): nobody does anything on Oculory unseen. Someone whose 3D is loaded posts, answers, reacts,
    // whispers, shops and befriends only with their device in hand; while they can't have it out nothing gets done, and
    // they know only what was there when they last looked. The far away are free, as before.
    enum class Use { Far, Ready, Wait };                        // not loaded (or the rule is off); in hand now; not yet
    Use Reach(const std::string& name);                         // game thread: Wait takes the device out when nothing is in the way
    bool HasOut(const std::string& name);                       // game thread: in hand still (or Far): what they did on it may land
    const char* Away(const std::string& name);                  // any thread: loaded, and something keeps the device away
    std::optional<std::int64_t> SeenUntil(const std::string& name);   // any thread: loaded: when they last looked (wall ms)
    // 2.1.7: a SkyrimNet event for someone who had to stop, or chose to stop, using their device: what they were doing
    // ("taking a selfie"), why (one of Slate::Blocked's reasons, or "told off", "saw it", "knocked down", "a break",
    // "done") and who by, where the reason does not say. Game thread.
    void NoteStop(RE::Actor* actor, const std::string& doing, const char* why, RE::Actor* by = nullptr, RE::Actor* other = nullptr);
    // 2.1.7: a talk (Skyrim's dialogue menu, its scripted lines, SkyrimNet's) goes on with the device in hand. It goes
    // away for a talk only when someone asks for that, or they choose to give someone their full attention (SkyrimNet's
    // actions PutResonatorAway and AskToPutResonatorAway), and stays away until that talk is over.
    void Spoke(RE::FormID speaker, RE::FormID listener, const std::string& text);   // any thread: a line said to someone (SkyrimNet)
    bool InTalk(RE::Actor* actor);                              // game thread: talking with someone now
    bool AskedAway(RE::Actor* actor);                           // game thread: put away for a talk that still goes on
    void RegisterTalk();                                        // SkyrimNet found: the two actions and their decorators
    void Touch(const std::string& name);                        // 2.8.7: reset an NPC's post-activity browsing linger timer on new phone stimulus
    std::vector<RE::FormID> Lookers();                          // any thread: the loaded people with their device out
    std::string Status();
}

// 2.8.5: Showing the phone screen to others (ShowPhone.cpp): NPCs bring up specific content (selfie, photo, meme,
// World chat post, SkyTube short, SkyBook profile, Flare item), close distance if needed, verbally notify the target
// when initiating autonomously, hold the screen perpendicularly toward the target's face for wcShowMinSeconds..Max,
// track their face height, follow closely, and turn naturally with their legs when outside comfortable arm range.
namespace ShowPhone
{
    void RegisterActions();                                     // SkyrimNet native actions (ShowPhone, AskToShowPhone) & decorators
    void Tick(const std::unordered_set<std::string>& wanted);   // game thread, once a second (autonomous NPC shows)
    void Frame();                                               // game thread, every drawn frame
    void Spoke(RE::FormID speaker, RE::FormID listener, const std::string& text);   // any thread: dialogue tracking for AskToShowPhone
    void Clear();                                               // load / revert cleanup
    bool Active(RE::Actor* actor);                              // any thread: currently in a ShowPhone session
    json ShowingTo(RE::FormID viewerFid);                       // any thread: {by, summary, kind} if shown to viewer now, else null
    json CatalogFor(RE::FormID actorFid);                       // any thread: brief showable items for prompt context
    std::string Start(RE::Actor* actor, RE::Actor* target, const std::string& content, const std::string& kind = "auto", bool spontaneous = false);   // game thread
    std::string TestNearest();                                  // game thread: SKSE menu test button
    std::string Status();                                       // any thread: for SKSE menu
}

namespace Neural
{
    void Init();          // kDataLoaded, after Config::Load: starts NR (while the game loads to its menu) when nrEnabled
    void OnSetting();     // nrEnabled changed in the menu: started now if it was turned on
    // Any thread but the game's: the picture (RGBA8, sRGB) through NR, in place. False, the picture as it was, when NR
    // is off, not running, busy past its wait or fails. Blocks while NR works on it (its passes; a second or so).
    bool Process(std::vector<std::uint8_t>& rgba, int w, int h, const char* what);
    std::string Status();  // a line for the menu
    // An NPC's picture is saved, described and posted as taken, and NR runs over its file after: as soon as it can, with a
    // wait between two of them (nrAsap, nrCooldown; 2.2.1), or only while the game is paused or loading (2.1.1). The pages
    // show the new file once it is there (Pictures::Rewritten).
    bool Deferred();       // NR is on: the saved file is for Later
    void Later(const std::filesystem::path& jpg, int quality, const char* what);   // any thread: the saved file, done later
    void Tick();           // game thread, about once a second: whether the game is paused (menus, loading) now
}

namespace Migrate
{
    void Run();             // first start: SNChatbox's settings, data, pictures and shots copied into Oculory's folders
    bool OldModLoaded();    // SNChatbox.dll is loaded too (the old mod still enabled)
    void ToPrisma();        // 2.0.5: drawing through PrismaUI: Magelight's pictures and avatars copied beside its page, once
}

// Parties and faction chat (Party.cpp, 2.0.0): the player's party (the player and their followers, others by invitation:
// SeverActions tag-alongs), NPC parties, invites, party and faction chat, faction ranks and leaders.
namespace Party
{
    void Init();                                      // kDataLoaded
    bool On();
    void Tick();                                      // game thread
    void Hold(std::chrono::steady_clock::duration step);   // 2.0.4: a menu was open this long: what waits moves on
    json State();                                     // for the page (cbParty)
    void PushPage();
    std::string PublicTagOf(const std::string& name); // a public party's name for its member, else ""
    std::string Recall(const std::string& name, std::size_t lines = 6);   // their party (and its private chat) for a talk; any thread
    std::string RankOf(const std::string& name);      // their faction rank's title ("Arch-Mage of the College"), "" none
    json PlayerRanks();                               // [{badge, title, leader}]
    std::string Say(const std::string& channel, const std::string& text, const std::string& faction);   // "party" or "faction"; why not, or ""
    void Invite(const std::string& name);
    // 2.7.0, for Minds: invitations between NPCs that wait for their answer, and an NPC who invites or answers ("" you).
    // Game thread, but for NameFor.
    struct Asked { std::string from, to, name, why; };
    std::vector<Asked> Waiting();
    std::string NameFor(const std::string& who);      // the party they are in, "" none
    bool MayInvite(const std::string& from, const std::string& to);
    void Propose(const std::string& from, const std::string& to, const std::string& name, const std::string& why);
    void Reply(const std::string& to, const std::string& from, bool yes);
    void Kick(const std::string& name);
    void Leave();
    void Rename(const std::string& name);
    void SetPublic(bool isPublic);
    void Answer(std::uint32_t inviteId, bool accept); // the invite dialog (0: the pending one)
    void RaiseLimit();                                // the party limit raised to the party's size
    void SetFaction(const std::string& badge);        // the faction /f writes to
    bool Command(const std::string& line);            // "/p", "/f", "/invite"...: true when it was one
    json Save();
    void Load(const json& j);
    void Restore();   // 2.3.0: the save's party and faction chat back in the box
    void Clear();
}

// The avatar studio (Studio.cpp, 2.0.0): portraits of the network's people who were never near the player, from a
// temporary copy of each; the scanner window, the background trickle and the avatar report.
// The dragons' portraits, painted from their own model files (Dragons.cpp, 2.7.2): nothing is placed in the world for them.
namespace Dragons
{
    bool On();
    bool Is(const std::string& name);                 // any thread
    bool IsNpc(const RE::TESNPC* npc);                // 2.8.2: template-aware dragon check (handles FoxRace TPLT placeholders)
    bool IsTrueDragon(const RE::TESNPC* npc);         // 2.10.2: requires real dragon skeleton/race (excludes bosses tagged ActorTypeDragon)
    void Again(const std::string& name);              // any thread: painted anew
    void Tick();                                      // game thread, once a second
    void Clear();                                     // a game is loaded
}

namespace Studio
{
    void Init();
    void Tick();                                      // game thread, once a second
    bool Start(bool fromMenu);                        // the scanner; game thread
    void Stop();
    void OnPage(const std::string& cmd, const std::string& arg);   // scanAnswer, scanStop, scanClose
    void OnBoxClosed();                               // the box lost the input: the ask is No, a scan stops
    void OnBoxOpened();                               // the box got the input: a window waiting for it shows
    json Status();                                    // for the menu
    bool IsCopy(RE::FormID id);                       // a studio copy (until it is deleted); any thread
    bool Busy();
    void OnPreLoad();
    void PushMediaPrefs();                           // 2.8.4: push SKSE Menu capture destination settings live to the chatbox                                 // a save is about to load: the session's copies are forgotten
    std::string WriteReport();                        // Oculory_avatars.txt beside the SKSE logs; its path or ""
}

// Achievements (Ledger.cpp, 2.3.0): what everyone has done, counted; "" or your name is you. Everything but Tick and Init
// may be called from any thread and under any lock but the ledger's own.
namespace Ledger
{
    struct Post   // a post, as far as the ledger cares
    {
        std::string text;
        bool reply = false, self = false, emojiOnly = false, meme = false, wanted = false, dungeon = false;
        bool memeVip = false, fitnessShot = false, craftShowcase = false, groupPhoto = false, skyShot = false, linkShare = false;
        int selfies = 0, photos = 0, crabPhotos = 0, crabEmojis = 0;
        std::vector<std::string> crabs;   // the mudcrab emojis/photos in it
    };
    void Init();                                      // kDataLoaded
    bool On();
    void Count(const std::string& who, const std::string& stat, long n = 1);
    void Reach(const std::string& who, const std::string& stat, long total, bool quiet = false);   // a total known from elsewhere
    void CountIn(const std::string& who, const std::string& stat, bool hour = false);              // so many in one day (or hour)
    long Get(const std::string& who, const std::string& stat);
    std::map<std::string, long> All(const std::string& stat);   // 2.5.0: small letters ("" you) -> what is counted since Oculory counts it
    long Fresh(const std::string& who, const std::string& stat);
    std::string NameOf(const std::string& key);
    void Reward(const std::string& who, int renown, int points, const std::string& why);   // 2.5.0: quests and challenges: renown under the day's limit
    bool Once(const std::string& who, const std::string& what);   // true the first time ever
    void SetTrade(const std::string& who, const std::string& trade);
    void GameStat(const std::string& name, long value);   // one of the game's own statistics
    void Posted(const std::string& who, const Post& post);
    void Took(const std::string& who, int renown, int points, const std::string& why);   // for taking part: renown under the day's limit
    int WithBonus(const std::string& who, bool renown, int amount);   // with what their achievements add
    std::vector<std::string> Goals(const std::string& who, std::size_t max);   // what they are close to, for the prompt
    json TakeBrag(const std::vector<std::string>& can);   // {who, name, what, tier, first} or null, once each
    std::vector<std::string> Bragging();
    void Tick();                                      // game thread
    json Page(const std::string& who);
    json Save();
    void Load(const json& j);
    void Clear();
}

// Work and trade (Economy.cpp, 2.3.0): what everyone does for a living and since when, the towns' markets, and the jobs
// SeverActions' Enterprises gives.
namespace Economy
{
    bool On();
    void Tick();                                      // game thread
    void Traded(std::uint32_t form, int count);       // sold to a shop (+) or bought from it (-) by you
    void Hit(const std::string& town, const std::string& why);
    void Report(std::uint64_t uuid, const std::string& role, const std::string& place, const std::string& kind, const std::string& employer, int since = -1);
    json AskAbout(const std::vector<std::string>& names);   // uuids a prompt should ask SeverActions about
    std::vector<std::pair<std::string, std::string>> Retainers();   // who works for you: name, role
    std::string Line(const std::string& name);        // their work in a line, for prompts
    json WorkOf(const std::string& name);             // for their profile
    json Businesses();                                // for SkyBook
    void SetBrand(const std::string& name);           // your business's name ("": its place's, or none)
    void NameIt(const std::string& firm);             // the model makes up a name for it ("e:you": yours)
    void LookAgain();                                 // a setting changed: who does what is read again
    struct Ware
    {
        std::string who, role, item;
        int price = 0;
        std::string place, town, for_, firm;
        std::uint32_t form = 0;   // the thing itself, its name, how many and the price of one (item and price: all of it)
        std::string name;
        int count = 1, each = 0;
    };
    std::optional<Ware> PickWare(const std::function<bool(const std::string&)>& can);
    std::optional<std::pair<std::string, std::string>> PickNeed(const std::function<bool(const std::string&)>& can);
    void Pay(const std::string& from, const std::string& to, int gold);
    void LaidUp(const std::string& who, int days);
    int GoldOf(const std::string& who);               // -1: no purse of theirs is known
    std::string TradeOf(const std::string& who);      // "blacksmith"; "" none
    std::vector<std::string> Known(const std::vector<std::string>& trades);   // people of the channel with one of these trades
    json Save();
    void Load(const json& j);
    void Clear();
}

// Deals (Deals.cpp, 2.3.0): what people of the channel agree on in whispers, and what becomes of it.
namespace Deals
{
    bool On();
    void Answered(const std::string& buyer, const std::string& seller, const json& ad);   // a request was answered: they settle it soon
    std::optional<json> Next();                       // the next whisper turn of two who settle something; game thread
    bool Waiting();
    std::string Settled(const json& ad, const std::string& text);   // reads how it ended; the text without that line
    void Forgiven(const std::string& who, const std::string& by);   // 2.7.2: the grudge is dropped
    void Wronged(const std::string& who, const std::string& by, const std::string& why);   // a grudge
    json TakeStory(const std::vector<std::string>& can);            // {who, text} or null, once each
    std::vector<std::string> WithStories();
    void Tick();                                      // game thread
    void Offered(const std::string& who, const std::string& item, int price);   // to you
    void Take();                                      // /deal; game thread
    json Save();
    void Load(const json& j);
    void Clear();
}

// The gods' curses (Curses.cpp, 2.4.0): who has one and what it does to their words. "" or your name is you. Any thread.
namespace Curses
{
    struct State { std::string name, id; bool you = false, worse = false; float hours = 0, left = 0; int posts = 0; };
    bool On();
    void Tick();                                      // game thread
    std::string Refused(const std::string& name, const std::string& id);   // "" when they may have it, else why not
    std::vector<std::string> ForGod(const std::string& god, const std::string& name);
    std::string What(const std::string& id);          // "Cheese Speech: Whatever they write becomes cheese"
    std::string Lay(const std::string& name, const std::string& id, const std::string& why);   // "" done, else why not
    bool Lift(const std::string& name, const std::string& how);
    void LiftAll(const std::string& how);
    std::string Id(const std::string& name);          // the curse on them, "" none
    std::vector<State> All();
    json Mark(const std::string& name);               // for the pages, null without one
    double HoldFor(const std::string& name);          // their posts wait so many days, 0 not
    std::string Speak(const std::string& name, const std::string& text, bool reply);
    std::pair<std::string, std::string> Posted(const std::string& name, const std::string& text, const std::string& answers);
    std::vector<std::pair<std::string, std::string>> Again();   // who says their last post again now
    std::string Sorry(const std::string& name, const std::string& text);   // "over", "shorter" or ""
    json Book();
    json List();
    json Save();
    void Load(const json& j);
    void Clear();
}

// The curses in the world (CurseShow.cpp, 2.4.0). Game thread unless said.
namespace CurseShow
{
    void Frame();                                     // every drawn frame
    bool QuestRole(RE::Actor* actor);
    void StopLater(RE::FormID actor, float seconds);
    void OnPost(const std::string& name, const std::string& text);   // any thread
    json Around(RE::FormID actor, const std::string& name);   // any thread: their curse and those plain to see near them, null for none
    json Save();
    void Load(const json& j);
    void SetWorldReady(bool ready);
}

// The moderators (Moderators.cpp, 2.4.0): the two gods on duty and what they do about whoever goes too far. Any thread.
namespace Contests   // 2.5.0: quests, special events and challenges (Contests.cpp)
{
    bool On();
    void Init();                                      // kDataLoaded
    void Tick();                                      // game thread
    void Push();                                      // game thread: the pages again
    std::optional<json> NextEntry(const std::vector<std::string>& can);   // game thread: the next entry due, for World chat's turn
    void EntryMade(const std::string& key, bool ok);
    json Open();                                      // 2.7.0: what people can go for: [{key, name, host, what, until, reward, stat, contest}]
    std::string Progress(const std::string& who, const std::string& key);   // "", "2 of 3", "done" or "entered"
    void Posted(const std::string& tag, std::uint32_t id, const std::string& who, const std::string& text, const std::string& cap, const std::string& pic, std::uint32_t re);
    std::uint32_t EnterWhere(std::string& text, std::string& which);   // /enter: the post it answers; which: several are open and it names none
    std::string Told(std::uint32_t post);             // 2.8.0: what a host's post is about, for prompts; World chat's lock may be held
    void Answering(const std::string& host, const std::string& key);   // their next post is about it
    bool Holds(std::uint32_t post);                   // 2.6.6: whether it is your entry in a contest that still runs
    void Reworded(std::uint32_t post, const std::string& text);   // 2.6.6: your entry's new words
    json ForPrompt(const std::vector<std::string>& writers);
    std::vector<std::string> WithStories();
    json TakeStory(const std::vector<std::string>& can);
    std::string ChampionOf(const std::string& who);
    bool ActiveStat(const std::string& stat);          // 2.9.8: whether an open quest currently tracks this stat
    json Brief();
    // 2.7.1: the hosts, whoever has set something that is on. World chat's lock may be held.
    bool Hosting(const std::string& who);
    std::string HostsText(bool whole);                // "Today's hosts on the network: Mara (one of the Divines) has set ..."; "" none
    json AskedOf(const std::string& text, const std::string& who, const std::string& to);   // a question about them: who answers it and with what, or null
    std::optional<json> HostTurn(bool busy);          // a host's word of their own accord, as a god's turn
    void NoHostNext();
    void HostSaid(const std::string& host, const std::string& text);
    json Page();
    std::string Status();
    void SetNow();
    void EventNow();
    json Save();
    void Load(const json& j);
    void Clear();
}
namespace Hall   // 2.5.0: the Hall of Echoes: every contest's winner (Hall.cpp)
{
    int Add(json entry);                              // game thread; its code
    json Mentioned(const std::string& text);          // the entry a text points at, for a prompt, or null
    void Cited(const std::string& who, const std::string& text);
    json Recent(std::size_t most);
    void Tick();                                      // game thread
    std::string Comment(int n, const std::string& text);   // yours; "" done
    void Vote(int n, int vote);
    json Codes();
    json Page();
    json Save();
    void Load(const json& j);
    void Clear();
}
namespace Moderators
{
    bool On();
    std::pair<std::string, std::string> Duty();       // the day's Divine and Prince
    void Read(const std::string& name, const std::string& text, const std::string& to, const std::string& chan = "chat", bool reply = false, std::uint32_t postId = 0);   // a post, as written; to: whom it answers or calls, ""
    void GaveAway(const std::string& name, const std::string& whom, const std::string& share, const std::string& line, bool plain, std::uint32_t postId = 0);
    bool LooksAgain(const std::string& god);          // 2.7.2: a verdict of theirs is about to be looked at again
    std::string Report(const std::string& name, const std::string& why);   // by you; what to tell you
    std::string ReportScam(const std::string& name, const std::string& item, int bid, int asked);   // 2.8.5: insulting 1g / lowball trade bid
    void ReportNude(const std::string& poster, const std::string& subject, const std::string& file, std::uint32_t postId, const std::string& caption, const std::string& why);   // 2.8.9: subject reports non-consensual nude image
    void PreserveEvidence(const std::string& file);   // 2.9.9: snapshot referenced case image into pictures/evidence/ before public deletion
    void AskNudeConsent(const std::string& poster, const std::string& subject, const std::string& file, std::uint32_t postId, const std::string& caption);                        // 2.8.9: moderator proactively checks consent
    void CaseSay(const std::string& text);            // 2.8.9: player speaks in active temporary case chat
    void CaseSayId(std::uint32_t id, const std::string& text);   // 2.9.0: speak in specific Resolution Center case
    std::string FileCase(const std::string& accused, const std::string& category, const std::string& why, const std::string& preferredGod = {});   // 2.9.0: file report / open dispute
    std::uint32_t OpenTradeDispute(std::uint32_t receiptId, const std::string& seller, const std::string& buyer, const std::string& businessName,
        const std::string& item, int qty, int totalGold, const std::string& receiptEvidence, const std::string& transitEvidence, const std::string& buyerStatement);   // 2.9.7: store/order dispute with receipt evidence
    std::string CaseWitness(std::uint32_t id, const std::string& witness);   // 2.9.0: summon an NPC witness into a case
    std::string CaseOffer(std::uint32_t id, const std::string& kind, int gold = 0);   // 2.9.0: offer apology or settlement
    std::string AppealCase(std::uint32_t id, const std::string& reason);     // 2.9.0: formally appeal a closed case
    void DismissCase();                               // 2.8.9: player dismisses closed case chat tab
    json CaseState();                                 // 2.8.9: active player-involved case room state (or {active:false})
    json CasesPage();                                 // 2.9.0: full Resolution Center docket (active + resolved + sanctions)
    json CaseDetail(std::uint32_t id);                // 2.9.0: single case view (enforcing participant privacy)
    json CasePreview(std::uint32_t id);               // 2.9.0: brief public link preview for http://skyrim.net/cases/<id>
    void PushCase();                                  // 2.8.9: push window.cbModCase & browser obCases to UI views
    bool Waiting();                                   // a case no god has yet
    std::optional<json> Next(const std::vector<std::string>& activeGods = {});   // the next case, for a god's turn
    void Decide(const json& ad, std::string& text);   // the god's answer: the verdict taken off it and done
    bool Silenced(const std::string& name);
    std::string Restricted(const std::string& name, const std::string& scope);   // 2.9.0: "" if allowed, else reason ("trade"|"lfm"|"guild"|"media")
    bool OnProbation(const std::string& name);        // 2.9.0: true while on 24h moderator probation
    bool TruceBetween(const std::string& a, const std::string& b);   // 2.9.0: active moderator-brokered truce
    bool CheckApology(const std::string& name, const std::string& text);   // 2.9.0: detect fulfilled ordered public apology (returns true if fulfilled)
    json StandingOf(const std::string& name);         // 2.9.0: probation/restrictions/apology status for SkyBook profile
    void Pardoned(const std::string& name, const std::string& god, bool over);
    void Tick(bool godsSpeak);                        // game thread
    json Page();
    json Today();                                     // 2.6.5: {divine, prince, divineSays, princeSays}: the message of the day; any thread
    json Save();
    void Load(const json& j);
    void Clear();
}

// Whereabouts (Whereabouts.cpp, 2.3.0): where people are, and who may know it. "" or your name is you. Any thread unless said.
namespace Whereabouts
{
    bool On();
    bool Tick();                                      // game thread; true: the pages should hear of it
    std::string ShareOf(const std::string& name);     // "public", "friends" or "private"
    std::string PlaceOf(const std::string& name);     // "The Bee and Barb, Riften", whoever may know it; "" not known
    bool Shown(const std::string& name, const std::string& to);   // may "to" know where name is?
    json For(const std::string& name);                // for the pages: {share, place ("" when kept from you)}
    void SetYours(const std::string& share);
    void Hide(const std::string& name, int days);     // they show it to nobody for so long
    void Unhide(const std::string& name);             // 2.7.2: as before
    // Whose hidden place a_text (by a_by) gives away, "" nobody's; named: whether it speaks of somebody.
    struct Given { std::string who; bool plain = false; };   // 2.7.2: plain: said of them outright; else a god may see it either way
    Given GivenAway(const std::string& by, const std::string& text, const std::function<bool(const std::string&)>& named);
    json Save();
    void Load(const json& j);
    void Clear();
}

// The Lexicon (Lexicon.cpp, 2.3.0): Oculory's guide, for its page and for people who look something up. Any thread.
namespace Lexicon
{
    void Init();                                      // kDataLoaded
    json Page();                                      // {chapters, entries} of what is switched on
    json Look(const std::string& text);               // [{id, title, brief}] on what the text asks about
    json About(const std::string& text, std::size_t most);   // [{id, title, brief}] on what it touches, asked or not
    std::string Cite(std::string& text);              // "[[id|words]]" -> words; what they lead to: "id~words;..."
    json Entry(const std::string& id);                // {id, title, chapter, text, notes}, or {id} for none
}

// Offer cards (Offers.cpp, 2.3.0): a deal made up ready in a post, to buy, haggle over or refuse with a click.
namespace Offers
{
    bool On();
    void Init();                                      // kDataLoaded: the game's things by name (2.6.0)
    std::uint32_t FromText(const std::string& who, const std::string& text);   // 2.6.0: a post in plain words; game thread
    std::uint32_t SpellLesson(const std::string& who, std::uint32_t spellForm, const std::string& spellName, int price);   // 2.8.8: spell-teaching service card in [Trade]
    std::uint32_t WantSpell(const std::string& who, std::uint32_t spellForm, const std::string& spellName, int price);     // 2.8.8: NPC WTB spell-learning card (Teach button)
    std::uint32_t WantItem(const std::string& who, std::uint32_t form, int qty, int price);   // 2.8.4: grounded [LFM] real non-quest item delivery card; game thread
    std::uint32_t FromAd(const std::string& who, const json& ad, const std::string& to, bool whisper);   // a card for it; 0: nothing to sell
    bool Post(const std::string& who, const json& ad, const std::string& to, bool whisper, std::uint32_t re = 0);   // with a few words, posted
    void Act(const json& act);                        // from a page; game thread
    void TakeLast();                                  // /deal; game thread
    json Yours();                                     // what you could offer, and what is held back: {items, held}; game thread
    void Answer(const json& said);                    // 2.8.0: {id, text}: written in the trade window; game thread
    void Cheaper(const std::string& who);             // 2.4.0: their open offers a septim less
    void Offer(const json& offer);                    // yours: {items: [{form, n, price}], to, whisper}; game thread
    std::string Told(std::uint32_t card);             // for prompts: " [offer: ...]"
    void Flush();
    void PushAll();
    void Tick();                                      // game thread
    json Save();
    void Load(const json& j, SKSE::SerializationInterface* intfc);
    void Clear();
}

// Flare, the points shop (Shop.cpp, 2.0.0): Flare points, the catalogue, purchases, what each person wears, NPC
// shoppers, faction fame and Tamriel's holiday wares.
namespace Shop
{
    void Init();                                      // kDataLoaded: SKSE/Plugins/Oculory/flare_shop.json
    json Catalog();
    json State();                                     // the player's points, items, what they wear, fame, the season
    json Cos(const std::string& name);                // what they wear: {kind: [style, color, color, name]} or null; "" the player
    void Earn(const std::string& name, int points, const std::string& why);
    void OnRenown(const std::string& name, int delta);
    void OnPost(const std::string& name);
    bool Buy(const std::string& id, std::string& why);   // the player; why: the item's name, or why not
    void Equip(const std::string& kind, const std::string& id);   // "" takes it off
    // 2.10.0: Flare Cosmetic Swaps (same-category 1-for-1) & Undercut Flare-Point Resale Market (NO gold!)
    bool ListMarket(const std::string& seller, const std::string& itemId, const std::string& mode, int askPoints, const std::string& wantItemId, std::string& why);
    bool CancelListing(std::uint32_t listingId, const std::string& seller, std::string& why);
    bool BuyResale(std::uint32_t listingId, const std::string& buyer, std::string& why);
    bool AcceptSwap(std::uint32_t listingId, const std::string& buyer, const std::string& offeredItemId, std::string& why);
    void TickMarket();                                   // game thread: NPCs list/buy/swap secondhand Flare cosmetics
    std::string Unlock(const std::string& name, const std::string& mark);   // 2.5.0: what can only be earned: the names of what is new
    void Special(int times, int off, double until);   // 2.5.0: an event: points count so often, so much % off, until this game day
    int Fame(const std::string& badge);
    std::string Season();                             // the holiday now ("" none)
    std::string Visit(const std::string& name);       // game thread, 2.0.9: they browse the shop on their device: what they bought ("" nothing; since 2.7.0 what they had their mind on)
    int PointsOf(const std::string& name);            // 2.1.5: an NPC's Flare points now (a live screen's shop)
    json Save();
    void Load(const json& j);
    void Clear();
}

// Oculory, the browser (Browser.cpp): Skyrim.net's Home, World chat, SkyBook and SkyTube in a window of its own.
// 2.8.2: Oculory browser hyperlinks, Discord-style site previews & NPC link access (Links.cpp).
namespace Links
{
    struct Match { std::string url, norm; bool noPreview = false; };
    std::vector<Match> Extract(const std::string& text);
    json Preview(const std::string& url);
    json ForPrompt(const std::string& text);
}

namespace Browser
{
    bool Open(const std::string& at = {});            // game thread; false when refused at once; at: a place in it ("lex:spam")
    void Close();                                     // game thread
    bool Toggle();                                    // game thread: the key or the chatbox's button
    bool IsOpen();
    void PushFirms();                                 // 2.3.0: SkyBook's businesses, again; any thread
    void ModsAgain();                                 // 2.6.0: the moderators' data, again; any thread
    void CasesAgain();                                // 2.9.0: push updated Resolution Center docket to browser; any thread
    void ProfileAgain(const std::string& name);       // 2.5.0: somebody's page changed; any thread
    void RefreshPlayerPictures();                     // 2.8.4: player uploaded a picture to SkyBook; any thread
    void OnFocused();                                 // the host: the browser has input
    void OnUnfocused();                               // the host: it lost it (Escape, close, load, the chatbox took it)
    void OnPage(const std::string& command, const std::string& arg);   // game thread
    int KeyModifier();                                // 0 off, 1 Shift, 2 Ctrl, 3 Alt (with the chatbox's open key)
}

namespace Config
{
    void Load();
    void SavePage(const json& page);   // merges the page's own section (layout, tabs, styles, filters, fmr) and writes the file
    json PageSettings();               // what the page gets at init
    json MediaPrefs();                 // 2.8.4: capture destination & review studio preferences for the chatbox
    json Values();                     // every setting but the page's own section (for the in-game menu)
    json Get(const std::string& key);  // one of those (its default when missing); any thread
    bool OthersOnTop();                // other mods' UI draws over the box, and it steps aside for their menus
    void Set(const std::string& key, const json& value);   // one of those, saved at once; any thread
    std::vector<std::string> SetMany(const json& some);    // 2.6.6: several, saved once; those that changed

    int   OpenKey();
    bool  PauseGame();
    bool  OpenInDialogue();
    bool  CloseAfterSend();
    bool  PlayerTTS();
    float TargetMaxDistance();
    float FloatingMaxDistance();
    bool  HideInMenus();
    bool  PrefillHistory();
    int   PrefillCount();
    int   HistoryLines();              // 2.3.0: per channel, for the box, Oculory and the save
    bool  CaptureGameSubtitles();
    bool  CaptureNotifications();
}

// Settings profiles (Profiles.cpp, 2.6.6): ready made ones and the player's own. Any thread.
namespace Profiles
{
    json List();                                     // {list [{name, note, own, holds, changes [[key, now, then]]}], now (the one in use, "" none), last, undo}
    bool Apply(const std::string& name);
    bool Undo();                                     // as it was before the last one used
    std::string Keep(const std::string& name);       // the settings as they are, as a new one; its name
    bool Update(const std::string& name);            // your own: the settings as they are
    std::string Rename(const std::string& name, const std::string& to);
    bool Remove(const std::string& name);
    void Push();                                     // to the chatbox (cbProfiles)
}

// The settings in SKSE Menu Framework's menu (when that mod is installed). kDataLoaded.
namespace Menu
{
    void Follow(const std::string& key);             // 2.6.6: a setting changed: whatever goes by it hears of it
    void Register();
    bool WindowOpen();   // a SKSE Menu Framework window that blocks input is open (false without that mod)
    bool Capturing();    // the menu is waiting for a key to assign (the key sink leaves that press alone)
    std::string KeyName(std::uint32_t code);   // a DirectInput scan code's name ("Enter")
}

namespace Chat
{
    // Categories the page filters on.
    inline constexpr auto kSnNpc = "sn_npc";
    inline constexpr auto kSnPlayer = "sn_player";
    inline constexpr auto kSnNarration = "sn_narration";
    inline constexpr auto kSnThought = "sn_thought";
    inline constexpr auto kGameDialogue = "game_dialogue";
    inline constexpr auto kGameFloating = "game_floating";
    inline constexpr auto kNotification = "notification";
    inline constexpr auto kSystem = "system";
    inline constexpr auto kWorld = "world";   // the World channel (WorldChat); target "you" or "divine" marks the poster
    inline constexpr auto kWhisper = "whisper";   // World chat whispers; speaker = the other person, target "to" (yours)
                                                  // or "from" (theirs), ":divine" added for a Prince or a Divine

    // Thread-safe. Drops a line the same speaker said within the last few seconds (SN and the game can both
    // report one line; the player's own line is echoed locally and comes back as an SN event).
    void Add(std::string_view category, std::string_view speaker, std::string_view text,
             std::string_view target = {}, bool old = false, std::int64_t timeMs = 0);   // 2.0.4: timeMs: when it was said (0 now)
    void System(std::string_view text);
    void Clear();
    void ChangePost(std::uint32_t post, const std::string& text, const std::string& target);   // 2.6.6: a World post by its number, on every page
    void RemovePost(std::uint32_t post);
    json Backlog();
    void Trim();   // 2.3.0: historyLines was lowered
    // 2.6.4: the rest of the box with the save (what SkyrimNet and the game said, notifications, its own notes): World chat,
    // whispers, party and faction chat are kept by their own.
    json Save();
    void Load(const json& lines);   // kept until Restore
    void Restore();                 // inside a Batch
    // 2.3.0: lines added while one of these lives go to the pages together, a hundred at a time (a save's history).
    // 2.6.4: in the order they were said, whoever added them.
    struct Batch
    {
        Batch();
        ~Batch();
    };
}

class Host
{
public:
    virtual ~Host() = default;
    virtual const char* Name() const = 0;
    virtual bool Create() = 0;
    virtual void Call(const char* fn, const std::string& arg) = 0;   // window.<fn>(arg) on every view; any thread
    // window.<fn>(arg) on one view: "feed" / "input" (Magelight's two views).
    virtual void CallRole(const std::string& role, const char* fn, const std::string& arg) = 0;
    virtual void Focus(bool pauseGame) = 0;                          // game thread
    virtual void Unfocus() = 0;                                       // game thread
    virtual void SetVisible(bool visible) = 0;                        // game thread
    virtual bool OtherUIActive() = 0;                                 // another page holds input
    // Below other mods' pages (true) or at the host's own place (false). The box being typed into stays on top. Game thread.
    virtual void SetBelowOthers(bool below) = 0;
    // Oculory, the browser (2.0.0): its own view and page (browser.html beside the chatbox's), shown only while open.
    // Call() reaches it too, so it hears the chat lines, the roster and the reactions as the chatbox does.
    virtual bool HasBrowser() const = 0;
    virtual void BrowserFocus(bool pauseGame) = 0;                    // game thread: shown and given input
    virtual void BrowserUnfocus() = 0;                                // game thread
    virtual void CallBrowser(const char* fn, const std::string& arg) = 0;
    // 2.7.2: the box beside the open browser: both shown, the pointer in either, the keyboard in the one clicked last (or
    // given it by KeysTo). Clicks: whether a click on the other page moves it there by itself. UIState::BesideKeys hears it.
    virtual bool CanBeside() const { return false; }
    virtual bool BesideClicks() const { return false; }
    virtual void Beside(bool on) {}                                   // game thread
    virtual void KeysTo(bool box) {}                                  // game thread; false: to the browser
    // 2.0.8: a view of the chatbox page has drawn its new look: the input view the open box ("open"), the feed its
    // uncovered self ("idle"). The views are swapped only then, so the box never blinks out. Game thread.
    virtual void OnPainted(const std::string& role, const std::string& what) {}
    // 2.1.4: typing in the game: the HUD view itself shows the open box and takes the keys Oculory sends it
    // (window.cbType with cbFocus's payload, "0" to end). Only where the host's HUD view can (Magelight). Game thread.
    virtual void Raise(bool) {}                                       // 2.1.6: the HUD view above other mods' (a pop-up on it). Game thread.
    virtual bool CanTypeInGame() const { return false; }
    virtual void TypeStart(const std::string& payload) {}
    virtual void TypeStop() {}
};

// 2.6.1: Windows' own cursor while the box is typed into (Pointer.cpp).
namespace Pointer
{
    void Start(double speed);   // game thread
    void Stop();                // any thread; Frame hides it
    int Frame(int dx, int dy, double& x, double& y);
    bool PressAt(int button, bool down, double& x, double& y);
}

namespace Hosts
{
    Host* CreateMagelight();   // nullptr when Magelight UI is absent or too old
    Host* CreatePrisma();      // 2.0.5: nullptr when PrismaUI is absent
    Host* Get();
    void Set(Host* host);
    // 2.6.1: a page is called only once it has said it is there ("ready"); it is told everything then. Any thread.
    bool Ready(std::string_view role);   // "feed", "input", "browser"
    void SetReady(std::string_view role);
    // 2.0.5: which UI framework draws Oculory: PrismaUI (its page in Data/PrismaUI/views/Oculory) or Magelight UI (in
    // Data/Magelight/Oculory). Decided once: the uiHost setting, else the one whose page is installed.
    bool UsePrisma();
    std::filesystem::path Root();               // the page's folder, where its pictures and avatars live too
    std::string PagePathAbsolute();             // UTF-8: <Root>/index.html
    inline constexpr auto kPrismaPage = "Oculory/index.html";      // relative to Data/PrismaUI/views
    inline constexpr auto kPrismaBrowser = "Oculory/browser.html";
}

// 2.1.6: what waits for you, in red on your avatar, the SkyBook tab and your page there (Notices.cpp). kind: "whisper",
// "post" (an answer to you, or your name called), "friend" (a request of yours answered).
namespace Notices
{
    void Add(const std::string& kind, const std::string& who, const std::string& text, std::uint32_t post = 0);   // any thread (post: the post's number)
    // 2.6.6: any thread: somebody calls you, answers you or whispers to you: a sound, and a card while the box is closed
    void Ping(const std::string& kind, const std::string& who, const std::string& text, const std::string& where);
    void Seen(const std::string& which);        // any thread: "" all of them, or the numbers a page has shown: [3, 5]
    void Answered(const std::string& who, std::uint32_t post);   // any thread, 2.7.1: you answered that post; post 0: you whispered to them
    json State();                               // {n, whispers, posts, friends, requests, invites, list}
    void Touch();                               // any thread: something it counts changed
    void Push(bool force = false);              // game thread: window.cbNotices, when it changed
    void Clear();
    json Save();                                // 2.7.1: with the save
    void Load(const json& j);
}

namespace UIState
{
    // 2.1.6: a pop-up of the HUD page (a friend request, an invitation) with the mouse and its few keys, without a menu
    bool AskOk();                                    // game thread: nothing else has the player's attention or the input
    void AskPump();                                  // game thread: gives the pop-up its input, or takes it away
    bool TradeLine();                                 // 2.8.0: Shift and the open key: the trade window's line; false: no such window
    bool TryOpen();                                  // game thread (input sink); false when refused at once
    void BesideStart();                              // 2.7.2: the box beside the browser, both to click and type in; game thread
    void BesideEnd();
    void BesideKeys(bool box);                       // the host: which of the two has the keyboard now
    bool ToBox();                                    // the keyboard to the box; false: it is not beside the browser
    void Close();                                    // game thread
    bool IsOpen();
    void OnFocused();                                // host says the page has input
    void OnUnfocused();                              // host says it lost it (Escape, load, release)
    // role: which page sent it ("feed", "input" or "single"). Game thread.
    void OnPage(const std::string& command, const std::string& arg, const std::string& role);
    void SetMenuHidden(bool hidden);                 // game thread
    void SetImmersionHidden(bool hidden);            // game thread: Ultimate Immersion Toggle has the UI hidden
    void SetSNSextrasHidden(bool hidden);            // game thread: the SNSextras page is open
    void SetOthersHidden(const std::string& why);    // game thread: another mod's menu or window is up ("" = none)
    void HideForSnap(bool hidden);                   // game thread: out of the player's screenshot for a moment
    void HoldIdle(bool hold, const char* who);       // game thread: the idle camera held off while "box" or "browser" has input
    bool TypingInGame();                             // 2.1.4: the box is open and typed into without a menu (Typing)
    void OnPreLoad();
    void PushMediaPrefs();                           // 2.8.4: push SKSE Menu capture destination settings live to the chatbox
    // The page's one listener channel. Both hosts install window.sncb for it; the page calls
    // window.sncb("<command>\x1f<payload>") with command = ready | send | close | settings | clear.
    inline constexpr auto kChannel = "sncb";
    // Splits a tagged page message and runs it. Game thread.
    void OnPageRaw(const std::string& raw, const std::string& role);
}

namespace SkyNet
{
    void Init();                                     // kDataLoaded
    bool Available();
    void Prefill();                                  // after a load; runs on a worker thread
    std::uint32_t Passed(std::uint32_t add = 0);     // 2.6.5: how many events SkyrimNet has had since the start
    void ForgetHeard();                              // another game
    std::string Heard(std::size_t lines);            // 2.6.5: the last spoken lines around the player ("Lydia: ..."), newest last; any thread
    void HandleInput(const std::string& text);       // game thread
    std::vector<std::string> NearbyNames();          // game thread, for @ autocomplete
    struct EventTypeInfo
    {
        std::string type;
        std::string displayName; // from SkyrimNet Events.yaml ("SeverActions: Book borrowed")
        std::string category;    // from SkyrimNet Events.yaml ("Core Actions", "Player Actions", "Other", ...)
        std::string source;      // "sn", "live", "builtin", "custom"
        bool snEnabled = true;   // whether enabled in SkyrimNet Events.yaml
        std::uint32_t seen = 0;  // times fired this session
    };
    void ScanEventTypes();                           // 2.8.4: discover SkyrimNet event types (live + SkyrimNet files + config)
    std::vector<EventTypeInfo> EventTypes();         // 2.8.4: sorted catalog for SKSE Menu
    void AddCustomEventType(const std::string& type);// 2.8.4: add custom event type manually
    void SyncEventTriggers();                        // 2.8.4: sync PublicRegisterEventCallback with snEventActions
}

namespace GameCapture
{
    void InstallHooks();                             // kDataLoaded
    void StartPolling();
    void SetWorldReady(bool ready);
}

namespace FMR
{
    // Fertility Mode Reloaded's tracking report for the page's FMR tab (window.cbFmr). Read through the Papyrus VM.
    void Init();                                     // kDataLoaded, after Config::Load
    bool Detected();                                 // Fertility Mode.esm is loaded
    void ApplySettings();                            // reads page.fmr.enabled; game thread
    void StartPolling();                             // every 2 s while the world is up and tracking is on
    void SetWorldReady(bool ready);
    std::string Snapshot();                          // the last report, for a page that just loaded
}

namespace Immersion
{
    // Ultimate Immersion Toggle: hides the box while its hotkey has the UI hidden (page.uit.hide).
    void Init();                                     // kDataLoaded, after Config::Load
    bool Detected();
    void ApplySettings();
    void StartPolling();                             // four times a second while the world is up
    void SetWorldReady(bool ready);
}

namespace WorldChat
{
    // The World channel: Skyrim's notable people chat like a World of Warcraft world chat, through SkyrimNet custom
    // prompts. Settings are the wc* keys (and worldChat) in Oculory_Settings.json, in SKSE Menu Framework's menu.
    // 2.1.1: a model's message made safe to post and to put in a prompt: a run of one sign kept to three (a reply that
    // looped wrote "’" twelve thousand times, and the posted part spread through the next prompts), stray quote marks
    // in front taken off, at most 400 bytes cut at a whole sign; "" when no word is left. Any thread.
    std::string CleanText(const std::string& text);
    json Earlier(const std::string& about);          // 2.6.5: World's older posts on what was said: [{when, tag, who, text}], five at most; any thread, g_lock not held
    void Init();                                     // kDataLoaded, after SkyNet::Init
    void SetWorldReady(bool ready);                  // load events (game thread)
    void PlayerSays(const std::string& text, const std::string& type = "chat", const std::string& pic = {}, std::uint32_t re = 0, const std::vector<std::string>& more = {});   // a line the player wrote to World, in a chat type
    void PlayerWhispers(const std::string& to, const std::string& text);   // a whisper to one person (WoW's /w)
    void WhisperCommand(const std::string& rest);    // "Name text" after /w: the longest name in the channel first
    void Reply(const std::string& text);             // WoW's /r: to whoever whispered last
    void Ignore(const std::string& name);            // out of the channel (wcRemoved), with WoW's notice
    void Unignore(const std::string& name);
    bool Enabled();
    void PushPage();                                 // window.cbWorld({enabled, roster, ignored, dead}): what changed (2.6.1); any thread
    void PushPageAll();                              // all of it: a page that is new or missed a part
    void OnSetting(const std::string& key);          // after Config::Set of a World chat setting; any thread
    struct RosterRow
    {
        std::string name, role, group;
        int flare = 0;                       // flare tier (0 none, 1 to 10)
        std::string badge, badgeColor;       // badge label and colour ("" none)
        std::string badgeId;                 // the badge's id (2.0.0: faction chat and ranks)
        RE::FormID base = 0;                 // the NPC's base form (0: none known)
    };
    std::vector<RosterRow> Roster();                 // as of the last rebuild; any thread
    // 2.0.0: everyone of the network (the roster and the traders) with the NPC base each is known by (0 none).
    struct Person
    {
        std::string name, role, group;
        RE::FormID base = 0;
    };
    std::vector<Person> Network();
    std::unordered_map<RE::FormID, std::string> VendorRoles();   // 2.3.0: merchants and trainers by base: "merchant at ..."
    // 2.3.0: a post (Trade) or a whisper with an offer card on it; who "" you. Game thread.
    struct Trader   // 2.6.0
    {
        std::uint32_t ref = 0;
        std::string skill;   // what they teach, "" nothing
        int skillIdx = -1;   // 2.8.3: index into kSkillNames (0..17 -> RE::ActorValue::kOneHanded + skillIdx)
        int maxLevel = 0;    // 2.8.3: trainer's maximumTrainingLevel
    };
    Trader TraderOf(const std::string& name);         // game thread
    RE::FormID ActorRefOf(const std::string& name);   // 2.8.3: game thread, actor reference for an NPC by name (0 none)
    void PostOffer(const std::string& who, const std::string& text, std::uint32_t card, const std::string& whisperTo, std::uint32_t re);
    std::uint32_t PostOfCard(std::uint32_t card);    // 2.8.0: the post it stands under, 0 none
    struct Walker { std::string name, role, group; RE::FormID base = 0, ref = 0; };
    std::vector<Walker> Walkers();                               // 2.3.0: everybody of the channel who is somewhere
    // 2.5.0: a host's post (a god, a Prince, a dragon), marked for Contests::Posted; game thread
    void HostSays(const std::string& host, const std::string& text, const std::string& tag, const std::string& pic);
    std::vector<std::string> CanWrite();                         // 2.5.0: who of the channel could write now
    std::vector<std::string> Happenings(std::size_t max);        // 2.5.0: what has happened lately, newest last
    void Memory(const std::string& name, const std::string& text);   // 2.5.0: a SkyrimNet memory for one person (wcRemember)
    std::string PlaythroughId();                                 // 2.5.0: this playthrough's name for files
    void Righted(const std::string& who, const std::string& about, bool plain);   // 2.7.2: a verdict taken back: what it cost comes back; game thread
    void SaysNow(const std::string& god, const std::string& text);
    void WhisperFromNpc(const std::string& who, const std::string& text);   // 2.8.5: NPC-originated status whisper (e.g. Meetings)   // 2.4.0: a god's ready words; game thread
    std::vector<std::string> Shoppers();                         // 2.3.0: who of the channel could buy something now
    json Shows();                                                // 2.6.0: which of the Network's notices show: {friends, answers, invites, left, flares, feats, begins, whispers}
    void SetShow(const std::string& id, bool on);                // ...one of them changed on the box's gear page
    json DealWindow();                                           // 2.3.0: {on, side, pos} of the offer window beside your avatar
    std::vector<std::string> MetNames();                         // 2.3.0: whom you have talked to
    RE::TESObjectREFR* ChestOf(const std::string& merchant);     // 2.3.0: their merchant chest, or null; game thread
    void Give(const std::string& who, int renown);               // 2.3.0: renown ("" you); any thread
    void Announce(const std::vector<std::string>& about, const std::string& text, bool talk);   // 2.3.0: a line of the Network's news; talk: people may take it up at once
    std::string RowNote();                           // a warning about World chat's LLM row ("" = none)
    json FlareStatus();                              // the player's flare and badges, the most renowned (for the menu)
    void PlayerEdits(const std::string& json);       // 2.6.6: {id, text}: your own post changed
    void PlayerDeletes(const std::string& id);       // 2.6.6: your own post taken back
    void RemovePostImage(std::uint32_t postId, const std::string& file, const std::string& god, const std::string& reason);   // 2.8.9: redact non-consensual image
    void RedactPost(std::uint32_t postId, const std::string& who, const std::string& god, const std::string& reason);         // 2.9.0: redact offending post in-place
    void QueueApology(const std::string& who, const std::string& to, const std::string& god, const std::string& reason);      // 2.9.0: schedule an NPC's ordered public apology
    void NoteNudeUpload(const std::string& file, const std::string& caption);                                                 // 2.8.9: check player SkyBook upload for bare NPCs
    void PlayerReacts(const std::string& json);      // the page: {id, r: like | dislike | boost, b: boost kind}
    std::vector<std::string> Dead();
    bool EmojiTaken(const std::string& code);        // 2.7.1: a name of Oculory's own drawings
    void EmojiGone(const std::string& code);         // one of yours was deleted: reactions with it go
    std::string LanesNote();                         // 2.7.0: how many requests World chat made this session, and what came of them
    std::string MenuNote();
    void Add(const std::string& name);
    void AddCrosshair();
    void Remove(const std::string& name);
    void Restore(const std::string& name);
    void ClearDead();
    void OnSave(SKSE::SerializationInterface* intfc);
    void OnLoad(SKSE::SerializationInterface* intfc);
    void OnRevert(SKSE::SerializationInterface* intfc);
    // A selfie session's pictures (file, description) for a post by who (1.15.0); taken in a realm the resonance does not
    // reach (held until then): its name. Any thread.
    void SelfiePost(const std::string& who, const std::vector<std::pair<std::string, std::string>>& pictures, const std::string& takenIn);
    void SelfieAsked(const std::string& who, const std::vector<std::pair<std::string, std::string>>& pictures, const std::string& words, const std::string& takenIn);   // 2.6.3: at once
    void NoteSnEvent(const std::string& summary);                                                                                     // 2.8.4: record SN event context for NPC posts
    void TriggerSnEvent(const std::string& who, const std::string& action, const std::string& eventType, const std::string& summary); // 2.8.4: trigger NPC "meme" or "chat" post on SN event
    void NotifyLfmDeal(std::uint32_t card);                                                                                           // 2.8.4: player completed a grounded [LFM] item delivery card
    void NotifyLfmWall(const std::string& owner);                                                                                     // 2.8.4: player wrote on an NPC's SkyBook wall for an [LFM] favor
    std::unordered_set<std::string> Wanted();        // lower-case names of the channel who may take pictures (as of the last refresh)
    std::vector<std::string> FollowerNames();        // the followers seen with the player (as of the last refresh)
    json Profile(const std::string& name);           // the browser's profile page: who they are, standing, their posts
    json TradeState();                               // 2.3.0: {on, inWorld}: Trade as a channel of its own
    json People();                                   // the browser: everyone it can show, with their standing
    json Stock(const std::string& name);             // game thread: a merchant's best wares [{id, n, price, count}]
    // 2.0.9 (Oculory Sandbox): who of the channel is on their device near the player and doing what ("scrolling World
    // chat"), for the next turns; "" or 0 seconds takes them off. Any thread.
    void OnDevice(const std::string& name, const std::string& doing, float seconds);
    // 2.1.0: the World post with this picture (a short's still): its likes, dislikes and boosts, while it is in the log
    struct PostScore
    {
        int likes = 0, dislikes = 0, boosts = 0;
    };
    std::optional<PostScore> PictureScore(const std::string& file);
    // 2.1.4 (live screens): the newest World posts, newest first, as a device's feed shows them. Any thread.
    struct FeedPost
    {
        std::uint32_t id = 0;
        std::string who;                 // "" the Network
        bool player = false;
        std::string type, text, pic;     // pic: the first picture (under the page's pictures/), "" none
        std::int64_t ms = 0;             // when it was posted (unix ms; 0 not known)
        int likes = 0, dislikes = 0, boosts = 0;
        std::vector<std::pair<std::string, int>> emoji;   // the other reactions: emoji, how many
        std::string reWho, reText;       // 2.7.1: what it answers: whose ("" the Network's or nothing), its words ("" nothing)
    };
    std::vector<FeedPost> Recent(std::size_t max);
    std::optional<FeedPost> PostById(std::uint32_t id);   // 2.1.5: one of them by its number, while it is in the log
    // 2.1.4: a line of the Network's own in World ("Friend request: Lydia > Mjoll"), with World chat on. Any thread.
    void Notice(const std::string& text);
    // 2.1.4: who has a reason to know the player, and the reason ("travels with Dragonborn", "has met Dragonborn",
    // "whispered with Dragonborn", "wrote to or about Dragonborn in World"), strongest first. Any thread.
    std::vector<std::pair<std::string, std::string>> PlayerTies(std::size_t max);
    std::string SyncStatus();                        // 2.1.4: how the loaded save stands with SkyrimNet's history ("" nothing yet)
    void NoteSaveName(const std::string& name, bool loading);   // 2.1.4: the game's name of a save being made or loaded
    std::string PlaythroughStatus();                 // 2.1.4: this playthrough and its save point, for the menu
    // 2.1.4 (Who knows whom): what World chat knows of someone, for the game's tie between two people. Any thread.
    struct WhoInfo
    {
        RE::FormID base = 0, ref = 0;    // the NPC's base and reference (0 none known)
        std::string badge, badgeLabel;   // their guild or order badge ("" none)
    };
    WhoInfo Who(const std::string& name);
    // 2.7.0, for Minds: each one's last posts in World with what they got, in words ('wrote in World chat: "..." (3 likes, 1
    // dislike: Hulda)'); SkyrimNet's id of somebody (0 not known; search: not on the game thread).
    std::map<std::string, std::vector<std::string>> Lately(const std::vector<std::string>& names, std::size_t each);
    std::uint64_t Uuid(const std::string& name, RE::FormID base, bool search);
}

namespace ModernMemes
{
    // 2.2.1: the memes of the day with a short guide to each (SKSE/Plugins/Oculory/modern_memes.json, read again when it
    // changes): what it means, when people use it in a message, how they say it. Any thread; it calls nothing else.
    // a_talk: those said out loud. a_recent: the latest messages (one just used is left out, one they call for comes
    // first). Each {line, means, how}; none offered twice within a few turns.
    nlohmann::json Offer(bool a_talk, std::size_t a_count, const std::string& a_recent);
    std::string ForTalk(std::uint32_t a_actor, int a_chance);   // some as lines for a SkyrimNet talk; "" when the dice (a_chance in a hundred) say none this time
    std::size_t Count();
}
namespace Familiarity
{
    // 2.1.4 (Who knows whom): how the people of Skyrim know each other, kept with the save and updated as it happens
    // (Familiarity.cpp). Any thread unless said; it calls nothing of World chat while its own lock is held.
    enum Level : int { kStranger = 0, kReputation = 1, kOnline = 2, kInPerson = 3, kClose = 4 };
    struct Tie
    {
        std::string other;               // the other person's name
        int level = kStranger;
        std::string how;                 // what the other is to them: "brother", "fellow Companions", "met in person"...
        bool game = false;               // how is the game's own word for them ("brother", "friend", "rival")
        bool friends = false;            // 2.1.4: friends on SkyBook
        int since = -1, last = -1;       // game days they first and last had to do with each other
        std::vector<std::string> notes;  // "day 212: first met in person (they talked)", oldest first
    };
    int Grown();                                                                        // 2.1.6: goes up each time two people come to know each other better
    void NoteOnline(const std::string& a, const std::string& b, const char* what, bool history = false);   // a reply, a mention, a reaction, a whisper
    void NoteTalk(const std::string& a, const std::string& b, bool history = false);    // SkyrimNet: a talk between them
    void NoteShared(const std::string& a, const std::string& b, int sharedEvents);      // SkyrimNet's memory: events together
    void NoteTogether(const std::vector<std::string>& names);                           // travelling together in the player's party
    void NoteParty(const std::vector<std::string>& names, const std::string& party);    // a party of their own on the network
    void NoteFriends(const std::string& a, const std::string& b, bool friends);         // 2.1.4: friends on SkyBook (or no longer)
    void NoteDeclined(const std::string& from, const std::string& to);                  // 2.1.4: to turned down from's friend request
    // the game's tie, as looked at: how says what b is to a ("brother"), back what a is to b ("sister")
    void SetGame(const std::string& a, const std::string& b, int level, const std::string& how, const std::string& back);
    Tie Get(const std::string& a, const std::string& b);
    std::vector<Tie> Of(const std::string& name, std::size_t max = 24);   // whom they know, closest first
    json Json(const std::string& name, std::size_t max = 24);             // for SkyBook's profile page
    std::string Text(const std::string& name, std::size_t max = 16);      // for SkyrimNet's character bio ("" none)
    std::string TextFor(const std::string& name, const std::string& heard, std::size_t others);   // 2.6.5: whoever the talk names, those close, and a few more
    // Game thread: the game's tie (relationship and association, guild badge, town) of pairs due a look.
    void Tick();
    RE::BGSLocation* TownOf(RE::BGSLocation* loc);
    std::pair<int, std::string> GameTie(RE::TESNPC* a, RE::TESNPC* b);
    json Save();
    void Load(const json& j);
    void Revert();
    std::size_t Count();
}

namespace Pictures
{
    // Meme pictures of NPCs, taken with Phantasm while they are near and kept on disk (Pictures.cpp).
    struct Pic
    {
        std::string id, file, description;   // file: under the page's pictures/ folder
    };
    // 2.1.3: a meme picture as it was posted, kept in pictures/posted/ (file "posted/<post>_<their file>")
    struct Posted
    {
        std::string file, who, id, source, text, cap;   // source: the NPC's own picture it was copied from
        std::uint32_t post = 0;
        int day = 0;
        std::int64_t ms = 0;
        bool checked = false;      // the player has looked at it (the menu's library)
        bool sourceKept = false;   // PostedList: the NPC still has the picture it came from
    };
    // any thread: a post with one of a_who's meme pictures (others are not kept); the copy is made off the caller's thread
    void NotePosted(const std::string& who, const std::string& file, std::uint32_t post, int day, const std::string& text, const std::string& cap);
    std::vector<Posted> PostedList();                        // newest first
    void PostedCheck(const std::string& file, bool checked);   // file "" = every one
    void PostedRemove(const std::string& file);              // the copy out of the library (the NPC's own picture stays)
    void Init();                                     // kDataLoaded
    // 2.0.0: lower-case name -> "dragon", "hound" or "" (a person), from each one's race: who gets a drawn emblem
    void SetCreatures(std::unordered_map<std::string, std::string> kinds);
    std::string CreatureKind(const std::string& name, const std::string& role);   // "dragon", "hound" or ""
    void SetWorldReady(bool ready);
    void Tick(const std::unordered_set<std::string>& wanted);   // game thread; wanted: lower-case names of the channel
    bool Available();                                // Phantasm found and taking pictures
    constexpr unsigned kHoldSnap = 1, kHoldEyes = 2;
    void Hold(unsigned who, bool held);              // no new picture starts while anyone holds (the player's, an eye picture)
    bool AdultNpc(RE::Actor* actor);
    bool InSightOfPlayer(RE::Actor* actor);          // game thread: in the camera's view, nothing in between
    // Phantasm draws an NPC as they are now, once (1.16.0: Undress.cpp, to describe how they look); the callback gets the
    // picture on a worker thread. Game thread.
    void RenderLook(RE::FormID actor, std::function<void(std::vector<std::uint8_t> rgba, int w, int h)> done);
    std::vector<Pic> Of(const std::string& name);    // an NPC's pictures; any thread
    std::string Describe(const std::string& file);   // what a picture shows
    void Forget();                                   // every NPC's pictures are taken again
    std::string Status();                            // for the menu
    std::vector<std::pair<std::string, std::vector<Pic>>> All();   // everyone with pictures, by name
    void SendMemes();                                // 2.6.6: all meme pictures to the pages (cbMemes), shuffled
    bool HasMeme(const std::string& file);           // 2.2.1: someone's meme picture; any thread
    std::string PathOf(const std::string& file);     // a picture's preview for the menu (game-folder relative), "" if none
    std::string FullOf(const std::string& file);     // the picture itself (game-folder relative), "" if gone
    std::string FolderPath();                        // the pictures folder
    std::filesystem::path FolderFs();                // the same, as a path
    std::string ArchiveEvidence(const std::string& file);   // 2.9.9: lock-free copy into pictures/evidence/<leaf> for Resolution Center cases
    void Rewritten(const std::string& file);         // 2.2.1, a worker: a picture's file has new pixels (NR): the pages and the copies get them
    void PushRewritten();                            // game thread: all of this session's, for a page that has just loaded
    std::vector<std::uint8_t> Jpeg(const std::uint8_t* rgba, int w, int h, int quality);   // empty on failure; any thread
    std::vector<std::uint8_t> Png(const std::uint8_t* rgba, int w, int h);   // 2.7.1: the same, see-through kept
    void ForgetPerson(const std::string& name);      // one NPC's pictures are taken again
    void Remove(const std::string& name, const std::string& id);   // one picture out
    std::string AvatarOf(const std::string& name, const std::string& role = {});   // "avatars/<file>.png" beside the page, or ""
    std::string AvatarSource(const std::string& name, const std::string& role = {});   // real, studio, sigil, emblem, none
    bool HasOwnAvatar(const std::string& name);       // a picture of them (taken near them or in the studio)
    bool HasSigil(const std::string& name);           // a god's drawn sigil
    // 2.2.0: head and shoulders of someone loaded, on a transparent ground (premultiplied in linear light); empty when it
    // failed. False when it could not be asked for. The answer comes on the game thread.
    bool Portrait(RE::FormID actor, int w, int h, const std::string& hints, std::function<void(std::vector<std::uint8_t>, int, int)> done);
    bool Cutout(RE::FormID actor, int w, int h, const std::string& hints, std::function<void(std::vector<std::uint8_t>, int, int)> done);
    bool StudioReady();                               // Phantasm is there
    std::uint32_t PhantasmVersion();
    // The studio (2.0.0): a Portrait of an actor (a copy of the NPC), saved as the name's avatar and marked as from the
    // studio; done(ok, Phantasm's reason or classic-pose / save-failed) on a worker thread. False if not asked.
    bool StudioShot(RE::FormID actor, const std::string& name, std::function<void(bool, std::string)> done);
    void StudioCancel(const std::string& name);
    void Face(const std::string& act, const std::string& name);   // 2.7.2: one portrait ("" yours): again, back, pick or paste; any thread
    void OwnFace(const std::string& name, const std::vector<std::uint8_t>& px, int w, int h);   // a picture of your own instead
    std::string FaceStatus();                        // yours, in words
    bool Painted(const std::string& name, const std::vector<std::uint8_t>& rgb, int side);   // a portrait made elsewhere (Dragons.cpp)
    // 2.8.0: pictures as large as the screen, and a small copy of each for the pages (pictures/small)
    int LongSide();                                  // wcPictureSize: at most so many pixels
    std::pair<int, int> CutOf(int w, int h, bool selfie, bool own);   // wcPictureShape: the part of the screen that is kept
    void KeepSmall(const std::string& file, const std::vector<std::uint8_t>& rgba, int w, int h);
    void Remove(const std::string& file);            // the picture and its small copy
    std::filesystem::path SmallOrFull(const std::string& file);   // for a picture shown small
    std::string DiskUse();                           // "1.4 GB in 812 files", for the menu
    bool AvatarsWanted();                            // the setting
    void ForgetAvatars();                            // every avatar is deleted (the people near you come back in person)
    void ForgetStudioAvatars();                      // 2.0.5: only those taken in the studio
    std::size_t AvatarCount();
    std::size_t StudioAvatarCount();                 // 2.0.5: of AvatarCount, those taken in the studio
    // An item drawn on its own by Phantasm (a transparent PNG, pictures/shop_<form id>.png, kept): "" until it is there.
    // Game thread: Item asks for it when missing and calls done on the game thread once it is saved (or failed).
    std::string ItemPicture(RE::FormID item);
    void Item(RE::FormID item, std::function<void()> done);
}

namespace Flare
{
    // Standing in the world chat (Flare.cpp): name colours kept for good, faction badges, renown tiers.
    void Init();                                          // kDataLoaded: the kept colours
    std::string ColorOf(const std::string& name);         // the name's colour, chosen once and kept
    void SaveColorsIfDue(bool now);
    std::string BadgeOf(const std::string& name, const std::string& role, const std::string& group, RE::FormID base);   // game thread
    std::vector<std::string> PlayerBadges();              // game thread
    json BadgeCatalog();                                  // id -> {label, color}
    // Faction ranks (2.0.0): the actor's rank in the badge's factions (-1 none), its title from the faction's ranks
    // ("" none), and whether it is the faction's top rank. Game thread.
    struct FactionRank
    {
        int rank = -1;
        std::string title;
        bool top = false;
    };
    FactionRank RankIn(RE::Actor* actor, const std::string& badge);
    const char* LeaderTitle(const std::string& badge);   // "Arch-Mage", "Harbinger"..., "" for "Leader"
    std::vector<std::string> Successors(const std::string& badge);   // who leads by lore, in order
    // Ten tiers: Kindled, Burnished, Resonant, Harmonic, Crowned, Aetherium, Heartsung, Mythic (the mortal limit),
    // Ascendant and Et'Ada (the gods').
    constexpr int kMortalCap = 8;
    void AddRenown(const std::string& name, int points, int standing, int cap = kMortalCap);   // "" = the player
    int Renown(const std::string& name);
    int Tier(int points);                                 // 0 none, 1 to 10
    const char* TierName(int tier);
    int StandingFor(int tier);                            // the score that tier starts at
    int LoreTier(const std::string& name);                // a god's, Prince's, demigod's or legend's tier by lore, else -1
    int NextNeed(int points, int cap = kMortalCap);       // the score of the next tier (0 at the cap)
    json Ladder();                                        // [{tier, title, need}]
    int FxOf(const std::string& name);                    // an NPC's flare effect choice (0 to 2), picked once and kept
    // Hype: lent daily (by in-game day) to spend boosting posts; 10 hype = 1 renown for the post's writer.
    int HypeDaily(int tier);
    int HypeLeft(const std::string& name, int tier, int day);    // "" = the player
    int HypeSpent(const std::string& name, int day);
    bool SpendHype(const std::string& name, int tier, int day, int cost);
    int BoostCount();                                     // Spark, Ember, Soul Gem, Tonal Bolt, Aetherium Star, Thu'um
    const char* BoostId(int i);
    const char* BoostName(int i);
    int BoostCost(int i);
    json SaveHype();
    void LoadHype(const json& hype);
    // What a person's posts received (likes, dislikes, hype), today and in all: {likes, dislikes, hype, likesToday...}.
    void NoteReceived(const std::string& name, int likes, int dislikes, int hype, int day);   // "" = the player
    json ReceivedOf(const std::string& name, int day);
    json SaveReceived();
    void LoadReceived(const json& received);
    std::vector<std::string> FxNames(int tier);           // the effects that tier offers
    std::optional<std::pair<std::string, int>> TakeTierUp();
    std::vector<std::pair<std::string, int>> Top(std::size_t max);
    json Save();
    void Load(const json& renown);
    void Clear();
    void Know(const std::string& name, int tier);
}

// 2.6.6: pictures from your own PC in the same slot (Share.cpp).
namespace Share
{
    void Pick(bool emoji = false);                   // any thread: Windows' window to choose one (2.7.1 emoji: for an emoji of yours, not to post)
    void Paste(bool asked, bool emoji = false);      // any thread: the picture in the clipboard (asked: and told when there is none)
    void Face(bool paste, const std::string& who);   // 2.7.2: any thread: one for somebody's portrait (Pictures::OwnFace)
    // 2.8.0: any thread: many for emojis: "files", "folder" (Windows' window), "paste", "drop" (the game's window takes files
    // dropped on it for a quarter of an hour from now)
    void Many(const std::string& how);
    void Tick();                                     // game thread, each second: the window stops taking them
    bool InClipboard();
}

// 2.7.1: emojis of your own (Emojis.cpp): a small picture with a name (":code:"), what it means and a kind, used wherever
// Oculory's own are, by you and by the people of the channel. Any thread, everything here; WorldChat's lock may be held but for
// Page, Draft and Push.
namespace Emojis
{
    bool Page(const std::string& command, const std::string& arg);   // what the pages' form asks for; false: not one of its commands
    void Draft(std::vector<std::uint8_t> px, int w, int h, const std::string& name);   // the picture chosen (colours times alpha), its file's name for a first guess at a code
    void Fail(const std::string& why);               // none was chosen: why
    // 2.8.0: many at once, from one thread of Share's: Begin (false: one import is being read already), Add for each picture
    // (false: no more of them), Reading for the tab's line, Done (left: what was not taken, in words)
    bool ManyBegin();
    bool ManyAdd(const std::vector<std::uint8_t>& px, int w, int h, const std::string& name);
    void ManyReading(int done, int of);
    void ManyDone(const std::string& left);
    json Catalog();                                  // [{c code, f file, m meaning, k kind, r as a reaction (1, 0, -1; 2 not one), was}]
    void Push();                                     // to every page (cbEmojis)
    std::size_t Count();
    bool Knows(const std::string& code);
    struct Kind
    {
        std::string emoji;                           // ":code:" as it is now
        bool feeling = false;                        // a face or a gesture (else a thing)
        std::vector<std::string> names;              // a thing's: the words it goes beside
        std::optional<int> react;                    // what it counts as in a reaction; none: not one
    };
    std::optional<Kind> Of(const std::string& emoji);   // ":code:" of one of yours
    std::string InWords(const std::string& text);    // for whoever does not see them: "[emoji: a frog in tears]"
    std::string Signs(const std::string& text);      // for the device's screens: a sign for each (AllSigns)
    std::uint32_t Version();                         // another number after each change
    std::vector<std::pair<std::uint32_t, std::filesystem::path>> AllSigns();   // sign, picture
    // [{code, meaning, kind}] for the writers, or [{code, meaning, counts}] of those that are reactions: the ones in what they
    // read first, then others in turn
    json ForPrompt(const std::string& read, std::size_t most, bool reactions);
}

namespace Snap
{
    void Posted(const std::string& file);            // 2.6.6: the picture that waited went out: every page's slot is empty
    // The picture button by the input: aim, take the screen, cut a part out, have SkyrimNet describe it (Snap.cpp).
    void Begin();                                    // game thread: the page's button
    bool Aiming();                                   // the open key takes the picture now
    void Shoot();                                    // game thread
    void Cancel(const char* why);                    // game thread
    void Cut(const std::string& argJson);            // game thread: {x, y, w, h} as parts of the screen
    void Drop(const std::string& file);              // the page took the attachment off
    bool Owns(const std::string& file);              // a picture the player took
    std::string Describe(const std::string& file);   // what it shows ("" not yet or never); any thread
    std::string KindOf(const std::string& file);     // 2.6.4: of the player's own: "selfie", "photo" or "short" (a short's still); "" not one of theirs
    void SendMine();                                 // 2.6.4: the player's own pictures to the emoji panel (cbPhotos), 2.6.6: then everyone's; any thread
    // Game thread: a picture from elsewhere (Photo Mode) put in the box's picture slot and described; false when the
    // picture button is in use.
    bool Attach(std::vector<std::uint8_t> rgba, int w, int h, const std::string& from, std::vector<std::string> people = {}, const json& meta = json::object());
    void ApplyEdit(const std::string& argJson);      // 2.8.4: save studio edits & route to chat or SkyBook/SkyTube
    json SkyBookUploads();                           // 2.8.4: player pictures uploaded directly to SkyBook
    std::vector<std::string> BareSubjects(const std::string& file);   // 2.8.9: bare NPCs visible in this player snap
    void RemoveSkyBookPicture(const std::string& file);               // 2.8.9: remove non-consensual upload from player SkyBook
    void Quick();                                    // 2.2.0, game thread: what you look at, taken at once, whole
}

// 2.2.0: the menu's buttons for Windows Explorer (Folders.cpp).
namespace Folders
{
    std::string Open(const std::string& kind);       // "selfie", "photo", "eye", "yours", "shorts": what to say beside the button
}

// 2.2.0: your own selfie (PlayerSelfie.cpp): the button under your avatar.
namespace PlayerSelfie
{
    void Take();                                     // game thread
    void Frame();                                    // game thread, each camera frame
}

namespace Eyes
{
    // NPCs near the player take pictures of what they see and selfies, kept per NPC for World chat (Eyes.cpp).
    void SetWorldReady(bool ready);
    void Tick(const std::unordered_set<std::string>& wanted);   // game thread
    // A selfie of a session (Selfies.cpp): what it is of, as written into its description and post; someone in it with
    // them (they look into the lens too); the lens lower for the sky; EnaPoser's kneeling pose beside a big trophy.
    struct SelfieOrder
    {
        std::uint32_t session = 0;
        std::string subjectKey, subjectName, subjectKind, phrase;
        RE::FormID with = 0;
        RE::FormID of = 0;      // 2.6.1: a photo: whom it is of
        float tilt = 0.0f;
        bool kneel = false;
        bool photo = false;     // 1.17.0: a photo of it from their device (they are not in it), toward `at`, for `why`
        RE::NiPoint3 at;
        std::string why;
        // 2.0.0: the NPC looks at each picture on their screen and judges it (canRetake: once per subject); a retake after
        // a poor one comes with lightFix: +1 the light on and turned up (it was too dark), -1 turned down (washed out)
        bool canRetake = false;
        int lightFix = 0;
    };
    bool CanShoot();                                            // game thread: no other picture on its way, no menu, the camera free
    // 2.5.0: the hidden camera: pictures drawn off-screen, several at once
    bool Hidden();                                              // it is what takes pictures now
    bool CanFilm();                                             // a short may begin
    float Range(float usual);                                   // how far away someone may take one (units): its own setting, or usual
    void HiddenInit();                                          // kDataLoaded
    std::string HiddenStatus();                                 // the menu
    void HiddenAgain();                                         // 2.6.0: the hidden camera tried afresh (switched on again)
    bool Selfie(RE::Actor* actor, const SelfieOrder& order);    // game thread: the pose, then the shot; Selfies::ShotDone follows
    // 2.0.9: a selfie in a scene (OStim): no pose; the device comes up in the free hand by the arm alone (Poses::HoldArm)
    // over the scene's animation, toward a lens before their face, with the others in it.
    bool SceneSelfie(RE::Actor* actor, char hand, const std::vector<RE::Actor*>& others, std::uint32_t session = 0);
    // 2.1.0: a short's background: one camera hop to `eye` looking along `fwd`, the actor hidden; the frame (RGBA) to
    // `done` on a worker, empty when it failed. Game thread.
    bool Plate(RE::Actor* actor, const RE::NiPoint3& eye, const RE::NiPoint3& fwd,
        std::function<void(std::vector<std::uint8_t>, int, int)> done, float tall = 0.0f, const RE::NiPoint3& up = {});
    bool RayBlocked(RE::Actor* actor, const RE::NiPoint3& from, const RE::NiPoint3& to);
    float FaceHandBlock(RE::Actor* actor, const RE::NiPoint3& lens, const RE::NiPoint3& head, char holdingHand = 0);
    void Interrupt(RE::Actor* actor, const char* why);          // game thread: a selfie being posed for is stopped
    std::size_t Describing();                                   // descriptions not yet back
    void TestSecondCamera();                                    // game thread (2.1.9): the menu's test of the second camera
    std::string TestText();                                     // any thread: what to do now, or what it found
    struct Entry
    {
        std::string id, file, description, place, subject;
        int day = 0;
        bool selfie = false, nsfw = false;
        bool photo = false;   // a photo they took (1.17.0), listed with the selfies
    };
    std::vector<std::pair<std::string, std::vector<Entry>>> List();   // every NPC's eye pictures and selfies, newest first
    void Remove(const std::string& name, const std::string& file);
    std::vector<Pictures::Pic> Of(const std::string& name);     // newest first (ids eye1, eye2..., selfie1, selfie2...)
    std::string Describe(const std::string& file);              // an eye picture's or selfie's description, "" if not one
    bool SeesYou();                                             // 2.7.2: whether you would be drawn in a picture taken now; game thread
    bool Has(const std::string& file);                          // 2.6.6: a selfie, photo or eye picture somebody took
    enum class Kind { Eye, Selfie, Nsfw };                       // 2.6.1: Nsfw: selfies and photos with skin or a scene, kept apart
    std::size_t Count(Kind kind);
    void Forget(Kind kind);                                     // every one of that kind deleted
    std::string Where(const std::string& file);                 // any thread: a file an older save names, where it is now (moved into nsfw/)
    struct BareInfo { std::vector<std::string> subjects; bool fromScene = false; };
    BareInfo BareSubjects(const std::string& file);             // 2.8.9: other bare NPCs pictured in this image
    bool Bare(RE::Actor* actor);                                // game thread: nothing on their body
    bool ShowsNsfw(const char* where);                          // any thread: NSFW pictures may be shown there ("wcNsfwPost", "wcNsfwBook")
    bool Busy(RE::Actor* actor);                                // game thread: striking a pose for a picture, or in one
    std::string Place(RE::Actor* actor);                        // game thread: "Bee and Barb, Riften"
    std::string When();                                         // game thread: "in the evening, in the rain"
    RE::NiPoint3 Head(RE::Actor* actor);                        // the head bone's place (or about it)
    void Face(RE::Actor* actor, RE::NiPoint3& head, RE::NiPoint3& ahead, RE::NiPoint3& up, RE::NiPoint3& right);   // 2.6.1: the way their face looks, however they lie
}

namespace Selfies
{
    // Selfie sessions (Selfies.cpp, 1.15.0): who takes selfies and of what (subjects found around them), where they
    // stand (they walk there), pauses and resumes, the subjects each NPC has had (saved with the game), and the post
    // that shares a session's best. Game thread unless noted.
    void SetWorldReady(bool ready);
    void Tick(const std::unordered_set<std::string>& wanted);   // once a second
    void Frame();                                               // every drawn frame (the camera's update)
    void ShotDone(std::uint32_t session, bool ok, const std::string& why);   // Eyes: a shot is taken, or not
    void Expect(std::uint32_t session);                         // any thread: a shot was drawn, its description will come
    void Kept(std::uint32_t session, const std::string& file, const std::string& description, const std::string& subject);   // any thread: described ("" none)
    // any thread (2.0.0): the vision row found the picture unusable (its subject hidden, cut off, too dark, a wall...):
    // it is not kept, and the subject goes back to the session once, to be taken again from another angle.
    void Rejected(std::uint32_t session, const std::string& subjectKey, const std::string& why, bool poor = false, int lightFix = 0);   // poor: they judged it poor and take it again
    bool Busy();                                                // a session is under way
    void RegisterActions();                                     // 2.6.1: SkyrimNet found: TakePhoto, TakeSelfie and TakeSelfieAndPost, and their choices
    bool Ask(RE::Actor* actor, bool photo, const std::string& said, bool post = false, const std::string& words = {});   // 2.8.4: ask an NPC to take a photo or selfie (optionally posting to World)
    bool Has(RE::Actor* actor);                                 // that NPC is in a session
    void Wait(std::chrono::steady_clock::duration duration);    // no new session for that long
    json Save();                                                // the subjects each NPC has had (the save)
    void Load(const json& j);
    void Revert();
    struct Found
    {
        std::string key, name, kind;
        int score = 0;
        float meters = 0.0f;   // 0: where they are (a realm, a place, the sky, a moment)
        bool fresh = true;     // not had lately
    };
    std::vector<Found> Around(RE::Actor* actor, const std::unordered_set<std::string>& wanted);   // nullptr: around the player
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, double>>>> Memory();    // npc -> subjects had, days ago
    void ForgetMemory();
    std::string Status();                                       // any thread
    std::string TakeNow(const std::unordered_set<std::string>& wanted);   // the nearest free NPC of the channel starts a session
    bool TakeFor(RE::Actor* actor, int count, const std::unordered_set<std::string>& wanted, std::string* why = nullptr);   // 2.0.9: this NPC, where they are (the sandbox's upload); 2.1.5: why not
    std::string Retake(const std::string& name, int count, const std::unordered_set<std::string>& wanted);   // 2.1.1: the menu's Retake all (their selfies deleted first)
}

namespace Undress
{
    // Taking something off for a reason (Undress.cpp, 1.16.0; NSFW only): asked once in a selfie session, by their own
    // judgement through SkyrimNet; by known slots, remembered, told to SkyrimNet, drawn by Phantasm and described, and put
    // back after the selfies. Game thread unless noted.
    void SetWorldReady(bool ready);
    void Consider(RE::Actor* actor, const std::string& subject, std::uint32_t session);   // asks (now and then); the answer comes later
    // In place for a selfie, before the pose: 0 go ahead, 1 wait (their answer is on its way, 12 s at most), 2 pieces
    // just came off (a moment for the look to settle before the pose).
    int Prepare(RE::Actor* actor, std::uint32_t session);
    bool Active(RE::Actor* actor);                              // any thread: something is off now
    std::string What(RE::Actor* actor);                         // any thread: "Vampire Armor (body ...)", "" none
    std::string Look(RE::Actor* actor);                         // any thread: how they look now (from Phantasm's drawing)
    void Shot(RE::Actor* actor);                                // an undressed selfie taken
    void Dress(RE::Actor* actor, const char* why);              // everything back on now
    void Tick();                                                // once a second
    json Save();
    void Load(const json& j, SKSE::SerializationInterface* intfc);
    void Revert();
    std::string Status();                                       // any thread, for the menu
}

namespace Poses
{
    // Faces (Poser Hotkeys face packs such as Nuance, else Oculory's own), EnaPoser's poses, a pose's props and the
    // snapped selfie pose (Poses.cpp). Game thread unless noted.
    enum class Use { Selfie, Photo, Typing, Kneel };
    struct SnapPlan
    {
        RE::NiPoint3 lens;
        std::string gesture;   // "vsign", "thumbsup", "wave" or "" (the free hand as it is)
    };
    std::string FacePacks();                                    // any thread: the packs found, for the menu
    std::size_t FaceCount();                                    // any thread
    std::string PickSelfieFace();                               // any thread: a face's name, "" if none
    bool SetFace(RE::Actor* actor, const std::string& name, bool toLens);
    void ClearFace(RE::Actor* actor);
    // 2.2.0: a mood alone ("happy", "sad", "angry", "afraid", "surprised", "puzzled", "disgusted"; "" takes it back), the
    // lips and eyes left to the game: they go on speaking and looking about.
    void SetMood(RE::Actor* actor, const std::string& mood);
    // 2.2.0: their face at rest for this long, before and while Phantasm puts an expression of its own on it (FaceFrames
    // has why). Any thread.
    void RestFace(RE::FormID actor, float seconds);
    void FaceFrames();                                          // game thread, each camera frame
    void ApplyEyeGaze(float dt);                                // 2.9.1: post-OGaze frame callback re-applying phone/selfie eye look modifiers
    bool EnaPoser();                                            // any thread: EnaPoser and its pose list found
    std::vector<std::string> EnaPoses(Use use, bool all = false);   // any thread: its poses for that use, in the install (2.2.0: not those that show the screen to others, unless all)
    // 2.2.0: which way a phone pose's screen looked once settled (1 at their own face, 0 past it, -1 away): true when it
    // is away, a pose for showing something to others. Seen twice, it is not used again (pose_hands.json).
    bool NoteScreen(const std::string& pose, float toFace);     // game thread
    bool Play(RE::Actor* actor, const std::string& animEvent);
    void Stop(RE::Actor* actor);
    bool PlayIdle(RE::Actor* actor, const std::string& idleOrEvent);   // 2.0.9: an idle by editor id, else an animation event
    std::vector<std::string> IdlesLike(const std::vector<std::string>& words);   // 2.1.1: idles whose editor id has one of the words
    // A pose for a posed selfie (1.16.0): its animation event, kind ('u' upper body to the lens, 's' standing, 'k'
    // kneeling, 'g' sitting on the ground) and pack.
    struct Pose
    {
        std::string event;
        char kind = 's';
        std::string pack;
        std::string group;   // its group in the pack's list, lower case ("ena_vsignstand_")
        std::string file;    // its animation file under meshes ("actors\\character\\animations\\EnaPoser\\x.hkx"), "" unknown (1.17.0)
    };
    // Up to `count` poses with their animation file whose group has `word` in it ("vsign", "heart", "kneel"...), at random.
    std::vector<Pose> PosingSample(const std::string& word, std::size_t count);
    std::size_t PosingCount();                                  // any thread
    // any thread: one they have not struck lately. needHand (2.0.0, hands-free poses off): none known to keep both
    // hands busy, and those known to leave a hand free for the device picked first.
    std::optional<Pose> PickPosing(RE::FormID npc, bool needHand = false);
    // Which hand a struck pose leaves free for the device (2.0.0): 'r' or 'l', 0 when both are busy (a two-handed
    // gesture, hands down or at the face). A free hand is raised in front of them at about arm's length, apart from
    // the other one. Game thread, once the pose has settled.
    char FreeHand(RE::Actor* actor);
    void NoteHands(const std::string& animEvent, char hand);    // any thread: kept in pose_hands.json
    struct HandCounts
    {
        std::size_t total = 0, measured = 0, oneHand = 0, busy = 0;
    };
    HandCounts CountHands();                                    // any thread: for the menu
    int ShowOnScreen(RE::NiAVObject* device, const std::string& texture);   // the picture on a device's screen
    bool ValidShotTexture(const std::string& texture);                       // 2.9.6: verify Data\Textures\Oculory\shots\*.dds exists & has valid DDS header
    RE::NiNode* PhoneModel();                                   // EnaPoser's phone mesh, for a hovering phone
    std::vector<RE::NiAVObject*> Props(RE::Actor* actor);       // what the pose holds (under the AnimObject nodes)
    std::optional<RE::NiPoint3> PropCenter(RE::Actor* actor);
    void HideProps(RE::Actor* actor, bool hide);
    int SolidScreens(RE::Actor* actor);                         // EnaPoser's phone screen opaque; how many panels changed
    void ApplySnap(RE::Actor* actor, const SnapPlan& plan);     // a drawn frame of a snapped selfie
    // 2.0.9: the device arm over whatever the body is doing (walking, running, sitting, a scene): only the arm, shoulder
    // to finger tips, set after the game's animation each frame, round a device before their chest (2.2.0: by the bones
    // of the chest themselves, so it turns, runs, sits down and gets up with them).
    // Read: before the chest, the screen to the face; Selfie: at arm's length before the face (a stream of themselves,
    // or toward a lens set with SetArmLens); Film: held up and ahead; Show: held outward facing another person's face.
    enum class ArmUse { Read, Selfie, Film, Show };
    char HoldArm(RE::Actor* actor, ArmUse use, char hand);      // game thread: eased in; the hand used ('r' / 'l')
    void ReleaseArm(RE::Actor* actor);                          // game thread: eased out, then let go
    bool ArmHeld(RE::Actor* actor);                             // game thread
    void SetArmShowTarget(RE::Actor* actor, const RE::NiPoint3& targetFace);   // game thread: viewer's face position for ArmUse::Show
    std::optional<float> ArmShowRelYaw(RE::Actor* actor);                      // game thread: signed bearing (rad) from chest fwd to viewer
    // 2.0.9: the other hand on the screen of a device held at the chest: 0 not, 1 scrolling (slides, a tap now and then),
    // 2 typing (quick taps). Eased in and out.
    void SetArmTap(RE::Actor* actor, int mode);
    void SetTypePace(float pace);                    // 2.6.6: how fast the typing hand goes: 1 as it was, 0.5 to 2
    // 2.1.4: what the other hand did on the screen since the last call (any thread): how many times the fingertip came
    // down on the glass (a tap, the start of a swipe, a key), and whether it is typing or tapping at it now. The device
    // sounds follow these, so a tap is heard when the finger lands and typing only while it types.
    struct ArmTouches
    {
        int touches = 0;
        bool typing = false, tapping = false;
    };
    ArmTouches TakeArmTouches(RE::Actor* actor);
    bool TapQuiet(RE::Actor* actor, float seconds);   // 2.8.0: game thread: that hand is off the screen for that long (no live screen of theirs)
    // 2.8.0: their face stays on this for a moment more (call it each frame): the neck and head turned over the frame's
    // animation until it is within 'dead' radians of it, whatever the game has them look at. Not in a scene, not you.
    void GazeAt(RE::Actor* actor, const RE::NiPoint3& at, float dead = 0.35f);
    bool Gazing(RE::Actor* actor);   // 2.8.7: true while Oculory is tilting their head down toward the device
    void GazeFrames(bool allowPaused = false);       // game thread, once a drawn frame, before ArmFrames
    void SetArmLens(RE::Actor* actor, const RE::NiPoint3& lens);
    struct ArmSnapshot
    {
        bool valid = false;
        char hand = 'r';
        float scale = 1.0f;
        float bust = 10.0f;
        RE::NiPoint3 head{}, face{}, chest{}, targetPoint{};
        RE::NiPoint3 right{}, fwd{}, up{};
        RE::NiPoint3 shoulder{}, elbow{}, wrist{};
        RE::NiPoint3 devAt{}, devNormal{}, devUp{};
        AngleCore::Angle reached{};
    };
    void SetArmAngle(RE::Actor* actor, const AngleCore::Angle& angle, bool studio = false);
    void ClearArmAngle(RE::Actor* actor);
    std::optional<ArmSnapshot> GetArmSnapshot(RE::Actor* actor);
    void ArmFrames(bool allowPaused = false);        // game thread, once a drawn frame, before Slate::Frame: every held arm over that frame's animation
    bool LockArmsBeforeDraw();                       // 2.9.4: game thread, right before Main::Draw: re-locks any arm overwritten after PlayerCamera::Update
    void LockGazeBeforeDraw();                       // 2.9.6: game thread, right before Main::Draw: applies temporally-smoothed body-anchored head gaze
    void LockBeforePhysics();                        // 2.10.1: pre-physics arm & gaze lock in Main::Update+0xc26 BEFORE Faster HDT-SMP
    void LockActorPostAnim(RE::Actor* a_actor);      // 2.9.9: per-actor post-animation hook (runs BEFORE Faster HDT-SMP steps cloth physics)
    int DumpNearbyPoses(bool all = true);            // 2.10.0: snapshot active phone-holding NPCs into Oculory_pose_probe.log
    void ArmDrawn();                                 // render thread, at a present: whether the arm is where it was put (the log, a few times)
    // 2.2.0: the device in the hand of a held arm: the hand's node, and where it is in the world now (the way its screen
    // looks, its top). None while nobody holds an arm up here.
    struct HeldDevice
    {
        RE::NiAVObject* hand = nullptr;
        RE::NiPoint3 at, normal, up;
        float scale = 1.0f;   // theirs
    };
    std::optional<HeldDevice> DeviceInHand(RE::Actor* actor);   // game thread, after ArmFrames
    char PropHand(RE::Actor* actor);                            // the hand the pose's prop is in, 0 none
    // A scene (OStim): the hand touching nobody (the others in it, nor their own body), 0 when both are busy.
    char SceneFreeHand(RE::Actor* actor, const std::vector<RE::Actor*>& others);
    std::vector<RE::NiPoint3> BodyPoints(RE::Actor* actor, char withoutArm = 0);   // 2.6.1: a body as points: its bones and the middle of each limb
}

// Oculory_activity.log beside the SKSE logs (Activity.cpp, 2.0.4): what each NPC did, one line each. Any thread.
namespace Activity
{
    bool On();
    std::string FileName();
    void Note(const std::string& who, const std::string& what);   // who "" = the Network's own
}

namespace Slate
{
    // The resonance slate in NPCs' hands while they write or read in World chat (Slate.cpp).
    void SetWorldReady(bool ready);
    void Writes(const std::string& name, std::chrono::steady_clock::time_point at, const std::string& text, int pictures);   // any thread: a post at `at`
    void NotWritten(const std::string& name);         // 2.7.0: that post will not come: nor does the device out for it; any thread
    // 2.0.3, Device time: the slate out now for a due post by a writer in view, and when the post may appear (nullopt:
    // post it now); someone in view reacting to a post (when the reaction lands); buying a Flare item; a picture's
    // framing and review (seconds). Game thread, except Browses.
    bool Typing(const std::string& name);   // game thread: they hold the device to write a post that is not out yet
    float TypeSpeed();                      // 2.6.6: any thread: the setting "Typing speed", 0.5 to 2
    std::optional<std::chrono::steady_clock::time_point> BeginPost(const std::string& name, const std::string& text, int pictures, const std::string& answers,
        const std::string& where = "World", const std::string& picture = {});   // 2.1.5: where it goes and its picture, for a live screen
    std::optional<std::chrono::steady_clock::time_point> Reacts(const std::string& name, const std::string& text, int pictures, int seen, int kind);   // kind 0 like, 1 emoji, 2 boost
    void Browses(const std::string& name, int tier);
    float FrameSeconds(int people, bool dark);
    float ReviewSeconds();
    void Posted(const std::string& writer, const std::string& text);   // any thread: a post appeared
    void Pinged(const std::vector<std::string>& names);         // 2.6.6: any thread: you called or answered them: the devices of those near sound
    void Frame();                                               // game thread, every drawn frame
    void SyncBeforeDraw();                                      // 2.9.4: game thread, right before Main::Draw after LockArmsBeforeDraw() rescues an arm
    enum class DeviceTier : int { Standard = 0, Luxury = 1, Tablet = 2 };   // 2.9.9: future device-tier foundation
    bool MayOwnPhone(RE::Actor* actor);                         // 2.9.9: Skyrim faction phone/slate ownership filter
    DeviceTier TierOf(RE::Actor* actor);                        // 2.9.9: Jarls/high-rank -> Tablet/Luxury, others -> Standard
    bool KeepShot(std::string_view leafName);                   // 2.9.6: any thread: true while g_lastPhoto references this shot_*.dds file
    bool Holds(RE::Actor* actor);                               // game thread
    bool Free(RE::Actor* actor, float range);                   // game thread: standing, idle, near enough
    void Swap(RE::Actor* actor);                                // game thread: a picture's pose prop becomes the slate
    void Release(RE::Actor* actor);
    // 2.0.0: held where they stand and facing one way while a phone pose is on (counted: each on needs its off). The
    // slate's own uses hold by themselves; Eyes holds for a picture's pose.
    void Still(RE::Actor* actor, bool on);
    json SaveStill();                                           // the held, when the game is saved...
    void LoadStill(const json& j);                              // ...released once loaded
    void Show(RE::Actor* actor, bool show);
    std::optional<float> ScreenToFace(RE::Actor* actor);   // 2.2.0: game thread: 1 its screen is to their face, -1 away from it
    std::optional<RE::NiPoint3> Where(RE::Actor* actor);       // game thread: the slate's middle, if it is held
    bool Hover(RE::Actor* actor);                               // game thread: a device in the air in front of them (until Release)
    void HoverAt(RE::Actor* actor, const RE::NiPoint3& at, const RE::NiPoint3& look);   // where it hovers, the face it turns to
    // The hovering device taken into a hand (2.0.0): 'r' or 'l'. It follows that hand each frame, its screen to their face.
    void Grip(RE::Actor* actor, char hand);
    // 2.0.9: tapping at the device they hold: 0 by what they do, 1 scrolling, 2 typing (the other hand on the screen, the
    // soft taps). Game thread.
    void Tap(RE::Actor* actor, int mode);
    // 2.0.9, Oculory Sandbox (Sandbox.cpp): a while on the device by the arm alone, no post asked of them. A post or a
    // reaction of theirs that comes meanwhile is written in the same session. Game thread.
    // 2.1.6: what keeps this NPC from having their device out right now (nullptr: nothing does). soft: it passes by
    // itself in a moment (sitting down, a sprint, an animation that has them).
    const char* Blocked(RE::Actor* actor, bool* soft = nullptr);
    // 2.1.6 (wcAuto): what people do on their device follows what goes on around them, not timers: something new to read,
    // a new place, points earned, someone they got to know. The settings that set a pace by hand are for when it is off.
    bool Auto();                                                // any thread
    float ReadTime(const std::string& name, const std::string& text, bool picture);   // seconds this person takes to read a post
    std::string PlaceKey(RE::Actor* actor);                     // the named place they are in ("" none: the open country)
    bool Physical();                                            // any thread: wcPhysical, with a device and the arm alone to hold it
    bool Taken(RE::Actor* actor);                               // their device is out for something else (a post, a picture)
    bool Sandbox(RE::Actor* actor, char hand);                  // out until SandboxEnd
    void SandboxDoing(RE::Actor* actor, int tap);               // 1 scrolling, 2 typing
    void SandboxEnd(RE::Actor* actor, const char* why);
    bool InSandbox(RE::Actor* actor);                           // false once the session ended, whatever ended it
    bool Writing(RE::Actor* actor);                             // writing a post now
    int SandboxCount();
    // 2.0.9: the device in this hand for a picture without a pose (a scene's selfie): it follows the hand, which the arm
    // alone holds (Poses::HoldArm; let go with Release); they are not held where they are.
    bool InHand(RE::Actor* actor, char hand);
    bool ShowPhoneStart(RE::Actor* actor, char hand);           // game thread: start/claim device for ShowPhone (Read posture while pulling up content)
    void ShowPhonePresent(RE::Actor* actor, bool presenting);   // game thread: toggle outward ArmUse::Show vs Read while keeping device out
    void ShowPhoneEnd(RE::Actor* actor, const char* why = nullptr);   // game thread: release ShowPhone hold
    float LingerSeconds();                                            // 2.8.7: natural post-activity idle browsing linger (wcLingerSeconds +/- 15%)
    bool Showing(RE::Actor* actor);                             // game thread: device currently claimed by ShowPhone
    bool StudioHold(RE::Actor* actor, char hand);
    void StudioFrame(RE::Actor* actor);
    void ShowPhoto(RE::Actor* actor, const std::string& texture);   // the picture just taken on their device's screen (kept there, 1.17.0)
    void Shutter(RE::Actor* actor);                                 // game thread: the shutter's click at them (1.17.0)
    std::string TestSounds();                                       // game thread: 2.0.5, the menu's sound test at the player
    std::string Describe(RE::Actor* actor);                         // game thread, 2.0.4: where their device is (the activity log)
    void Light(RE::Actor* actor, bool on, bool outward, int fix = 0);            // game thread: their device's light (screen side, or the back)
    bool Dark(RE::Actor* actor);                                    // game thread: too dark where they are for a picture without light
    std::string LightMiss(RE::Actor* actor);                        // game thread: how their device's metering misjudged the light ("", "strong", "weak", "off")
    json SavePhotos();                                              // game thread: each NPC's last picture (co-save)
    void LoadPhotos(const json& j, SKSE::SerializationInterface* intfc);
    std::string Device();                                       // any thread: "slate", or "phone" (EnaPoser's smartphone)
}

namespace LiveScreens
{
    // Live device screens (2.1.4, src/live): the World feed on the slate's glass while an NPC scrolls it, moving with
    // their fingertip. Settings wcLiveScreens, wcLiveMax, wcLiveRange (and wcScreenBright for its glow).
    // 2.1.5: phases 2 to 4: the screen follows what they do (wcLiveApps), opens from the lock screen when the device has
    // just come out (wcLiveIntro), and is on EnaPoser's phone's panel too (wcLivePhone).
    void Want(RE::Actor* actor, RE::NiAVObject* device, float outFor, bool phone);   // game thread, each frame: their device is out (seconds since it came out)
    // 2.1.5: what they do on it (any thread; nothing happens when no screen of theirs is live)
    void Writes(const std::string& name, const std::string& where, const std::string& text, float seconds, const std::string& picture);   // the post goes out in 'seconds'
    void Reacts(const std::string& name, std::uint32_t post, const std::string& emoji, const std::string& boost, float seconds);       // the reaction lands in 'seconds'
    void Shops(const std::string& name, const std::string& bought, float seconds);   // the Flare shop ("" buys nothing)
    void Visits(const std::string& name, const std::string& whose, float seconds);   // a SkyBook page
    void Scrolls(const std::string& name, float seconds);                            // World chat
    void Rests(const std::string& name, float seconds);                              // 2.8.0: talked to: the chat as it is, the finger off it (not while a post or a reaction is under way)
    std::optional<bool> Quiet(RE::Actor* actor, float seconds);                      // 2.8.0: nothing typed, touched or photographed on it for that long; none: no live screen of theirs
    void Camera(const std::string& name, bool selfie, float seconds);                // the camera, the shutter in 'seconds'
    void Shot(const std::string& name, const std::vector<std::uint8_t>& rgba, int w, int h, bool selfie, float seconds);   // the photo just taken: the look at it
    void Edits(const std::string& name, const std::string& title, const std::string& filter, const std::vector<std::string>& tags, float seconds);   // a short posted
    struct ShowSpec
    {
        std::string kind;          // "photo" | "meme" | "post" | "short" | "profile" | "shop"
        std::string title;         // screen bar header
        std::string subtitle;      // author / secondary label
        std::string text;          // caption / post text / description
        std::string imagePath;     // absolute or Pictures-relative image file path (empty if none)
        std::string whose;         // for "profile": whose SkyBook page; for "shop": item name
        std::uint32_t postId = 0;  // for "post": WorldChat post id
    };
    void Watches(const std::string& name, const std::string& title, float seconds, const std::string& picture = {});   // 2.8.8: SkyTube short watching on live screen
    void ShowContent(const std::string& name, const ShowSpec& spec, float seconds);   // dedicated full-clarity display while showing phone to someone
    void Notify(const std::string& name, const std::string& from, const std::string& text, const std::string& kind);   // a whisper or party line comes in
    void Frame();                                          // game thread, every frame, after Slate::Frame (frames go up here)
    struct Tip
    {
        RE::NiPoint3 at, normal, up;   // primary fingertip (or active thumb) spot on the glass, face normal & up
        float lift = 1.0f;             // 0 on the glass .. 1 hovering clear of it
        bool touching = false;
        // 2.9.5: Normalized glass coordinates [-0.5..+0.5] so Poses.cpp maps directly onto current-frame dev0 (zero 1-frame lag)
        bool hasGlass = false;
        float gx = 0.0f, gy = 0.0f;
        float lgx = 0.0f, lgy = 0.0f, rgx = 0.0f, rgy = 0.0f;
        // 2.8.8: Dual-grip two-thumb targets (left half x < 236 -> left thumb, right half x >= 236 -> right thumb)
        bool dual = false;
        RE::NiPoint3 leftAt{}, rightAt{};
        float leftLift = 1.0f, rightLift = 1.0f;
        bool leftTouch = false, rightTouch = false;
    };
    std::optional<Tip> Fingertip(RE::Actor* actor);       // any thread: where their screen's script has the fingertip now
    int Count();                                           // screens live now
    std::string Status();                                  // for the menu
}

namespace PhotoMode
{
    // powerofthree's Photo Mode: the photos taken in it, offered for World chat when it closes (PhotoMode.cpp).
    void Tick();                                                // game thread, once a second
    std::string Status();                                       // for the menu
}

// ReShade (Reshade.cpp, 2.0.0): Oculory as a ReShade add-on, to switch depth of field off while a picture is read.
namespace Reshade
{
    void Init();                                     // SKSE plugin load
    int DofOff(bool all);                            // how many were switched off (0: none, or no ReShade)
    void DofRestore();
    std::string Status();
}

namespace Screen
{
    // The game's screen, read at its swap chain's Present (Snap.cpp), for the picture button and NPCs' eye pictures.
    using Pixels = std::function<void(std::vector<std::uint8_t> rgba, int w, int h, std::string error)>;
    bool Hook();                                     // game thread: Present hooked (once)
    // 2.6.3: the game's picture without the HUD, 15 times a second, its middle at 9:16, for your own short: when it was drawn
    // (the steady clock's count), its size, and what makes it RGBA8 (slow: on a worker). Called on the render thread. An
    // empty sink ends it. False: this game's finished picture is not found (HiddenStatus).
    using FilmSink = std::function<void(std::int64_t at, int w, int h, std::function<std::vector<std::uint8_t>()> make)>;
    bool Film(FilmSink sink);                        // game thread
    // An eye picture: the frames the camera hook marks (MarkHopFrame) are counted; the third is read and handed to
    // a_done on a worker thread (RGBA8, or an error). With a_hold none of them is shown. False if busy or unhooked.
    bool BeginHop(bool hold, Pixels done, int frames = 0);   // 2.1.8: frames 0: wcHopFrames
    // 2.1.8: game thread, every frame: whether NPCs' pictures can be taken without ever being on the player's screen is
    // found out on the first frames of play. Until it is, and where they cannot (wcPictureHidden), BeginHop refuses.
    void Prepare();
    bool MayHop();                                   // any thread: BeginHop would not refuse for that
    std::string HiddenStatus();                      // a line for the menu
    // 2.1.9: a second camera (Snap.cpp, ExtraView): the world drawn once more in the same frame, after yours, from where
    // `place` puts the camera, and your frame put back. post: with the game's effects (and the upscaler's); else before
    // them. read: its picture is wanted. done: a worker thread. Game thread; false: one is waiting already, or not here.
    struct ExtraResult
    {
        std::vector<std::uint8_t> rgba;
        int w = 0, h = 0, format = 0;
        float cpuMs = 0.0f, allMs = 0.0f, gpuMs = -2.0f, readMs = 0.0f;   // gpuMs below 0: could not be told
        float scaleW = 1.0f, scaleH = 1.0f;          // the game's dynamic resolution then
        bool postInside = false;                     // the effects run inside the view
        float dark = 0.0f, ownDark = -1.0f;          // 2.6.0: how much of it is black, and of your own world read the same way (below 0: not read)
        std::vector<std::uint8_t> own;
        int ownW = 0, ownH = 0;
        std::string error;
    };
    bool BeginExtra(bool post, bool read, std::function<bool()> place, std::function<void()> back, std::function<void(ExtraResult)> done);
    void CancelExtra();
    // 2.5.0: the hidden camera: the same for real pictures (Eyes.cpp)
    bool HiddenHere();                               // nothing found that rules it out
    bool HiddenFree();                               // no picture of it on its way
    std::uint32_t Hidden(bool post, std::function<bool()> place, std::function<void()> back, Pixels done);   // game thread
    bool HiddenCancel(std::uint32_t serial);
    constexpr int kWays = 3;                         // 2.6.0: ways to begin the second view (Snap.cpp's g_way)
    constexpr const char* kUnlit = "the view came out without its light";   // how a failed picture's reason then begins
    void SetWay(int way);
    int Way();
    std::pair<int, float> HiddenCost();              // pictures drawn, ms each on the processor
    void EndExtra();                                 // game thread, none on its way: its textures given back
    std::string ExtraWhyNot();                       // why there is no second camera here, once tried
    void WatchOwn(int frames);                       // how much your own view changes from frame to frame, for so many frames
    std::vector<float> OwnMoved();
    void MarkHopFrame(bool good = true);             // the camera hook: this frame is drawn from the NPC's eyes (good: from where it should be)
    bool QuickReady();                               // 2.6.1: any thread: the next picture would be one: nothing on your screen is in its way
    bool WatchDraw(void (*before)(), void (*after)());   // 2.6.1: called right before and after the game draws your view
    bool Quick();                                    // 2.6.1: the hop just begun is a quick one: two frames, your own frame kept for them
    bool LensNow();                                  // 2.6.1: the camera may go to the lens (a quick one waits a frame)
    bool HopActive();
    void EndHop();                                   // give up a hop
    void HopRestored();                              // 2.0.4: the game thread put the HUD and all back: show frames again
    // 2.1.4: Oculory's box is being shown again after a picture and says when it has drawn (Painted): while a picture's
    // hold is on, it lasts until then (350 ms at most), so the box doesn't blink out and in after it. Any thread.
    void ExpectPaint();
    bool HudStays();                                 // 2.1.6: the hop just begun leaves the HUD and Oculory's views on (after BeginHop)
    void Painted();
    std::string ReshadeStatus();
    std::vector<std::uint8_t> Fit(const std::vector<std::uint8_t>& rgba, int w, int x, int y, int cw, int ch, int max, int& ow, int& oh);
    // 2.0.8: the JPEG the vision row is sent: the picture at most `max` px on its long side (the kept file is twice that;
    // a vision model scales a picture down anyway, and a bigger one only costs it time)
    std::vector<std::uint8_t> VisionJpeg(const std::vector<std::uint8_t>& rgba, int w, int h, int max);
    std::string Base64Of(const std::vector<std::uint8_t>& bytes);
    bool Write(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes);
}

namespace SnLink
{
    // 2.1.4: SkyrimNet detected and followed (SnLink.cpp): its version and calls, its settings page for Oculory applied
    // when changed there, and Oculory's LLM row with a fall-back to SkyrimNet's default model. Any thread.
    void Init();                                     // kDataLoaded, after SkyNet::Init
    void Tick();                                     // game thread: SkyrimNet's settings page looked at every 10 s
    std::string Row();                               // the row to send on ("" SkyrimNet's default model)
    std::string Row(const char* ownSetting);         // 2.1.5: that setting's row when one is set (wcReactVariant), else Row()
    void RowFailed(const std::string& error);        // a request failed: a row with no model falls back
    void RowFailed(const std::string& error, const char* ownSetting);   // 2.1.5: the same for a turn with a row of its own
    bool Fallback();
    json Status();                                   // for the menu
}

namespace OcEvents
{
    // 2.1.4: SkyrimNet events for what people do on Oculory (OcEvents.cpp): one stored type, "oculory_activity", in
    // the history of those near it. kind: post, whisper (heard by the two alone), device, picture, short, friends.
    // Only for the loaded world and the player; any thread.
    void Init();                                     // kDataLoaded, after SkyNet::Init
    bool On();
    void Note(RE::FormID who, const std::string& kind, const std::string& text, RE::FormID with = 0, std::uint64_t post = 0);
    void NoteNamed(const std::string& who, const std::string& kind, const std::string& text, const std::string& with = {}, std::uint64_t post = 0);   // "" or your name: you
    // 2.6.5: the posts (RecallCore::KeyOf) that stand in SkyrimNet's history of this person: lately enough to be in a talk's
    // prompt, or in what a memory is made of. Any thread.
    std::unordered_set<std::uint64_t> Known(RE::FormID who, bool lately);
    void Reread();                                   // after a load: from SkyrimNet's history; a worker thread
    void Forget();                                   // another game
}

namespace Friends
{
    // 2.1.4: SkyBook friends (Friends.cpp): friend requests between NPCs, from NPCs to you and from you, and who is
    // whose friend, kept with the save. "" (or your name) is you. Any thread unless said.
    bool On();
    void Tick();                                     // game thread
    void Hold(std::chrono::steady_clock::duration step);
    // a request made (game thread); answer "": since 2.7.0 an NPC who is asked decides when they have their turn (Minds).
    void Offer(const std::string& from, const std::string& to, const std::string& answer, const std::string& why);
    void OfferByHand(const std::string& from, const std::string& to, const std::string& answer, const std::string& why);   // game thread, 2.1.6: once the sender has the device in hand
    // 2.7.0, for Minds: requests between NPCs that wait for their answer, the answer ("accept", "decline", "block"), and
    // what an NPC does about somebody ("" you). Game thread, but for the questions.
    struct Asked { std::string from, to, why; };
    std::vector<Asked> Waiting();
    void Reply(const std::string& to, const std::string& from, const std::string& answer);
    bool MayAsk(const std::string& from, const std::string& to);
    void BlockBy(const std::string& by, const std::string& whom);
    void DropBy(const std::string& by, const std::string& whom);   // no longer friends
    bool Request(const std::string& name);           // you ask name (game thread)
    void Answer(const std::string& from, bool accept);   // you answer name's request ("" the oldest)
    void Remove(const std::string& name);            // no longer your friend
    bool Command(const std::string& line);           // /friend add|accept|decline|remove Name, /friends, /unfriend Name
    bool Are(const std::string& a, const std::string& b);
    std::vector<std::string> Of(const std::string& name);
    std::string Between(const std::string& name);    // you and name: "friends", "sent", "received" or ""
    bool BlockedBetween(const std::string& a, const std::string& b);   // 2.6.3: one of them blocked the other
    json ProfileOf(const std::string& name);         // {list, count, you}
    json State();                                    // yours: {on, friends, incoming, outgoing, today}
    void PushPage();                                 // window.cbFriends(State) on every view
    json Save();
    void Load(const json& j);
    void Clear();
}

namespace Shop
{
    // 2.7.0: what an NPC could have (Minds.cpp decides): state "can" (they have the points), "later" or "own" (not worn).
    struct Ware { std::string id, name, kind, state; int price = 0; };
    std::vector<Ware> ForMind(const WorldChat::RosterRow& who, const std::string& wish, std::size_t max);
    std::vector<std::string> Wears(const std::string& name);
    std::string TitleOf(const std::string& id);
    std::optional<int> Lacks(const WorldChat::RosterRow& who, const std::string& id);   // the points still missing; nothing: not for them
    std::string BuyNow(const WorldChat::RosterRow& who, const std::string& id, std::string& why);   // game thread: its name, or "" and why not
    bool Wear(const std::string& name, const std::string& id);
}

// What people decide for themselves (Minds.cpp, 2.7.0): one request to SkyrimNet's model for many people at once, with who
// each of them is (SkyrimNet's biography), what has happened to them lately and what they could do: friend requests and the
// answers to them, parties, whispers, what to save for and buy in the Flare shop, quests, their page. "" or your name is
// you. Needs SkyrimNet. Notes and questions may come from any thread, with World chat's lock held; it calls nothing while
// holding its own.
namespace Minds
{
    bool On();                                       // cmOn, and SkyrimNet is there
    void Tick();                                     // game thread
    void Note(const std::string& who, const std::string& what, double weight = 1.0);   // something happened to them: "Ysolda turned down their friend request"
    void Stir(const std::string& who, double weight = 1.0);   // the same without words (reactions: counted when they have their turn)
    std::optional<json> TakeWhisper(const std::function<bool(const std::string&)>& can);   // the next one somebody decided to send: {from, target, between, why}
    json ForPrompt(const std::vector<std::string>& writers);   // what is on their minds, for World chat's turn: [{who, text}]
    double Drive(const std::string& name, const char* what);   // "speak", "react": how much likelier their quest and their aim make it (1: as anybody)
    bool Wants(const std::string& name, const std::string& contest);   // they mean to take part in it
    std::string WishOf(const std::string& name);     // the ware they save for, "" none
    void Got(const std::string& name, const std::string& ware);   // they have it now
    json PageOf(const std::string& name);            // what they wrote on their page: {status, about, day} or null
    std::string Within(const std::string& name);     // what only they know: their aim, what they save for, in a sentence or two
    std::string Write(const std::string& kind, const std::string& text);   // you: "status" or "about"; "" done, else why not
    bool Command(const std::string& line);           // /status words, /about words: true when it was one
    void Now();                                      // the next turn at once
    json List();                                     // for the menu: [{name, aim, wish, quest, status, about}]
    std::string Status();                            // for the menu
    json Save();
    void Load(const json& j);
    void Clear();
}

namespace Walls   // 2.5.0: friends write on each other's pages on SkyBook (Wall.cpp)
{
    bool On();
    void Tick();                                     // game thread
    std::string Write(const std::string& owner, const std::string& text);              // you; "" done, else why not
    void PostOwn(const std::string& text, const std::string& pic = {});                // 2.8.4: post text/link and/or picture onto your own SkyBook page wall
    void PostPicture(const std::string& pic, const std::string& text);                 // 2.8.4: upload a picture onto your SkyBook page wall
    std::string Answer(const std::string& owner, int id, const std::string& text);     // you, under a post
    struct Open { std::string who, text; };          // 2.7.0, for Minds
    std::vector<Open> Unanswered(const std::string& owner);   // what friends wrote on their page without a word back
    bool MayWrite(const std::string& who, const std::string& owner);
    void WriteBy(const std::string& who, const std::string& owner, const std::string& text);   // an NPC on a friend's page ("" yours); game thread
    bool AnswerBy(const std::string& owner, const std::string& who, const std::string& text);  // the page's owner, under who's post; game thread
    json Page(const std::string& owner);             // World chat's lock may be held
    json Save();
    void Load(const json& j);
    void Clear();
}

namespace Factions   // 2.8.4: WoW-style faction guild management, recruitment & guild bank (Factions.cpp)
{
    std::vector<std::string> PlayerGuilds();                            // guilds joined by player through Oculory
    bool PlayerLeft(const std::string& guildId);                        // guild player left via Oculory
    std::string MemberGuild(const std::string& name);                   // custom guild an NPC was recruited into, "" none
    bool MemberKicked(const std::string& guildId, const std::string& name);
    json Directory();                                                   // summary cards for SkyBook Groups directory
    json Page(const std::string& guildId);                              // full Guild Hall data (roster, apps, bank, vault, log)
    std::string Act(const json& req);                                   // game thread: join/apply/leave/promote/demote/kick/invite/bank/motd
    void Tick();                                                        // game thread: autonomous NPC dues & applications
    void SyncBuffs();                                                   // 2.9.9: game thread: apply/remove reversible stacking guild tier buffs
    int GuildTier(const std::string& guildId);                          // 2.9.9: current guild tier (0..5)
    std::vector<std::string> HighRankOfficers(const std::string& guildId, int minCount = 2);   // 2.9.9: officers/leaders for panel interviews
    json Save();
    void Load(const json& j, SKSE::SerializationInterface* intfc);
    void Clear();
}

// 2.8.5: NPC Meetings & Scheduling (Meetings.cpp): whisper/chat & /meet scheduling with live door-step exit,
// venue staging, game-clock travel ETA, co-save persistence, and optional IntelEngine.esp bridge.
namespace Meetings
{
    std::string Schedule(const std::string& who, const std::string& place, const std::string& when = "now", bool announce = true);   // game thread
    std::string Cancel(const std::string& whoOrId);   // game thread
    void FromWhisper(const std::string& who, const std::string& asked, std::string& reply);   // any thread; strips MEET: line & schedules
    void Command(const std::string& rest);            // /meet <Name> [place] [when]
    void ListCommand();                               // /meetings
    void Tick();                                      // game thread
    std::string ForPrompt(const std::vector<std::string>& writers);
    json Page();
    json Save();
    void Load(const json& j, SKSE::SerializationInterface* intfc);
    void Clear();
}

// 2.9.3: Oculory Jobs, Contracts & Skyrim Craft/Service Exchange (Jobs.cpp): employment vacancies (permanent,
// temporary, apprentice, freelance), autonomous NPC hiring & payroll, self-employed directory, and real Skyrim
// smithing/alchemy/enchanting/spell/training/healing/escort service orders with Collect or Oculory Courier Delivery.
namespace Jobs
{
    json Page();                                                 // full http://skyrim.net/jobs payload; game thread
    json ForBusiness(const std::string& businessName);           // open vacancies & services for one SkyBook business
    json ForGuild(const std::string& guildId);                   // open vacancies for one SkyBook Guild Hall
    json LookupVacancy(std::uint32_t id);                        // rich preview metadata for Links.cpp
    json LookupService(const std::string& slug);                 // rich preview metadata for Links.cpp
    std::string BusinessSlugForNpc(const std::string& name);     // canonical business slug for an NPC's workplace
    std::string BusinessNameForNpc(const std::string& name);     // canonical business name for an NPC's workplace
    std::optional<json> PickRecruitVacancy();                    // game thread: pick an open job to advertise in [Recruit]
    std::string Act(const json& req);                            // game thread: accept/resign/post/order/collect/freelance
    void Tick();                                                 // game thread: courier deliveries, daily payroll, seeding
    json Save();
    void Load(const json& j, SKSE::SerializationInterface* intfc);
    void Clear();
}

// 2.9.7: Merchant Storefronts, Real Skyrim Vendor Inventories, 1-3 Day Distance Delivery, Automatic Receipt Ledger,
// Lost-in-Transit Refunds & Resolution Center Trade Disputes (src/Store.cpp).
namespace Store
{
    struct SellerInfo
    {
        std::string sellerName;
        std::string sellerRole = "personal";   // "owner" | "employee" | "personal"
        std::string businessName;
        std::string businessSlug;
        std::string storeSlug;
        std::string town;
        std::string hold;
        std::string category = "market";
        std::string tagline;
        bool isBusiness = false;
        bool hasChest = false;
    };
    bool On();
    SellerInfo SellerOf(const std::string& nameOrSlug);
    int EtaDaysFor(const std::string& originPlace, const std::string& destPlace = {});
    json DirectoryPage();
    json StoreDetail(const std::string& slugOrName);
    json LookupStorePreview(const std::string& slugOrName);
    json ReceiptsForBusiness(const std::string& businessSlug);
    json ReceiptsForNpc(const std::string& name);
    std::uint32_t RecordDirectSale(const std::string& seller, const std::string& buyer, std::uint32_t form,
        const std::string& item, int qty, int unitPrice, bool buyerIsPlayer, bool sellerIsPlayer);
    std::string PlaceOrder(const std::string& storeSlug, std::uint32_t form, int qty, const std::string& buyer, bool buyerIsPlayer);
    std::string RequestRefund(std::uint32_t receiptId, const std::string& reason);
    std::string RespondRefund(std::uint32_t receiptId, bool approve, const std::string& reply);
    std::string OpenDispute(std::uint32_t receiptId, const std::string& statement);
    void OnDisputeVerdict(std::uint32_t receiptId, const std::string& winner, const std::string& verdictText, int refundPct);
    std::string Act(const json& req);
    void Tick();
    json Save();
    void Load(const json& j, SKSE::SerializationInterface* intfc);
    void Clear();
}

namespace Typing
{
    // 2.1.4: typing in the game (Typing.cpp): while the box is typed into, Oculory takes the keyboard and the mouse
    // out of the game's input and sends them to the chatbox's HUD view (window.cbKeys), so no menu opens and the HUD
    // stays. Install at plugin load; Start/Stop on the game thread.
    void Install();
    bool Available();                                // the input hook is in (a known game version)
    bool Active();
    void Start();
    void Stop();
    void Copy(const std::string& text);              // the page copied: Windows' clipboard
    // 2.1.6: a pop-up: the mouse, left and right (the arrows, A and D), Enter or E, and Escape go to it; every other key
    // stays the game's. Game thread.
    void AskStart();
    void AskStop();
    bool Asking();
    void OnSetting();                                // 2.6.3: typeOnly was switched. Game thread
}

// 2.6.3: other mods' hotkeys (Hotkeys.cpp), for those that don't come through the game's input. Game thread.
namespace Hotkeys
{
    void Off();
    void On();
}

namespace SelfieStudio
{
    // Selfie Studio (SelfieStudio.cpp): pose the arm and phone on a real NPC in the world, see the aim line, frustum,
    // checks and hidden-camera preview, save titled angle profiles to SKSE/Plugins/Oculory/selfie_angles.json, and let
    // every selfie pick from the enabled profiles.
    struct ChosenAngle
    {
        std::size_t index = 0;
        AngleCore::Angle angle;
    };
    void Init();                                      // kDataLoaded
    void SetWorldReady(bool ready);                   // kPreLoadGame / kPostLoadGame
    bool Open();                                      // any thread
    RE::FormID EditingActor();                        // any thread
    void OpenFor(RE::FormID actor = 0);               // any thread (0: crosshair / nearest loaded NPC)
    void Close();                                     // any thread
    void Frame();                                     // game thread, each drawn frame (and while paused when Open())
    void RenderTab();                                 // SMF render thread (Menu.cpp)
    float PicFullTanV();                              // full-frame vertical half-tangent for angle-profile shots
    std::pair<float, float> PicHalfTans(int screenW = 0, int screenH = 0);   // (tanH, tanV) of the cropped selfie
    std::size_t EnabledCount();                       // any thread
    std::optional<ChosenAngle> PickAngle(RE::FormID actor, const std::vector<std::size_t>& exclude = {});   // any thread
    void NoteUsed(RE::FormID actor, const std::string& title);   // any thread
    AngleCore::CheckReport CheckActorAngle(RE::Actor* actor, const Poses::ArmSnapshot& snap,
        const std::vector<RE::Actor*>& others = {});   // game thread
}

namespace Input
{
    void Register();                                 // kInputLoaded / kDataLoaded
    std::string Overlay();                           // game thread: a menu, window or page a picture would catch ("" none)
}
