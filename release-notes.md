A chat window for SkyrimNet that stays on screen. It shows SkyrimNet's lines, the game's own subtitles and corner notifications, and you can type to SkyrimNet from it. It also carries World chat: Skyrim's notable people talking in a World of Warcraft style world channel that you can join.

## Install

Drag `Oculory-v*.zip` into Mod Organizer 2 (or install it with any mod manager) and enable it. Disable the old **ChatBox** mod, since it also opens on Enter.

**Coming from SNChatbox (1.x):** disable or remove the SNChatbox mod (both would load). On the first start Oculory copies SNChatbox's settings, pictures, avatars, selfies and shots over once, and saves keep their World chat. Then set its LLM row in SkyrimNet (**AI > LLMs**): it is now `oculory_network`.

## Requirements

- SKSE and Address Library
- SkyrimNet, optional since 2.1.4 (built against its plugin API v22, works with 1.4.2; World chat needs plugin API 8 or later, quest givers 19). Oculory finds it and turns its SkyrimNet parts on by itself; without it they are greyed out and the rest goes on
- Magelight UI 0.30.1 or later
- Optional: Phantasm for avatars and pictures; ReShade with add-on support to keep depth of field out of pictures

## Use

- **Enter** opens the box for typing; Enter sends, and Enter on an empty line, Esc, or a click outside closes it (a click outside an open picture closes only the picture)
- Drag the title bar to move the box, and the bottom-right corner to resize it
- The gear icon opens the settings page inside the box: filters (NPC, You, Narration, Thoughts, Game, Ambient, Notices, System), text size, font, backdrop, timestamps and fading. The gear (now an X) goes back to the chat
- Text opacity and a text outline are set separately from the backdrop, so the text can stay solid over a nearly clear box. System and notice lines are no longer dimmed several times over
- The listener after the arrow on your lines is shown like any other name: same size and weight, in the NPC colour
- Game notifications are bright, upright and in the UI font, so they stay readable on their own; colours set by mods still show
- The text size setting changes only the chat lines; the title bar, input and settings keep their size and follow the screen resolution
- `@Name text` speaks to a nearby NPC (Tab completes the name), `!text` narrates, `/transform text` lets SkyrimNet rewrite your line
- `/status text` and `/about text` write the two lines on your SkyBook page
- `/1 text` writes in World chat as [Chat] (`/2` Trade, `/3` LFM, `/4` LFG, `/5` Defense, `/6` Guild), `/w Name text` whispers, `/r` answers the last whisper; `/1` to `/6` alone switch the box to World with that chat type and `/s` back to Say
- The scissors in the line you type in post a part of your screen to World: aim, press Enter, cut it out, post it with or without words (Ctrl on its own does the same). Beside them: a photo at once, a selfie, a short, memes and emojis
- Click a picture in World to see it large and comment on it; rest the pointer on it to read what it shows
- React to World posts with emojis (👍 ❤️ 😂 🔥 🫡 👏 like, 👎 😡 🤡 🧢 dislike, 😮 😢 🤔 neither)

### New in 2.10.3

- **True Skyrim faction & location business matching:** `Economy` and **Live Storefronts** now inspect real Skyrim vendor factions (`IsVendor()`, `merchantContainer` cell/location, `Job*` shop factions, and trainer classes) to match real shop owners, unify major faction HQs (**College of Winterhold**, **Jorrvaskr**, **The Ragged Flagon**, **Fort Dawnguard**, **Castle Volkihar**, **Bards College**, **Dark Brotherhood Sanctuary**) to their actual merchants, spell-sellers, and trainers instead of splitting sub-halls, and filter out debug cells, dungeons, orphanages, crypts, monasteries, and private sleeping houses
- **`OculoryNR.dll` install path & Plugins tab polish:** packaged `OculoryNR.dll` in `SKSE/Plugins/Oculory/OculoryNR.dll` (with fallback lookup beside `Oculory.dll`) and replaced non-ASCII dashes in the `Plugins` tab headers
- **Head gaze, SMP cloth/hair stability & Dual-Grip cradle:** removed remaining competing `SetHeadtrackTarget` calls, paused Havok `bHeadTrack` while Oculory drives phone gaze, anchored `ArmPose::Look` to the real shoulder line, preserved `previousWorld` on arm relocks and `Neck`/`Head`, locked both before and after `Main::Update+0xc26`, tightened `HoldDual` into a flat back-support cradle, relaxed seated forward-lean grace, and added per-hook rescue breakdown to `Oculory_pose_probe.log`

### New in 2.10.2

- **Unified business ownership, establishment years & race-scaled tenures:** merged NPC employer rosters with their real Skyrim venues (always listing the owner in **People at Work** with an **Owner** badge), added curated & predicted business establishment years (`Est. 4E ...`), scaled pre-existing staff tenures by Skyrim race lifespan and establishment age, and added category-themed SVG business cover banners
- **Strict mod-dragon filter & opt-in toggle:** added `Dragons::IsTrueDragon()` (requiring a real dragon skeleton/race + `IsUnique()`), filtered modded boss/creature/placeholder NPCs out of World Chat, and added **World chat > People > Named dragons from mods** (`wcModDragons`, off by default)
- **Trade off-topic moderation fix:** expanded Trade commerce phrases and Skyrim materials/gear/services vocabulary so valid price checks and gear inquiries are no longer falsely flagged

### New in 2.10.1

- **Dedicated `Plugins` main tab in SKSE Menu:** live glowing status indicators (**Active**, **Detected / Standby**, **Not detected**) for SkyrimNet and 14 supported plugins/integrations with per-module status, summary counts, Refresh, Expand/Collapse All, and Only Detected filter
- **Pose-probe fixes:** removed inverted head roll-fix in `ArmPose::Look`, added lazily-bound pre-physics hook at `Main::Update+0xc26`, improved single-hand thumb clearance, and recalibrated symmetrical Dual-Grip palm seating

### New in 2.10.0

- **SkyTube Music (`skyrim.net/skytube/music`):** AI bard songs generated via SkyrimNet from fresh, deduplicated Skyrim & Oculory events (with zero player bias, configurable daily/weekly caps), playable audio playback with synced karaoke lyrics, **50×50** procedural auto vinyl cover studio (Phantasm cutout + 50 backgrounds × 50 typography styles), and **1.0–5.0 partial-decimal star ratings** on both Music and Shorts
- **Smooth scroll animation:** framerate-independent `requestAnimationFrame` smooth wheel scrolling for both the Chatbox and Oculory Browser
- **Flare Swap & Resale Market:** NPCs and players can swap same-type Flare items or resell unwanted cosmetics under store price (no gold exchange)
- **ShowPhone overhaul:** same-elevation filtering, skips seated presenters, Seek-First arrival before presenting, and Oculory interaction-history viewer selection (fair NPC-to-NPC showcases)
- **Self-calibrating hands & Pose Probe:** `MeasureHand` per-NPC hand/glove sizing, `Oculory_pose_probe.log` diagnostics, NR/FG crisp live scroll, and SMP hair/sleeve shake guards

### New in 2.9.9

- **Skyrim faction phone ownership filter (`wcPhoneFactions`):** whitelist which Skyrim factions carry slates/phones (with future tier foundation for luxury slates and Jarl tablets)
- **6-Tier Guild Progression & stacking permanent buffs:** expanded faction ladders with lore-aligned perks/buffs and private member-only Guild Banks with visible donation logs
- **Verified Dossier / CV, criminal background checks, social-media history review, panel interviews, relocation & faction meetings:** full recruitment pipeline with auto-generated verified skills/perks, optional guarantors, SkyrimNet relocation/family notifications, and scheduled faction meetings
- **HD 60 FPS live phone screens:** upgraded live screen resolution (`1024×2048`) at 60 FPS within 2 m or during ShowPhone (hotfixed `ReadySlot` D3D11 buffer sizing)
- **Sealed Resolution Center evidence vault & clear verdicts:** deleted chat/browser images remain preserved as case evidence, with explicit verdict & sanction summaries
- **First 10 painterly Flare adornments** (`adorn_antlers`, `adorn_crown`, `adorn_ears_cat`, `adorn_ears_fox`, `adorn_flowers`, `adorn_halo`, `adorn_thumb`, `adorn_wave`, `s_planting_crown`, `s_witches_hat`)
- **Sitting knee-up compensation** and post-animation arm lock hook

### New in 2.9.8

- **100% shared Player + NPC Quest & Challenge overhaul:** replaced player-only quests with 17 new lore-matched archetypes doable by both NPCs and the player (celebrity/Jarl memes, spell teaching, scenic landmarks, workout/training photos, craft/cook/brew showcases) plus split Daily & Weekly Mudcrab quests
- **Browser right-click context menus:** right-click quests, profiles, Flare items, businesses, or media to copy links or open actions directly
- **Realistic merchant delivery discrepancies:** courier deliveries can experience partial/full loss, shortages, or wrong/swapped orders based on hold distance & route risk, with automatic arrival notices
- **HDT-safe skeleton `Refresh()`, shorter non-clipping tap strokes, and symmetrical Dual-Grip**

### New in 2.9.7

- **Merchant Storefronts & Official Receipts (`skyrim.net/store`):** live Skyrim merchant chest inventories linked from merchant posts, 1–3 day distance-based courier deliveries, automatic receipt ledgers (1,000 per business, 100 per NPC), lost-parcel refunds, and Resolution Center trade disputes with receipt evidence
- **Painterly Announcer Mudcrab avatar** and guaranteed interactive WTB/storefront tabs

### New in 2.9.6

- **Atomic screenshot DDS writes & pre-load validation** (eliminating corrupt-save / half-written texture issues)
- **Body-anchored pre-draw head gaze**, fingertip pad glass clearance, ShowPhone bezel pinch grip, and female Havok hand-scale normalization

### New in 2.9.5

- **Full-width media staging bar above the chat input bar** and new posts arriving directly above the input bar
- **Hover/click rich reference tooltips** with fade-shadow styling across profiles, factions, emblems, and links
- **Pinpoint tapping IK**, upright portrait & ShowPhone aim fixes, native hand scale, and Dual-Grip corner fit

### New in 2.9.4

- **SeverActions 4.9.6 Enterprises / CommissionStore / Ledger integration** across recruitment, jobs, and services
- **Rebalanced quests & mudcrab photo counts**, pre-draw arm lock, XPMSSE Dual-Grip fixes, and calibrated live phone screen brightness

### New in 2.9.3

- **Jobs, Vacancies & Craft/Service Exchange (`skyrim.net/jobs`):** temporary/permanent/self-employed contracts, spell teaching, training, alchemy, enchanting, healing, and smithing custom orders with in-person pickup or Oculory courier delivery
- **Fleshed-out SkyBook Businesses & Guild Halls:** illustrated shop signs, descriptions, and clickable faction/group/business links in chat
- **Full quest & challenge progress details on Skyrim.net Home** and restored v2.8.7 tapping IK + verified Dual-Grip separation

### New in 2.9.2

- **Remaining 8 painterly lesser dragon avatars**, ShowPhone running follow + step-back distance guard, stacked Dual-Grip, `modifier3` eye-gaze, inline link titles, and Home quest completion state

### New in 2.9.1

- **Real-evidence Resolution Center:** raised archive limit to 1,000 cases, added dedicated Evidence section, fixed duplicate case numbers & "Back to Resolution Center" navigation, and stopped hallucinated/non-Oculory cases
- **OGaze API v2 callback integration**, stricter dragon race filtering, and phone grip/ShowPhone fixes

### New in 2.9.0

- **Oculory Resolution Center (`skyrim.net/cases`):** full dispute & moderation hub where NPCs and the player file reports, moderators open case threads with affected parties, and closed cases publish formal verdicts and sanctions, plus **10 expanded moderation actions**

### New in 2.8.9

- **Auto-attached SkyTube & SkyBook share hyperlinks** when NPCs share uploaded shorts or photos
- **Consensual-only nude image moderation:** subject NPCs can report non-consensual uploads and moderators can question posters in private temporary case chats with published verdicts

### New in 2.8.8

- **OGaze API v2 & eye-first gaze support:** NPCs look at their phone primarily with their eyes while limiting head pitch, coordinating held hands with OGaze
- **Dual-Grip two-thumb typing IK** and redesigned **ShowPhone** grip + recipient NPC lineup/watching
- **Universal spell-learning quest tracking** (works with SeverActions, SkyrimNet, and any `AddSpell` source) + NPC spell requests & spell-teaching trade service
- Fixed `1400_task.prompt` JSON control-character parse error and live screen display

### New in 2.8.7

- **DLSS 5 Neural Rendering phone compatibility:** preserved true `previousWorld` motion vectors on phone & arm bones, rebuilt `resonanceslate.nif` without depth Z-fighting, and switched live screen to unlit emissive POT texture
- **Natural 30s browsing linger (`wcLingerSeconds`)** and fixed 1-second phone take-out/put-away posture loop
- **Instant NPC replies** to player whispers, quote-replies, and `@Name` mentions across all channels
- **Pulled holding elbow clear of fuller busts**

### New in 2.8.6

- **Biomechanically accurate IRL phone-hold pose** (90–105° elbow bend, neutral wrist, natural ribside elbows)
- **Final 7 Daedric Prince medallions (26/26 complete)** and **5 painterly dragon portraits**

### New in 2.8.5

- **NPC ShowPhone action (`Oculory.ShowPhone` / `AskToShowPhone`):** NPCs walk over and hold out their live phone screen to show photos, memes, posts, shorts, or profiles with viewer face tracking and natural leg-turning
- **NPC Meetings & Scheduling (`Meetings.cpp` + optional IntelEngine bridge):** arrange meetings via whispers, chat, `/meet`, or SkyBook profiles with real in-world arrival
- **Scam bid reporting** on lowball trade bids, multi-item trade popup bid headers & pill indicators, LFM/Recruit tab persistence, and Ultralight Review & Edit Studio canvas fixes

### New in 2.8.4

- **WoW-style Faction Guild System & SkyBook Guild Halls** with Recruitment & LFM chatbox tabs, grounded Skyrim quest LFM listings, off-topic moderation, and Lexicon guides
- **SkyrimNet Event Types SKSE Menu tab** reading live schemas from `config/Events.yaml` with per-event NPC photo/selfie/short/meme/chat triggers & cooldowns
- **Post-Capture Review & Edit Studio** with direct SkyBook / SkyTube upload and cross-site Share menu
- **14 remade Divine & Daedric Prince medallion avatars**, closer NPC photo approach with line-of-sight checks, and posture safety for leaning/lying NPCs

### New in 2.8.3

- **Today's Hosts & all-gods moderation**, angle-aware selfie vision descriptions, training card logs & NPC training, input spinner/glow/multi-file staging, WorldChat/Links deadlock fix, browser hotkey & Home flash fixes, and SkyTube shorts fixes

### New in 2.8.2

- **Chatbox improvements:** separate **Top bar opacity** slider (defaults to 100%), **Input box visibility** toggle (**Always show** default vs. **Auto hide**), and **Sans** as the default chatbox font
- **Oculory hyperlinks & Discord-style previews:** selectable/copyable `http://` URLs with a Copy button in the browser address bar, clickable hyperlinks with rich preview cards in chat (`<...>` hides the preview), and NPC link access so NPCs can open and check linked pages
- **SkyTube shorts interaction & sharing:** comments/posts and emoji reactions on shorts, one-click **Share** to World chat from SkyTube, and a new **Shorts** tab in the chatbox media picker to insert shorts directly into chat
- **Lesser & modded dragons:** resolved `TESNPC` / `TESLevCharacter` templates so lesser dragons (`Mirmulnir`, `Sahloknir`, etc.) paint from their real in-game models with color-matched backgrounds, added the 9 remaining vanilla/DLC named dragons, and added automatic detection of named dragons from installed mods
- **New deities, Night Mother & medallion avatars:** added `Shor`, `Sithis`, `Magnus`, `Auri-El`, `Y'ffre`, `Phynaster`, `Ithelia`, fixed `Night Mother` joining without a `TESNPC`, and included new sculpted medallion avatars for them plus remade medallions for `Akatosh`, `Arkay`, `Julianos`, `Kynareth`, and `Stendarr`

### New in 2.8.1

- **Selfie Studio.** Pose the arm and device live in-game (from **Pictures > Selfie angles** in the SKSE menu): drag the device, wheel for distance, right-drag to aim, adjust elbow swing and target region (`face`, `bust`, `groin`, `butt`), mirror, undo/redo, preview framing, and save custom angle profiles to `SKSE/Plugins/Oculory/selfie_angles.json`
- **Unrestricted angle profiles everywhere.** Saved profiles work across all NPC selfies, player selfies, and meme photos/selfies with weighted selection
- **Ten starter profiles** covering face (`High right`, `High left`, `Eye level`, `Three-quarter`), bust/torso (`Bust front`, `Bust angled`), groin (`Groin front`, `Groin angled`), and butt (`Butt rear`, `Butt angled`), with automatic downward top-edge grip for low and rear-hip angles

### New in 2.8.0

- **Sell anything you carry.** The list to sell from is complete, with a search, kinds and sorting. Tick several things, or mark them with Shift and Ctrl as in Windows, press Enter, set number and price of each: up to 12 go into one post
- **Answer in the trade window itself.** It has its own line: Shift and the open key put the cursor there. A price is a haggle, "deal" and "no" are the buttons
- **Quests and challenges have a card under the host's post**: that it is new, what is to be done, until when, what it is worth, how far you are, a link to its page, and **Enter this**, which works with one click
- **One to three quests and challenges a day, and one to three a week**, by how the gods feel. Each has a temper and a mood: keen ones pay more, lazy ones come late or not at all. Nobody hosts two challenges at once. 100 quests and 100 challenges, some for everybody together, some a wager between two gods
- **Add many emojis at once**: drop pictures, folders, .zip or .7z files on the game's window while the emoji panel's tab Yours is open, or choose or paste them. You look through them before any is kept. A thousand emojis at most
- **Pictures open over the whole screen**, and are as large as your screen (Pictures: Size and Shape of pictures)
- **People don't swipe where there is nothing left to scroll**, and their eyes stay on the device while they type, scroll or take a picture
- **Who is** in the menu of a name opens their SkyBook page

### New in 2.7.2

- **You are in people's pictures.** Followers, friends and people who know you well take selfies with you and photos of you, in first person too. How often is a slider (Pictures: "How often you are in them")
- **One portrait at a time.** Right click a name: **New Portrait**. Right click your own avatar and you can also choose a picture, paste one, or put the old one back. SkyBook and the SKSE menu have all of it for everyone
- A portrait of you without a head is never kept. One you have already is put aside and taken again
- **Dragons have portraits.** Each is painted from their own model and textures as your mods have them, in their own colours and light. Only the files are read: no dragon is placed in the world, so no quest can start or go on because of it
- Gods and Princes keep their drawn pictures in any body they walk in
- **The chatbox works beside the open browser**: click its line, or press the open key, and write

**Pictures in the browser**

- Large pictures scroll with the wheel and drag with the mouse; Ctrl and the wheel, or a click, zooms. A single picture in a post is shown whole
- The mouse wheel scrolls long posts and the post beside a picture

**The gods look twice**

- Telling where someone is counts only when it is said of them. Hashtags, questions, guesses and where the writer is themselves are nothing
- Told that they were wrong, a god looks at it again, says what they find and takes the curse back if they were

**Fixed**

- The halo and the dunce's cap are even all the way round
- A buyer who names a price keeps to it: no "too dear" at the price they offered themselves

### New in 2.7.1

- **Emojis of your own.** In the emoji panel, the tab **Yours**, then **+ Add an emoji**: a picture from your PC or one you copied, a name, what it means in a few words, a category, and what it counts as when somebody reacts with it. In the chatbox and in the browser
- They work like the others: in posts, party chat and whispers, as reactions, large when they stand alone, and on people's device screens
- **The people of the channel use them too**, by what you said they mean. Memories and talks get the meaning in words. **Your own emojis too** in the SKSE menu (World chat > Writing) turns that off
- **Suggest** lets SkyrimNet's vision look at the picture and say what it means. Leave the meaning empty and it does so once you save
- See-through parts of a picture stay see-through. A moving GIF gives its first frame
- The pencil on an emoji changes its picture, name or meaning, or deletes it. Posts keep it when you rename it
- They are kept for every save

**The chatbox**

- The line you type in is now part of the chat, under the posts, as on Discord. In the gear page you can still attach it to an edge of the window or put it on its own
- Two new sliders there: **UI size**, and **Input bar size**, which begins at 60 % of what it was
- The buttons under your avatar are gone; the line you type in has them

**People's devices**

- The chat on their screens is the real chatbox: same look, replies, reactions, newest at the bottom, 60 posts. They type in the line under it
- Nobody swipes any more where there is nothing further to see

**Hosts**

- The gods, Princes and dragons who set the day's quests and challenges are **today's hosts**, and everyone knows who they are and what they have set. The two who keep order are now "the day's moderators"
- Ask who hosts, what there is to do or how to enter, in World or in a whisper: a host answers, with the time left, the reward and how far you are
- Hosts announce their own quests, and now and then say something about them unasked: how it stands, a nudge, a tease. How often is a slider
- People want points and renown: they pick quests that suit them, work on them, ask, compare and brag. How many of them is a slider
- Robbed of a win: the news now says who won, whose pick it was and whom the crowd wanted

**Trade cards**

- They show what the post names. "WTS Lavender" is lavender, not lavender soap, and nothing unlike it gets a card
- Rooms and training are recognised by what is really offered. Items that mods keep for themselves are off the market

**The red number**

- It stands still until you have seen, answered or marked as read what it counts, and it is kept with the save
- It is off the big portrait on your SkyBook page, and avatar frames no longer cover it

### New in 2.7.0

- **People make up their own minds.** Who befriends whom, who turns somebody down or blocks them, who starts a party and who joins it, who whispers to you and what about: until now it was drawn by lot. Now each of them decides, from who they are in SkyrimNet, what has just happened to them and what they want
- They have an aim on the network, save their Flare points for something and buy it once they can, go for quests and contests, and change what they wear. Everybody gets a turn, the quiet and the far away too, not only those around you
- **A status and a few words about themselves** on SkyBook, and the status on the card of a name. Yours too: on your page, or with `/status` and `/about`
- Whoever is asked something answers by themselves, a little later. A post about somebody can end in a friend request, a whisper or a block
- World chat's writers are told who they are, not only how they speak
- **One turn of World chat does more**, with the same number of messages at the same pace for about half the tokens: a turn writes a stretch of talk whose messages answer each other, and news, ads and the gods' words go out with it. When you write, or something happens, what is left of it is dropped and people turn to that. Your messages, whispers and reactions are as quick as before
- A talk can come back to something said long ago, and news no longer repeats older news
- Selfie posts use a prompt a third the size, with who the person is in it, and come sooner
- To compare: World chat > Activity > One turn writes, or the settings profile "Smart lookback, separate turns". A line there counts this session's requests
- One request to the model for 16 people at a time, in place of about a hundred small ones an hour. World chat > Decisions in the SKSE menu: how often, how many, how much comes of it, and what everybody has in mind
- The part about people's own minds needs SkyrimNet

### New in 2.6.6

- **Posts work as on Discord**, in the chatbox and on the World page of the browser. Rest the pointer on a post for reactions, reply and forward; right click for the menu; edit (Ctrl+Up for your last one) or delete your own; select words over several posts and copy them
- **Bold**, *italic*, underlined, struck out, `code`, quotes and spoilers, by hand or with the small bar that comes up when you select words you typed
- **@** brings the people of the channel. The name you take stands there without the @, in blue
- **Pings**: when somebody calls you, answers you or whispers, the post stands out, a sound rings, and a card shows it while the chatbox is closed. The ones you call hear it from their device. Chatbox > Pop-ups and notices in the SKSE menu
- **Share a picture from your PC**: the + in the line you type in, or paste one with Ctrl+V. SkyrimNet's vision looks at it, then it waits for your words. It goes to the model your vision row uses
- Everyone's selfies and photos can be posted from the + too
- The line you type in is laid out as Discord's, attaches to any edge of the chat window, and its buttons can fold into one
- **Typing speed** for NPCs, 50 to 200%, beside the device's other settings
- **Settings profiles**: three ready made ones to compare how much goes into prompts, and your own. In the SKSE menu and on the gear page
- People know how all of it works: they call each other, mark words and talk about what was passed on
- A click on a post no longer answers it, and a right click no longer copies it: both are in the menu now

### New in 2.6.5

- **Oculory adds far fewer tokens to your prompts.** People are reminded of the posts a talk touches instead of the latest ones, whatever they are about. It looks through the last 500 posts, so ask about something older and they can still find it
- Each post comes with its day and time, and never twice: what SkyrimNet already tells them is left out
- Write about something in World, a whisper or party chat, and older posts on it come along
- Ask somebody about another person's SkyBook page, about today's quests, contests and winners on Skyrim.net, or how something works in the Lexicon, and they know what stands there
- Memories, diaries and letters no longer carry the whole channel, and scrolling on the device no longer fills the history
- World chat turns are about half as long
- To switch it off: World chat > Network > Only what the talk needs

### New in 2.6.4

- **After loading a save the chatbox looks as it did when you saved.** In long playthroughs only a heap of old whispers was to be seen, because they were put below everything else
- Dialogue, notifications and the rest of the box are kept with the save now too, from your next save on
- Posts with a picture but no words no longer go missing after a load
- **Typing in Oculory's browser goes to the channel you have open.** Lines written in Party or Faction ended up in World chat before. A whisper command typed there is held back, not posted for all to read
- **New: Photos tab in the emoji panel.** Every picture you took, searchable, one click to post it or to reply with it
- **Quests now count what you do**: lines in party and faction chat, your own selfies and photos, gold from sales, new friends, and more
- **NPCs know their own SkyBook page.** Ask how many friends they have, what they do, how many likes or achievements they got, and they tell you what the page says
- Avatar rings are in the right place on all SkyBook pages

### New in 2.6.3

- **Selfies in OStim scenes look like selfies**: the arm goes right out and stays there until the picture is taken, and the picture is no longer a close-up of a cheek. OStim narrows the game's field of view, and pictures were taken with it; they have one of their own now
- **DLSS NR's passes add up**: more passes are visibly stronger. The setting starts anew at 2
- **"Take a selfie and post it"**: a new SkyrimNet action. Ask somebody near you, and it goes to World chat right away, with the words you agreed on or their own
- **Two more buttons under your avatar**: **Snip** (aim, then cut out a part) and **Short** (films what you see with its sound, up to 30 seconds, for SkyTube; Enter stops it)
- **Click a post's words to answer it** with the post quoted; **right-click them to copy**
- **Other mods' hotkeys are off while you type** (SkyrimNet's too). A switch for it is in the SKSE menu and on the chatbox's settings page
- **Blocks on SkyBook**: people who can't stand each other block each other now and then, and World chat shows it
- The faces beside the posts are centred in their column

### New in 2.6.2

- **Crash fixed: 2.6.1 stopped the game whenever a save was loaded.** Please update
- Two rarer crashes of the same kind are gone: sending a friend request to somebody who had already asked you, and loading a save whose chat history file is missing or damaged
- An error while Oculory's part of a save is loaded or saved is logged now and no longer stops the game

### New in 2.6.1

- **NPCs' pictures no longer freeze or flicker your screen** with Community Shaders: your view stands still for two frames, about a twentieth of a second, instead of up to 0.9 s. (Pictures > Camera > Quick pictures; the old way gives slightly sharper pictures.)
- **Fewer stutters**: a hitch of about a third of a second every 20 seconds or so is gone when many people are in the channel
- **The chatbox and the browser react quickly**, also with a long chat history
- **The cursor in the chatbox is Windows' own**: it follows your hand at your monitor's rate, with frame generation or without
- **Click a face or a name**: `@Name` in the chatbox, their SkyBook page in Oculory's browser. Clicks there no longer get lost
- **NPCs understand your pictures better**: they know who is in them, also when the face is not, and stop talking about the light
- **Whoever you speak to answers**, also when an older post of theirs is still waiting
- **The avatar scanner takes nearly everybody**, Valerica included
- **Fixed: the chatbox could stay invisible** for a whole session after loading a save with a long chat history
- **Right-click a name or a face** in the chatbox for the menu: whisper, invite, ignore and more. It never opened while typing in the game
- **Type @ and two letters** and pick from the names that match, with the arrow keys or the mouse
- **Up and down keys** bring back the last 25 messages you sent, also in your next game
- **Popcorn** 🍿 as an emoji and a neutral reaction
- **Ask an NPC to take a photo** of someone or something, or a selfie, alone or with you, and they do it if they agree (needs SkyrimNet with Actions v2)
- **Nothing else in the hand**: a tankard, food or a broom goes out of sight while the phone is out, and comes back after
- **OStim scenes** (with NSFW on): NPCs hold their phone out properly and take selfies, in your scenes too. Choose in the menu whether the arm is always held out, only when a hand is free, or the phone put away
- **NSFW selfies and photos** have their own folder, limit and settings
- Fixed: the chat jumped to the end while you were reading further up, a whisper turned into Say while you were writing it, and the notices' switches on the gear page did nothing

### New in 2.6.0

- **Crash fixed**: the game could stop a moment after an NPC asked for something in Trade (WTB). It was there since 2.2.1
- **Trade posts in people's own words get their card too**, when they name something the game or your mods have. Several things in one post are small buttons with an icon and a price: click one to open its card, and it says SOLD OUT when it is gone
- **Sell to whoever asks**: a request (WTB) has a card that buys from your pack. **Rent** a room or **Train** right from the post
- **The device sits in the hand properly**, hands no longer vanish when you come close, and nobody takes it out with a flagon or a broom in hand
- **Typing is heard again**, tap for tap. The slate is dull bronze now, no longer grainy or mirror-like
- **Skyrim.net's front page** shows who is on duty, today's and this week's quests, the challenges open now and the last winners, with buttons to their pages
- **Message of the day** from the Divine and the Daedric Prince on duty
- **Choose which notices World shows**: friend requests, group invites, who left and more, each with its own switch on the chatbox's gear page. Trade windows can be kept to the Trade channel there, too
- **Black NPC selfies** with Community Shaders or an upscaler: the hidden camera now keeps the game's lighting, checks every picture, never posts an unlit one and goes back to the old way if it has to
- **More people get a portrait** from the avatar scanner, and blank white ones are taken again
- **Shorts**: the video is alone in its folder, the pictures are in a subfolder. The ones you have are tidied too
- Oculory's pages no longer blink when somebody takes a picture, the Flare shop's cards no longer overlap, and chat text stays clear of the avatars
- **EnaPoser's smartphone as the device**: good left-hand poses are no longer put aside, the finger is in front of the glass, and pictures fill the screen

### New in 2.5.0

- **Quests of the day and the week** set by gods, Princes and living dragons, for you and everyone in the channel: sell ten things, make two friends, clear a dungeon. Flare points and renown for whoever does it, news for whoever is first
- **50 challenges** with a deadline and one winner: meme of the day, ugliest selfie, worst pickup line. Press **Enter** on the post, or type `/enter your words`. The channel votes, the host decides, sometimes against everyone, and says why
- **Special events** every 3 to 10 game days: double points, a sale, a riddle, somebody in hiding, two factions against each other
- **The Hall of Echoes**: every winner with the host's verdict and who came second and third. Write its code in chat, such as `H27`, and everyone knows which one you mean
- **Badges and frames that cannot be bought**: for finished achievements, wins, special events and a god's favour
- **Friends write on each other's SkyBook pages**, and on yours
- **The hidden camera**: NPCs' pictures are now drawn off-screen. Your view no longer jumps or freezes, menus can stay open, and several people can take pictures at once. Settings for how many, how far away (up to 5,000 units, 71 m), and a frame rate below which pictures wait
- The hidden camera is new and changes how the game draws. It can be switched off (Pictures > Camera), and switches itself off if the game ever stops while it draws; pictures are then taken the old way

### New in 2.4.0

- **The gods moderate World chat.** Each day a Divine and a Daedric Prince are on duty and step in on spam, cruelty and doxxing: a warning first, then a curse for a day, then three hours of silence. Quarrels stay allowed, nobody is banned, and an apology shortens a curse
- **80 real curses**, at least three for each of the 26 gods. Posts come out as cheese, backwards or with a bill. A dagger hilt sticks out of a back that everyone can see but them. A wheel of cheese for a head, a private rain cloud, falling over nothing, sudden dances, and one chicken that stalks its victim all day and pecks
- **NPCs notice.** They stare, laugh and ask about it when they talk near somebody cursed, and tease in the chat
- **Report** someone from the menu on a name, from their SkyBook page, or with `/report Name why`
- **The moderators' page** in Oculory: who is on duty, who is cursed and why, and the whole book of curses
- **Safe for your game**: the curses use Skyrim's own items where there is a thing to show, what you see on people is never saved, the chicken is taken away again after a load, and children, essential NPCs and anyone in a running quest never fall, dance or get pecked
- **You** are only warned unless you allow curses on yourself. The menu can try any curse on anyone, and lift it

### New in 2.3.0

- **Achievements** for everyone of the channel and for you: 62 ladders from Bronze to Aetherium and 40 secrets. They give Flare points, a little renown and a small bonus for good; the great ones are news, and people brag about theirs
- **Everyone has a living**: sixteen trades work, buy and sell by the game's clock, with prices, shortages and good and bad weeks. No shop or purse of the game is touched. SkyBook shows someone's work and since when, and has a page for every business
- **SeverActions' Enterprises**, when installed: your retainers have their jobs here too, sell for the business in Trade, and the business has a page of its own
- **Trade** is a channel of its own (/2 or /trade); World stays the global one
- **Offer cards**: things for sale show the item itself, how many are left and the price, with Buy, Haggle and Refuse on the post. The card updates as people buy and bid, and ends in SOLD OUT. Real gold for the real thing, and no tokens spent
- **Sell your own things** in Trade or to one person; people buy and haggle. Offers to you also open a window beside your avatar, wherever you like it
- **The chat window** can't be made smaller than an offer card needs at your text size, and the type box stays attached while you resize it
- **Requests for work** end in deals, haggled over in a whisper; some go wrong
- **Grudges and bounties**: someone wronged may hire a sellsword. Only on paper, and never on children, the gods or you
- **The Lexicon**: a guide to all of it, begun by the Dwemer, with the gods' notes in the margins. NPCs look things up in it too
- **The gods quote the Lexicon in chat**: blue words that open the entry in a window, with a button to its page. You can too: `[[spam]]`
- **Where people are**: nobody in World chat knows it by magic any more. SkyBook pages and the card on a face show it to everyone, to friends or to nobody, as each person wants; you choose for yourself
- **Doxxing** someone who keeps their place back costs renown, and a god steps in. You are not exempt
- **Longer history**: up to 1,000 lines kept in each channel, with the save; set it in the menu or on the chatbox's gear page. NPCs recall up to 250

### New in 2.2.1

- **DLSS NR as soon as possible**, while you play, with a wait of 0 to 60 seconds between pictures (10 by default). If you feel a stutter, raise the wait or turn it off: NR then waits until the game is paused or loading
- **Posted pictures show NR** in the chat and in Oculory, once it has run
- **Memes about more than the lighting**: more varied ideas, no caption told twice, and the lighting joke only once in a while
- **Livelier likes, dislikes and hype**: more of them, they gather and stack under the posts that earn them, and people hype what stands out. How freely: few, normal or lots
- **Whispers only with a reason**, and merchants whisper an offer only when someone asked in World for something they have in stock
- **Replies as on Discord**: the arrow on a post, then words, an emoji, a picture or a meme from the new **Memes** tab with search. A message of only emojis shows big. NPCs do the same
- **Mudcrab emojis**: one mudcrab in 18 moods, from `:crabhappy:` to `:crabrage:`
- **WTB posts**: people ask for goods and work, and whoever has it or does it answers
- **Phone sounds follow the fingers**: one tap, one sound
- **SkyTube is a real video site now**: a menu, search, filters, trending, creators' channels, and a player with what to watch next
- **The salt shaker emoji pours salt now**, and is a new dislike reaction (salty)
- NPCs know about reactions, hype, friends, pictures, memes and whisper manners (SkyrimNet world knowledge)
- **Modern memes** (World chat > Writing): six seven, let him cook, -1000 aura, he tryna ignore it and 38 more, each with a guide to when and what for people use it. On in World chat; **in talks too** is a toggle of its own, off by default. Add your own in `SKSE/Plugins/Oculory/modern_memes.json`
- **No one lying down in meme pictures**

### New in 2.2.0

- **Arms, hair and capes no longer break into lines** while an NPC holds a device. Already broken in your game: `smp reset` in the console, or a reload
- **The device goes with the body**: turning, running, sitting down and getting up, the arms no longer come after it
- **A better hold**: the device in the palm, the finger on the glass, both clear of the chest
- **Click the red number** beside the chatbox for the list of what waits: accept or decline friend requests and invitations, reply to whispers, see the posts that call you
- **Blindfolds, masks, helmets and hats are kept in NPCs' pictures.** Selfies > What covers a face has switches to refuse them, all off
- **Less of a stutter for a picture**: the game no longer waits for the graphics card to hand it over
- **Shorts no longer flicker, and are sharp**: twice as wide on SkyTube, a clean outline, steady light. Best with Phantasm 1.4.0. Shorts already made stay as they are
- **Photo and selfie buttons under your avatar**, taken at once (the selfie needs Phantasm)
- **Open the folder** buttons in the menu for selfies, photos, your pictures and shorts
- **No typing or selfies in poses that show the screen to others**
- **Eyes in place** in memes and portraits (delete the bad ones and they are taken again), and lips that move in shorts
- **`/r` answers the right person**, and turns the box to them as you type it
- **Avatar sizes up to 300%**

### New in 2.1.9

- **A test of a second camera** (Pictures, in the SKSE menu): the world drawn a second time in one frame, without moving your camera. If your view stays clean with your mods, NPCs' pictures and shorts can be taken that way: no frozen moment, and several people at once. Nothing uses it yet. Save before you try it
- **Distances show metres** beside game units: "210 units (3 m)"

### New in 2.1.8

- **An NPC's picture never shows on your screen.** With frame generation you saw it, without the HUD, for a moment each time. It is now taken out of the frame before anything can show it, and the HUD stays on. Where that cannot be done, NPCs take no pictures (**Never show NPCs' pictures on your screen**)
- **NPCs hold the device with their whole arm**, from the shoulder, in front of the chest, the other hand on the screen. On extended skeletons (XPMSSE) the arms had stayed in their idle pose
- **Live screens are no longer black**
- **One sound at a time from each device**, a key sound for each key they really hit, and slower typing. The typing had been started a dozen times on top of itself

### New in 2.1.7

- **SkyrimNet events for why someone stopped using their device**: interrupted (by whom or what) and put away by choice (and why), with what they were doing on it. Each has its own switch (World chat > SkyrimNet)
- **NPCs talk with their device in hand**, in Skyrim's dialogue and in SkyrimNet's. They put it away for a talk only when someone asks (you, or an NPC who minds) and they agree, which is up to who they are, or when they choose to give someone their full attention, and take it out again when the talk is over
- **New sounds for the device**, softer and like a phone's: typing, taps, the camera and "sent", four of each, picked at random by shares you set in the SKSE menu (25% each by default). Made from the Android Open Source Project's sounds (Apache License 2.0)

### New in 2.1.6: people who stay on their phones

- **NPCs stay on their device** whenever nothing needs their hands, walking and following you included. A controlled animation of their arms, not an AI package, so follower mods are left alone. A fight, a drawn weapon, you talking to them, a scene, sleep, work, water, a horse, sneaking or an alarm puts it away
- **The arm really comes up**: the device hung at a lowered hand for most NPCs
- **Automatic**: what they do on it follows what goes on around them, not timers. The sliders for it are gone from the menu while it is on (Selfies and photos > Phone use)
- **Nothing unseen**: people near you post, answer, react, whisper, shop and befriend with the device in hand or not at all, and know World chat only as it was when they last looked
- **Live screens** no longer stay black, and are brighter
- **No blink** of the HUD and World chat when an NPC takes a picture
- **Pop-ups** in Oculory's look, with the mouse, the arrows or A and D, Enter or E; off by default (The chatbox > Pop-ups)
- **Red numbers** for whispers, answers, friend requests and invitations on your avatar, the SkyBook tab and your page, which has Notifications now
- What NPCs do on their device stands still while the game is paused

### New in 2.1.5: live screens that follow what NPCs do, steadier reactions, selfie retakes, the scanner's ask

- **Live screens follow what the NPC does.** Writing a post: the keyboard, the text typed key by key, sent as it appears in World chat. Reacting: the post scrolled to, the reaction bar, the emoji tapped as it lands (and a boost from the hype sheet). SkyBook pages with their pictures, the Flare shop and what they buy, the camera and the photo just taken, the SkyTube editor, whispers and party lines as banners, and the lock and home screens when the device comes out.
- **On EnaPoser's phone too**: its screen panel is measured from the mesh so the picture fits and the finger lands right.
- **Reactions read whole posts** (replies were cut in half), followers no longer react in every pass, and the reactions turn can have a row of its own.
- **World chat writers no longer place themselves in your camp** (the player's whereabouts have a heading of their own in the prompt).
- **Selfie retakes come back** instead of "the shot never came back".
- **The avatar scanner asks after a load again**, and says in the log why when it doesn't.
- **No SkyrimNet database row for each studio copy** any more.

### New in 2.1.4: typing without a menu, who knows whom, SkyBook friends, SkyrimNet optional and in step

- **Typing without a menu.** Enter opens the box without a menu: your HUD stays, nothing redraws, the game goes on. The type box floats on its own (drag it, size it, lock it) and the box draws its own cursor while you type.
- **Who knows whom.** People know each other only as well as they really do, kept with your save and growing as they meet, talk, travel and chat. SkyBook profiles show it, and SkyrimNet's talks know it.
- **SkyBook friends.** NPCs befriend each other (and you), you befriend them; requests and answers can show in World chat.
- **SkyrimNet events** for posts, pictures, shorts and friendships near you, so talks afterwards know them.
- **In step with SkyrimNet's history.** Load an older save and let SkyrimNet keep what came after: World chat comes back as SkyrimNet remembers it.
- **Playthroughs and saves told apart**, with or without SkyrimNet.
- **SkyrimNet is optional**: found and turned on by itself, its settings greyed out until then. Its settings page has Oculory's switches too, and a row with no model falls back to SkyrimNet's default.
- **Asleep or out of it, off the device**: sleeping, unconscious, downed or fighting NPCs don't post, react, whisper or take selfies.
- **Quieter devices**: sounds within 3 m, fading, only from real taps; live screens show the feed scrolling under the finger.

### New in 2.1.3: a new slate, posted memes kept, a mudcrab for the News

- **A new slate.** Phone-shaped, so it fits the hand without going through the fingers. The screen fills the face to a thin border; the front camera and its light sit in an island in the screen, the rear camera island on the back has two lenses, a light and a sensor. Polished bronze that reflects, and the camera light in use glows.
- **No more slate turning into a phone** halfway through a selfie.
- **Posted memes are kept** in `pictures/posted` and listed in the menu (**Posted memes**) to check, remove, or stop being posted again.
- **The News avatar is a mudcrab with a megaphone.**
- **Phantasm 1.4.0 supported.** Face-only meme pictures stay off until a Phantasm with a face hint.
- **One download** from now on (the Magelight UI one); the PrismaUI download is not made for now.

### New in 2.1.2: device sounds where the device is, a sandbox that holds, a chatbox that doesn't redraw

- **Device sounds come from the device.** Typing, taps, the shutter and the posted chime played at your character's head, whoever was holding the device. Each now comes from the hand holding it, placed in 3D and fading with distance, and is not played out of earshot.
- **Scrolling taps, typing types.** Scrolling plays a short tap every few seconds; only writing a post plays typing.
- **Fingers move on the screen**: keys at about five a second while typing, swipes and taps while scrolling.
- **The sandbox holds.** Only a fight or catching up with you ends a session. Animations, furniture, sitting down and getting up no longer put the device down; anything else only pauses it until it passes.
- **The chatbox doesn't redraw when it opens.** The text field's space is always kept; the hotkey shows the tabs and buttons and puts the cursor in the field.
- **The browser's hotkey closes it too.**
- **Party and faction chat fixes**: invitations with "From"/"To" labels are read, no more parties named "->", far fewer invitations (at most one a turn, a chance roll, you at most every 45 minutes), members named short keep their lines, and the model is told never to write for you.
- **Looping model answers are cut** before they are posted or fed back into later prompts, and reply numbers no longer stay in the text.
- **A one-time note** after the update reminds you to choose a model for Oculory's LLM row, oculory_network.
- The background avatar studio no longer retries the same failed portrait every 90 seconds.

### New in 2.1.1: the sandbox you can see, sounds, no stutter at pictures, sharper pictures, a News emblem

- **The Oculory Sandbox works.** Sessions started but were put away within seconds: a follower picked too far away was dropped at once, and sitting down, getting up, a sprint to catch up or a moment of furniture ended it. Now a short interruption puts the device down for a moment and it comes back when they settle (seated, they keep it); it ends only when it lasts over 12 s or for a real reason (a fight, a weapon, water, a horse, a scene, you talking to them, sleep). Followers keep it out until you are 2000 units away, and are picked that far too. The activity log says what ended each one.
- **Device sounds.** Typing, the shutter, the posted chime, the party invite chime and SkyTube's sound asked the game for their files in a form it accepted but never played. They are asked for as the game expects now, and the log says a moment later whether one is really sounding.
- **No stutter when someone takes a picture.** DLSS NR took the GPU for a second or so per picture, in play. By default it now goes over an NPC's picture in a quiet moment, while the game is paused (a menu, the map, the inventory) or loading (Pictures > Neural rendering, **When**; **At once** as before).
- **Sharper selfies and photos.** The picture is read 10 frames after the camera jumps to the NPC's lens (3 before): DLSS and other temporal upscalers build each frame from the ones before, so the third came out soft and low-res. A setting still at 3 is raised once.
- **Pose pictures face you.** Pose-pack pictures were framed from where the NPC faces, so a pose that turns the body showed many from behind, small and low in the picture. They are aimed at the face now, and every NPC picture is cut down to the figure. The old pose pictures are taken again once.
- **Retake all** in each NPC's selfies (Selfies > Each NPC's selfies): their selfies and photos are deleted and they take as many again, first in line.
- **The News bot has an emblem**: a Dwemer herald's horn sounding over a broadsheet, in the chatbox and on Skyrim.net.
- **Avatars**: **Avatar border** (0 to 300%) and **Flare on the border** (the writer's flare on their ring as on their name) on the gear page; text size down to 5.
- **Settings**: between selfie sessions from 10 seconds, up to 25 selfies a session, the sandbox's **At once** from 0 to 50 or unlimited, and **Smack animations** picked from the punch, kick, slap and shove idles of your load order.
- **Smaller fixes**: the portrait scanner's rows hold their circles in one column, and the menu's picture tooltips are half as wide.

### New in 2.1.0: SkyTube shorts

- **NPCs film shorts** and post them to SkyTube (Selfies > Shorts; needs Phantasm 1.0.0+ and SkyrimNet). Someone of World chat near you plans one from who they are (a title, what they say, words on screen, a filter, effects, hashtags), raises their device by the arm alone and says their piece out loud in their SkyrimNet voice while it films. They are filmed moving with a Phantasm live view, cut out and laid over a frame from their lens, softened like a phone's portrait mode.
- **Their own voice, as the phone heard it.** On Windows 11, Skyrim's own sound is recorded while they film (only Skyrim, nothing else on your PC), so the short has what they said and the place around them. On Windows 10, captions and words on screen only.
- **Walking shorts.** Near you, the plan may have them film it walking, a walk-and-talk: they walk on with the device held up, and the background is renewed from their lens every few seconds, falling back as they go and crossfading into the next.
- **Who films.** Only the people of World chat in the groups you tick (courts, guilds and factions, legends, notable townsfolk, followers, quest givers, advertising merchants by default; locals, people you merely met and guards off), and each faction can be unticked.
- **Kept as files.** Each short has its frames, a `short.json` and a `short.mp4` (H.264 and AAC, the words drawn in) in `shorts/<id>/` beside the page's pictures, and its sound in `Sound/FX/Oculory/shorts/`. At most 5 a person and 60 on SkyTube (both settings): a new one past a limit replaces the lowest rated (World post reactions and your own 👍/👎), else the oldest.
- **SkyTube plays them**: a grid with views and length, and a vertical player with the words on screen and captions, the sound played by the plugin as it shows. People's SkyBook pages get a Shorts tab, and they tell World chat about a new short with a still from it.
- **In the sandbox**, a session may end in filming a short. **Film one** in the menu starts one with the nearest free person, for a test.

### New in 2.0.9: the device on the move, slower selfies, the Oculory Sandbox, and selfies in scenes

- **Selfies and photos take their time.** The device comes out first and they tap and slide through it a few seconds, then line up and take the picture, then the pose ends and they tap away at it a good ten seconds (the post) before putting it away (Selfies > Sessions > Taking one).
- **The other hand taps.** With the device at the chest, the other hand's index finger is on the screen: quick taps while they write, slides and the odd tap while they scroll.
- **Oculory Sandbox** (Selfies > Sandbox, on by default). People near you with nothing to do spend a while on their device, standing or seated (inns, benches, thrones). They scroll World chat, look through SkyBook, browse the Flare shop and sometimes buy, chat (World chat knows they are on it, so they write more) and upload a quick selfie. Guards and patrons scroll too.
- **Told off at court.** In a jarl's hall, someone on their device may be told off by the jarl or the housecarl in a voiced SkyrimNet line, and put it away; a jarl on their device gets a word from the housecarl. Now and then a guard gets a smack and lands on the floor. Add a punch or kick animation's event in Smack animations; by default the scolder jabs a finger.
- **The arm alone.** NPCs who are walking, running or sitting now write and read in World chat without stopping: only their arm comes up with the device, and the rest of them goes on as it was (Selfies > The device on the move; **Always** does it for standing NPCs too, in place of the full pose). The device is held steady: the hand goes to a point fixed to where they are and which way they head, at chest height smoothed over half a second, so a walk's or a run's bob is taken up by the arm, not the device. The grip comes from EnaPoser's phone poses, recorded the first time each one is used standing (`pose_arms.json`).
- **Selfies in OStim scenes** (Selfies > Selfies in scenes, off, NSFW only). Now and then, one of the NPCs in an OStim scene near you raises the device in the hand that touches nobody (measured against every body in the scene and their own) and takes a selfie with the others while the scene goes on. Kept as NSFW. Your own scenes are left alone.

### New in 2.0.8: the box stays on screen when you open it, pictures twice the size, DLSS neural rendering on them, and Oculory's LLM row is `oculory_network`

- **Pictures twice the size.** Eye pictures, photos and your picture button's cuts are kept at up to 2560 px wide (1280 before), selfies at up to 2048 px tall (1024), meme pictures at 1280 px (640), never larger than your screen. JPEG at quality 92 (86 to 88 before), which keeps the colour at full resolution. The vision row still gets a copy at the old size, so describing them takes no longer.
- **DLSS neural rendering on Oculory's own pictures** (Pictures > **Neural rendering**, off by default, experimental). NVIDIA's DLSS NR runs over eye pictures, selfies, photos, your picture button and meme pictures before they are saved and described. Phantasm covers only the pictures it draws, so Oculory brings its own: `OculoryNR.dll`, Phantasm's NR library (MIT) built under Oculory's name, run from a private copy of your neural rendering mod's `nvngx_dlssnr.dll`. RTX only. It starts while the game loads, keeps several hundred MB of memory for the session, and makes each picture a moment slower to post; a fault in NVIDIA's code is a crash to desktop, hence off by default.
- **No blink on Enter.** Opening the box to type made it vanish for a moment and come back with the text field, and it could do the same on closing. The box is two pages, one that only shows the chat and one you type into; the first was hidden the moment the second took the keyboard, before the second had drawn. Now the chat page stays until the typing page says it has drawn the open box, and on closing the typing page stays until the chat page has drawn again (half a second at most if a page never answers). The chat page is no longer hidden while you type, only emptied, because Magelight draws a page that comes back only after painting it afresh. Under Magelight and PrismaUI alike.
- **SkyrimNet's LLM row is now `oculory_network`** (it was `oculory_world_chat`). It has carried more than World chat since 2.0.0: World chat, reactions, party and faction chat, invites and undress decisions all go on it. SkyrimNet keeps a row's settings by its name, so **set the model (and the rest) for `oculory_network` on SkyrimNet's AI > LLMs page** once; until then it uses SkyrimNet's base model. A settings file that pointed Oculory at the old row by name (World chat > Advanced) is set back to Oculory's own row once.
- **The activity log** wrote a whisper an NPC sent you as "Serana: whispered to Serana"; it now names you.
- **The camera that zoomed in and drifted** when the box or the browser took the keyboard was not Oculory or Magelight: the probe showed the game's camera switched to third person at every keyboard focus, and the cause was Improved Camera SE with the SOS - Improved Camera Sit Patch (see Known issues in the readme).

### New in 2.0.7: the probe

- **The probe** (Chatbox > Advanced > **The probe**, on): `Oculory_probe.log` beside `Oculory.log`, to find out what moves the camera when a page takes the keyboard (it zooms in and drifts with the box and the browser, under Magelight and PrismaUI alike) and what makes the flash at NPC pictures. Each record covers 1.5 seconds before to 6 seconds after one of these moments: you press Enter, the box gets or lets go of the keyboard, the browser opens or closes, and an NPC's picture moves the camera to their lens or eyes. It writes one line for each frame where something changed:
  - the camera: its state (first person, third person, auto-vanity, free, furniture...), where its root and the drawing camera are and which way they look, the field of view, and the third-person zoom and free rotation;
  - the player: place and heading, and whether the first-person body is drawn;
  - the game: the idle timer, the enabled controls, the input context on top, the menus open, and whether menus are shown or the game is paused.

  Between those lines go every menu opened or closed and every animation event of the player, with the time. A mod playing an idle on the player moves a camera that follows the head. A line also says when another plugin moved the camera after the game's own camera update, which is what a camera mod does. Each record ends with a summary, and the log starts with the SKSE plugins loaded (names only). It is new each session.

### New in 2.0.6: a PrismaUI download, the device's lamp and sounds, no flash at pictures, portraits

- **A PrismaUI download** (`Oculory-PrismaUI-v2.0.6.zip`): the same Oculory drawn through PrismaUI instead of Magelight UI. It puts the page in `Data/PrismaUI/views/Oculory` instead of `Data/Magelight/Oculory`, and the plugin draws through whichever framework's page is installed. Use one download, not both: disable the Magelight one before you enable the PrismaUI one. On its first start the pictures and avatars taken under Magelight (in MO2's overwrite) are copied beside the PrismaUI page; Magelight's folder is left as it was, so going back keeps everything. The box, the feed, the browser, the scanner window and the menus work the same: the feed is a view that is never focused, so clicks pass through it, the box's view is shown and focused while you type, and the browser has a view of its own. PrismaUI has no event for a lost focus, so Oculory checks four times a second whether its view still has the input. Chatbox > Advanced > **Drawn by** can choose the framework (from the next start). PrismaUI 1.x (its API V1; V2 also passes the page's console messages to Oculory.log).
- **News gets people's roles right:** a news report once called Mikael, the Bannered Mare's bard, "Court wizard Mikael of Whiterun". The news turn only had the two people's names, and their roles were somewhere in a long list of the channel, so the model guessed. Now each name comes with its role in brackets ("Mikael (bard of the Bannered Mare)"), and the report is told never to give anyone another title or trade.
- **"re #30" after a picture or an :emoji: code:** a reply that began with a meme picture or an emoji code before its reference ("re #30 you're lucky" under a picture) is now a reply too.
- **The picture on the slate's screen looks like a screen** (Selfies and photos > The device > **Screen brightness**, 45%): it was white and harsh, because the glass kept its own strong glow and shine and the picture was also lit by the device's light a hand away. Now the screen shows the picture by its own light only, at the brightness set, the same in any room, with no shine on the glass.
- **No leaning on thin air:** one of EnaPoser's two typing poses leans back as if against a wall, and NPCs used it wherever they stood, hanging at an angle with nothing behind them. Now each phone pose is measured once it has settled: if the head is more than about 20 cm behind the feet, a short ray behind the shoulders checks for something to lean on. With nothing there, the NPC switches to the other pose (or the book). For the rest of the session a pose known to lean is only chosen where a wall or similar is behind them. The activity log notes each swap.
- **The device's lamp** (Selfies and photos > The device > Its light > **Show the lamp**, on): since 2.0.0 the light is a soft fill spread wide, which lights a face evenly but left nothing on the device to show it was on. Now a small glowing lamp with a soft halo sits on the device while its light is on. For a selfie it is on the slate's top edge, and its glow shows over the edge from behind. For a photo it is on the slate's back, or the back of EnaPoser's phone. For a phone selfie the phone's screen is its light. It is hidden for the picture itself.
- **Device sounds you can hear:** the typing, the chime and the shutter were quiet (the typing about -35 dB on average) and fade with distance from the NPC. They are now 4 to 11 dB louder, played louder, and **Device sounds volume** (10 to 100%) sets them. **Hear them** in the same place plays the shutter and some typing at you to check that they play at all. Oculory.log notes the first two plays of each sound, and whether the game would play it. **Typing sounds** off silences the shutter too.
- **Fix: the flash at every picture** (Pictures > Camera > **Keep the screen refreshing**, on): to keep your view still while a picture is taken, the screen stopped presenting new frames for 0.1 to 0.4 seconds. On a G-Sync or FreeSync display, OLED and VA panels most of all, a sudden stall like that makes the screen flicker white or dark. So the flash came at every picture, even from an NPC far away behind walls. Now the screen is held by presenting its last frame again at the normal rate, so the display's refresh never stops. The frame is copied on the graphics card, a fraction of a millisecond each frame. Off brings back the old way.
- **Fix: the camera eased back from the NPC after a picture.** For the frames of a picture the camera is moved to the NPC's lens. The game's third-person camera eases from where it was the frame before, so after each picture your view swung back from the NPC to you: a zoom for a split second, then back. Now the camera is put back where the game left it before its next update, so it has nothing to ease from.
- **The camera stays put while you type:** with the box (or the browser) open, the mouse and the wheel could still move and zoom the camera behind it. The game's look and wheel-zoom controls are now off while either has the input, and back as they were when it closes. This is on top of the idle camera hold from 2.0.0.
- **The exposure held too** (Pictures > Camera > **Hold the exposure**, on): the frames drawn from the NPC's lens went through the game's eye adaptation like any others. A close, lit face or a dark corner moved the exposure, so your own view came back too bright or too dark for a moment and then faded back. Now the eye adaptation stands still while the camera is at the lens, and the screen holds a little longer after the view is back (four presents and 90 ms instead of two and 45 ms), so anti-aliasing that blends the last frames has let go of the NPC's view. An ENB's own adaptation is not reached by this.
- **Fix: 215 more people can have a studio portrait.** `WIDeadBodyCleanupScript`, the one script on most vanilla NPCs (it only acts after their death), was meant to be let through but was misspelt in the list, so everyone carrying it was refused "has scripts of its own": 215 of 336 refusals in one report. They are taken now.
- **Portraits in one place** (Pictures > Portraits): the avatar and the studio portrait are the same picture, one per person, used in the chat, World chat, Oculory's pages and SkyBook profiles. It is taken in person when the NPC is near you, or by the scanner for everyone else, and a studio portrait is taken again in person the next time they are near. The page now says this and shows how many came each way. **Take them again** has **The studio ones** (only the scanner's portraits, so those taken in person stay) and **All** (every portrait); both start the scanner. **Delete them** deletes every portrait and takes none. Each asks for a second click. 2.0.4's **Take them again** at the top did the same as **All** and is gone.
- **Correction: SkyrimNet and studio copies.** 2.0.3's copy shield works: in a 103-portrait scan it kept 10,329 events about copies from SkyrimNet and every other listener. But each copy still leaves one row in SkyrimNet's database (`UUID mapping saved`, `Name: ' '`). The row comes from SkyrimNet's own nearby-actor scan, which runs about every 0.75 seconds with its AI and events switched off and the blacklist faction on the copy. No event is involved, so nothing outside SkyrimNet can stop it. The rows have no memories, diary or events.

### New in 2.0.5: World chat after a load, the Faction and Party tabs, cleaner selfies

- **Fix: the Faction and Party tabs jumped back.** A click on either showed it for a moment, then the box went back to the tab before: the plugin did not keep those two tabs when the box saved its settings, and sent the old one back.
- **Fix: double answers.** Someone you @ could answer twice in a row, the same thing in other words. Your message waits 2 seconds for its own turn, and an ordinary turn sent in those 2 seconds saw your @Name and answered it; then your turn answered it again. Now no other turn is sent while your message waits for its own. Each person also has one message at a time: a second line from them in the same answer, while one of theirs is still waiting to be posted, or after one of theirs the turn could not see yet, is dropped, and so is a second reply from them to the same post.
- **The same offer once:** a trade post whose first four words match a trade post in the last 40 lines is dropped ("WTS Master One-handed training. 1000g" came from five trainers in ten minutes). Ads, which are planned, are not touched.
- **Fix: "re #9" in a message.** A reply that began with an emoji ("🙄 re #9 oh please") kept the reference in its words and was not shown as a reply. Now it is taken out there too and the message becomes a reply.
- **Selfies: no hand in front of the face.** Before each selfie, the plugin checks the NPC's hands (wrists, finger tips and forearms) against the line from the lens to the face. With a hand in the way, the lens goes 20 or 40 degrees round the face, or a little higher. If no angle is clear, another phone selfie pose is played instead, and a pose that keeps getting in the way is not picked while others are clear. One of EnaPoser's three phone selfies had a hand over the face in every picture. The activity log says when the lens moved or the pose was changed.
- **Fix: a selfie while still typing.** A selfie session could start while the NPC still had the slate out to write a post: the writing slate stayed in their hand, in front of their face, for the selfie. An NPC with the slate out is no longer free to start or resume a session.
- **Fewer walks given up:** the spot beside someone or in front of something can be on a table or in a wall, and the game gave up the walk at once (four sessions in one log ended "could not get to" within 3 seconds). Now the NPC is sent once more, straight to that person or thing, and arriving there is close enough.
- **Fix: the feed after a load looked stuck.** After a load the box showed the save's last 20 posts and then its last 10 whispers after them, all stamped with the time of the load, so whispers from long before sat at the bottom as if just written, and every load of that save looked the same. Now each post and whisper keeps the time it was posted (in the save from now on), and after a load the box shows the save's last 40 posts with the whispers in between, in the order they happened and at their own times, under a line saying this is World chat as it was when the game was saved. Saves made before 2.0.5 have no times, so they come back as before once, until the next save. World chat belongs to the save, like SkyrimNet's own memories: a save brings back the chat as it was then, and what was posted after the last save is gone if you quit without saving.

### New in 2.0.4: replies, paced party and faction chat, a still screen at pictures, an activity log, and a wider menu and browser

- **Replies instead of @Name** (World chat > Writing > **Reply to posts, not @Name**, on): an NPC answering a post replies to it, and the box shows the post above their words: its writer's name in their flare (the plate behind the brightest tiers dimmed 30% so it reads), the post's own words, and a small picture for a selfie, photo or meme. Click the quote to find the post: the box scrolls to it and lights it up (a click on the small picture opens the picture). A reply needs no @ of the one it answers, so it is taken off, and a message that starts with @Name right after that person's post becomes a reply to it. @Name is left for talking to someone in public. On the box's gear page, **Replies** sets how many lines of the post show (1 to 6, 2 by default) and whether the name keeps its flare. The quoted words stay plain, with only the writer's emoji pack. Oculory's World chat page shows replies the same way.
- **Party and faction chat come one by one** (World chat > Parties > **Pace**): a party or faction turn's lines used to arrive all at once. Now the first comes a moment after the turn (a few seconds when it answers you), each next one 4 to 15 seconds later (**Between lines**), and someone near you takes the slate out and types theirs first. In your party during a fight (in combat, or sneaking with an enemy near), the lines come a second or two apart as quick call-outs, without the slate (**Quick call-outs in a fight**).
- **Oculory holds still while a menu is open:** with the SKSE Menu Framework menu, MCM (the journal) or the pause menu open, nothing is sent and nothing is posted, reactions, Flare purchases and selfies included; what was waiting moves on by the time spent in the menu. The box's own **Pause the game while typing** still lets answers to you come in.
- **Fix: the flash at every picture.** The HUD and the box stayed hidden after a selfie, photo or eye picture until the picture had been converted, a blink at every shot, and the device vanished from the NPC's hand for that long. Now everything comes back the moment the picture is read, and the screen stays held until it has.
- **Real selfie poses.** With **Hands-free poses** off (the default), every selfie is now one of EnaPoser's phone selfie poses, the device held up at arm's length toward the face. Before, half the selfies were pose-pack poses with the device put in whichever hand was free, which never looked like taking a selfie, and a pose with both hands busy could end in a selfie with an arm out and no device at all. If the phone selfie will not play at once, it is tried again for a second and a half, and otherwise that selfie is given up. Pose-pack poses (with the device hovering) come only with **Hands-free poses** on, mixed with phone selfies as **Held up instead** says.
- **The activity log** (Chatbox > Advanced > **Activity log**, on): `Oculory_activity.log` beside `Oculory.log`, one line for each thing an NPC did, with the time. For selfies, photos and eye pictures it gives the pose, where the device was at the shot (held how, hidden or not, how far from each hand and the face) and whether the picture was kept (with its file) and why not. It also has World posts and whispers (the post's number and words), reactions (to which post), the slate taken out and put away (for how long and why), party and faction lines, and Flare purchases. Search it for a name to follow someone, or to find the poses that go wrong. It is new each session.
- **Avatars come back fast.** **Take them again** (Pictures > Portraits) forgot every avatar and then only took the people near you, one every 12 seconds: with 700 to 800 people it never finished. Now it also starts the scanner at once (its window opens when the menu closes), the people near you are taken one every second and a half, and the scanner works on up to 8 people at once (**Scanner: at once**, 4 by default; 3 before), with less wait after each copy loads.
- **Fix: dark pictures.** The device's light hangs under the slate, and the slate was hidden for the picture's frames, so the light went out exactly when the picture was taken: many selfies and photos were judged too dark and retaken with the light "turned up", dark again. Now only the slate's shapes are hidden and its light stays on.
- **The picture on the slate is the right way up.** Some poses hold their phone upside down, and the picture on the slate showed upside down; the slate now turns itself upright on its screen.
- **Better captions:** a selfie post's caption now knows the moment (the time of day with the hour, indoors or out, the place) and is written like a real person's caption on their own photo; poetic titles ("Twilight's Gaze") and times or weather the moment does not have are out, and no caption is better than a weak one. The same goes for meme pictures.
- **Fix: "(replying to Name: ...)" in messages.** The model sometimes copied the log's own reply note into its message; it is taken off (and, with replies on, the message becomes a reply to that post).
- **The SKSE menu uses the whole width,** from the left edge, on any screen (2.0.2 capped it at 1180 pixels and centred it, a narrow strip on large screens). The picture grids wrap to the width and their previews grow with the screen.
- **Oculory's browser fills a wide window:** on Skyrim.net the Herald and the other sections sit side by side, with the side column beside them (its boxes in two columns when wider still). SkyBook's feed goes to two columns, and profiles, the Flare market and the settings page get wider. This follows the window's own width, not the screen's.

### New in 2.0.3: SkyrimNet never sees studio copies, NPCs take their time with the device, fewer people skipped, avatar sizes

- **Fix: SkyrimNet kept a database entry for every studio copy** (124 of 130 in a 2.0.2 scan), even with SkyrimNet switched off. Its event handlers add an entry for any actor an event names, mostly the equip events sent as a copy is dressed, before its switches or actor filter are looked at. Now Oculory's **copy shield** sits first in each of the game's script event sources SkyrimNet listens to (and a few more) and stops every event about a copy there, so neither SkyrimNet nor any other mod or script hears of it: while it is being placed, while it is out, for 10 seconds after it is deleted, and a copy left in a save before it is removed. The log says how many events the shield kept back once the copies are gone. Copies still go into SkyrimNet's blacklist faction, and the switch-off while copies are out stays as a second guard. To check: SkyrimNet.log should have no new `UUID mapping saved` line with `Name: ' '` during a scan.
- **Device time:** NPCs hold the slate or phone as long as what they do with it takes, not half a second. With **Auto** (on), writing counts the letters they type, each NPC at a pace of their own (3.75 to 8 letters a second), the emojis and tags they pick and the pictures they choose, then a glance at the post; reading counts the words (170 to 275 a minute each), the pictures, the reactions already there and the one they add; buying a Flare item counts browsing the shop. A short post takes a few seconds, a long one with pictures up to 30. A selfie's or photo's framing takes longer with someone else in it or the light to come on, and they look at it a moment after. **Time scale** (50 to 200%) slows or quickens it all; without Auto, **Each use** sets one time for everything (2 to 30 seconds).
- **Posts wait for the writer** (on): a post by an NPC you can see appears when they finish typing it, and the rest of that exchange waits as long. People out of sight post on time.
- **Reactions you can see:** an NPC near you who likes or reacts to a post takes the device out, reads it and reacts as they tap it.
- **Keep the pose until done** (on): when the reading or phone pose ends early (the NPC's AI moves on), it is played again, three times at most; then the slate stays in their hand until they finish.
- These are in Selfies and photos > The device > **How long they use it**.

- **Fix: three in four people were skipped as "has scripts of its own".** The studio read the scripts bound to the real NPC's reference, which also counted the reference's own scripts (`WIDeadBodyCleanupScript` on most townsfolk, quest scripts put on one NPC) and plain `Actor` or `ObjectReference` bindings, none of which a copy runs. Now it reads the scripts on the base record itself, from the plugin that has the last say on it (and from its template when the base takes its scripts from one), once a session on a worker thread. Durnehviir and others whose base carries scripts are still refused, and so are dragons and creatures. `WIDeadBodyCleanupScript`, `RentRoomScript` and `TrainerGoldScript` only act after a death or through dialogue and are let through. The old `studio_refused.json` is removed, since it held the reference-level refusals.
- **Fix: model requests while the game was paused.** Reaction turns and the party, faction and invite turns did not wait while the game was paused, and the main menu did not count as paused. Now nothing that sends a request on its own starts while the game is paused, at the main menu or loading; what fell due goes a few seconds after.
- **Studio copies go into SkyrimNet's blacklist faction** (`SkyrimNet_ActorBlacklistFaction`, what its "block this NPC" uses) the moment they are placed, as a test of whether SkyrimNet then leaves them out of its database.
- **Avatar sizes** on the box's gear page (**Avatars**): **Avatar size** for the faces beside World chat, party and faction posts and whispers (50 to 200%), and **Your avatar** for yours, beside the window or floating, with its bar and badge (50 to 250%).

### New in 2.0.2: a crash fix and a settings menu that reads like one

- **Fix: a crash a second or two after a load (the avatar studio).** For a person with no NPC of their base in the world to read (Alduin was the case), 2.0.1 placed a copy to read its scripts and deleted it in the same frame. The game still had work queued for the new actor and crashed on it. Now nothing is placed unless a real NPC of that base shows it has no scripts; dragons and other creatures with an emblem are never copied; a copy that is let go is disabled at once and deleted a few seconds later; nothing is placed until the game has settled after a load (15 seconds after the loading screen, no message box, no fight); bases found to have scripts are remembered across sessions (`SKSE/Plugins/Oculory/studio_refused.json`); and scans of nearby people skip deleted, disabled and copied actors. The log names each copy before it is placed (base, plugins, scanner or background), then when it is disabled and deleted. A copy left in a save (one made while a copy was out) is found after the next load and removed.
- **The SKSE menu, redone.** Each page is split into tabs, each tab into headed sections, and each setting is one row: its name on the left, its switch, slider or list on the right, every control in one column at one width. Click a switch's name to flip it. Rest the pointer on a row and the help pane beside the settings says what it does (no more tooltips over the settings below). A setting that needs another is indented under it and greyed out while that one is off. The page stays a readable width on a wide window. Avatars moved to Pictures > Portraits, beside the scanner.
- **SkyrimNet looks away while copies are out:** SkyrimNet noticed studio copies like any actor and kept a database entry for each. Now a scan (the scanner window or the menu's button) and **Take one now and then** turn off SkyrimNet's master switch (the setting its toggle hotkey flips) and its event processing just before the first copy, quietly, and put back exactly what was on once the last copy is gone; a crash or a load in between is put right after the next load. **Switch SkyrimNet off while copies are out** (Pictures > Portraits, on by default) turns it off.
- **Take one now and then is off by default** and is turned off once when you upgrade: each background portrait switches SkyrimNet off for several seconds and is a stutter while the copy loads. The menu says so in yellow. Turn it back on if you want the portraits to fill in by themselves.
- **The avatar settings are documented:** `stAsk`, `stAskOver`, `stBackground` and `stCopies` are in the README's settings table.

### New in 2.0.1: fixes from the first days of 2.0.0

- **Fix: studio copies never run scripts.** A copy of an NPC whose base carries Papyrus scripts ran them like the real NPC: rendering Durnehviir taught the player a word of Soul Tear and moved his quest on. NPCs whose base has scripts (dragons among them) are no longer copied: they keep their emblem or monogram until a real portrait is taken near them, and the avatar report says why. If the Soul Tear objective appeared in your game during a scan, load a save from before it.
- **The avatar scanner's window shows.** The ask after a load waited for nothing and was dropped when the load's message boxes were up, and a scan started from the SKSE menu never opened its window while the menu was open. Now the ask waits for a quiet moment, and the window opens as soon as the box can take the input (close the SKSE menu and it appears). The menu's rows read "taken", "skipped" or "not taken" in colour (the menu's font has no check marks).
- **Emblems by race:** only dragons and dogs or wolves get a drawn emblem; innkeepers of Dragon Bridge, the Naked Dragon and Legacy of the Dragonborn's staff no longer show a dragon. Alduin gets one.
- **Too dark to make out:** a picture rejected for darkness is taken again with the device's light on (or turned up), from the same spot.
- **Your avatar outside the chat window** (on): your avatar, flare, bar and badge float on their own, dragged anywhere while the box is open, so the chat has the window's whole width. **Your avatar outside the chat window** off puts them back as a rail at one end; **Put it back beside the window** resets the place.
- **Oculory's own key:** besides the open key with its modifier, a key of its own opens and closes Oculory (SKSE menu, Chatbox > Oculory, the browser). A key that types a character is not taken while you are typing.
- **Recall up to 100:** NPCs can be reminded of up to 100 of their own posts and 100 of the channel's lines in a talk (100 posts each and 120 lines are now kept with the save).
- **Name tags in Oculory stay on one line:** the flare mark, the name and the badge no longer stack, and the badge is a compact pill again (Talked about, SkyBook's cards and People, and anywhere else).
- **Readable flare names:** the white glow at the heart of the brighter flare effects is now a dark edge under the letters, and the patterned backgrounds behind the highest tiers are toned down, in the box and in Oculory.

### New in 2.0.0: Oculory (SNChatbox is renamed), its browser, and fixes

- **SNChatbox is now Oculory.** Disable the SNChatbox mod. Settings, pictures, avatars, selfies and shots are copied over once on the first start; saves keep their World chat. **Set World chat's LLM row again** in SkyrimNet: it is now `oculory_world_chat`.
- **Oculory, the browser:** Shift + Enter (or the eye button in the box's header) opens a window with tabs: Skyrim.net's news, World chat in a big window, SkyBook (posts with pictures, reactions, comments, profiles with standing, pictures, selfies, past posts and merchants' shops drawn by Phantasm, people, groups) and SkyTube. Drag, resize from any edge, full screen, text size, dark or light, all kept between games.
- **The box:** the profile panel is a slim rail that opens a card on hover or click; resize from any edge or corner; pictures in a post are all the same size; a post without words keeps its layout; a "[caption: ...]" written in the words becomes the caption; picture ids never show in captions.
- **The idle camera** no longer circles while you type (held off three ways, and its countdown starts over after).
- **Selfies and photos:** the device light is a soft fill; NPCs hold the slate in their hand unless Hands-free poses is on (off by default), and the slate sits on EnaPoser's phone at the phone's own angle; photos and eye pictures hide the taker's own body (no hands lit white in front of the lens); the screen hold keeps back every frame while the camera is away (frame generation showed one).
- **Pictures are checked:** the vision prompts reject a picture whose subject is hidden, cut off, too dark or blurred, or mostly wall; the NPC retakes it once from another angle. Reactions judge pictures by what they show, and a bad one is not liked.
- **Whispers are private.** World chat is one channel everyone reads, you included, and anyone can bring up its public lines; a whisper is known only to the two who whisper. **Followers see your world chat** is gone: it also told your followers your whispers.
- **Parties and faction chat:** you and your followers are a party; invite others (right-click a name, /invite) and they answer in character; those who join become SeverActions tag-alongs and catch up with you at the next load screen or rest. NPCs invite you (a dialog in the middle of the screen with a chime) and each other (parties of their own). Party names, public party tags, size limits (5 each, a warning and an offer to raise it when your party is bigger), the Faction and Party tabs, /p /f /invite /kick /leave /pname /ppublic /accept /decline, faction ranks and leaders. NPCs know how Oculory's sites, parties and faction chat work.
- **Flare, the points market:** a site in Oculory where Flare points (earned with renown and posts) buy name and chat effects, portrait frames, ears, horns, halos and gestures, portrait tints, badges, an emoji pack and backgrounds; faction wares (members pay less, sales raise the faction's fame) and wares for each of Tamriel's holidays. NPCs shop too, and what everyone wears shows in the box and on every site.
- **Avatars for everyone:** when more than 10 of the channel's people have no avatar, Oculory asks after a load, a rest or fast travel whether to take them now. Yes holds the screen and takes them at full speed (`Name → portrait ✅`, a count, Esc stops, OK at the end); No takes them slowly in the background. It works with short-lived copies placed out of sight, so the real NPCs never move. Also on the menu's Pictures page, with progress and the last portraits.
- **Sigils for the gods:** the Divines and the Daedric Princes, who have no body to draw, each have a painted sigil from their lore; dragons and hounds without a portrait get an emblem. **Write the avatar report** lists everyone's avatar source and why any failed (`Oculory_avatars.txt` next to the log).
- **No sliding in poses:** NPCs stand still and keep their heading while they pose with the slate, and turn smoothly to the picture before it. Followers put it away when you walk off or fight.
- **The device's light works like a real camera's:** it meters how dark it is (**Follow the darkness**) and has its own strength slider (**Device light strength**, 10 to 200%; 1.17.0's light was about 300 to 400%). Selfies and photos are no longer brightened afterwards. The metering is a little off every time and badly wrong now and then (**Light misjudged**, 15%): washed out, too dim, or no light at all. Bad pictures are kept, described as they are, pointed out in comments, and sometimes posted anyway.
- **NPCs judge their own pictures:** each one looks at the selfie or photo on their screen and decides, by who they are, whether to take a poor one again (turning the light up or down when that was the trouble) or keep it as it is (**They judge their pictures**).
- **ReShade depth of field:** with ReShade's add-on version, Oculory is a ReShade add-on and switches depth of field off (or every effect, or nothing: **ReShade while a picture is taken**) only for the frames an NPC's picture is read from. **Frames before the picture** (3 to 30) is the fallback without add-ons.
- **Smoother text:** a soft shadow around the letters replaces the hard outline (**Text shadow**), and a **Book** font (EB Garamond).
- **Chat types stand out:** Trade is rust, LFM teal, LFG sky blue, Defense red, Guild green, News gold and whispers pink, in both chat styles and in Oculory.
- **The picture viewer** moves its words and comment box under the picture when there's no room beside it, and a click outside closes only the picture, not the box.
- **More slang:** deeper MMO jargon for the WoW chat style, and adult internet slang when both the NSFW switch and a slang style are on.
- **Fix:** the undress decision prompt no longer fails to render in SkyrimNet ("expected statement, got '{'").
- **NSFW language** (the NSFW switch): NPCs swear, use slang and talk about sex openly, each in their own voice, in World, party and faction chat.
- **Avatars** have smooth rings instead of stair-stepped edges.
- **News:** the Network reports real news (crime, politics, trade, danger, discovery, drama, the famous, the gods' deeds, and adult scandal with the NSFW switch), about courts and factions first.
- **The SKSE menu** has five pages of two-column cards (Chatbox, World chat, Pictures, Selfies and photos, Standing); its picture viewers are opaque with white text.

### New in 1.17.0: photos, the shutter, the light, the last picture on the screen, and pose packs in Phantasm's pictures

- **NPCs take photos, not only selfies.** In a session some pictures are photos of what caught their eye, for the reasons people take them: an animal that finally held still, the sky, a landmark to remember, a trophy, the Dragonborn caught off guard, a friend, a meal on the table. They walk to a distance that suits it, face it, hold the slate up in one of EnaPoser's photo poses (or let it hover in front of their chest) and take it from the back of the device. A new prompt, `oculory_describe_photo`, describes it with what it is of, why they took it and who else is in view. Photos are kept with the selfies (marked "(photo)" in the menu) and posted with them; the post knows which are photos. **Photos too** (on) and **How often a photo** (100%).
- **The shutter clicks** when a device takes a picture, heard at the NPC (**Shutter sound**).
- **The last picture stays on the screen.** Each NPC's last picture stays on their slate's screen whenever they take it out (to type, to read, for the next selfie) until they take another. It's kept with the save (**Last picture stays on the screen**).
- **A light on the device in the dark.** Where it's dark, a small warm light at the device comes on for the picture: toward their face for a selfie, out the back for a photo. It lights what's close, the way a phone's light does, and the description knows (**Light on the device in the dark**, **Dark below** light level 30).
- **Pose packs in Phantasm's pictures.** Phantasm can play an animation file on its view of an NPC, so the Poser Hotkeys pose packs you have now go into the meme pictures too: a few V-signs, hearts, standing, kneeling and sitting poses, dances and ballet poses, picked each session. Each pose's file is read from its pack's FNIS list (Nemesis and newer behavior engines read the same lists). **Pose-pack poses in the pictures** (on).
- **Dungeon switches.** **Selfies in dungeons** and **Photos in dungeons** (both on). With selfies off there, every picture in a dungeon is a photo; with both off, no session starts or goes on inside one.
- **World chat in Oculory's look.** World chat and whispers in the chat window now look like the World chat page of the coming Oculory browser. Each post has its writer's face on the left (the Phantasm portrait the plugin keeps, or their initials on their colour, ringed in their flare's colour), then a small tag for its chat type (Chat, Trade, LFM, LFG, Defense, Guild, Whisper, News), the name in its colour without brackets and the time. The words are on the line below in a light ink, pictures under the words, reactions last. **Chat style** on the gear page switches between **Oculory** (the default) and **WoW** (`[Chat] [Name]: text`, as before).

### New in 1.16.0: undressing only for a reason, hundreds of poses, the photo on the screen, no more sliding, and posts that draw attention

- **Fix: followers no longer take clothes off at random.** The undressed meme pictures (1.13.0) took a piece or two off NPCs out of your sight, without a reason, and hid it from SkyrimNet, which is why Serana and others were seen with a piece missing soon after a load, doing nothing with it. They are gone. What was off from an older save is put back on when you load it.
- **Undressing is the NPC's own choice, for a reason.** With NSFW and **Undressed selfies** on, now and then (35% of sessions, at most once a game day each) a selfie session asks the NPC through SkyrimNet whether they would take anything off for these selfies. The prompt (`oculory_undress_decision`) gives their character profile, where they are, who can see, what the selfies are of, and what they wear piece by piece with the body slots each covers. Most of the time they say no. If they say yes:
  - once they are in position for the next selfie, before the pose, only the pieces they chose come off, by their slots, and what was in each slot is remembered (enchantments and tempering too);
  - SkyrimNet sees the unequip events, and is told what came off, what that leaves bare, what is still on and why;
  - Phantasm draws them as they are now and the vision row describes it (`oculory_describe_look`), so they know how they look; that goes to SkyrimNet too;
  - the selfies come within a minute (**Time for each undressed selfie**), as many as they said (one to four);
  - then everything goes back on in its own slot. A pause, a fight, the time running out or a load puts it back on early.
- **Hundreds of selfie poses.** Selfies now strike the poses of the Poser Hotkeys pose packs you have, with the slate (or the phone) hovering in front of them by Dwemer levitation, both hands free: EnaPoser alone gives 381 (V-signs and hearts standing, kneeling and sitting; standing, kneeling and sitting poses; dances, ballet, figures). Each NPC's last 40 poses are left out, so they do not repeat. A quarter of selfies (**Held up instead**) are still EnaPoser's phone selfies at arm's length. The framing fits the pose: the upper body for V-signs and hearts, the whole figure for the rest.
- **The photo shows on the screen.** After each selfie the NPC looks at it for a moment on their slate or phone, and the picture just taken is on its screen (not a see-through glass any more).
- **The slate instead of the white phone.** The game kept showing EnaPoser's phone over the slate (it shows an animation object again by its root node); each of the phone's shapes is now hidden too, every frame.
- **Each selfie in order, and back to normal after it.** They get into position, take off what they chose to (if anything), strike the pose, take the selfie, look at it a moment, and go back to their normal stance (the game's own idle stop as well as `IdleForceDefaultState`, sent again over two seconds), then dress again once their undressed selfies are done.
- **No more sliding, and no more stalled sessions.** Walks are short (8 m at most; farther subjects are taken where they stand, their back to it) and give up after 3 seconds without getting closer; one failed walk and the rest of the session is taken where they stand. The pose is taken back for sure before any walk and when a session pauses or ends (sent again over two seconds), so nobody walks about with the phone in hand. SkyrimNet sees them as busy ("taking selfies") meanwhile.
- **Selfies post even when the session pauses.** What they took so far goes into a post at the pause; the rest gets a post of its own.
- **No pictures of your menus.** No NPC picture is taken while a menu, a SKSE Menu Framework window, the chatbox in use or another mod's page is on screen.
- **Brighter, better framed selfies.** Dark pictures are brightened like a phone camera would (**Brighten dark pictures**), and selfies with someone else are framed wide enough for both.
- **The vision row is told what they really wear**, piece by piece, so a dark or blurry picture is no longer described as nudity.
- **Posts that people react to draw attention.** As on a real feed, a post that gets reactions, boosts, or yours most of all, heats up (it cools by half every ten minutes). While it is warm it comes back in the next reaction turns to readers who have not reacted yet, marked "getting noticed", "drawing a crowd" or "everyone is talking about it", more likely the hotter it is; a post that takes off brings the next turn sooner, and readers who love it are a bit likelier to hype it. They still need a reason of their own to react (**Reactions draw attention**, on).
- New defaults: **EnaPoser's phone poses for writing** is on. Values you already set in the menu stay as you set them.

### New in 1.15.0: selfie sessions with something worth it, several pictures in one post, and the camera fixed

- **Fix: no NPC picture was ever taken in 1.14.0.** The camera's per-frame hook went through the camera's vtable, which the game never uses for that call, so eye pictures were all "not drawn in time", selfies were never taken, the slate never came out or replaced EnaPoser's phone (even with the slate chosen), and an NPC who struck a selfie pose kept it (with the face) until the console's `sae IdleForceDefaultState`. Eye pictures, selfies and meme pictures then stopped for the rest of the session. The hook is now on the call the game really makes (the place True Directional Movement and Precision use).
- **No pose can get stuck any more.** A pose that is not taken within 4 seconds of its time is given up, and a check that runs once a second ends any pose after 12 seconds whatever happens: pose, face, slate and clothes are put back.
- **Selfie sessions.** NPCs of the channel take 8 selfies in a row (sessions 5 minutes apart). A session starts or resumes only when they have had 20 seconds to themselves (idle or sandboxing, not walking, sitting, talking or fighting; for a follower, you standing still too) and something interesting is near.
- **Something worth a selfie.** Each selfie has a subject, best first:
  - moments: a place you just found or cleared, a wedding, you in beast form
  - trophies: a dragon (kneeling beside it with EnaPoser), a dragon priest, a giant, a dungeon's boss or a named enemy just slain, once the fight is over
  - the realms: Soul Cairn, Forgotten Vale, Apocrypha, Sovngarde, Blackreach
  - famous places, and landmarks: the Gildergreen, the Skyforge, the Eye of Magnus, word walls, standing stones, wayshrines, Black Books, Daedric shrines and statues
  - people: a friend side by side, a notable NPC, a dragon at peace far behind, fan selfies with you
  - the sky: the aurora, sunrise, sunset, the moons
  - points of interest in dungeons and out: dragon bones, Lexicon pedestals, dynamos, giant mushrooms, claw doors, thrones, waterfalls
  - common things (a forge, an alchemy lab) only as a last resort, never to start a session
- **They walk there.** Between selfies the NPC walks to the next subject with the game's own pathing (no plugin file), stops at a distance that suits it and turns their back to it so it is in the picture.
- **No spam of the same thing.** Each NPC remembers what they have had a selfie with (in your save) and waits 7 game days before the same subject again; one forge covers every forge.
- **Interrupted, then resumed.** A fight, a hit, a drawn weapon, sitting down, a talk with you, their schedule moving them on, or you walking away from a follower pauses the session at once. They take the rest when they are free again with something new around them.
- **Several pictures in one post.** After a session the NPC picks 1 to 3 of their new selfies for one post (settings: **Pictures per post**). Their eye pictures and selfies may go several in a post in ordinary turns too; memes stay one. The page shows the first large and the others beside it; the large view steps through them with arrows or the arrow keys.
- **No signal.** Selfies taken in the Soul Cairn, Apocrypha or Sovngarde are posted when you are back in Tamriel, marked where they were taken.
- **Selfies of each NPC in the menu.** A new section lists each NPC's selfies and eye pictures with what each is of, where and when, and its description, with full size on a click and a Delete button. **Take a selfie session now** starts one at once; **What is around me?** lists the subjects an NPC could use there.
- **Smartphone screen.** EnaPoser's smartphone has a see-through screen behind its camera overlay by design. With the smartphone as the device, **Solid phone screen** (on) makes it black on NPCs' phones, in memory only.
- **The drawn-arm selfie** (without EnaPoser's poses) now sets the arm right after the NPC's animation update too, so the game's animation cannot undo it before the frame is drawn.
- New defaults: selfie sessions 5 minutes apart (was one selfie every 8), 24 selfies kept per NPC (was 8). Values you already set in the menu stay as you set them.

### New in 1.14.0: selfies, the resonance slate, Photo Mode, EnaPoser and face packs

- **NPCs take selfies.** Now and then a free NPC of the channel near you (standing and idle) strikes a pose, pulls a face, looks into the lens and takes a selfie, which they keep (8 each) and post in World like their other pictures (`[pic:selfie1]`), described by SkyrimNet's vision row with a new prompt, `oculory_describe_selfie`.
  - **The pose:** with EnaPoser installed, one of its phone selfie poses (its phone swapped for the slate). Otherwise the plugin snaps the arm toward the lens for the frames that are drawn, and the other hand makes a V-sign, a thumbs-up or a wave. No animation file is needed.
  - **The face:** from a Poser Hotkeys Plus face pack you have (Nuance and the like are read from your install), else Oculory's own six. The eyes look into the lens.
  - **The shot:** the camera goes to the lens (the slate held up, or arm's length in front of the face) for a few frames while the screen holds, as for eye pictures; the picture stands upright.
  - **Undressed selfies (NSFW):** with NSFW on, adults out of your sight may take one with a piece or two off, put back right after.
- **The resonance slate.** The world chat's device is now something you see: a Dwemer slate with a glowing glass face, made for Oculory (mesh, textures and sounds are its own). An NPC near you who writes a post takes it out a few seconds before the post appears, in the game's book-reading pose with the slate in place of the book, and puts it away after. NPCs named in a post read it on theirs. Soft taps play while they write, and a chime when the post goes out. Only free NPCs, two at a time. Nobody carries it as an item, so SkyrimNet sees no equip events. The lore now calls the resonators brass slates with a glowing glass face.
- **EnaPoser support.** With EnaPoser installed, selfies use its phone selfie poses, and eye pictures are taken from the device held up in its photo poses. Optionally, NPCs writing use its standing phone poses instead of the reading pose.
- **Smartphone or slate.** With EnaPoser, "Use EnaPoser's smartphone instead of the slate" makes its smartphone everyone's device: NPCs write and read in its phone poses, and its selfie and photo poses keep their phone. Off (the default), its phone is swapped for the Dwemer slate. Poses are played by their animation events, checked against EnaPoser's own pose list in your install; nothing of EnaPoser is copied.
- **Photo Mode photos to World chat.** When you close powerofthree's Photo Mode, your newest photo from it goes to World chat's picture slot, described, ready to post with your words.
- New settings: Selfies, Resonance slate and Photo Mode sections in the SKSE menu, and "Hold up the slate first (EnaPoser)" under Eye pictures.

### New in 1.13.1: the whisper crash fixed

- **Whispering someone in World chat no longer crashes the game.** About two seconds after your whisper, when its turn started, the plugin read a field that only NPC whispers carry from your whisper's empty details, and the error ended the game (1.12.0 and 1.13.0). The whisper now gets its answer.
- **No error inside Oculory can end the game any more.** Every task on the game thread, every worker thread, the page's messages and the World chat action now catch an error and write it to Oculory.log instead. A World chat turn that fails this way frees the channel for the next one instead of blocking it.
- **The picture index is saved safely.** When Mod Organizer refuses to replace `pictures/index.json` ("Access is denied"), the plugin tries again, then writes the file in place, and logs the Windows error. On load, pictures whose file is gone are dropped from the index and taken again.
- **NPC whispers that are not remembered say why** in the log (no one of that exact name in SkyrimNet's actor search, no form id, or SkyrimNet refusing the memory). Names with a typographic apostrophe ("Dro’marash") now match.
- The World chat prompt's notes list every kind of turn and the details each one carries.

### New in 1.13.0: NPCs who remember what they posted, eye pictures, comments on pictures and emoji reactions

- **Fix: the camera button gave up almost at once.** Any menu opening while you aimed counted as Esc, and Phantasm opens an invisible menu (`PhantasmActorCarrier`) whenever Oculory takes an NPC's picture in the background: in the 1.12.0 log 11 of 14 aims were given up about 50 ms after the click. Now only a menu you would open yourself gives it up (one that pauses the game or shows the cursor, a dialogue, the console), and NPC pictures wait while you take yours
- **Ctrl** pressed and let go on its own with the box open starts the camera too (Ctrl+A, Ctrl+C and Ctrl+V still work)
- **NPCs remember the world chat in a talk.** When you talk to someone, SkyrimNet is told what they wrote in World themselves (their last 50 posts are kept with the save; 20 go in by default), what was written to or about them, your whispers with them, and the channel's latest 15 lines. In 1.12.0 an innkeeper posted "women are being snatched, come to Bee and Barb", and when you went there and asked, she had no idea: only a memory of mixed lines was stored, and SkyrimNet didn't pick it. Menu: **NPCs recall the world chat in a talk**, **Their own posts**, **The channel's latest**
- **Eye pictures**: now and then, while you roam, a notable NPC near you takes a picture of what is in front of their eyes and keeps it (12 each, the oldest replaced when you are around them again). The game draws three frames from their eyes (a hand's width in front of their head, looking where they look) with the HUD and the box hidden, and keeps the third; the screen holds its last frame meanwhile, so you only see an 80 ms hitch. SkyrimNet's vision row describes it, told who took it, where, when and who was in front of them. They post them in World (offered beside their meme pictures, `[pic:eye1]` the latest), and the **message world chat** action can post them ("post a picture of what you see"). Menu: **NPCs take pictures of what they see**, **At most one every** (5 minutes), **Kept per NPC**, **Hold the screen while the camera is away**
- **Comments on pictures**: click a picture in World to see it large with who posted it, what it shows, its reactions and a box to comment on it; Enter posts your comment to World with a little quote of the picture in front. NPCs comment on pictures too (`re #N` in front of a message comments on that line of the history the model reads), shown the same way
- **Hover a picture** in World to read what it shows
- **Emoji reactions**: 👍 ❤️ 😂 🔥 🫡 👏 count as likes, 👎 😡 🤡 🧢 as dislikes, 😮 😢 🤔 as neither. NPCs react with emojis too (❤️ is a love and may bring hype). Old likes and dislikes in saves show as 👍 and 👎
- **Undressed pictures (NSFW)**: with NSFW on, up to three of each adult NPC's pictures (beyond **Pictures each**) are taken with one or two worn pieces off: the body piece mostly, sometimes with what's under it, or the hands, feet or head. Phantasm draws the real actor, and armour usually carries the body inside it, so the pieces really come off, but only while the NPC is out of your sight (back in sight, they go back on at once and the picture is dropped), for a few seconds, then go back on with the same enchantment and tempering. SkyrimNet and outfit mods aren't told (their equip events are stopped for that moment), and a journal puts the pieces back after a crash or a load. Children never; posted only while NSFW is on. Menu: **Undressed pictures (NSFW)**
- **Picture descriptions read like the world**: your pictures and eye pictures are described as a real place, without "screenshot", "female character" or "adult-oriented mods" (all three appeared in 1.12.0's descriptions), and they are told where and when it was and who is in the picture by name
- **Fix (1.12.0): its one-time cleanup deleted good pictures.** It removed every picture under 20 KB, and a good whole-figure picture is often that small (56 went in one save; they are taken again). Coming from 1.11.0, only the zoomed whole-figure pictures that bug could spoil are removed now. Its first save also failed (the index was saved while still open: "Access is denied"); later saves were fine
- **Fix: a picture session kept going when Phantasm couldn't draw someone.** Drifa's twelve pictures each timed out (two minutes of work for one picture); two timeouts in a row end the session now
- **Fix: a World chat timeout blamed temperature 0.** In this session the server was busy (the row was at temperature 1); the warning now says so and how to raise the row's timeout
- **Fix: lines the model wrote as "[Chat] Chat: ..." were dropped** (four in one turn); they go to the turn's writers who haven't spoken yet
- **Reactions**: dislikes are held back a little more (agreeing with a post is no reason to dislike it, nor is a warning disliked for the danger it warns of)

### New in 1.12.0: the picture button, pictures with words, an NSFW switch and fairer reactions

- **Picture button**: a camera beside the emoji button posts a picture of your game to World. Click it, the box steps aside so the camera moves, aim and press Enter (the open key) to take the screen; the box opens over the frozen screen, where you drag to cut out a part, as with Windows' Snipping Tool (a click takes it all, Esc gives up). The picture waits by the input, pulsing while SkyrimNet describes it, then shows a green tick; type a few words or just press Enter to post it (Enter before the tick posts it as soon as it is ready). SkyrimNet writes the description itself, on its **vision** LLM row (the one OmniSight uses), through a new prompt, `oculory_describe_picture`, with the picture in an `[ image ]` block: no extra endpoint or key. People in World read the description, answer and react to it. Menu: **LLM row for your pictures** (`vision`)
- **Fix: followers still didn't message the world chat when asked.** SkyrimNet's action judge picked "none" over the old-style action nearly every time (0.22 to 0.28 against 0.76 in the log), even when the NPC said "I'll do it", and pictures couldn't be asked for at all. **Message world chat** is now a SkyrimNet Actions v2 action (`actions/messageworldchat.yaml`, category world, normal risk, no confidence threshold) carried out by Oculory's native handler, with `message`, `to` and `picture` slots; the picture is picked from that person's own meme pictures. Ask a follower to post a picture of themselves. Older SkyrimNet (before plugin API 22) keeps the old registration
- **Pictures with words**: a meme picture can now come with a line beside it, shown to the right of the picture, as people post an image with a few words. The caption stays on the picture in meme letters
- **Fix: meme pictures of a strange object instead of the NPC** (Agmaer's and others'). A zoom key panned the full-figure camera toward the upper part of the frame and the pan stayed, so some pictures showed a bit of wall or a prop. The zoom now stays centred. Pictures already taken that way (they are tiny files, under 20 KB) are deleted once on the first start and taken again
- **Fix: random whispers from people with nothing to do with you** (a Falkreath merchant, again and again). An NPC's own earlier whisper to you counted as "you whispered with them before", so whoever whispered once kept being picked. Only your own whispers count now; someone who only talked about you or whom you met is picked now and then, not every time
- **Fix: the menu's picture checker couldn't switch to another NPC.** The choice was reset right after the list closed
- **NSFW switch** (off by default): **NSFW (adult talk)** lets World chat swear, joke dirty and talk about adult subjects, each in their own way. While it is on, children leave the channel. Off, they keep to Skyrim's mild curses
- **Fairer likes, dislikes and hype.** Reactions came in waves and ordinary posts got liked and disliked for no reason: the reactions prompt asked every reader to react to a post or two, and the last ten posts were shown again every pass, so they kept collecting more. Now each pass judges only the posts written since the last one (a few earlier ones come along as context), most posts get nothing, a like needs a reason from who the reader is (funny, useful, kind, brave, good for their side), a dislike needs a concrete cause (an insult to them or their people, cruelty, a lie, undercutting their trade, spam), never just dullness, and each reaction comes with a short reason the log can show. A reader reacts to two posts at most, about one post in two or three gets anything, and the reactions come in one by one over the next minutes instead of all at once. Hype now follows a **love** (a rare, strong like) most of the time, and a plain like only now and then on a post many like
- **Emojis**: ❤️ and 🫡 first in the picker, more hearts (🤍 🤎 ❤️‍🔥 ❤️‍🩹 💖 💗 💞 💘 💝 ❣️), 🧂 for salty, 🧢 for cap, 🚩 🍿 ☕ 🗿 🫠 🥹 🥲 🤩 🤗 🤌 🫶 🤷 🤦 🙇 🫂 🤑 💸 📈 📉 and more; the World chat prompt knows a few of them too

### New in 1.11.0: reactions, hype, deeds, your panel and followers who see the chat

- **Fix: NPCs never messaged the world chat when asked.** The action was registered with a tag (`world_chat`), which SkyrimNet reads as one of its own tag groups; not finding it, it made the action ineligible for every actor (0 eligible on SkyrimNet's Actions page, "Tag 'world_chat' not found in ActionLibrary" in its log), so it never reached the dialogue model's list. It now has no tag. Ask Serana again
- **Reactions, as on Discord**: World posts carry likes (resonance, +1 renown to the writer), dislikes (dissonance, -1) and hype boosts under them, stacked with counts. Hover a post with the box open and click the face to react, or click a reaction to add yours; hover one to see who gave it. Every few minutes (sooner after you post) the people of the channel react too, through a short model turn (`oculory_world_reactions`) that reads the last posts and a dozen of them and says who likes or dislikes what, as each would
- **Hype**: each in-game day everyone is lent hype by their flare (50 without one, 100 at Kindled, up to 1200 at Et'Ada) to boost posts: Spark 10, Ember 20, Soul Gem 50, Tonal Bolt 100, Aetherium Star 200, Thu'um 500, each with its own symbol and an effect that grows with it. Ten hype make one renown for the writer. People boost posts they like, at most once a day each, more often the top posts
- **Renown no longer comes from posting**, being named, or news about you: only from reactions, hype and deeds, the same for you as for everyone. Your standing is now twice your level (it was four times), so you climb no faster than the NPCs
- **Deeds**: what you, your followers and the channel's people do near you is told as Network news with the renown it earned, and reactions to that news credit whom it is about: notable foes slain (a troll 4, a giant 6, a dragon priest 12, a bandit chief 3, a named enemy 5...; not dragons), quests finished (+5, +3 each for your party), places cleared (+3, +2 each), your dragon souls (+4). LLM-written news about someone credits them too
- **Lore**: the world knowledge now tells how the hum answers a voice: resonance, dissonance, hype and deeds make up renown
- **Your panel**: on the General and World tabs, a narrow panel at one end of the chat window (beside the text, never over it, open or closed) shows your avatar, your name in your flare, your tier and a bar to the next, the likes, dislikes and hype your posts got today and in all, your renown, your hype left today and your badges. Switches: **Your panel in the chat window** (on by default) and **Panel side** (right or left)
- **Cards on names**: with the box open, rest the pointer on a name in World and a card shows that person's avatar, name in flare, title and role, badge, tier, renown and the likes and hype their posts got
- **Avatars**: with Phantasm, a portrait of you and of each of the channel's people who comes near you, taken once (head and shoulders on a transparent ground) and kept in `Magelight/Oculory/avatars`; without one, a monogram in their colour. **Take the avatars again** in the menu
- **Followers see your world chat**: your posts and whispers, the answers to your posts, posts that name you, whispers to you and news about you go into your followers' recent events in SkyrimNet (theirs and yours only), gathered per exchange, so they know about it when you talk and may comment on their own. SkyrimNet's Events page has a row for it, **World chat seen**. Switch: **Followers see your world chat**
- **You are no longer the centre of the channel.** Nobody brings you up unless they answer a post of yours or you took part in something they heard of (news of your deeds, a finished quest). The prompt no longer tells the whole channel where you are: only your followers and those close by know, and the rest are told they don't, so no more "@Dragonborn be careful in Bleak Falls Barrow". A message that still names or @'s you in a turn that has nothing to do with you (new topics, the talk going on, a happening without you) is left out (logged), except from your followers. Quests you take up or move on are no longer told to the channel, only finished ones. Unasked whispers to you come only from someone with a reason (a follower, someone you whispered or wrote to, someone you met), never from a random person. Gods speak of your deeds no more than a third of the time when others did things too
- **More intense meme pictures**: 37 new memes (138 in all): rage, horror, disbelief, disgust and ugly-crying with the face filling the frame, the hardest side-eye and judging in profile, a maniac grin in firelight, a thousand-yard stare, a villain's smirk in shadow, and gestures: come at me, a fist pump, hands up, a contemptuous slow clap, waving for attention, a manic dance, a meltdown, arms flung to the sky, an accusing finger, doubled over. The catalog gets two camera keys, `turn` (degrees around them) and `zoom` (1 to 3 steps closer), used through Phantasm's view camera, and a `face` key for Phantasm 1.4.0's `face` hint: the face's own FaceGen morphs on top of the expression (brows, eyes up or shut, squints, an open mouth, the shout face), which 21 memes use; five are their face (an eye roll, a battle scream, a jaw on the floor, a wink, a long-suffering sigh) and are taken only with Phantasm 1.4.0. Phantasm 1.3.5 ignores the key and draws the expression alone. New memes go to NPCs with room left; **Take them all again** gives everyone a fresh draw. Not possible: a tongue out (no vanilla .tri has the morph) and finger signs (Skyrim has no such animations; a pose pack can be named with `file:`)
- **Pictures more often, and matching**: offered in 45% of turns (was 25%), twice as often when a follower writes (followers are offered all their pictures and are told they love posting them). The prompt now asks for the picture whose face and pose show the very feeling of the message, with a caption in the same tone, and words only when none matches
- **Posts come up in talk**: a chance (**Posts come up in talk**, 20%, at most one in 90 s) that a post by you or someone beside you is brought up out loud in ordinary dialogue: the poster mentions it to those around, or a follower or someone close by points out they saw it on their resonator (for your posts, with you). A SkyrimNet event type that makes the speaker talk at once and is never stored, and a prompt part in `user_final_instructions` that prints it. Needs SkyrimNet 1.5.0's plugin API 20
- **Menu pictures**: the previews in **Pictures of each NPC** are 224 px (were 128) and a click opens the picture at full size. New previews are made at 320 px
- **Fix: whispers were never remembered.** The lines were queued (moved out) before the memory was written from them, so every NPC whisper was remembered by nobody and yours read `I whispered back: ""`. The memory is now written first, and the log names who got it
- **Fix: names matched inside other words and names.** "delicious" and "Destruction" counted as naming Io, "Old Hroldan Inn" as naming Olda, and news about Fathis Indaryn was pinned on Indaryn. Names now match as whole words, a longer name is taken before a shorter one inside it, and a first name alone counts only when nobody else has it. This decides who answers, who a Prince speaks of, who gets renown and who has a reason to whisper
- **Fix: one-line turns answered with a page of World chat.** The last line of every request said "Write the next messages now", also for whispers, news, ads and divine turns that ask for exactly one line, and a whisper came back as 20 lines of `[Chat]`. Those turns now end with their own closing line (`Write Tuula's one whisper now ... This replaces the output format above`); the system block is unchanged, so the prompt cache stays warm
- **World chat's LLM row starts at temperature 1.0.** `settings/Oculory.yaml` seeds a new oculory_world_chat row with it again (1.7.0 had dropped the field); max tokens and the rest stay SkyrimNet's base config, and a row already saved keeps its own. When the row shows the signs of temperature 0 (the same ad dropped word for word three times, or a turn that times out), the log and the top of the menu's World chat section say once to set its temperature to about 1.0
- **Blue broadcasts from flare** now defaults to 1 (was 2): at 2, 8 ads in 9 went out as ordinary posts. A value you already saved stays
- **Menu**: switches for reactions, how often people react, NPC hype and deeds; your hype left today in the Flare section; the panel, its side, avatars and the followers' event
- The model's emojis: a proxy or provider dashboard shows the model's raw answer, where they still sit at the end; Oculory places them before posting (inside the sentence, beside what they stand for, or not at all), as the chat itself shows

### New in 1.10.0: badges, flare and names that keep their colour

- **Magelight UI only.** Oculory no longer uses PrismaUI: one UI mod to install. The page moved to `Magelight/Oculory/` (Magelight's own folder), and the meme pictures with it; pictures from 1.9.0 are copied over from the old folder on the first start. The **Drawn by** setting is gone. Delete the old `PrismaUI/views/Oculory` folder from Overwrite if you like
- **Badges**: like a Discord server tag, members of a guild, a court or an order carry its badge beside their name: an emblem (the order's sigil on a shaded plate in its colour: roundels for guilds, shields for holds and armies, lozenges for the great families, hexagons for orders, sunbursts for the gods) and a short tag (COMP, CoW, WHRN, SONS, LGN, TG, DB...) in a softly glowing frame, centred on the line. 25 guilds, orders and families, the nine holds' courts, the Princes and the Nine. They come from the NPC's factions, their role and a list of notable members; yours from the factions you join. The Thieves Guild and the Dark Brotherhood show theirs only to fellow members. Switch: **Badges**
- **Flare**: earned, never bought, in **ten tiers with titles**: Kindled, Burnished, Resonant, Harmonic, Crowned, Aetherium, Heartsung, Mythic, Ascendant and Et'Ada. Like Discord's Nitro display name styles, a tier shows as an effect and not as a colour (the name keeps its own): a mark before the name that evolves like the Nitro badge (an ember, a bronze disc, a tuning fork, twin rings, a crown, an Aetherium crystal, a heart-gem, a star-gem, a winged sun, a prismatic star at each side), an effect on the letters (warm glow, bronze toon edge, silver neon, embossed gold, gold neon, cyan neon, ember heartbeat, violet-gold glow, white-gold aura, prism aura) and from Aetherium on a nameplate behind the name (Aetherium, ember, starry, moving rays, moving prism). Standing sets where one starts: jarls Crowned, Ulfric and Elisif Aetherium, the Emperor and living legends Heartsung, demigods (Alduin, Tsun) Mythic, the Divines and Princes Ascendant, and Akatosh, Hermaeus Mora, Molag Bal, Mehrunes Dagon and Sheogorath Et'Ada. Renown in the hum (posting, being named, news, a god speaking of you, and your quests and dragon souls) climbs from there; mortals stop at Mythic. The Network says in yellow when a flare rises. Kept with each save; the prompt knows whose flare burns. From Resonant on, ten Dwemer glyphs wake that only their owner can send; yours are in the emoji picker's new **Flare** tab
- **Blue broadcasts take a flare**: an ad (merchant, trainer, service, quest giver) rings out in the announcement blue only from someone whose flare is at least Burnished (**Blue broadcasts from flare**, 0 to 10); below it the same post goes out as an ordinary one. Network news still rolls for everyone. Each ad adds to its writer's renown, so a merchant who keeps advertising earns the blue in time
- **Effect choices per tier**, like picking an effect on Discord: two plain styles up to Harmonic, then three moving ones from Crowned on, fancier the higher: shines, glints, sparks, Aetherium motes, rising embers and wildfire, lightning arcs (static at Aetherium, a violet storm at Mythic, a golden storm at Ascendant, a tempest at Et'Ada), falling stars, comets circling the name and a halo. NPCs get one at random, kept for good; you pick yours (**Your effect**) in the menu
- **In the menu**: a **Flare** section (your tier and a bar to the next, the ten tiers with who starts where, the most renowned) and a **Badges** section; the list under **Who is in it** now shows each NPC's flare and badge, sortable and searchable
- **The lore** (world knowledge and prompt) now tells how orders tune their sigil into members' resonators, and how the lattice tunes itself to the voices it carries, so renown makes a name burn brighter through the ten degrees
- **Names keep their colour for good**, saved in `SKSE/Plugins/Oculory/people.json` and used for the name, @mentions and the name menu in every save and version (edit a `color` there to change one)
- **Emojis where people put them.** In 1.9.0, every emoji the model wrote was still at the end of the message, mostly in pairs. The plugin now places them itself: about one message in three keeps one; an emoji of a thing goes after the sentence or word that names it ("WTS Block training 🛡️ 500 gold"), and one that stands for nothing in the message is dropped; a reaction goes before the message or after the sentence it reacts to, and at the end only now and then, never twice in a row; news has none
- **Fix: asking someone to message the chat never worked.** The action was registered as `Oculory_WorldChat` with no event types and never reached the dialogue model's list (in 1.9.0's logs the list had 166 actions, not this one). It is now **message world chat** (`MessageWorldChat`), offered on dialogue like SkyrimNet's own "deliver message". Needs SkyrimNet's actions on
- **Pictures of each NPC** in the menu: pick someone to see their meme pictures with their descriptions, delete one, or have theirs taken again. New pictures also get a small PNG copy for the menu (`pictures/thumbs`)
- Pictures: Phantasm's list of an NPC's idles fills in over the view's first frames, so it is now asked for a few times and the longest answer is used (1.9.0 often got 1 idle and skipped most poses). A picture whose file is gone shows "[picture missing]" and its caption as text instead of over the next lines

### New in 1.9.0: meme pictures

- **NPCs post meme pictures of themselves**, taken with [Phantasm](https://www.nexusmods.com/skyrimspecialedition/mods/197470) (optional). People of the channel who come near you get up to 12 pictures each (**Pictures each**), picked at random from a catalog of about 100 memes: a pose from their own idles (slow clap, wave, salute, dance, laugh, point, drink, lute, kneel, cower...), an expression (smug, dead inside, shocked, side-eye, disgusted, rage, terrified...), a light and a close-up or the whole figure. Phantasm draws them in its own studio, one at a time, without touching the NPC in the world; each is saved as a JPEG in the page's folder with a description of what it shows
- **Posted from anywhere**: in about a quarter of turns (**Offered in**) the turn's writers are told which of their pictures they could post, and one may post one that fits, with a caption of their own. In the box: the name, then the picture with the caption in meme letters; click it to see it large. An NPC far away posts theirs all the same. A picture is not posted twice by its owner within 40 lines, and the model, the memories and the chat history read a posted picture as what it shows
- The catalog is `SKSE/Plugins/Oculory/memes.json` and can be edited (poses by words in idle names or an animation file, expressions, lights, descriptions). **Take them all again** retakes everyone's pictures (after new outfits, say). Without Phantasm no pictures are taken; saved ones are still posted

### New in 1.8.3

- **Fix: world knowledge added again on every load.** SkyrimNet lists world knowledge in its own order, up to the count asked for; with a big knowledge pack installed, World chat's two entries were past the first 1000, so Oculory never saw them, added them again on every load (twice since 1.8.2's second look) and NPC prompts carried many copies. It now asks for all of them, removes every extra copy on the next load (logged as "old or extra world knowledge ... removed"), and before adding checks what NPCs actually get, so it adds none while copies are there
- **The world chat is common knowledge**: the world knowledge and the lore no longer say common folk only know it as a rumour. Everyone knows it, anyone can join, and resonators are common, copied by smiths and sold by merchants. Who writes in it is still the people in the channel; NPCs are not told that
- **Ask someone to message the chat**: tell Serana to ask her mother how she is doing in the Soul Cairn, and she whispers to Valerica, who answers a little later. SkyrimNet's action list gets Oculory_WorldChat (post in World, or whisper one person, wherever they are); the dialogue model writes the message. Switch: **They message the chat when asked** (on; needs SkyrimNet's actions on). Whispers you asked for always show

- **NPC whispers.** NPCs now whisper to you unasked now and then (**NPCs whisper to you**, on by default): a tip, a warning, an offer, gossip, a favour, mostly from someone with a reason (a follower, someone you whispered with or wrote to, someone who talked about you, someone you met). Answer with Shift+click on the name or /r. With **See NPCs whisper to each other** (off by default) two NPCs whisper to each other, one of the last to write in World and someone they spoke of, shown a little faded as "[A] whispers to [B]: ...". **A whisper about every** 6 minutes; with both on, half go to you. Whispers become memories of those who whispered

- **Random intervals, for answers too.** 1.8.2 spread new topics at random but posted answers at a near-fixed 8-second beat. Now every turn's messages come at random intervals that add up to the time until the next turn of their kind: new topics over the conversation timer, answers over the answers' own timer. The slider is now **Answers come over** (default 45 seconds, 0 = as soon as written): one answer turn's messages are spread over it at random (the first soon when it answers you), and more answers may follow after it. It replaces 1.8.2's "Answers, one about every"
- **Your message goes first**: it no longer waits for answers still being posted
- **Followers know they are with you**: each turn is told who travels with you (your followers, keeping the role they are known by, as "travels with you as a follower; housecarl of Whiterun") and the named people close by. Followers write as companions on the road with you and each other, not as strangers far apart ("@Lydia be careful out there" while standing next to her)
- **No more stale answers**: the log showed turns started within 3 seconds of the previous answer getting that answer back word for word (an ad's text handed to the news, a Prince's turn and an idle turn in a row). Automatic turns now start at least 10 seconds after the last answer (yours 5), and a repeated answer that still slips through is set aside and its turn tried again (see below)
- Job titles from mods ("Barkeep", "Innkeeper"...) no longer chat as if they were names

- **Emojis for emphasis, not decoration.** The prompt no longer says "they use emojis often": an emoji now stands by the word or feeling it stresses, at the start, in the middle or after a punchline, and most messages have none. As a backstop, two messages in a row never both end with emojis (the second loses them), and a pair of different emojis at the end keeps only the first. A message of emojis alone, or a few words and an emoji, stays as written
- **Announcements in blue**: the Network's [News] and the ads and requests ([Trade], [LFM], [LFG] from merchants, trainers, services and quest givers) are blue, tag and text, the name keeping its colour. Channel notices ("X left the channel.") stay system yellow, Hardcore deaths red. Hashtags move from blue to lilac
- **News sooner**: the first news comes 2 to 4 minutes after loading (was 3 to 7), and changing a timer in the menu never puts the next post later than it already was (turning the news down from 8 to 2 minutes used to restart the wait)
- **Lost turns tried again**: twice a turn got the previous turn's answer back word for word in under a second (an ad's text handed to the news or idle turn right after it), so the news or the new topic was lost. Such an answer is now set aside and the turn tried again in about half a minute (at most twice in a row)

### New in 1.8.2: pacing

- **New topics no longer arrive all at once.** An idle turn's posts are now separate topics from different people, and they appear at random moments spread over the time until the next idle turn (about 5 minutes by default), so the channel trickles instead of bursting. Nothing waits for them
- **Answers have their own clock**, apart from the topic timer: answers to you, to a subject or to someone called out by @name come about 8 seconds apart (new slider **Answers, one about every**; 0 = as soon as written). Each new topic gets its own chance of an answer (the "Conversations go on" chance; news and a Prince's word 70%; calling someone out 80%)
- While the game is paused, waiting posts wait too

### Also in 1.8.2

- **Titles before names**, as WoW shows them: [Jarl Balgruuf the Greater], [Arch-Mage Savos Aren], [Harbinger Kodlak Whitemane], [Steward Proventus Avenicci], [Housecarl Lydia], [Lord Harkon]. On by default (**Titles before names** under Who is in it). Clicking a name still gives @ and the name alone
- **Emoji button** at the end of the input: opens a panel upwards with Skyrim's own drawings, Faces, Hands and Things. Click to put one at the caret, Shift+click to pick several
- **@mentions** now use the same font as the names in brackets, in that person's colour, in bold
- **@ the one you answer**: the prompt now says @Name means "I am talking to you", so an answer @'s the one who wrote what it answers, not the person it is about, and most messages need no @. Answers in a row that all start with the same @Name keep it only on the first (seen when everyone answering a joke about Balgruuf @'d Balgruuf)
- **Selling in the right channel**: a message that starts with WTS, WTB or WTT, or says WTS/WTB in capitals, goes in [Trade] even when the model tagged it [Chat]; one starting with LFM (or LF2M...) goes in [LFM] and LFG in [LFG]. The prompt now says selling and buying is always [Trade], and no longer invites the "take it to [Trade]" joke that made models post ads in [Chat] on purpose
- **Fix**: World chat's two world knowledge entries could be added again on each load, so NPC prompts carried them twice. SkyrimNet restores its saved entries after Oculory first looks, so Oculory now looks again about a minute after loading and removes any copy

### New in 1.8.1

- **The roster in the in-game menu is part of the page again**: the whole list, as long as it is, scrolls with the menu instead of sitting in its own small scroll box. Search, filters and sorting stay
- The filters, the Group column and the Remove/Restore buttons are now sized to their text, so nothing is cut off at bigger font sizes ("In the channe", "Remov")
- **@mentions**: click a name to put `@Name ` in your line and answer that person in public (the box switches to World); Shift+click now whispers, right-click still opens the name menu. NPCs answer each other the same way (`@Ulfric Stormcloak ...`), and whoever is mentioned is picked to answer. Mentions show in that person's name colour
- **Hashtags** (new switch, on): now and then a hashtag meme made up for the moment, like `#ulfricsucks` or `#sweetrollgate`, shown in blue
- **Fix**: the "Gods and Princes comment on mortals" and "Ads and requests" sliders moved together (both are labelled "One about every", and the menu took the label as the widget's identity). Every setting's widget now goes by its setting instead

### New in 1.8.0: who writes, Network news, gods on mortals, Hardcore deaths

Tuned with about 1,000 test replies from Gemma 4 31B and 26B (four rounds of the same channel moments, the old prompt against the new):

- **Oculory now picks who writes each turn**, as many as the line limit: whoever your line or the event names, or whoever the last line addresses, then people who have not written lately, from the whole channel (the Princes and the Divines seldom). The model kept the same few people talking (26B let the busiest three carry on in over half its lines) and kept bringing in the famous names with their catchphrases (31B had Nazeem ask about the Cloud District in about one line in five). With the picks: no more same three, catchphrases down from about one line in five to about one in a hundred, and only the picked people wrote in nearly every test reply. Their SkyrimNet speech styles now go with the prompt
- **Prompt tuning**: famous lines kept rare, no slang word twice in one answer, a reply takes the chat type of the message it answers (31B: 83% to 95% right), quest requests under 25 words, and a whisper answer with nothing in front of the name. A "[Whisper]" tag some models put there is now taken off instead of the line being dropped
- **Network news** (new, on, about every 8 minutes): the Network itself posts harmless gossip about two people in the channel, in orange: `[News] Maven Black-Briar was served watered-down mead at the Bee and Barb, and she is furious!` Those it names answer first
- **Gods and Princes comment on mortals** (new, on, about every 15 minutes): a Daedric Prince or a Divine speaks of one mortal, true to their sphere: you, for a recent quest or dragon soul, or someone the news or the happenings named
- **Deaths are now a switch, off by default** (they are spoilers): off, a member who dies only "left the channel" and nobody talks of it. On, deaths are announced the WoW Hardcore way, in red, with level, race and occupation: `[Hardcore] Nazeem the level 9 Redguard Merchant has been slain by Uthgerd the Unbroken in Whiterun!`, and talked about
- **Switches for your quests and dragon souls** (both on)
- **Fix**: someone who just died could be picked to write about their own death

### New in 1.7.0: chat types, a fuller channel, no repeats

- **Chat types inside World**: everything is still one World channel, but every message carries the type of its subject, as in WoW: **[Chat]** for talk, **[Trade]** for buying, selling and services, **[LFM]** for recruiting and asking around, **[LFG]** for those looking to join, **[Defense]** for attacks and threats, **[Guild]** for guilds recruiting. Lines read `[Trade] [Name]: text`. The prompt tells everyone to use the type that fits; merchants and services post in [Trade], swords for hire in [LFG], quest givers in [LFM]. You pick yours with `/1` to `/6` (or `/chat`, `/trade`, `/lfm`, `/lfg`, `/defense`, `/guild`); alone they switch the box to that type
- **No more repeats**: the model sometimes posted an earlier message again word for word. Now the history goes to it numbered as already posted, with who has talked most lately; the prompt asks for something new in every message and for subjects to be dropped after a few exchanges (after two follow-ups in a row someone starts something new). And the plugin drops any message that repeats one of the last 80, word for word or nearly, before it is posted
- **Slang for emphasis**: slang no longer gets tacked onto every line. Most messages carry one slang word or none, nobody ends every message with the same tag (lol, fr fr), and the stiff and proud use little. Many more words to pick from: poggers, sadge, copium, hopium, kekw, monkaS, pepega, skill issue, git gud, touch grass... and for brainrot aura, cooked, chopped, rent free, ate and left no crumbs, pookie...
- **Text faces**: new switch **Text faces** for ¯\_(ツ)_/¯, (╯°□°)╯︵ ┻━┻, ( ͡° ͜ʖ ͡°), ಠ_ಠ, (づ｡◕‿‿◕｡)づ, o7 and other kaomoji (on by default)
- **16 more Skyrim emojis**: :chicken: :bucket: :cabbage: :lute: :crown: :wabbajack: :mammoth: :giant: :draugr: :wolf: :fang: :moons: :potion: :lockpick: :sword: :bow:, plus a longer list of ordinary ones
- **A much fuller channel** (it was about 100 people):
  - **Notable townsfolk**: housecarls, the great families' kin, smiths, innkeepers, bards and the people Skyrim's stories keep coming back to (Lydia, Nazeem, Ysolda, Belethor, Mjoll, Erandur, Uthgerd, Viola Giordano...)
  - **More guild and faction members**: the Companions, the College's masters and apprentices, the Thieves Guild, the Dark Brotherhood, the Bards College's teachers, the Greybeards, the Dawnguard, the Volkihar court, Raven Rock
  - **Merchants, trainers and services of your hold** (or of all Skyrim, or none): they change as you travel
  - **Quest givers of your hold** while their quest is not begun
  - Characters the game does not mark as unique (Odahviing, Harkon, the Night Mother...) are now found too
- **The roster in the in-game menu** is a table with a search box, filters by group and by status (in the channel, taken out or ignored, dead) and sorting by any column; Remove and Restore on each row
- **Editable prompt**: the World chat prompt is now in parts, one file each, so each can be opened, edited and restored to the default on SkyrimNet's **Prompts** page (**submodules > oculory_world**). SkyrimNet's plugin settings page can only hold single-line values, so it now just points there
- **The LLM fields are gone from Settings > Plugins > Oculory.** Set World chat's model, temperature and the rest on its row, `oculory_world_chat`, on the **AI > LLMs** page. The old Temperature field's 0 was sent as a temperature of 0, which makes the chat repeat itself; if the row has no temperature of its own, give it one (about 0.9 to 1.1)
- **Big channels stay cheap**: the model gets a sample of the channel ("People named in a prompt", 80 by default) that stays the same for a quarter of an hour so a server's prompt cache keeps it, plus whoever is part of the talk
- **Special characters**: names, places and items now keep their apostrophes, accents and umlauts (Arcadia's Cauldron, not Arcadia�s Cauldron); item names lose mod sorting tags such as `[IW]`
- **The World tab uses the box's full width** again outside Split
- **Lighter on other prompts**: the "everyone knows the network exists" world knowledge entry is shorter, and a duplicate copy that could appear in NPC prompts is removed; the lore entry now only comes up when a conversation touches on it instead of being in every NPC prompt

### New in 1.6.0: services and quest givers

- **Services advertise in World chat**:
  - bards (Sven, Mikael, Lisette, Karita, Lurbuk, Talsgar) offering songs at their inn
  - every innkeeper: rooms for 10 gold a night
  - carriage drivers' rides
  - stable masters' horses for 1000 gold
  - the boat to Solstheim for 250 gold
  - swords for hire for 500 gold, unless already following you
  - stewards' houses until the house is yours
  - Maramal's Amulets of Mara and weddings
  - fences (any vendor that buys stolen goods)
  - mill owners buying firewood
- **Quest givers ask for help**: people of the hold you are in who have a quest you have not begun ("some lowlife broke into the Riverwood Trader and took our golden claw..."). They come from SkyrimNet's quest leads: their dialogue as the game would offer it now, so done, begun or no longer available quests are not announced; main quests are left out. Each quest at most twice a save, and the count is kept in your save. Needs SkyrimNet's Dialogue Actions on
- Settings: **Ads and requests** (One about every, default 6 minutes) with switches for **Merchants and trainers**, **Services** and **Quest givers**
- **SkyrimNet 1.5.0-rc1**: checked; nothing changes for Oculory. The plugin API headers are updated to its v22 (no calls changed), and World chat's prompt and LLM row work as before

### New in 1.5.0: merchants and trainers advertise

- **WTS ads in World chat**: Skyrim's merchants advertise an item from their actual stock at its value (`[Lucan Valerius]: WTS Steel Battleaxe for 150 gold! ...`), and trainers their skill and level (`[Faendal]: Adept level Archery for reasonable fees in Riverwood!`). Every unique NPC with a vendor faction and a merchant chest can advertise, and every NPC whose class trains a skill. The merchant chest is read as SeverActions and SkyrimNet read it, and one of the ten most valuable items is picked
- The model writes each ad in the trader's voice and the chosen chat style; when it gets the item, the price or the skill wrong, a plain ad is posted instead
- Nobody dead or ignored advertises, and nobody twice in a row. Whisper a trader to talk to them; recent traders are in the name menu (Who Is, Ignore)
- Settings in SKSE Menu Framework > Oculory > World chat: **Merchants and trainers advertise** and **An ad about every** (default 6 minutes, 0 = never)

### New in 1.4.0: WoW chat

- **Whispers**, as in WoW: `/w Name text` (or `/whisper`, `/t`, `/tell`; a first name or the start of a name is enough, Tab completes it) whispers to one person, who answers privately in a line or two. `To [Name]: text` and `[Name] whispers: text` in WoW's whisper pink. The box stays on "Tell Name:" so you can go on, and `/r` answers whoever whispered last. Anyone can be whispered; the dead get "No player named ... is currently playing". Whispers stay out of World chat, and each one becomes a SkyrimNet memory for the one you whispered (with "They remember the chat" on). **`/w` now whispers** (as in WoW): write in World chat with `/1` or `/world`
- **Clickable names**: click a name in World chat, a whisper or an NPC line to whisper them; right-click it (or Shift+click) for WoW's name menu: Whisper, Who Is, Mention, Ignore / Unignore. `/who Name` too
- **WoW's chat colours for every line**: NPC speech in NPC-say yellow, your lines white, narration in emote orange, thoughts in NPC-whisper pink, notifications and the box's own lines in system yellow, skill gains blue, items in loot green, World chat peach, whispers pink. **Colours** on the gear page switches back to SkyrimNet's
- **A lore reason that needs no quest**: World chat now runs on the Dwemer machinery beneath Skyrim. Blackreach and the old tonal works never stopped humming, and Dwemer resonators from the ruins send words through that hum. It is there from the start of a new game. The world knowledge entry updates itself on the next load
- The page gets the channel's list from the plugin (for the name menu, `/who` and Tab completion)

### New in 1.3.1: World chat's own LLM row

- **World chat runs on its own row on SkyrimNet's AI > LLMs page**, `oculory_world_chat`. Give it its own model, provider, temperature, token limit, timeout and other settings, apart from NPC dialogue. Until the row has settings of its own it starts from **Settings > Plugins > Oculory** (empty or 0 = SkyrimNet's base config). The Advanced field in SKSE Menu Framework > Oculory > World chat can still point it at another row
- **Better for prompt caching**: the system message now changes only with the settings and who is in the channel; the speech styles of the people in focus moved to the user message with everything else that changes every turn
- The Oculory.log line for each turn names the LLM row it used

### New in 1.3.0: World chat

- **A World channel in the box**, like a World of Warcraft world chat. Jarls and their courts, guild and faction leaders, main quest and DLC figures (Alduin, Paarthurnax, Miraak, Harkon, Valerica, Serana...), the Daedric Princes and the Divines, your followers and the unique NPCs you have talked to write short lines, banter, gossip, boast, trade and feud with each other
- **They react to the world**: quests you take up, move on or end, notable deaths and dragon souls get talked about by those they concern. They answer you when you write, start topics on their own every few minutes, and keep conversations going
- **Join in** with `/1` in front of a line, the new **World** tab, or by clicking the channel name left of the input. Lines read `[World] [Name]: text` (since 1.7.0 `[Chat] [Name]: text` and the other chat types), names in WoW class colours, the Princes and Divines in legendary orange. Your followers read the channel and take part
- **How they write**: switches for WoW chat speak (lol, gg, glhf, nm, brb, wts, lfg...), Brainrot (skibidi, rizz, gigachad, no cap, fr fr...), both or neither, and emojis, including sixteen Skyrim emojis the box draws (:sweetroll:, :fusrodah:, :arrowknee:, :mudcrab:, :skooma:, :elderscroll:...)
- **The network in the world**: switches for SkyrimNet memories of each conversation (for those who wrote and your followers), for every NPC knowing the network exists (SkyrimNet world knowledge), and for a lore reason for it (the Tonal Lattice: Dwemer resonance stones woken by Calcelmo and the College after the Eye of Magnus)
- **Settings** in SKSE Menu Framework's menu, **Oculory > World chat**: how often they start topics, answering you, reacting to events and its cooldown, how likely conversations go on, messages per turn, languages, emojis, the network switches, who is in the channel (groups on or off, add the NPC under your crosshair or any name, take out and restore), and the SkyrimNet LLM variant
- The chat, recent events, the NPCs you have met and who has died are kept in your save. Each turn is one LLM call through SkyrimNet; the prompt is a SkyrimNet plugin bundle in the mod (`SKSE/Plugins/SkyrimNet/external/community.oculory/`)

### New in 1.2.5: other UI over the box

- **New setting "Let other UI draw over the box"** (`othersOnTop`, on by default, in SKSE Menu Framework's menu). Other mods' Magelight and PrismaUI pages are drawn over the box, and the box steps aside while another mod's menu (a SkyUI or UIExtensions menu, a mod's own menu, a message box), a SKSE Menu Framework window or another mod's page that takes input is open. Game menus and ImGui windows are drawn before Magelight's and PrismaUI's pages, so stepping aside is the only way they can be seen. The dialogue menu and HUD menus such as QuickLoot and TrueHUD never move it; the vanilla full-screen menus still follow "Hide in menus"

### New in 1.2.4: in-game settings menu, steady camera while typing

- **Settings in SKSE Menu Framework's menu** (when that mod, Nexus 120352, is installed): open its menu and pick Oculory > Settings. Every setting that was only in the file is there: the open key (press the new key), pausing, closing after sending, your voice, ranges, what the box captures, history, the UI host and the log level. Each change is saved at once and works at once (the UI host after a restart). Without SKSE Menu Framework nothing changes
- **The camera no longer starts circling while you type.** With the game running while the box has input, the game's idle camera (auto-vanity) took over after a while, since it saw no input from you. The box now holds it off while it is open and starts the idle countdown over when it closes

### New in 1.2.3: settings survive updates

- Settings now live in `SKSE/Plugins/Oculory_Settings.json`, which the zip no longer ships. The plugin creates it, so MO2 puts it in Overwrite and updating, reinstalling or removing Oculory no longer resets your layout, filters and options
- On the first start of 1.2.3 your current settings from the old `Oculory.json` are taken over, so nothing has to be set again. The old file is left alone and no longer used

### New in 1.2.2: SNSextras

- While the SNSextras page is open (its settings, or adjusting an NPC's hair), the box is hidden, and it comes back when the page closes. Needs SNSextras 1.5.4 or later; nothing changes without it

### New in 1.2.1: Ultimate Immersion Toggle

- With Ultimate Immersion Toggle installed, the box hides while its hotkey has the UI hidden (setting: Hide with Ultimate Immersion Toggle, on by default). Enter still opens the box to type; it hides again when closed

### New in 1.2.0: emojis

- Chat lines start with an emoji for their type (spoken, you, game dialogue, thought, narration, ambient, notification, system)
- SkyrimNet's emotion tags show as emojis (🤔 contemplation, 😠 anger, 😊 contentment, ...), and its voice and sound tags too (🤫 whispering, 😂 laughter, 😔 sigh, ...)
- One switch per element on the settings page; switched-off tags show their text again
- FMR report: emojis for states, father, insemination, egg timer, distance and potions, with a Labels setting (Text, Emoji or Both)

### New in 1.1.0: Fertility Mode Reloaded

- With FMR installed, the header has **General**, **FMR** and **Split** tabs
- The FMR tab reads FMR's tracking data every 2 seconds and lists the women it tracks, ranked pregnant > ovulating > ovulating soon > nearby > the rest, with a colour and symbol per rank and the father or inseminator under each name
- Entries stack in columns that multiply as the box gets wider, and the list scrolls
- Split shows the chat and the report side by side; drag the glowing divider to resize them, and click ⇄ on it to swap sides
- Text settings per tab and per Split half, backdrop per tab, and an FMR tracking toggle (on when FMR is detected)
- 1.1.2: "Ovulates today" on the ovulation day (FMR releases the egg at its next hourly check), the egg's remaining life while ovulating, and "Egg expired" / "No ovulation this cycle" afterwards; a just-released egg is no longer shown as none

SkyrimNet's own chat commands (`^`, `&`, `/think` and so on) are not available here, because SkyrimNet has no public call for submitting a line through its own chat. Its own chat hotkey still works for those.

Settings are in `SKSE/Plugins/Oculory_Settings.json` (MO2: Overwrite), and the log is in `Documents\My Games\Skyrim Special Edition\SKSE\Oculory.log`. See `Oculory-README.md` in the download for every setting.
