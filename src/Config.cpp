#include "Oculory.h"

// Data/SKSE/Plugins/Oculory_Settings.json. No mod ships that file, so the first save creates it where the mod
// manager keeps new files (MO2: Overwrite) and an update or reinstall of Oculory never resets it. Versions before
// 1.2.3 shipped and wrote Oculory.json inside the mod's own folder; when there is no settings file yet, that file is
// taken over once. Missing keys take the defaults below, so an old or hand-trimmed file keeps working; the page's own
// section ("page": layout, filters, style) is written back whenever the player moves, resizes or re-filters the box.

namespace
{
    std::mutex g_mutex;
    json g_cfg;

    const std::filesystem::path kPath = "Data/SKSE/Plugins/Oculory_Settings.json";   // SNChatbox's are copied here once (Migrate)

    json Defaults()
    {
        return {
            { "openKey", 28 },               // DirectInput scancode, 28 = Enter
            { "pauseGame", false },
            { "openInDialogue", false },     // Enter picks topics in the dialogue menu
            { "closeAfterSend", true },
            { "typeWinCursor", true },       // 2.6.1: Windows' own cursor while typing in the game
            { "typed", json::array() },      // 2.6.1: the last 25 lines sent from the box, for its arrow keys
            { "typeInGame", true },          // 2.1.4: the box is typed into without a menu (Oculory takes the keys; the HUD stays)
            { "typeOnly", true },            // 2.6.3: other mods' hotkeys are off while typing in the box (Hotkeys.cpp)
            { "typeMouse", 100 },            // 2.1.4: the box's own cursor while typing in the game: speed in percent
            { "playerTTS", true },           // speak your line with SkyrimNet's player voice
            { "targetMaxDistance", 2000.0 }, // crosshair / last speaker / @name must be this close
            { "floatingMaxDistance", 2500.0 },
            { "hideInMenus", true },
            { "othersOnTop", true },
            // 2.8.4: player capture destinations ("chat", "upload", "ask") & post-capture Review & Edit Studio popup
            { "mediaEditor", true },
            { "mediaDestSelfie", "ask" },
            { "mediaDestPhoto", "ask" },
            { "mediaDestSnip", "ask" },
            { "mediaDestShort", "ask" },
            { "mediaDestMeme", "chat" },
            { "mediaDestUpload", "chat" },
            // 2.8.4: SkyrimNet event types -> per-event NPC action toggles (photo, selfie, short, meme, chat)
            { "snEventTriggers", true },
            { "snEventCooldown", 45 },
            { "snEventChance", 100 },
            { "snEventActions", json::object() },
            // World chat (WorldChat.cpp)
            { "worldChat", true },
            { "wcAmbientMinutes", 5.0 },      // they start a conversation on their own about this often (0 = never)
            { "wcReplyToPlayer", true },
            { "wcReactToEvents", true },
            { "wcEventDeaths", false },       // deaths: a Hardcore style announcement and talk (a spoiler); off: "X left the channel."
            { "wcEventQuests", true },        // the player's finished quests (taken up or moved on: nobody hears of them)
            { "wcEventDragonSouls", true },   // dragon souls the player absorbs
            { "wcNews", true },               // the Network's own gossip about people in the channel
            { "wcNewsMinutes", 8.0 },         // about every so many minutes (0 = never)
            { "qsOn", true },                 // 2.5.0: quests of the day and the week, set by gods, Princes and dragons
            { "qsDayMin", 1 }, { "qsDayMax", 3 }, { "qsWeekMin", 1 }, { "qsWeekMax", 3 },   // 2.8.0: how many quests a day and a week...
            { "chDayMin", 1 }, { "chDayMax", 3 }, { "chWeekMin", 1 }, { "chWeekMax", 3 },   // ...and challenges
            { "qsMoods", true },              // ...as the gods are in the mood; off: as many as the most
            { "chOn", true },                 // challenges: contests with a deadline and one winner
            { "evOn", true },                 // special events...
            { "evMin", 3 },                   // ...every so many game days at least
            { "evMax", 10 },                  // ...and at most
            { "qsModel", true },              // the hosts choose and announce with the model (else drawn, with ready words)
            { "qsDragons", "all" },           // living dragons as hosts: all, met (only those you have met) or off
            { "qsNews", true },               // the Network tells who was first and who won
            { "qsNotices", true },            // the plain facts under a host's announcement (2.7.1; a line of the Network's before)
            { "qsHostPosts", 2 },             // 2.7.1: a host's own posts a game day, at most (0 none)
            { "qsShare", 40 },                // 2.7.1: of a hundred people who write here, how many go for a quest or a contest on a day
            { "chEntries", 6 },               // about how many NPCs take part in a challenge
            { "chVision", true },             // the host sees the three best pictures (the vision row)
            { "hallComments", true },         // NPCs comment in the Hall of Echoes
            { "hallPerDay", 12 },             // comments a game day at most
            { "hallRecent", 3 },              // game days a day's winner stays of interest (a week's three times as long)
            { "hallKeep", 0 },                // entries kept (0 all)
            { "mdOn", true },                 // 2.4.0: the gods on duty moderate World chat
            { "mdStrict", false },            // sooner than usual
            { "mdNudeConsent", true },        // 2.8.9: nude images of others require consent; pictured NPCs may report & moderators may inquire
            { "mdCaseRooms", true },          // 2.8.9: moderators pull involved parties into temporary private case group chats
            { "mdExpandedActions", true },    // 2.9.0: expanded moderation sanctions (fines, renown loss, channel/media restrictions, ordered apologies, redactions, truces, probation)
            { "mdNpcDisputes", true },        // 2.9.0: NPCs autonomously file disputes in the Resolution Center over grudges & channel infractions
            { "mdCurses", "all" },            // off, looks (words, pages and looks) or all (they also happen to people)
            { "mdYou", false },               // you can be cursed and silenced too
            { "mdHours", 24 },                // how long a curse lasts, game hours
            { "mdEvery", 3.0 },               // about how many minutes between a curse's falls, pecks and dances
            { "mdSounds", true },
            { "mdMotd", true },               // 2.6.0: a message of the day from the two on duty
            { "mdMotdSay", true },            // 2.6.0: ...as lines in World chat too
            { "mdVolume", 70 },
            { "plOn", true },                 // 2.3.0: SkyBook shows where people are, as openly as each wants
            { "sbWalls", true },            // 2.5.0: friends write on each other's pages
            { "sbWallsDay", 6 },            // so many posts a game day at most
            { "plShare", "friends" },         // yours: public, friends or private
            { "plDox", true },                // telling where somebody is who keeps it back: a god speaks up, renown is lost
            { "lxQuote", true },              // 2.3.0: the gods quote the Lexicon in chat (blue words that open the entry)
            { "wcDivineComments", true },     // a Prince or a Divine speaks of a mortal and their deeds
            { "wcDivineMinutes", 15.0 },      // about every so many minutes (0 = never)
            { "wcNpcWhispers", true },        // NPCs whisper to the player now and then
            { "wcAsked", true },              // an NPC asked in a talk messages the chat (SkyrimNet action)
            { "wcNpcWhispersBetween", false },// NPCs whisper to each other, shown faded
            { "wcNpcWhisperMinutes", 6.0 },   // a whisper about every so many minutes (0 = never)
            { "wcEventCooldown", 2.0 },       // minutes between turns about world events
            { "wcMomentum", 40 },             // % chance a conversation goes on after a turn
            { "wcReplyCooldown", 45.0 },      // an answer turn's lines spread at random over this many seconds (0 = at once)
            { "wcMaxLines", 3 },
            { "wcMerge", "full" },            // 2.7.0: how much one World chat turn does: off (a turn for everything), jobs (news, ads and gods ride along with a talk), full (and a talk is a stretch of messages that answer each other)
            { "wcThreadLines", 5 },           // 2.7.0: messages in such a stretch, at most (3 to 8)
            { "wcAds", true },                // merchants and trainers advertise in World
            { "wcAdMinutes", 6.0 },           // about every so many minutes (0 = never)
            { "wcAdFlare", 1.0 },             // the flare an ad needs to go out as a blue broadcast (with wcFlare on)
            { "wcTradeChannel", true },       // 2.3.0: Trade is a channel of its own (a tab), World stays the global one
            { "wcTradeInWorld", false },      // and its posts show in World too
            { "wcAdsTrade", true },           // merchants (an item from their stock) and trainers
            { "wcAdsWanted", true },          // 2.2.1: people ask for things and work (WTB), and whoever has it or does it answers
            { "wcAdsServices", true },        // bards, innkeepers, carriages, horses, the ferry, hirelings, houses, weddings, fences, odd jobs
            { "wcAdsQuests", true },          // quest givers (SkyrimNet's quest leads)
            { "wcJobs", true },               // 2.9.3: Oculory Jobs, Contracts & Self-Employed Exchange
            { "wcCraftOrders", true },        // 2.9.3: custom smithing/alchemy/enchanting orders by quantity (Collect or Oculory Courier)
            { "wcJobsSeverBridge", true },    // 2.9.4: bidirectional SeverActions 4.9.6 Enterprises, CommissionStore & Cash-Book Ledger bridge
            { "wcRowNoticeShown", false },    // 2.1.2: the one-time chatbox note about the oculory_network row
            { "wcVariant", "" },              // another SkyrimNet LLM row ("" = Oculory's own, oculory_network; 2.0.8)
            { "wcReactVariant", "" },         // 2.1.5: the reactions turn on a row of its own ("" = Oculory's row)
            { "wcRefuseBlindfold", false },   // 2.2.0: NPCs' pictures not kept when a face in them wears one of these (all off)
            { "wcRefuseMask", false },
            { "wcRefuseHelmet", false },
            { "wcRefuseOrnament", false },
            { "wcVisionRow", "vision" },      // the SkyrimNet LLM row that describes the player's pictures (Snap)
            { "snSmart", true },              // 2.6.5: a talk, a memory and a turn get what they need of Oculory, not all of it (RecallCore)
            { "snSmartBack", 500 },           // 2.6.5: how many of the channel's posts are searched for those a talk touches (50 to 1000)
            { "wcRecall", true },             // NPCs recall the world chat in a talk (their own posts, what was said to them)
            { "wcRecallOwn", 20 },            // how many of their own last posts (up to 100 kept, 2.0.0)
            { "wcRecallChannel", 15 },        // the channel's latest lines in their talk
            { "wcEyes", true },               // NPCs near you take pictures of what they see (eye pictures)
            { "wcEyesMinutes", 5 },           // at most one eye picture every this many minutes
            { "wcEyesCount", 12 },            // eye pictures kept per NPC (the oldest go)
            { "wcEyesHold", true },           // the screen holds its last frame while the camera is at the NPC's eyes
            { "wcEyesPoses", true },          // with EnaPoser: a free NPC holds up the slate in a photo pose for an eye picture
            { "wcSelfies", true },            // NPCs near you take selfies
            { "wcSelfiesMinutes", 5 },        // real minutes between two selfie sessions (1.15.0: sessions; was 8 for one selfie)
            { "wcSelfiesSeconds", 300 },      // 2.1.1: the same in seconds, 10 to 3600 (the menu's slider); taken from wcSelfiesMinutes once
            { "wcSelfiesCount", 24 },         // selfies kept per NPC (the oldest go; 1.15.0: 24, a session takes 8)
            { "wcSelfiesPerSession", 8 },     // selfies in one session (1.15.0)
            { "wcSelfieIdleSeconds", 20 },    // seconds an NPC must have been idle (and a follower's player still) before a session
            { "wcSelfieSubjectDays", 7 },     // game days before an NPC takes a selfie with the same subject again
            { "wcSelfieRoam", 1500 },         // how far (game units) they walk from where the session began
            { "wcSelfieTrophies", true },     // selfies with notable foes just slain (a dragon, a boss), once the fight is over
            { "wcSelfieSky", true },          // selfies under the aurora, at sunrise and sunset, under the moons
            { "wcSelfieWithPlayer", true },   // selfies and photos with the player (followers, friends, or with a bright flare)
            { "wcDragonFaces", true },        // 2.7.2: the dragons' portraits, painted from their own models
            { "wcSelfieYouShare", 30 },       // 2.7.2: of a hundred pictures taken near you, how many have you in them
            { "wcYouInFirst", true },         // 2.7.2: you are in people's pictures in first person too
            { "wcSelfieFriends", true },      // selfies with followers and friends near
            { "wcSelfieCommon", true },       // common things (a forge, an alchemy lab) when nothing better is in reach
            { "wcNoSignal", true },           // selfies in the Soul Cairn, Apocrypha and Sovngarde are posted back in Tamriel
            { "wcPostPicsMin", 1 },           // pictures of their own in one World post: at least
            { "wcPostPicsMax", 3 },           // and at most (meme pictures stay one a post)
            { "wcSelfiePoses", true },        // the installed pose packs' poses (the device hovering) and EnaPoser's phone selfies
            { "wcSelfieHeldChance", 25 },     // of those, the share held up in EnaPoser's phone selfie poses (1.16.0)
            { "wcHandsFreePoses", false },
            { "ptParty", true },              // 2.0.0: parties (the player and their followers, invites) and faction chat
            { "ptMaxPlayer", 5 },             // the player's party at most (followers join it whatever the size)
            { "ptMaxNpc", 5 },                // an NPC party at most
            { "ptNpcInvitePlayer", true },    // NPCs may invite the player
            { "ptNpcInviteNpc", true },       // NPCs may invite each other (parties for company and talk)
            { "ptSeeOtherParties", false },   // the player reads NPC parties' chat
            { "ptSeeInvites", false },        // the player sees invites between others (who, whom, how many in the party)
            { "ptFactionChat", true },        // the people of the player's factions talk in faction chat
            { "ptChatMinutes", 6 },           // party chat now and then (0: only answers to the player)
            { "ptFactionMinutes", 8 },        // faction chat now and then (0: only answers)
            { "ptPlayerInviteMinutes", 45 },  // 2.1.1: at most one invitation to the player in this many minutes
            { "popFriend", false },           // 2.1.6: pop-ups, off by default: a friend request...
            { "popParty", false },            // ...an invitation to a group (the chat, the red number and SkyBook tell of both)
            { "popReset", false },            // 2.1.6: stAsk turned off once on the upgrade (Load)
            { "wcPing", true }, { "wcPingWhispers", true }, { "wcPingCard", true }, { "wcPingVolume", 60 },   // 2.6.6: called, answered or whispered to: a sound (0 to 100%) and a card
            { "noticeBadges", true },         // 2.1.6: the red number on your avatar, the SkyBook tab and your page
            { "stAsk", false },               // (2.1.6: off by default) 2.0.0: the avatar studio asks after a load, a rest or a fast travel...
            { "stAskOver", 10 },              // ...when more than this many portraits can be taken
            { "stBackground", false },        // one portrait every 90 seconds at a quiet moment (2.0.2: off by default; it
                                              // switches SkyrimNet off for a few seconds each time)
            { "stBackgroundReset", false },   // 2.0.2: stBackground turned off once on the upgrade (Load)
            { "stCopies", 4 },                // copies the scanner works on at once
            { "stPauseSkyrimNet", true },     // 2.0.2: SkyrimNet's own on/off switch is turned off while copies are out
            { "stNoRows", true },             // 2.1.5: a copy's base is nameless while it is out, so SkyrimNet makes no row for it
            { "stSkyrimNetPaused", { { "events", false }, { "ai", false } } },   // what the studio turned off (put back after a crash)
            { "wcHoldRefresh", true },        // 2.0.5: the screen held by showing its last frame again (no stall for VRR displays)
            { "wcHoldExposure", true },
            { "wcPictureHidden", true },      // 2.1.8: NPCs take pictures only where these never show on the player's screen
            { "wcKeepHud", true },            // 2.1.6: the HUD and pages stay on while an NPC takes a picture
            // 2.0.9: the device held by the arm alone, over whatever the body does (Poses::HoldArm)
            { "wcArmHold", "auto" },          // "auto" (when they cannot stop for a pose: walking, running, sitting), "always", "off"
            // 2.0.9: selfies in OStim scenes (Scenes.cpp; NSFW only)
            { "wcSceneShots", true },         // 2.6.1 (with wcNsfw; wcSceneSelfies, off, before): selfies in OStim scenes, the player's own too
            { "wcSceneArm", "always" },       // 2.6.1: the device in a scene: always (the arm held out over the animation), free (only a free hand) or off (put away)
            { "wcPictureSize", "screen" },    // 2.8.0: pictures taken are kept at the screen's own pixels; or at most "2560" or "1920"
            { "wcPictureShape", "screen" },   // ...and its shape; upright: selfies 4:5; classic: selfies 4:5, photos 16:9
            { "wcNsfwCount", 24 },            // 2.6.1: NSFW selfies and photos kept per NPC, in pictures/nsfw
            { "wcNsfwPost", true },           // ...with wcNsfw: they may go in World chat...
            { "wcNsfwBook", true },           // ...and show on SkyBook
            { "wcAskedPictures", true },      // 2.6.1: a photo or a selfie when asked in a talk (SkyrimNet's Actions v2)
            { "wcSceneSelfieMinutes", 4 },    // at most one selfie per scene this often
            { "wcSceneSelfieAfter", 25 },     // seconds a scene has gone on before one
            // 2.0.9: a selfie's or photo's pace: the device out and tapping first, then the pose; after the shot, tapping
            // away at it (the post), then put away
            { "wcShotLead", 4 },              // seconds before the pose (0: straight to it)
            { "wcShotAfter", 10 },            // seconds after the shot (0: the short look of Device time)
            // Oculory Sandbox (Sandbox.cpp): on their device whenever nothing needs their hands (2.1.6)
            { "wcSandbox", true },
            { "wcSandboxEveryone", false },   // anyone near, not only World chat's people (they only scroll)
            { "wcSandboxMax", -1 },           // at once (0 to 50, -1 for no limit)
            { "wcAuto", true },               // 2.1.6: what people do on their device follows what goes on around them (no timers, waits or chances)
            { "wcPhysical", true },           // 2.1.6: people whose 3D is loaded do everything on Oculory with the device in hand, or not at all
            { "wcSandboxAfter", 3 },          // 2.1.6: seconds with nothing in the way before the device comes out
            { "wcSandboxShare", 100 },        // 2.1.6: how much of that time they are on it, in percent (less: breaks)
            { "wcSandboxAlways", false },     // 2.1.6: the old limits lifted once on the upgrade (Load)
            { "wcSandboxUploads", true },     // a session may end in a quick selfie session (its best posted)
            { "wcLingerSeconds", 30 },        // 2.8.7: seconds an NPC keeps browsing their phone after finishing an action (resets on new stimulus)
            { "wcDualGrip", true },           // 2.8.8: smooth dual-grip two-thumb hold for typing/whispers/editing vs single-grip for viewing
            { "wcEyeGaze", true },            // 2.8.8: eye-first, head-limited object gaze (phone screen, selfie lens, ShowPhone) + OGaze API sync
            { "wcGazeHeadMaxDown", 28 },      // 2.8.8: max downward head tilt (deg) when looking at phone so chin never buries into chest/bust
            { "wcTalkAway", true },           // 2.1.7: someone may ask them to put it away for a talk (else a talk goes on with it in hand)
            { "wcShowPhone", true },          // 2.8.5: NPCs hold out their phone screen to show specific content to others
            { "wcShowMinSeconds", 10 },       // 2.8.5: minimum seconds holding the phone out toward the target (5..60)
            { "wcShowMaxSeconds", 30 },       // 2.8.5: maximum seconds holding the phone out toward the target (5..120)
            { "wcShowAuto", true },           // 2.8.5: NPCs autonomously decide to walk over and show content
            { "wcShowAutoMinutes", 4.0 },     // 2.8.5: average minutes between autonomous NPC phone shows (1..30)
            { "wcPhoneFilter", true },        // 2.9.9: whitelist/filter which Skyrim factions & social groups can own a resonator/phone
            { "wcPhoneFactions", json{
                { "citizens", true }, { "merchants", true }, { "nobles", true }, { "guards", true },
                { "companions", true }, { "college", true }, { "thieves", true }, { "brotherhood", true },
                { "dawnguard", true }, { "volkihar", true }, { "bards", true }, { "priests", true },
                { "followers", true },
                { "beggars", false }, { "bandits", false }, { "forsworn", false }, { "necromancers", false }, { "outlaws", false }
            } },
            { "wcLiveRes", "high" },          // 2.9.9: live phone screen resolution: "standard" (512x1024) or "high" (1024x2048 POT)
            { "wcLiveMaxFps", 60 },           // 2.9.9: max live screen refresh rate (30 or 60 FPS; 60 only within 2m or when showing)
            { "wcLiveScrollStyle", "crisp" }, // 2.10.0: live screen scrolling: "crisp" (NR/FG-friendly short snaps) or "smooth"
            { "wcPoseProbe", true },          // 2.10.0: auto-log one-shot per-NPC+mode phone pose/body diagnostics to Oculory_pose_probe.log
            { "gcBuffsOn", true },            // 2.9.9: stacking faction-specific permanent guild tier buffs (+1..+15%)
            { "wcRelocCheating", true },      // 2.9.9: relocated NPCs with neglected family/spouse can drift & spark affairs (communicated to SkyrimNet)
            { "wcSandboxCourt", true },       // a jarl's hall: told off by the jarl or the housecarl
            { "wcCourtScoldChance", 60 },     // % of sessions at court that get a telling-off
            { "wcCourtSmackChance", 20 },     // % of guards told off who get a smack and land on the floor
            { "wcCourtSmackAnims", "" },      // animation events or idle editor ids tried for the smack, first that plays
            { "wcCourtSmackForce", 3 },       // PushActorAway's force
            { "wcCourtMinutes", 3 },          // one telling-off per hall at most this often
            // 2.1.0: SkyTube shorts (Shorts.cpp)
            { "wcShorts", true },
            { "wcSandboxShorts", true },      // the sandbox's "film a short" step
            { "wcShortsMinutes", 10 },        // real minutes from one short to the next
            { "wcShortsYours", 30 },          // 2.6.3: your own at most (seconds, 5 to 40)
            { "wcShortsMaxSeconds", 25 },     // the longest a short is
            { "wcShortsSound", true },        // Skyrim's own sound recorded (Windows 11)
            { "wcShortsCaptions", true },     // word-by-word captions of what they say
            { "wcShortsMp4", true },          // short.mp4 beside the frames
            { "wcShortsPost", true },         // a word about it in World chat
            { "wcShortsKept", 60 },           // on SkyTube at most
            { "wcShortsPerNpc", 5 },          // a person's at most (the lowest rated makes room, else the oldest)
            { "wcShortsWalking", true },      // walking shorts, near the player
            { "wcShortsWalkRange", 1500 },    // how near the player they must be to film walking
            { "wcMusic", true },              // 2.10.0: SkyTube Music (autonomous Skyrim bard songs via SkyrimNet + vinyl covers)
            { "wcMusicPerWeek", 5 },          // 2.10.0: max autonomous bard songs per in-game week (1..20)
            { "wcMusicPerDay", 2 },           // 2.10.0: max autonomous bard songs per in-game day (1..10)
            { "wcMusicKept", 80 },            // 2.10.0: max songs kept on SkyTube Music (10..200)
            { "wcMusicVolume", 80 },          // 2.10.0: SkyTube Music playback volume % (10..100)
            { "wcShortsSoft", 2 },            // 2.2.0: how soft the background is (pixels of 720; 0 sharp)
            { "wcShortsBgEvery", 2.5 },       // seconds between background frames while they walk
            { "wcShortsGroups", json::object() },     // group -> ticked (Shorts.cpp's defaults where missing)
            { "wcShortsFactions", json::object() },   // faction badge -> ticked (missing: ticked)
            { "wcShortsVolume", 100 },        // SkyTube playing a short's sound
            // 2.0.8: Oculory's own DLSS NR over the pictures it takes (Neural.cpp; OculoryNR.dll)
            { "nrEnabled", false },           // off by default: several hundred MB for the session, NVIDIA's code in the game
            { "nrLibrary", "auto" },          // "auto" (the copy a neural rendering mod installed), a folder or a library file
            { "nrUnsigned", true },           // an unsigned copy (a community or pre-release build) may be loaded directly
            { "nrModel", 1 },                 // NVIDIA's model 0, 1, 2 (A, B, C)
            { "nrAsap", true },               // 2.2.1: NR over a saved picture as soon as it can, in play too (off: only while the game is paused or loading)
            { "nrCooldown", 10 },             // 2.2.1: seconds between two pictures in play (0 to 60)
            { "nrIntensity", 100 },           // % (0 to 100)
            { "nrTone", 100 },
            { "nrStructure", 100 },
            { "nrSkin", 100 },
            { "nrRuns", 2 },                  // 2.6.3: NR's runs over one picture (1 to 8), each over the last one's (nrPasses before it, whose runs added nothing)       // 2.0.5: the game's eye adaptation held still while the camera is at an NPC's lens
            { "hcOn", true },                 // 2.5.0: the hidden camera: NPCs' pictures drawn off-screen, your view untouched
            { "hcPictures", 3 },              // selfies, photos and eye pictures at once (1 to 10)
            { "hcShorts", 1 },                // shorts at once (1 to 5)
            { "hcRange", 2100 },              // units from you (500 to 5000)
            { "hcFps", 30 },                  // pictures wait while the game runs slower (0 never)
            { "hcFinish", "own" },            // own: Oculory's tone curve; game: the game's effects and upscaler run for it too
            { "hcWay", 0 },                   // 2.6.0: how its view is begun (Snap.cpp's g_way): found by itself
            { "hcUnlit", "" },               // 2.6.0: the version in which none of them gave a lit view: pictures the old way
            { "hcCrashed", false },           // it switched itself off after a crash
            { "wcQuick", true },              // 2.6.1: a picture in two frames, taken before the effects, your own frame given to them
            { "wcQuickFrames", 2 },
            { "wcHopFrames", 10 },            // frames before an NPC's picture is read (2.1.1: 10, was 3: a temporal upscaler's history settles)
            { "wcReshadeMode", "dof" },       // ReShade while a picture is read: dof (its depth of field off), all (every effect off), off
            { "obKeyMod", "shift" },
            { "obKey", 0 },                   // 2.0.0: a key of Oculory's own (a scan code; 0 none)          // 2.0.0: Oculory opens on the open key with this held (off, shift, ctrl, alt)
            { "obPause", false },             // the game paused while Oculory is open
            { "obChat", true },               // 2.7.2: the chatbox beside it stays open to click and type in
            { "obPage", json::object() },     // the browser page's own state (window, text size, theme, tabs)    // 2.0.0: poses with both hands busy, the device hovering; off = always in a hand
            { "wcPictureExposure", true },    // eye pictures brightened when dark (1.16.0; since 2.0.0 not the device's pictures)
            { "wcPhotos", true },             // in selfie sessions, photos of what caught their eye too (1.17.0)
            { "wcPhotoShare", 100 },          // how likely a subject is a photo rather than a selfie (% of each kind's own chance)
            { "wcSelfiesInDungeons", true },  // selfies inside dungeons
            { "wcPhotosInDungeons", true },   // photos inside dungeons
            { "wcShutterSound", true },       // the shutter's click when a device takes a picture (1.17.0)
            { "wcKeepPhoto", true },          // each NPC's last picture stays on their device's screen until the next one
            { "wcDeviceLight", true },
            { "wcDeviceLamp", true },
            { "wcSlateVolume", 100 },         // 2.0.5: the device's sounds (typing, sent, shutter), 10 to 200%         // 2.0.5: a small glowing lamp on the device while its light is on        // the device's light comes on for a picture in the dark
            { "wcDeviceLightLevel", 30 },     // below this light level (where the NPC stands) it is dark
            { "wcDeviceLightStrength", 100 }, // 2.0.0: how strong the device's soft light is (10 to 200%; 1.17.0's was about 300-400%)
            { "wcDeviceLightAuto", true },    // 2.0.0: the device meters the dark: the darker, the stronger (a faint glow just under Dark below)
            { "wcLightMistakes", 15 },
            { "wcJudgePictures", true },      // 2.0.0: NPCs look at each picture they take and take a poor one again, or keep it        // 2.0.0: % of lit pictures where the metering misjudges (too strong, too weak, no light)
            { "wcSelfieGestures", true },     // the free hand makes a V-sign, a thumbs-up or a wave (snapped selfies)
            { "wcSelfieFaces", true },        // a face from a Poser Hotkeys face pack (Nuance and the like) or Oculory's own
            { "wcNsfwSelfies", true },        // with NSFW on: an NPC may choose to take something off for selfies, for a reason (1.16.0)
            { "wcUndressAskChance", 35 },     // how often a selfie session asks them at all (%)
            { "wcUndressAskDays", 1 },        // and at most once in this many game days per NPC
            { "wcUndressSeconds", 60 },       // seconds for each undressed selfie; then everything goes back on
            { "wcSlate", true },              // NPCs near you hold the resonance slate while they write or read in World
            { "wcSlateSound", true },         // typing taps and the sent chime at the NPC
            // 2.1.7: how often each of the device's sounds comes up, against the others of its kind (0 to 100)
            { "wcTypingRound", 25 }, { "wcTypingLight", 25 }, { "wcTypingDeep", 25 }, { "wcTypingAndroid", 25 },
            { "wcTapRound", 25 }, { "wcTapLight", 25 }, { "wcTapDeep", 25 }, { "wcTapAndroid", 25 },
            { "wcCameraWarm", 25 }, { "wcCameraSoft", 25 }, { "wcCameraClear", 25 }, { "wcCameraAndroid", 25 },
            { "wcSentMuted", 25 }, { "wcSentAndroid", 25 }, { "wcSentVelvet", 25 }, { "wcSentBubbles", 25 },
            { "wcSoundReach", 210 },          // 2.1.4: device sounds heard within this distance (game units; 3 m), fading out
            { "wcSlateRange", 2000 },         // how far from you (game units) NPCs take the slate out
            { "wcSlatePoses", true },         // with EnaPoser: its phone poses for writing instead of the book-reading pose (on 1.16.0)
            { "wcDevicePhone", false },       // with EnaPoser: its smartphone is the device instead of the Dwemer slate
            { "wcScreenBright", 45 },         // 2.0.5: how bright the picture on the slate's screen glows (10 to 150%)
            { "wcLiveScreens", true },        // 2.1.4: the World feed live on the slate while an NPC scrolls it, with their finger
            { "wcLiveApps", true },           // 2.1.5: the screen follows what they do: writing, reacting, SkyBook, the Flare shop, the camera, SkyTube, banners
            { "wcLiveIntro", true },          // 2.1.5: a device just taken out opens from its lock screen and home screen
            { "wcLiveBright", 85 },          // 2.9.4: calibrated live screen brightness (10 to 200%, live-updated with highlight soft-knee so photos never clip under Community Shaders)
            { "wcLivePhone", true },          // 2.1.5: EnaPoser's phone (wcDevicePhone) gets the live screen on its panel too
            { "wcLiveMax", 4 },               // 2.1.4: live screens at once at most (1 to 8), the nearest first
            { "wcLiveRange", 840 },           // 2.1.4: within this distance of the camera (game units; about 12 m)
            { "wcPhoneScreen", true },        // with the smartphone as the device: its see-through screen made opaque (1.15.0)
            { "wcTypeSpeed", 100 },           // 2.6.6: how fast NPCs type, 50 to 200% of the pace each has of their own
            { "wcDeviceAuto", true },         // 2.0.3: how long NPCs use the device follows what they do with it (Slate.cpp)
            { "wcDeviceScale", 100 },         // 2.0.3: with Auto, all of it slower or faster (50 to 200%)
            { "wcDeviceSeconds", 8 },         // 2.0.3: without Auto, seconds for every use (2 to 30)
            { "wcPostsWait", true },          // 2.0.3: a post by an NPC in view appears when they finish typing it
            { "wcPoseHold", true },           // 2.0.3: a phone or reading pose that ends early is played again (3 times at most)
            { "wcPhotoMode", true },          // Photo Mode's photos go to World chat's picture slot when it closes
            { "wcWow", true },
            { "wcBrainrot", false },
            { "wcModernMemes", true },        // 2.2.1: the memes of the day (modern_memes.json) in posts and captions
            { "wcModernMemesChance", 50 },    // 2.2.1: in how many of a hundred turns the writers get some
            { "wcMemeTalk", false },          // 2.2.1: in SkyrimNet's talks too, said out loud
            { "wcMemeTalkChance", 15 },       // 2.2.1: in how many of a hundred answers the speaker gets some
            { "wcEmoji", true },
            { "wcOwnEmojis", true },          // 2.7.1: people use the emojis you made (Emojis.cpp) too
            { "wcRemember", true },           // SkyrimNet memories of the chat for those who wrote and followers
            { "wcAware", true },              // world knowledge: the network exists
            { "wcLore", true },               // world knowledge: why it exists (the Dwemer machinery under Skyrim)
            { "wcCourts", true },
            { "wcFactions", true },
            { "wcLegends", true },
            { "wcModDragons", false },        // 2.10.2: opt-in unique named dragons from installed mods (off by default to keep mod boss spawns out)
            { "wcDivines", true },
            { "wcFollowers", true },
            { "wcMet", true },
            { "wcNotables", true },           // notable townsfolk (housecarls, great families, smiths, innkeepers...)
            { "wcQuestGivers", true },        // quest givers of the player's hold (SkyrimNet's quest leads)
            { "wcLocals", 1 },                // merchants, trainers, services: 0 none, 1 of the player's hold, 2 all Skyrim
            { "wcAscii", true },
            { "wcTitles", true },
            { "wcFlare", true },              // renown tiers: names flare in the hum (Kindled, Resonant, Aetherium)
            { "wcShowLeft", true },            // 2.6.0: "X left the channel."
            { "wcFlareNotices", true },       // the Network says when someone's flare rises
            { "wcFlareFx", 1.0 },             // your flare's effect: the 1st, 2nd or 3rd your tier offers
            { "wcReactions", true },          // likes, dislikes and hype boosts on World posts (renown comes from them)
            { "wcReactLevel", "normal" },     // 2.2.1: how freely people react: few, normal, lots
            { "wcReactAttention", true },     // a post people react to gets noticed: shown again to other readers while warm (1.16.0)
            { "wcReactMinutes", 3.0 },        // how often people of the channel react (a model turn; sooner after your post)
            { "wcNpcHype", true },            // people of the channel boost posts they like from their day's hype
            { "wcNsfw", false },              // adult talk in World chat: swearing, crude jokes, adult subjects (children leave the channel)
            { "wcTalkChance", 20.0 },         // % of posts by you or someone beside you that come up out loud in talk (0 = never)       // followers see your world chat: your posts and whispers, and what is written to you
            { "wcPanel", true },              // your panel at one end of the chat window: avatar, flare, renown, likes and hype
            { "wcPanelSide", "right" },       // which end: right or left
            { "wcPanelFloat", true },         // 2.0.0: your avatar floats outside the chat window, dragged where you like
            { "wcPanelPos", json{ { "x", -1.0 }, { "y", -1.0 } } },   // its place (screen fractions); x < 0: beside the window
            { "wcAvatars", true },            // avatars: a Phantasm portrait of you and of each of the channel's people near you
            { "wcDeeds", true },              // deeds (foes slain, quests finished, places cleared, dragon souls) earn renown, told as news
            { "wcBadges", true },             // faction badges beside names
            { "wcPictures", true },           // meme pictures (taken with Phantasm), posted now and then
            { "wcPhantasmPoses", true },      // pose-pack poses among the meme pictures (Phantasm plays their files, 1.17.0)
            { "wcPictureCount", 12 },         // pictures each NPC gets
            { "wcPictureChance", 45 },        // % of turns whose writers are offered their pictures             // a title in front of a name in the box: Jarl Balgruuf the Greater
            { "wcMarks", true },              // 2.6.6: people mark words now and then: **bold**, *italic*, ~~struck~~, ||hidden||...
            { "wcHashtags", true },           // hashtag memes now and then: #ulfricsucks, #sweetrollgate
            { "wcPromptRoster", 80 },         // most people listed in a World chat prompt (a sample of a bigger channel)              // ASCII and kaomoji faces: ¯\_(ツ)_/¯, (╯°□°)╯︵ ┻━┻, ಠ_ಠ
            { "wcAdded", json::array() },     // names added from the menu
            { "wcRemoved", json::array() },   // names taken out from the menu
            { "prefillHistory", true },
            { "prefillCount", 30 },
            { "lgOn", true },                 // 2.3.0: achievements
            { "lgPlayer", true },             // yours too
            { "lgNews", true },               // the great ones are the Network's news
            { "lgBrag", true },               // and their owners bring them up
            { "lgGoals", true },              // writers know what they are close to
            { "lgActive", true },             // renown and points for taking part: friends, replies, pictures, parties, the day's first post
            { "lgRenownDaily", 15 },          // renown from taking part and achievements, at most a day each
            { "lgBonusMax", 50 },             // percent more Flare points from achievements, at most
            { "lgRenownBonusMax", 25 },       // percent more renown
            { "ecOn", true },                 // 2.3.0: everyone's work and the towns' markets
            { "ecNews", true },               // shortages and prices are news
            { "ecTroubles", true },           // floods, wolves, blights, lost carts
            { "ecAds", true },                // those who make things sell them, and ask for what they run short of
            { "ecNames", true },              // an NPC's business that stands in no named place gets a name from the model, once
            { "ecEnterprises", true },        // SeverActions' Enterprises: who works for whom
            { "dlOn", true },                 // 2.3.0: requests end in deals, agreed in whispers
            { "dlBeatings", true },           // a grudge may be put in other hands
            { "dlBounties", true },           // bounties on bandits
            { "dlDeaths", false },            // and once in a while a named nobody far away really dies of one
            { "dcOn", true },                 // 2.3.0: offer cards: things for sale with Buy, Haggle and Refuse on the post
            { "dcWords", false },             // the model writes the ads' words (costs tokens); off: from a list
            { "dcPlain", true },              // 2.6.0: posts in people's own words get their card too, requests and work as well
            { "dcInWorld", true },            // 2.6.0: the cards on trade posts show in World as well; off: in Trade alone
            { "dcSell", true },               // you may offer your things too
            { "dcFavourites", false },        // 2.8.0: your favourites are in the list to sell, too
            { "dcStolen", false },            // ...and what you stole
            { "dcPop", true },                // an offer to you opens a window beside your avatar
            { "dcSide", "drag" },             // where: drag (where you put it; at first left of the avatar), left, right, top, below
            { "dcPos", json{ { "x", -1.0 }, { "y", -1.0 } } },
            { "stOn", true },                 // 2.9.7: Merchant Storefronts, real Skyrim inventory orders, 1-3d courier delivery & receipt ledgers
            { "stLostChance", 8 },            // 2.9.7: % base chance a courier package is lost in transit (scaled by hold distance & route hazard, 0-35%)
            { "stErrorChance", 6 },           // 2.9.8: % base chance of packing/shipping error (short-shipped, wrong item, or swapped order, 0-25%)
            { "stNpcOrders", true },          // 2.9.7: NPCs place occasional orders from Skyrim stores, logging receipts & occasional disputes
            { "ecCourtesans", json::array() },// names who keep company for coin (with ecNsfw; SeverActions' courtesans come by themselves)
            { "ecNsfw", false },              // with wcNsfw: courtesans are part of it
            { "historyLines", 1000 },         // 2.3.0: lines kept in the box for each channel (World, Trade, Party, Faction, whispers, the rest); 100 to 1000
            { "wcPromptLines", 20 },          // 2.3.0 (30 until 2.6.5): the channel's latest lines a World chat turn reads (10 to 250)
            { "captureGameSubtitles", true },
            { "captureNotifications", true },
            { "wcFamiliarity", true },       // 2.1.4: who knows whom, kept with the save and told to World chat, profiles, whispers, the sandbox
            { "wcPageInTalks", true },       // 2.6.4: what stands on their own SkyBook page (character bio: oculory_page), in talks and whispers
            { "wcTiesInTalks", true },       // 2.1.4: and to SkyrimNet's talks (character bio: oculory_ties)
            { "snSync", true },              // 2.1.4: World chat kept in step with SkyrimNet's history when a save is loaded
            { "snJournalMinutes", 2 },       // 2.1.4: the playthrough's journal written this often (and at each save)
            { "snApplyPlugin", true },       // 2.1.4: settings changed on SkyrimNet's page for Oculory are applied
            { "snRowFallback", true },       // 2.1.4: Oculory's row with no model: SkyrimNet's default model instead
            { "snEvents", true },            // 2.1.4: SkyrimNet events for what people do on Oculory (oculory_activity)
            { "snEventsPosts", true },       // 2.1.4: posts in World, party and faction chat, whispers with you
            { "snEventsDevice", true },      // 2.1.4: reading the channel, SkyBook, the Flare shop (once in 3 minutes each)
            { "snEventsPictures", true },    // 2.1.4: selfies and photos kept
            { "snEventsShorts", true },      // 2.1.4: SkyTube shorts filmed
            { "snEventsInterrupted", true }, // 2.1.7: their phone use was interrupted, by whom or what
            { "snEventsPutAway", true },     // 2.1.7: they chose to put it away, and why
            { "snEventsCurses", true },      // 2.4.0: curses, warnings and what a curse does to people
            { "snEventsFriends", true },     // 2.1.4: friend requests and friendships on SkyBook
            { "cmOn", true },                // 2.7.0: people decide for themselves (Minds): friends, parties, whispers, the Flare shop, quests, their page
            { "cmMinutes", 8 },              // minutes between two turns (0 none)
            { "cmPeople", 16 },              // how many people decide in one turn
            { "cmBusy", "normal" },          // calm, normal, busy: how much comes of it
            { "cmShop", true },              // they save for, buy and wear things of the Flare shop
            { "cmQuests", true },            // they go for quests and contests
            { "cmPages", true },             // they write a status and a few words about themselves on SkyBook
            { "cmBios", true },              // World chat's writers get their SkyrimNet biography (summary, personality, goals), beside how they speak
            { "cmVariant", "" },             // the turn's LLM row ("" = Oculory's row)
            { "sbFriends", true },           // 2.1.4: SkyBook friends: requests between NPCs, to and from you
            { "sbFriendToPlayer", true },    // 2.1.4: NPCs with a reason may send you requests
            { "sbFriendShowRequests", true },// 2.1.4: World chat shows "Friend request: A > B"
            { "sbFriendShowBlocks", true },  // 2.6.3: and "B blocked A on SkyBook."
            { "sbFriendShowAnswers", true }, // 2.1.4: and "B accepted (declined) A's friend request."
            { "sbFriendMax", 40 },           // 2.1.4: friends one person keeps at most
            { "wcReplies", true },           // 2.0.4: NPCs reply to a post (its quote above) instead of starting with @Name
            { "logActivity", true },         // 2.0.4: Oculory_activity.log beside the SKSE logs: what each NPC did
            { "ptPace", true },              // 2.0.4: party and faction lines come one by one, as World's do
            { "ptPaceMin", 4 },              // 2.0.4: seconds between them, at least...
            { "ptPaceMax", 15 },             // ...and at most
            { "ptCombatQuick", true },       // 2.0.4: in your party during a fight, a second or two apart
            { "probe", true },                // 2.0.7: Oculory_probe.log at the moments a page takes the keyboard or an NPC takes a picture
            { "uiHost", "auto" },             // 2.0.5: "auto" (the page installed), "magelight" or "prismaui"; read at start
            { "logLevel", "info" },          // "debug" also traces keys, sends, SN answers and captured lines
            { "page",
                { { "layout", { { "x", 0.015 }, { "y", 0.55 }, { "w", 0.21 }, { "h", 0.23 } } },
                  { "filters",
                      { { "sn_npc", true }, { "sn_player", true }, { "sn_narration", true }, { "sn_thought", true },
                        { "game_dialogue", true }, { "game_floating", true }, { "notification", true },
                        { "system", true }, { "world", true }, { "whisper", true } } },
                  { "style",
                      { { "fontSize", 11 }, { "font", "sans" }, { "textOpacity", 1.0 }, { "textOutline", 0.7 },
                        { "bgIdle", 0.30 }, { "bgFocus", 0.80 }, { "headOpacity", 1.0 },
                        { "fadeAfter", 0 }, { "showTimestamps", false } } },
                  { "typeBox", { { "vis", "always" } } },
                  // Tabs (General, World, FMR, Split) and the Split tab's divider. Per-tab "styles" and "backdrops" are not
                  // defaulted here: the page seeds them from "style" the first time, so older settings carry over.
                  { "tab", "general" },
                  { "split", 0.5 },
                  { "splitSwap", false },
                  { "fmr", { { "enabled", true }, { "nearDays", 3 }, { "nearbyMeters", 50 }, { "labels", "both" } } },
                  // Hide while Ultimate Immersion Toggle has the UI hidden (when that mod is installed).
                  { "uit", { { "hide", true } } },
                  // Emojis in chat lines, one switch per element.
                  { "emoji",
                      { { "spoken", true }, { "thought", true }, { "narration", true }, { "ambient", true },
                        { "notification", true }, { "system", true }, { "emotion", true }, { "voice", true } } } } }
        };
    }

    // Defaults first, file on top: objects merge key by key, anything else replaces.
    void MergeInto(json& base, const json& over)
    {
        if (!over.is_object()) return;
        for (auto it = over.begin(); it != over.end(); ++it) {
            if (base.contains(it.key()) && base[it.key()].is_object() && it.value().is_object()) {
                MergeInto(base[it.key()], it.value());
            } else {
                base[it.key()] = it.value();
            }
        }
    }

    void MergeIntoCfg(const json& a_over) { MergeInto(g_cfg, a_over); }

    // Merges a settings file over g_cfg; false when there is none (or it is not JSON).
    bool ReadInto(const std::filesystem::path& a_path)
    {
        try {
            std::ifstream in(a_path, std::ios::binary);
            if (!in) return false;
            MergeIntoCfg(json::parse(in, nullptr, true, true));   // comments allowed
            return true;
        } catch (const std::exception& e) {
            logger::warn("Config: {} is not valid JSON ({}); not used", a_path.string(), e.what());
            return false;
        }
    }

    void WriteLocked()
    {
        try {
            std::ofstream out(kPath, std::ios::binary | std::ios::trunc);
            out << Util::Dump(g_cfg, 2);
        } catch (const std::exception& e) {
            logger::warn("Config: could not write {}: {}", kPath.string(), e.what());
        }
    }

    void ApplyLogLevelLocked()
    {
        const auto level = Util::Lower(g_cfg.value("logLevel", std::string("info")));
        const auto spdLevel = level == "debug" || level == "trace" ? spdlog::level::debug : spdlog::level::info;
        if (auto log = spdlog::default_logger()) {
            log->set_level(spdLevel);
            log->flush_on(spdLevel);   // every line reaches the file, even if the game crashes right after
        }
    }

    template <class T>
    T Value(const char* key)
    {
        std::lock_guard lk(g_mutex);
        try {
            return g_cfg.at(key).get<T>();
        } catch (...) {
            return Defaults().at(key).get<T>();
        }
    }
}

namespace Config
{
    void Load()
    {
        std::lock_guard lk(g_mutex);
        g_cfg = Defaults();
        if (!ReadInto(kPath)) WriteLocked();   // creates the settings file outside the mod's folder
        // 2.0.2: the studio's background portraits are off by default now (each switches SkyrimNet off for a few seconds
        // and is a short stutter); a settings file written by 2.0.0 or 2.0.1 holds the old default, so it is turned off
        // once. Turned on again in the menu, it stays on.
        if (!g_cfg.value("stBackgroundReset", false)) {
            g_cfg["stBackgroundReset"] = true;
            if (g_cfg.value("stBackground", false)) logger::info("Config: stBackground turned off once (2.0.2: off by default)");
            g_cfg["stBackground"] = false;
            WriteLocked();
        }
        // 2.6.5: a World chat turn reads 20 of the channel's lines by default. A file still at the old default follows once.
        if (!g_cfg.value("wcPromptLinesSet", false)) {
            g_cfg["wcPromptLinesSet"] = true;
            if (g_cfg.value("wcPromptLines", 20) == 30) g_cfg["wcPromptLines"] = 20;
            WriteLocked();
        }
        // 2.1.6: pop-ups are off by default, the avatar studio's question too: turned off once; on again in the menu, it stays.
        if (!g_cfg.value("popReset", false)) {
            g_cfg["popReset"] = true;
            g_cfg["stAsk"] = false;
            WriteLocked();
        }
        // 2.1.6: people are on their device whenever nothing needs their hands. A settings file from before holds the
        // short sessions' limits (three at once, anyone near), so they are lifted once; set again in the menu, they stay.
        if (!g_cfg.value("wcSandboxAlways", false)) {
            g_cfg["wcSandboxAlways"] = true;
            g_cfg["wcSandboxMax"] = -1;
            g_cfg["wcSandboxEveryone"] = false;
            logger::info("Config: the device habit's old limits are lifted once (2.1.6)");
            WriteLocked();
        }
        // 2.3.0: the faces in the chat are twice as big and their ring a thin line by default. A file still at the old
        // defaults (100 % each) follows once; any other value is the player's.
        if (!g_cfg.value("avatarLookSet", false)) {
            g_cfg["avatarLookSet"] = true;
            if (g_cfg.contains("page") && g_cfg["page"].is_object() && g_cfg["page"].contains("style") && g_cfg["page"]["style"].is_object()) {
                auto& style = g_cfg["page"]["style"];
                const auto at = [&](const char* a_key) { return !style.contains(a_key) || (style[a_key].is_number() && style[a_key].get<double>() == 100.0); };
                if (at("avatarSize")) style["avatarSize"] = 200;
                if (at("avatarRing")) style["avatarRing"] = 10;
            }
            WriteLocked();
        }
        // 2.0.8: Oculory's own row is oculory_network. A settings file that names one of its old rows (oculory_world_chat,
        // SNChatbox's snchatbox_world_chat) as "another row" means Oculory's own: emptied, so it follows the new name.
        if (const auto v = g_cfg.value("wcVariant", std::string{}); v == "oculory_world_chat" || v == "snchatbox_world_chat") {
            g_cfg["wcVariant"] = "";
            logger::info("Config: wcVariant named the old row '{}'; it now uses Oculory's own, oculory_network", v);
            WriteLocked();
        }

        // 2.1.1: 10 frames before an NPC's picture is read (3 before): DLSS or another temporal upscaler starts from little
        // after the camera's jump to their lens, and the third frame came out soft and low-res. A file still at the old
        // default is raised once; any other value is the player's.
        if (!g_cfg.value("wcHopFramesSet", false)) {
            g_cfg["wcHopFramesSet"] = true;
            if (g_cfg.value("wcHopFrames", 10) == 3) g_cfg["wcHopFrames"] = 10;
            WriteLocked();
        }
        // 2.1.1: the time between selfie sessions is kept in seconds (down to 10 s); a settings file from before keeps its
        // minutes, carried over once
        if (!g_cfg.value("wcSelfiesSecondsSet", false)) {
            g_cfg["wcSelfiesSecondsSet"] = true;
            if (g_cfg.contains("wcSelfiesMinutes") && g_cfg["wcSelfiesMinutes"].is_number()) {
                g_cfg["wcSelfiesSeconds"] = std::clamp(static_cast<int>(std::lround(g_cfg["wcSelfiesMinutes"].get<double>() * 60.0)), 10, 3600);
            }
            WriteLocked();
        }

        ApplyLogLevelLocked();
        logger::info("Config loaded (openKey {}, logLevel '{}')", g_cfg.value("openKey", 28), g_cfg.value("logLevel", std::string("info")));
    }

    void SavePage(const json& page)
    {
        std::lock_guard lk(g_mutex);
        json allowed = json::object();
        for (const char* key : { "layout", "filters", "style", "styles", "backdrops", "fmr", "emoji", "uit", "typeBox" }) {   // 2.1.4: typeBox
            if (page.contains(key) && page[key].is_object()) allowed[key] = page[key];
        }
        if (page.contains("tab") && page["tab"].is_string()) {
            const auto tab = page["tab"].get<std::string>();
            // 2.0.5 / 2.8.5: include faction, party, lfm, and recruit so SavePage doesn't drop them and bounce the box back
            if (tab == "general" || tab == "world" || tab == "trade" || tab == "lfm" || tab == "recruit" || tab == "faction" || tab == "party" || tab == "fmr" || tab == "split") allowed["tab"] = tab;
        }
        if (page.contains("palette") && page["palette"].is_string()) {
            const auto pal = page["palette"].get<std::string>();
            if (pal == "wow" || pal == "classic") allowed["palette"] = pal;
        }
        if (page.contains("chatStyle") && page["chatStyle"].is_string()) {   // World chat's look: Oculory's or WoW's
            const auto cs = page["chatStyle"].get<std::string>();
            if (cs == "oculory" || cs == "wow") allowed["chatStyle"] = cs;
        }
        if (page.contains("splitSwap") && page["splitSwap"].is_boolean()) allowed["splitSwap"] = page["splitSwap"];
        if (page.contains("split") && page["split"].is_number()) {
            allowed["split"] = std::clamp(page["split"].get<double>(), 0.15, 0.85);
        }
        MergeInto(g_cfg["page"], allowed);
        WriteLocked();
    }

    json Values()
    {
        std::lock_guard lk(g_mutex);
        json out = g_cfg;
        out.erase("page");
        return out;
    }

    json MediaPrefs()
    {
        const auto mode = [](const char* k, const char* def) -> std::string {
            const auto v = Get(k);
            if (!v.is_string()) return def;
            const auto s = v.get<std::string>();
            return (s == "chat" || s == "upload" || s == "ask") ? s : def;
        };
        return {
            { "editor", Get("mediaEditor") != json(false) },
            { "selfie", mode("mediaDestSelfie", "ask") },
            { "photo", mode("mediaDestPhoto", "ask") },
            { "snip", mode("mediaDestSnip", "ask") },
            { "short", mode("mediaDestShort", "ask") },
            { "meme", mode("mediaDestMeme", "chat") },
            { "upload", mode("mediaDestUpload", "chat") }
        };
    }

    json Get(const std::string& key)
    {
        {
            std::lock_guard lk(g_mutex);
            if (g_cfg.contains(key)) return g_cfg[key];
        }
        const auto defaults = Defaults();
        return defaults.contains(key) ? defaults[key] : json();
    }

    std::vector<std::string> SetMany(const json& a_some)
    {
        std::vector<std::string> changed;
        const auto defaults = Defaults();
        std::lock_guard lk(g_mutex);
        for (const auto& [key, value] : a_some.items()) {
            if (key == "page" || !defaults.contains(key)) continue;
            const auto& d = defaults[key];
            const bool sameKind = (d.is_boolean() && value.is_boolean()) || (d.is_number() && value.is_number()) || (d.is_string() && value.is_string()) ||
                                  (d.is_array() && value.is_array()) || (d.is_object() && value.is_object());
            if (!sameKind || (g_cfg.contains(key) && g_cfg[key] == value)) continue;
            g_cfg[key] = value;
            changed.push_back(key);
        }
        if (changed.empty()) return changed;
        WriteLocked();
        ApplyLogLevelLocked();
        return changed;
    }

    void Set(const std::string& key, const json& value)
    {
        const auto defaults = Defaults();
        if (key == "page" || !defaults.contains(key)) return;
        const auto& d = defaults[key];
        const bool sameKind = (d.is_boolean() && value.is_boolean()) || (d.is_number() && value.is_number()) ||
                              (d.is_string() && value.is_string()) || (d.is_array() && value.is_array()) ||
                              (d.is_object() && value.is_object());
        if (!sameKind) return;
        std::lock_guard lk(g_mutex);
        if (g_cfg.contains(key) && g_cfg[key] == value) return;
        g_cfg[key] = value;
        WriteLocked();
        if (key == "logLevel") ApplyLogLevelLocked();
        if (key == "obPage") logger::debug("Config: Oculory's page state saved");   // moved or resized: often
        else if (key == "typed") logger::debug("Config: the lines sent saved");   // (never what they say)
        else logger::info("Config: {} set to {} (in-game menu)", key, Util::Dump(value));
    }

    json PageSettings()
    {
        std::lock_guard lk(g_mutex);
        return g_cfg.value("page", json::object());
    }

    int   OpenKey() { return Value<int>("openKey"); }
    bool  PauseGame() { return Value<bool>("pauseGame"); }
    bool  OpenInDialogue() { return Value<bool>("openInDialogue"); }
    bool  CloseAfterSend() { return Value<bool>("closeAfterSend"); }
    bool  PlayerTTS() { return Value<bool>("playerTTS"); }
    float TargetMaxDistance() { return Value<float>("targetMaxDistance"); }
    float FloatingMaxDistance() { return Value<float>("floatingMaxDistance"); }
    bool  HideInMenus() { return Value<bool>("hideInMenus"); }
    bool  OthersOnTop() { return Value<bool>("othersOnTop"); }
    bool  PrefillHistory() { return Value<bool>("prefillHistory"); }
    int   PrefillCount() { return Value<int>("prefillCount"); }
    int   HistoryLines() { return std::clamp(Value<int>("historyLines"), 100, 1000); }
    bool  CaptureGameSubtitles() { return Value<bool>("captureGameSubtitles"); }
    bool  CaptureNotifications() { return Value<bool>("captureNotifications"); }
}
