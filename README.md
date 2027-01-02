# Oculory

A chat window for SkyrimNet that stays on screen. It shows SkyrimNet's lines, the game's own subtitles and corner notifications, and you can type to SkyrimNet from it. It also carries **World chat**: Skyrim's notable people talking in a World of Warcraft style world channel that you can join. Press Enter to type, drag the title bar to move it, and drag any edge or corner to resize it. It draws through Magelight UI, or through PrismaUI with the PrismaUI download (2.0.6).

Since 2.0.0 it also has a browser, **Oculory** (Shift + Enter, or the eye button in the box's header): Skyrim.net's news, World chat in a big window, SkyBook (the people of the channel, their posts, pictures, standing, groups and shops) and SkyTube. Oculory was called **SNChatbox** before 2.0.0; see [Coming from SNChatbox](#coming-from-snchatbox).

With Magelight, the box you see while playing is a click-through HUD view that holds no menu open, so other UI mods (QuickLoot and the like), Escape and the Journal behave exactly as without it. The interactive view is shown only between Enter and sending or Escape.

## Requirements

- SKSE and Address Library
- Optional since 2.1.4: SkyrimNet (built against its plugin API v22, works with 1.4.2; its lines need API v5 or later, World chat API v8 or later, quest givers v19). Oculory finds it when the game starts and turns its SkyrimNet parts on by itself (World chat's writers, recall and who knows whom in talks, events in its history, keeping in step with it); without it they are greyed out in the menu and the rest goes on: the chatbox with the game's subtitles and notifications, pictures, the Sandbox, live screens, SkyBook with friends, who knows whom, playthroughs and their saves
- Magelight UI 0.30.1 or later (2.0.6 to 2.1.1 also had a PrismaUI download; it is not made for now)
- Optional: SKSE Menu Framework (Nexus 120352), for the settings in its in-game menu
- Optional: ReShade with add-on support (6.0 or later), to keep a preset's depth of field out of NPCs' pictures
- Optional: EnaPoser (Nexus 123007) or other Poser Hotkeys pose packs for selfie poses (EnaPoser also for its photo and phone poses and its phone); a Poser Hotkeys Plus face pack such as Nuance (Nexus 101948) for selfie faces; powerofthree's Photo Mode (Nexus 91701) to post its photos

Disable the old **ChatBox** mod. It also opens on Enter, and both would try to take the key.

## Install

Install `Oculory-v*.zip` with MO2 like any other mod. 2.0.6 to 2.1.1 also had a PrismaUI download
(`Oculory-PrismaUI-v*.zip`, the page in `PrismaUI/views/Oculory/`); it is not made for now. The plugin still draws
through whichever framework's page is installed (Chatbox > Advanced > **Drawn by** can choose instead, from the next
start). The pictures and avatars live beside the page. The download contains:

```
SKSE/Plugins/Oculory.dll
Magelight/Oculory/index.html         the chat window, in Magelight UI's own folder
Magelight/Oculory/browser.html       Oculory, the browser (2.0.0)
SKSE/Plugins/Oculory/OculoryNR.dll   Oculory's own DLSS neural rendering for its pictures (2.0.8, off by default), with its licences
SKSE/Plugins/SkyrimNet/external/community.oculory/    World chat's SkyrimNet prompt and LLM row (a SkyrimNet plugin bundle)
```

Settings are kept in `SKSE/Plugins/Oculory_Settings.json`. The zip does not contain that file: the plugin creates it on the first start, so under MO2 it lands in **Overwrite** (or in whichever mod you move it to) and survives updating, reinstalling or removing Oculory. Versions before 1.2.3 kept the settings in `Oculory.json` inside the mod's own folder, so every update replaced them; if `Oculory_Settings.json` does not exist yet, those settings are taken over once.

## Coming from SNChatbox

2.0.0 renames SNChatbox to Oculory: `Oculory.dll`, `Magelight/Oculory`, `SKSE/Plugins/Oculory`, and the SkyrimNet bundle `community.oculory`.

- **Disable or remove the SNChatbox mod** before enabling Oculory. If both are loaded, Oculory says so in the box and in its log, because both would open on Enter and both would run World chat.
- **Your settings, pictures, avatars, selfies and screenshots are copied over once**, on the first start: `SNChatbox_Settings.json` becomes `Oculory_Settings.json`, and the pictures, avatars and shots folders are copied into Oculory's. Nothing of SNChatbox's is changed or deleted. `SKSE/Plugins/Oculory/migrated.json` marks it done.
- **Saves keep their World chat** (the log, reactions, renown, the roster's changes): the save data's tag is the same.
- **SkyrimNet's LLM row is now `oculory_network`** (2.0.8; it was `oculory_world_chat` in 2.0.0 to 2.0.7 and `snchatbox_world_chat` before). SkyrimNet keeps row settings by name, so set the model for the new row again in SkyrimNet's LLM settings.

## Oculory, the browser (2.0.0)

A window of its own with tabs, an address bar, back and forward. Open it with **Shift + Enter** (the box's open key with a modifier: Shift, Ctrl, Alt or off, in the SKSE menu under Chatbox > Opening) or the eye button in the box's header. Escape, the same key, or its X close it. Shift + `~` was the first idea, but `~` opens the console whatever else is held.

- **The window:** drag the title bar, resize from any edge or corner, double-click the title bar (or ⛶) for full screen, and set its text size (70 to 160%) on its settings page. Each site is dark or light. Its place, size, text size, looks and open tabs are kept between games (in `Oculory_Settings.json`, `obPage`).
- **Skyrim.net:** the network's news, the picture everyone is talking about, the posts with the most reactions, the most renowned people, and your own standing.
- **World chat:** the channel itself, with its chat types as channels (World, Chat, Trade, LFM, LFG, Defense, Guild, News), pictures, captions, reactions and comments, who is in it, and a line to write in with its chat type.
- **SkyBook:** a feed of the posts with pictures (or everything), with reactions (and hype), comments and a line to post to World. Profiles: the flare tier, badges, renown and standing, what they received today, their pictures (Phantasm's portraits, their photos, what their eyes caught) and selfies, their posts in World and what they wrote before (from the save), and for merchants a **Shop**: the most valuable things in their merchant chest, each drawn on its own by Phantasm the first time it is shown (kept as `pictures/shop_<form id>.png`), on a counter, slab, cloth or tray of your choice. **People** lists the whole channel (searchable); **Groups** gathers members by faction badge and by how they came into the channel.
- **SkyTube:** shorts, once people film them.
- Everything in it comes from the game: the same chat lines, roster, flare, badges and reactions as the box. Pausing the game while it is open is a setting (off: posts keep coming in).

## Parties and faction chat (2.0.0)

As in World of Warcraft. Settings: SKSE menu > World chat > **Parties**.

- **Your party** is you and your followers, always: followers join it on their own, whatever the size limit. Others join by invitation: right-click a name and **Invite**, or `/invite Name`. The one you invite answers in character (the LLM decides as them). An NPC who joins becomes a **SeverActions tag-along** (its casual follow, not a companion) and turns up beside you at the next load screen or rest if they are not about. **Remove from Party** (or `/kick Name`) and `/leave` end that follow. Without SeverActions they join the party but do not follow.
- **Invites to you** (**NPCs invite you**, on): a dialog in the middle of the screen with its own chime: "<name> invites you to join a group", or, when you already have a party, "<name> tried to invite you to a group. Do you want to invite them to your group?". Press Enter to answer with the mouse, or type `/accept` or `/decline`; it runs out after 60 seconds. The dialog and the chime are Oculory's own, drawn in that style (no Blizzard art or sound is used; put any sound of your own at `Sound/FX/Oculory/party_invite.wav` to replace the chime).
- **NPC parties** (**NPCs invite each other**, on): NPCs form parties of their own for company and talk. Nobody moves in the world for them. **See other parties' chat** and **See invites between others** (both off) show their chat and their invites (who invites whom, the answer, how many are in the party) to you.
- **Size:** **Your party at most** and **An NPC party at most** (5 each). If your party is already bigger (you had more followers when you installed Oculory), it stays whole: your card in the box shows a warning and offers to raise the limit to your party's size, and no one more can be invited until then. Recruiting followers through other mods is never blocked.
- **Names:** `/pname Name` names your party (NPCs name theirs); `/ppublic on` shows a named party's name beside its members' names everywhere, like a WoW guild tag (`/ppublic off` hides it).
- **Party chat:** the **Party** tab, or `/p`, `/party`, `/partychat`. Your party talks among itself now and then (**Party chat every**, 6 minutes) and answers you there.
- **Faction chat:** the **Faction** tab, second after World, or `/f`, `/faction`, `/factionchat`. The people of each faction you belong to (by badge) talk there and answer you; with several factions the tab has a button for each. Empty when you are in none.
- **Ranks:** every member's rank in their faction (the faction's own rank titles), and its leader: the one the game's ranks single out (you, once you reach the faction's top rank; a mod's successor given it), else the first alive of the lore's line (the College: Savos Aren, then Mirabelle Ervine; the Companions: Kodlak, then Vilkas...). The leader is called by the faction's head title (Arch-Mage, Harbinger, Guild Master, Listener, Jarl...). Ranks show beside names in faction chat and on your card, and NPCs know them.
- **The World tab shows everything** said on the network: World chat, whispers, party and faction chat. Commands: `/1`, `/world`, `/worldchat` (World), `/w Name` (whisper), `/p` (party), `/f` (faction), `/invite`, `/kick`, `/leave`, `/pname`, `/ppublic`, `/accept`, `/decline`.
- **Private:** party and faction chat are known to their members only (they recall it in a talk); whispers to the two who whisper.

NPCs know all of this: SkyrimNet's world knowledge says what Oculory's sites are (Skyrim.net, SkyBook, SkyTube, Flare), how parties and faction chat work, and that ranks and leaders are known.

## Flare, the points market (2.0.0)

A site in Oculory (the flame button in its address bar, or `skyrim.net/flare`), laid out like a points shop: a menu on the left, a banner, cards of wares with their price, your balance in the corner.

- **Flare points:** 25 for each point of renown gained and 5 for each post in World chat, and a welcome purse of 1,000. NPCs earn theirs the same way (they start with what their renown so far would have earned). Spending never touches renown or the flare tier: no ware raises your flare.
- **Wares:** name effects (Emberglow, Frostbite, Aurora, Thu'um...), chat effects (Parchment, Frosted Glass, Dwemer Plate, Daedric Script...), portrait frames (Iron Band to Aetherial), adornments and gestures over the portrait (Khajiit, fox and wolf ears, Dremora horns, Hircine's antlers, a halo, a circlet, a cowl, a flower crown, thumbs up, wave, V-sign), portrait tints (Old Portrait, Frozen, Night-Eye, Soul Trapped...), badges after the name, an emoji pack (`:mudcrab:` `:skeever:` `:horker:` `:chicken:` `:goat:` `:slaughterfish:` in your messages) and backgrounds for your card and SkyBook cover. Some need a flare tier. A ware is worn once bought; **My items** puts it on or takes it off.
- **Faction wares:** each guild and order sells a frame and a name in its colours. Members pay 20% less, and every sale raises the faction's fame; the Thieves Guild and the Dark Brotherhood sell to their members only, as their badges show only to members.
- **Holidays:** each of Tamriel's holidays (New Life, Heart's Day, First Planting, Mid Year, the Merchants' Festival, Winter's End, the Witches' Festival, Saturalia) has wares sold from a week before it to three days after, by the game's calendar.
- **Everyone shops:** now and then someone in the channel buys a ware that suits them (their faction's and the holiday's first) and wears it.
- **Everywhere:** what people wear shows in the box (names, messages, portraits, the cards on names) and on every Oculory site. The catalogue is `SKSE/Plugins/Oculory/flare_shop.json` (written by `tools/flare/make_catalog.py`); points, wares and fame are kept with the save. All the art is Oculory's own drawing (`web/cosmetics.js`).

## Avatars for everyone (2.0.0)

Phantasm can only draw someone whose body is loaded, so before 2.0.0 only the people you had met had a face. Now:

- **The avatar scanner.** After a save loads, after sleeping or waiting, or after fast travel, when more than 10 of the channel's people have no avatar (**Ask when more than**), a window asks whether to take them now. Yes holds the screen still with the controls off and takes them at full speed: a count, and each person as `Name → portrait ✅` as it's taken (❌ with the reason when it can't be). Esc stops; at the end, a summary and OK (Enter or Space). It asks at most every 30 minutes. **Take the N missing portraits** on the menu's Pictures > Portraits tab does the same at any time, with a progress bar and the last portraits taken.
- **How it works.** Oculory places a short-lived copy of each person far below the world, waits for their body to load, has Phantasm take the portrait, and removes the copy (disabled at once, deleted a few seconds later). The real NPC never moves. Nothing is placed until the game has settled after a load or fast travel (15 seconds after the loading screen, no message box, no fight, no dialogue), whichever path asks: the scanner, the background or the menu.
- **Take one now and then** (off since 2.0.2): the missing ones are taken one at a time, one every 90 seconds at a quiet moment. Each switches SkyrimNet off for several seconds (below) and is a stutter while the copy loads, so it is off by default and turned off once on the upgrade to 2.0.2. **Scanner: at once** (3 copies) sets the scanner's pace.
- **Never a copy that would run scripts (2.0.1 to 2.0.3).** An NPC whose base carries Papyrus scripts (Durnehviir and other scripted uniques) is not copied: a copy would run those scripts like the real NPC (a copy of Durnehviir moved his quest on and taught a word of Soul Tear). Since 2.0.3 the base's scripts are read from its winning plugin record, once a session and before anything is placed (and from its template's record when the base takes its scripts from a template). A copy runs only those: the scripts on a placed NPC's own reference (such as `WIDeadBodyCleanupScript` or a quest's script on one NPC) and plain `Actor` or `ObjectReference` bindings (some Papyrus code holds that NPC) do not count, though 2.0.1 and 2.0.2 counted them and refused three people in four. Three vanilla scripts that only act after the actor's death or through a dialogue choice are let through: `WIDeadBodyCleanupScript`, `RentRoomScript` and `TrainerGoldScript`. A base whose record cannot be read is not copied, and neither is a dragon or any creature with an emblem. (2.0.1 placed a copy to read its scripts and deleted it at once, which could crash the game a second later.) These people keep their emblem or monogram until a real portrait is taken near them; the report says why.
- **SkyrimNet hears no event about a copy (2.0.3).** SkyrimNet's event handlers add a database entry for any actor an event names, before its switches or actor filter are looked at: in a 2.0.2 scan, the equip events sent as each copy was dressed gave 124 of 130 copies an entry, with SkyrimNet switched off. Oculory's copy shield is an event sink placed first in each of the game's script event sources SkyrimNet listens to (activate, magic effects, cell attach and detach, combat, containers, death, bleedout, equip, hit, spell casts, race switches) and a few more (object loaded, script init, move attach); for an event about a copy it stops the event there, so no later listener sees it: SkyrimNet's, another mod's or a Papyrus script's. A copy counts while it is being placed (its first events come before the game hands it over), while it is out, for 10 seconds after it is deleted, and when it is one left in a save (a nameless created actor) until it is removed. It is put first again before each copy, in case another sink was put in front since. Copies also go into SkyrimNet's blacklist faction (`SkyrimNet_ActorBlacklistFaction`). The log says how many events it kept back once the copies are gone (10,329 in a 103-portrait scan). **One row per copy still comes (found in 2.0.6):** SkyrimNet's own nearby-actor scan runs about every 0.75 seconds on the game's main thread and adds each actor it finds as an entity, with a `UUID mapping saved` row in its database (`Name: ' '`, BioTemplate `__<id>`). That happens with its AI and events switched off and the blacklist faction on the copy, and no event is involved, so nothing outside SkyrimNet can stop it. The only actor it skips is one with no name at all, and a copy cannot be nameless (an empty name shows the NPC's own name). These rows have no memories, diary or events.
- **SkyrimNet looks away while copies are out (2.0.2; a second guard since 2.0.3).** SkyrimNet notices every actor that appears, copies included, and keeps an entry in its database for each (empty-named, with no memories: their events are dropped as too far away). Its actor filter does not prevent this. While copies are out (a scan, or **Take one now and then**), Oculory turns off SkyrimNet's master switch (`general.globalAIEnabled`, the setting its toggle hotkey flips) and its event processing (`global.enabled` in its Events settings, the **SkyrimNet Enabled** switch of its own config menu), and puts back exactly what was on once the last copy is gone. Both are read first and set quietly, without the hotkey's "SkyrimNet Disabled" notice. What it turned off is written to Oculory's settings first, so a crash or a load in the middle is put right after the next load. **Switch SkyrimNet off while copies are out** (Pictures > Portraits) turns this off. It does not stop the one row per copy above.
- **The window waits for the box (2.0.1).** The ask waits for a quiet moment after the load (message boxes are often up then), and a scan started from the SKSE menu opens its window when the menu closes.
- **Gods and creatures.** The Divines and the Daedric Princes have no body to draw, so each has a drawn sigil of their own: 26 of them, painted from their lore (Akatosh's dragon, Kynareth's hawk, Mara's heart, Azura's moon and star, Hermaeus Mora's eye, and so on). A dragon or a dog or wolf (by race since 2.0.1) that has no portrait gets an emblem, and is never copied. Sigils are shipped files (`avatars/divine_*.png`, `emblem_*.png`) and are never retaken or deleted.
- **The avatar report.** **Write the avatar report** writes `Oculory_avatars.txt` next to the log: everyone in the channel with their group, base form, plugin, race, where their avatar comes from (sigil, portrait, scanner, emblem, none) and why the last attempt failed. Leveled templates, dynamic forms and actors with no base are listed, not taken.

## Pictures and the camera (2.0.0)

- **No more sliding.** Every posed use of the slate (selfies, photos, reading and typing in a pose) holds the NPC still and keeps their heading, so they no longer slide across the floor in a pose. Turning to face the picture is eased over half a second before the pose, not snapped.
- **Followers put it away.** A follower using the slate stops when you walk off (more than 600 units) or when you're in combat.
- **The device's light works like a real camera's.** A soft fill whose strength the device meters from how dark it is where they stand (**Follow the darkness**, on): a faint glow just under **Dark below**, full strength in pitch dark, times **Device light strength** (10 to 200%; 100% is the soft fill, 1.17.0's light was about 300 to 400%). Like a real camera it is a little off every time and badly wrong now and then (**Light misjudged**, 15% of lit pictures): far too strong (a washed-out, shiny face), too weak (a dim one), or it doesn't fire. Nothing brightens a selfie or photo afterwards: it is kept as it came out, its description says what went wrong, people point it out in the comments, and a poster may share a bad one anyway when the moment is worth it. With Follow the darkness off, the light is always the set strength, with no mistakes.
- **They judge their own pictures** (**They judge their pictures**, on). Each NPC looks at every selfie and photo on their screen. A good one is kept. A poor one (washed out, too dark, blurred, crooked) they take again if it bothers them: the light turned up when it came out too dark or the light didn't fire, down when it was washed out, from another angle otherwise. Or they keep it as it is, because they don't mind, it's funny that way, or the moment matters more than the picture. Some people are fussy about their pictures and some hardly care, the same person the same way every time. Once a subject; the rest is kept as it came out.
- **Depth of field.** A ReShade preset with depth of field focuses on the screen's centre over a few frames, so pictures taken through an NPC's lens could come out blurred. With ReShade's add-on version, Oculory loads as a ReShade add-on (listed as Oculory on ReShade's Add-ons tab) and switches off the techniques whose names say depth of field (DOF, DepthOfField, Bokeh) for those frames only. **ReShade while a picture is taken**: depth of field off (the default), every effect off, or leave it. Without ReShade's add-on support, **Frames before the picture** (3 to 30) gives the focus time to settle.
- **The picture viewer** puts its words and comment box under the picture when the box is too narrow for a column beside it. A click outside the picture closes only the picture; you keep typing in the box.

## 2.10.3

- **Skyrim faction + location business & storefront matching** (`src/Economy.cpp`, `src/Store.cpp`): Uses real Skyrim vendor factions, merchant-chest locations, and trainer classes to match shop owners; unifies major faction HQs (**College of Winterhold**, **Jorrvaskr**, **The Ragged Flagon**, **Fort Dawnguard**, **Castle Volkihar**, **Bards College**, **Dark Brotherhood Sanctuary**) to their actual merchants, spell-sellers, and trainers; filters out debug cells, dungeons, orphanages, crypts, monasteries, and private sleeping houses.
- **`OculoryNR.dll` path & Plugins tab** (`src/Neural.cpp`, `src/Menu.cpp`): Packaged `OculoryNR.dll` in `SKSE/Plugins/Oculory/OculoryNR.dll` (plus fallback lookup beside `Oculory.dll`) and switched `Plugins` tab header separators to ASCII `-`.
- **Head gaze, SMP cloth/hair stability & Dual-Grip cradle** (`src/ArmPose.h`, `src/Poses.cpp`, `src/Slate.cpp`, `src/ShowPhone.cpp`, `src/Eyes.cpp`): Removed remaining competing `SetHeadtrackTarget` calls, paused Havok `bHeadTrack` while gazing, anchored `ArmPose::Look` to the shoulder line, preserved `previousWorld` on arm relocks and `Neck`/`Head`, locked both before and after `Main::Update+0xc26`, tightened `HoldDual` into a flat back-support cradle, relaxed seated forward-lean grace, and added per-hook rescue telemetry to `Oculory_pose_probe.log`.

## 2.10.2

- **Unified business ownership, establishment years & race-scaled tenures** (`src/Economy.cpp`, `web/browser/43_work.js`, `20_art.js`, `10_style.html`): Unifies NPC employer rosters with their real Skyrim venues, always includes the owner in **People at Work** with an **Owner** badge, adds curated & predicted establishment years (`Est. 4E ...`), scales pre-existing staff tenures by Skyrim race lifespan and establishment age, and adds category-themed SVG cover banners.
- **Strict mod-dragon filter & `wcModDragons` toggle** (`src/Dragons.cpp`, `src/WorldChat.cpp`, `src/Config.cpp`, `src/Menu.cpp`): Added `Dragons::IsTrueDragon()` (real dragon skeleton/race + `IsUnique()`), filtered modded bosses/creatures/placeholders out of World Chat, and added **World chat > People > Named dragons from mods** (off by default).
- **Trade off-topic moderation fix** (`src/ModCore.h`): Expanded Trade commerce phrases and Skyrim materials/gear/services vocabulary; raised normal-mode single-post off-topic threshold from 14 to 24 words.

## 2.10.1

- **Dedicated `Plugins` main tab in SKSE Menu** (`src/Menu.cpp`): Live glowing status lights (**Active**, **Detected / Standby**, **Not detected**) for SkyrimNet and 14 supported plugins/integrations with per-module feature rows, Refresh, Expand/Collapse All, and Only Detected filter.
- **Pose-probe fixes** (`src/ArmPose.h`, `src/Poses.cpp`, `src/Eyes.cpp`): Removed broken head roll-fix in `ArmPose::Look`, added lazily-bound pre-physics hook at `Main::Update+0xc26`, improved single-hand thumb clearance, and recalibrated symmetrical Dual-Grip palm seating.

## 2.10.0

- **SkyTube Music (`skyrim.net/skytube/music`)** (`src/Music.cpp`, `web/browser/42_tube.js`, `oculory_song.prompt`): AI bard songs generated via SkyrimNet from fresh, deduplicated Skyrim & Oculory events (zero player bias, configurable weekly/daily limits), playable `.wav` audio with synced karaoke lyrics, **50×50** procedural auto vinyl cover studio, and **1.0–5.0 partial-decimal star ratings** on both Music and Shorts.
- **Smooth scroll animation** (`index.html`, `web/browser/50_app.js`): `requestAnimationFrame` smooth wheel scrolling for Chatbox and Oculory Browser.
- **Flare Swap & Resale Market** (`src/Shop.cpp`, `web/browser/45_flare.js`): Same-type cosmetic swaps and undercut store resales without gold.
- **ShowPhone & Pose Probe upgrades** (`src/ShowPhone.cpp`, `src/ArmPose.h`, `src/Poses.cpp`, `src/Probe.cpp`): Same-elevation filtering, no seated presenters, Seek-First arrival, interaction-history viewer selection, `MeasureHand` per-NPC calibration, `Oculory_pose_probe.log`, and NR/FG crisp live scrolling.

## 2.9.9

- **Faction phone filter** (`src/Slate.cpp`, `src/Menu.cpp`): Whitelist which Skyrim factions carry phones/slates (plus device-tier foundation).
- **6-Tier Guild Progression, buffs & private Guild Banks** (`src/Factions.cpp`, `src/Hall.cpp`, `web/browser/40_pages.js`): Stacking permanent lore buffs and member-only guild banks with visible donation logs.
- **Verified Dossier / CV, background checks, social-media review, panel interviews, relocation & meetings** (`src/Jobs.cpp`, `src/Meetings.cpp`, `oculory_cover_letter.prompt`, `oculory_interview.prompt`).
- **HD 60 FPS live screens** (`1024×2048` within 2 m or ShowPhone, plus `ReadySlot` D3D11 buffer hotfix), **sealed Resolution Center evidence vault & explicit verdicts**, **10 painterly Flare adornments**, and sitting knee-up compensation.

## 2.9.8

- **100% shared Player + NPC Quest & Challenge overhaul** (`src/Contests.cpp`, `games.json`): 17 new lore-matched archetypes doable by both NPCs and the player (celebrity/Jarl memes, spell teaching, scenic landmarks, training photos, craft/cook/brew showcases) plus Daily & Weekly Mudcrab quests.
- **Browser right-click menus** (`web/browser/50_app.js`), **realistic merchant delivery discrepancies** (`src/Store.cpp`), HDT-safe skeleton `Refresh()`, shorter non-clipping tap strokes, and symmetrical Dual-Grip.

## 2.9.7

- **Merchant Storefronts & Official Receipts (`skyrim.net/store`)** (`src/Store.cpp`, `web/browser/49_store.js`): Live Skyrim merchant chest inventories, 1–3 day courier deliveries, automatic receipt ledgers (1,000/business, 100/NPC), lost-parcel refunds, and Resolution Center trade disputes.
- **Painterly Announcer Mudcrab avatar** and guaranteed interactive WTB/storefront tabs.

## 2.9.6

- Atomic screenshot DDS writes & pre-load validation, body-anchored pre-draw head gaze, fingertip pad glass clearance, ShowPhone bezel pinch grip, and female Havok hand-scale clamp.

## 2.9.5

- Full-width media staging bar above the chat input bar, hover/click fade-shadow reference tooltips across profiles/factions/links, pinpoint tapping IK, upright portrait & ShowPhone aim fixes, and native hand scale.

## 2.9.4

- **SeverActions 4.9.6 Enterprises / CommissionStore / Ledger bridge** (`src/Jobs.cpp`, `src/Economy.cpp`), rebalanced quests & mudcrab photos, pre-draw arm lock, XPMSSE Dual-Grip fixes, and calibrated live phone screen brightness.

## 2.9.3

- **Jobs, Vacancies & Craft/Service Exchange (`skyrim.net/jobs`)** (`src/Jobs.cpp`, `web/browser/49_jobs.js`), fleshed-out SkyBook Businesses & Guild Halls with signs/descriptions/links, full Home quest details, and restored v2.8.7 tapping IK.

## 2.9.2

- Remaining 8 painterly lesser dragon avatars, ShowPhone running follow + backup distance guard, stacked Dual-Grip, `modifier3` eye-gaze, inline link titles, and Home quest completion state.

## 2.9.1

- **Real-evidence Resolution Center** (1,000-case archive, Evidence section, unified case numbers, working navigation, zero hallucinated cases), OGaze callback integration, stricter dragon filtering, and ShowPhone/pose fixes.

## 2.9.0

- **Oculory Resolution Center (`skyrim.net/cases`)** (`src/Moderators.cpp`, `web/browser/47_mods.js`) and **10 expanded moderation actions**.

## 2.8.9

- Auto-attached SkyTube/SkyBook share hyperlinks and consensual-only nude image moderation with private case chats & verdicts.

## 2.8.8

- **OGaze API v2 & eye-first gaze**, Dual-Grip two-thumb typing IK, ShowPhone grip & target lineup, universal spell-learning quest tracking & spell-teaching trades, and `1400_task.prompt` parse fix.

## 2.8.7

- DLSS 5 Neural Rendering phone/screen compatibility (`previousWorld`, rebuilt `resonanceslate.nif`, unlit emissive POT screen), 30s phone linger & posture-loop fix, instant replies to player whispers/quotes/`@Name`, and bust-clear holding elbow.

## 2.8.6

- Biomechanical IRL phone-hold pose (90–105° elbow, neutral wrist), final 7 Daedric Prince medallions (26/26), and 5 painterly dragon portraits.

## 2.8.5

- **NPC ShowPhone action**, **NPC Meetings & Scheduling** (with optional IntelEngine bridge), scam bid reporting, multi-item trade popup bid headers/pills, LFM/Recruit tab persistence, and Review & Edit Studio canvas fixes.

## 2.8.4

- **WoW-style Faction Guild System & SkyBook Guild Halls**, Recruitment & LFM tabs, **SkyrimNet Event Types** SKSE Menu tab (`Events.yaml`), **Post-Capture Review & Edit Studio**, 14 remade Divine/Daedric medallions, and closer NPC photo approach.

## 2.8.3

- Today's Hosts & all-gods moderation, angle-aware selfie vision, training card logs & NPC training, input spinner/glow/multi-file stack, WorldChat/Links deadlock fix, browser hotkey & Home flash fixes, and SkyTube shorts fixes.

## 2.8.2

**Chatbox & usability** (`dist/Magelight/Oculory/index.html`, `src/Config.cpp`)

- **Top bar opacity:** separate `Top bar opacity` slider in Chatbox settings (defaults to **100%**) so scrolling chat text no longer bleeds behind the tab bar.
- **Input box visibility:** new `Input box visibility` setting (**Always show** by default, or **Auto hide**).
- **Default font:** Sans is now the default chatbox font.

**Oculory hyperlinks, Discord-style previews & NPC link access** (`src/Links.cpp`, `web/links.js`, `web/browser/00_head.html`, `web/browser/50_app.js`, `1275_links.prompt`)

- Selectable, copyable `http://skyrim.net/...` and `http://oculory/...` addresses in the browser address bar with a one-click Copy button.
- Links pasted in any chat become clickable hyperlinks with Discord-style site preview cards; wrapping a link in `<...>` suppresses the preview while keeping the clickable link.
- NPCs can open and check linked Oculory pages (SkyTube shorts, SkyBook profiles, Hall of Echoes entries, Lexicon articles, quests, businesses) and respond to what is on them.

**SkyTube shorts: comments, emoji reactions & chat sharing** (`src/Shorts.cpp`, `web/browser/42_tube.js`, `dist/Magelight/Oculory/index.html`)

- Post comments (with emoji quick-insert) and toggle emoji reactions directly on any SkyTube short.
- Share shorts directly to World chat from SkyTube or insert any SkyTube short from the new **Shorts** tab in the chatbox media picker.

**Dragons, deities & medallion avatars** (`src/Dragons.cpp`, `src/DragonArt.h`, `src/WorldChat.cpp`, `src/Pictures.cpp`, `src/Flare.cpp`, `dist/Magelight/Oculory/avatars/`)

- Fixed template-inherited lesser dragons (`Mirmulnir`, `Sahloknir`, and other `TPLT`/`FoxRace`-placeholder dragons) so they paint from their actual in-game models with hide- and element-matched painterly backgrounds instead of falling back to `emblem_dragon.png`.
- Added the 9 remaining vanilla/DLC named dragons (`Nahagliiv`, `Viinturuth`, `Vuljotnaak`, `Naaslaarum`, `Voslaarum`, `Sahrotaar`, `Krosulhah`, `Kruziikrel`, `Relonikiv`) plus mod-aware auto-detection of named dragons from installed mods.
- Added `Shor`, `Sithis`, `Magnus`, `Auri-El`, `Y'ffre`, `Phynaster`, and `Ithelia`, fixed `Night Mother` joining without a `TESNPC`, and shipped new sculpted medallion sigil avatars for them plus remade medallions for `Akatosh`, `Arkay`, `Julianos`, `Kynareth`, and `Stendarr`.

## 2.8.1

**Selfie Studio & angle profiles** (`src/SelfieStudio.cpp`, `src/AngleCore.h`, `src/ArmPose.h`, `dist/SKSE/Plugins/Oculory/selfie_angles.json`)

- **Selfie Studio.** Open **Pictures > Selfie angles** in the SKSE menu (or use the studio on any standing NPC or yourself) to pose the arm and device directly in the game: drag the device on screen, wheel for distance, right-drag for aim, adjust elbow swing, target region (`face`, `bust`, `groin`, `butt`), mirror left/right, undo/redo, preview the lens framing, and save named profiles to `SKSE/Plugins/Oculory/selfie_angles.json`.
- **Unrestricted angle profiles for every selfie and meme.** Saved profiles (with weights, avoiding back-to-back repeats) are used across NPC selfies, player selfies, and meme photos/selfies without restriction.
- **Ten starter profiles**, including face (`High right`, `High left`, `Eye level`, `Three-quarter`), bust/torso (`Bust front`, `Bust angled`), groin (`Groin front`, `Groin angled`), and butt (`Butt rear`, `Butt angled`), with automatic top-edge downward wrist grip for low and rear-hip angles.

## 2.8.0

**Selling** (`src/Offers.cpp`, `src/OffersCore.h`, `web/deals.js`)

- **Everything you carry is in the list.** It showed 40 things at most, and whatever sorted behind them could not be sold. It has a search, kinds (weapons, armour, potions, ingredients, food, books and so on) and a sort by name, number, value or weight.
- **Several things in one post**: tick them, or as in Windows: a click, Ctrl and a click, Shift and a click for a stretch, Ctrl+A, the arrow keys. Enter or the button goes on to a page with number and price of each. Up to 12 go into one post; the rest are offered as the next one.
- What you wear, what is improved, enchanted, renamed or poisoned, and what a quest needs is never in the list, and it says how much is held back and why. Favourites (`dcFavourites`) and stolen things (`dcStolen`) only if you say so. What changes hands is a plain piece, never the improved one beside it.
- **The trade window has a line of its own.** What you typed went into the chatbox's line behind it. Shift and the open key put the cursor into the window's line (while the window shows; at other times that opens Oculory, as before). A price there is a haggle, "deal" and "no" are the buttons, and anything else goes to whoever you trade with.

**Quests and challenges** (`src/Contests.cpp`, `src/ContestCore.h`, `web/gamecards.js`, `games.json`)

- **A card under every post of a host** about what they have set, in the chatbox and on Oculory's pages (`qsNotices`): New quest or New challenge while it is one, its name, what is to be done, until when, what it is worth, how far you are or how many are in it. Its link opens the place on Skyrim.net's page. The hosts say that it is new, too.
- **Enter this** on the card begins an entry with one press: the line opens, says whose challenge it is for, and what you send is your entry. An answer to any of the host's posts about it counts, not only to the first.
- **One to three of each a day, and one to three a week** (`qsDayMin`, `qsDayMax`, `qsWeekMin`, `qsWeekMax`, `chDayMin`, `chDayMax`, `chWeekMin`, `chWeekMax`). The least come in any case; each one beyond is some god's turn, and they may not feel like it. The first of the day comes in the morning, the others later. Several at once pay less each.
- **Moods** (`qsMoods`): each god has a temper, and is pleased or sulks by how many did what they asked last time. A keen one pays more and writes with zest; a lazy one comes late, writes little, pays less, or leaves it. Who could not be bothered is told of by the Network and on the page.
- **Nobody hosts two challenges at once**, neither god nor dragon.
- 100 quests and 100 challenges (50 of each before). New kinds: two things in one quest, one that everybody works on together, and a wager between two gods. A quest counts from when it was set.

**Many emojis at once** (`src/Emojis.cpp`, `src/Share.cpp`, `src/ArchiveCore.h`, `web/emojis.js`, `vendor/lzma`)

- **+ Add many** in the emoji panel's tab Yours: pictures, whole folders, .zip and .7z files, mixed as you like. Drop them on the game's window while the tab is open (the game in a window, borderless too), choose them, or paste what you copied in Explorer.
- **You look through them first**: a name each, taken from the file's, some left out, one category for all or by what they show. What you have already is known by its looks and not ticked. A line says how many were left out and why.
- **What they mean** is said by SkyrimNet's vision row in the background, six to a request, or not at all: then their names stand in. "Let the vision model say it" asks later.
- Archives are opened in memory; nothing of them is written to disk but the small pictures you keep. Those with a password are named as such; .rar has to be unpacked first.
- A thousand emojis at most (300 before), a line to look for one, and **Delete some** for many at once.

**Pictures** (`src/Pictures.cpp`, `src/Eyes.cpp`, `src/Snap.cpp`)

- A picture opens over the whole screen, not in the chatbox: the wheel and a click zoom, the mouse drags.
- Pictures have as many pixels as the screen, and its shape (`wcPictureSize`, `wcPictureShape`). The chat, the pages and the devices load small copies, so nothing gets slower; the menu says what all of it takes on disk.

**The device in people's hands** (`src/live`, `src/Poses.cpp`, `src/ArmPose.h`, `src/Slate.cpp`)

- **No page is pushed past its end.** The chat had learned that in 2.7.1; the Flare shop and SkyBook had not. On a device whose screen is not live (too far off, or more of them than `wcLiveMax`) the finger swiped over a picture that stands still: it is held over it now, with a tap now and then.
- **They look at what they do.** While somebody types, scrolls, taps or takes a picture their face stays on the device, or on the lens for a selfie, whoever passes or speaks. They glance up only when nothing is under way. Talked to, they let the finger rest and look at whoever it is.

**Also**

- **Who is** in the menu of a name opens their SkyBook page.

## 2.7.2

**You in people's pictures** (`src/Selfies.cpp`, `src/Eyes.cpp`)

- Selfies with you and photos of you were rare, and none could be taken in first person, where the game hides your body. Now followers, friends, people who know you well, and others once your flare is bright walk up when you have stood still for a few seconds, or take a photo of you.
- **How often you are in them** (`wcSelfieYouShare`, 30): of a hundred pictures taken near you, about how many have you in them.
- **In first person too** (`wcYouInFirst`): your body is shown for the picture's own frame alone. You never see it on your screen. The same goes for the eye's pictures.

**One portrait at a time** (`src/FaceCore.h`, `src/Pictures.cpp`)

- **New Portrait** in the menu of a name takes it again. A right click on your own avatar, SkyBook pages and the SKSE menu (Pictures, "Whose" and "This portrait") have the rest, too: a picture of your own, paste one, the old one back.
- Taken again, the old one stays until the new one is there, and is kept (`avatars/before`). Somebody who is not near you is taken when you meet them, or by the scanner.
- A picture of your own is cut to a square and stays: neither Phantasm nor the scanner nor the "make anew" buttons replace it.
- **A portrait of you without a head is never kept** (Phantasm left the head out in first person before its 1.4.0). One from before is moved to `avatars/blank` and taken again.
- Gods and Daedric Princes keep their drawn pictures in whatever human form a mod gives them.

**The dragons' portraits** (`src/Dragons.cpp`, `src/DragonArt.h`, `src/NifCore.h`, `src/DdsCore.h`; `wcDragonFaces`)

- All dragons had the same emblem. Phantasm draws only who stands in the world, and a copy of Alduin or Paarthurnax placed there could start or move on their quests. So nothing is placed: Oculory reads the files the game itself would (the model of the dragon's race and the textures it wears, from the archives or your mods, whichever wins) and paints the head from them, on a thread of its own.
- Each in their own colours, with their own light, eyes and air: Alduin nearly black among embers, Paarthurnax pale in the snow, Odahviing red, Durnehviir in a purple mist.
- One after another, about a second each, from half a minute after a game is loaded. They are kept like all other portraits.
- A dragon whose model can't be read, or has no head to be found, keeps the emblem, and the log says why. **Take it again** paints one anew, say after you changed the textures.

**The chatbox beside the open browser** (`obChat`)

- While Oculory is open, the chatbox stays there to click and to type in: click its line, or press the open key while you are not typing in Oculory. Escape or a click in Oculory takes you back.

**Pictures in the browser**

- A large picture fits the window; the wheel scrolls it, the mouse drags it, Ctrl and the wheel or a click zooms. The post beside it scrolls by itself. A single picture in a post is shown whole, not cut.

**The gods look twice** (`src/WhereCore.h`, `src/ModCore.h`, `src/Moderators.cpp`)

- Telling the channel where somebody is counts when it is said of them in the same sentence. A hashtag, a question, or where the writer is themselves never does. What may be meant so is a doubt, which the god is told of and may let go.
- **"You were wrong"**, said to the god in World by the one it was passed on, the one it was about, or you: they read it again, say what they find, and take curse and renown back if they were wrong. Within a day of the verdict, twice at most; those from before this version, too.

**Also**

- The halo and the dunce's cap were narrower at one spot: a ring now closes on itself.
- A buyer who names their price ("WTB, pays 20 each") takes it at that price, and never refuses the same offer twice over.

## 2.7.1

**Emojis of your own** (`src/Emojis.cpp`, `src/EmojiCore.h`, `web/emojis.js`, `oculory_describe_emoji.prompt`)

- **Making one**: the smile at the end of the line you type in, then **Yours**, then **+ Add an emoji**, in the chatbox and in Oculory's browser. A picture from your PC (JPG, PNG, BMP, GIF, TIFF, WebP where Windows can read it; of a moving one the first frame) or the one you copied, a **name** (3 to 20 letters and digits, guessed from the file's), **what it means** in a few words, a **category** (Face, Gesture, Thing, Skyrim, Meme) and what it counts as when somebody **reacts** with it (like, neither, dislike, not offered).
- **Suggest** has SkyrimNet's vision row look at the picture and say what it means. An emoji saved without a meaning gets it the same way, once.
- **The picture** is made anew from the pixels: empty margins cut off, no larger than 128 by 128, see-through parts kept. Nothing of the file, its name or its folder stays with it, and the log says neither names nor meanings.
- **It works like Oculory's own**: by its `:name:` or a click in the panel (in Yours, and first in the tab of its category), in posts, party chat and whispers, large when it stands alone, as a reaction, on Oculory's pages and on the screens of people's devices.
- **People use them too** (`wcOwnEmojis`): World chat's prompt lists up to 14, those in the posts they read first and others in turn, each with its meaning and category; the reactions prompt up to 10. A face, a gesture or a meme stands for a mood; a thing goes beside the word it shows or is left out.
- **Who only reads the words** (memories, SkyrimNet talks, the moderators) gets what it means: `[emoji: a frog in tears]`.
- **Changing**: the pencil on it, or a right click. A new name keeps the old posts as they are. Deleted (asked once more), posts show its name in words, and a like or a dislike given with it stays one.
- They are kept in `pictures/emojis` beside the page (the pictures and `emojis.json`), for every save, a thousand at most (300 before 2.8.0). The SKSE menu opens the folder (World chat > Writing).

**The chatbox**

- **The line you type in is part of the chat**, its last row under the posts, as on Discord. The gear page's **Input bar** has the other two places: **Attached** to an edge of the window from outside, and **On its own** where you drag it. A line dragged to a place of its own before stays there.
- **UI size** (60 to 160 %) for tabs, buttons, menus and cards, and **Input bar size** (40 to 150 %) for the line alone. It begins at 60 % of what it was. The posts keep their own text size.
- **No buttons under your avatar**: the line has them.
- The Lexicon's blue words have their line right under them (the game's page engine drew it far below).

**The chat on people's devices is the chatbox** (`src/live`)

- The same tabs, dark ground, round faces in their rings, type tags, colours, reading font and avatar size, replies over the post they answer, reactions and the line to type in. The newest post is at the bottom, with 60 posts above it (24 before).
- They type in that line, on the keyboard that comes up under the posts, and what they send appears below the others. The page of its own for writing is gone.
- **Nobody swipes where there is nothing to see.** They read up, come back down to the newest and rest there; a chat that fits the screen is only read. New posts glide in for who is at the bottom, and leave the place of who reads further up.

**Today's hosts** (`src/HostCore.h`, `src/Contests.cpp`, `1270_contests.prompt`)

- **Hosts** are the gods, Princes and dragons who have set something that is on now. All gods and Princes moderate, and the two who used to be "on duty" are now called the day's moderators everywhere. Every turn in World, whispers, party and faction chat knows today's hosts with what each has set, until when and for what; so do the Lexicon (a new entry, **Hosts**), the world knowledge, and people in a talk when it comes up.
- **Ask, and a host answers**: "who is the chat host today?", "what is the daily quest?", "how do I enter?" in World is answered by the host whose it is, first of all: what to do, how, until when, what it is worth, how far you are, and who else hosts. A whisper to a host works the same way. A god who hosts nothing says whose it is and calls them. When somebody of the channel asks, a host answers them, too.
- **They announce their own.** The Network's line about it is gone; the plain facts stand in brackets under the host's words (`qsNotices` turns them off). The title no longer slips into the announcement itself.
- **They look after it** (`qsHostPosts`, 2): once or twice a game day each host says something about it unasked, with a reason for wanting it that they keep all day: how it is done, how it stands, a nudge before the end, praise, a tease. Never two hosts in a row, never in a busy channel, and in place of another god's word.
- **Dragons who host** can write and be whispered to wherever they are.
- **People go for it** (`qsShare`, 40 %): they know what a quest is worth, choose one by who they are and what they want points for, and really work on it: more posts, pictures or sales, by what it asks. They know how far they are and say so, ask, compare, brag, complain or team up. What is over is nobody's aim any more.
- **Robbed**: the news and the one it happened to now have it straight: who won, whose pick it was and whom the crowd had wanted.

**Trade cards show the thing that is for sale** (`src/AdText.h`, `src/Requests.h`)

- The very thing named goes first, in the seller's stock and then in the whole game. Of 791 names tried, 503 could turn into something else on the wrong shelf ("Lavender" into "Soap - Lavender", "Garlic" into bread, a poison into its recipe) and 17 were never found as written. None of either now.
- Something like it only when the post is general ("mead"), and what sets a thing apart has to fit: lavender soap is not any soap, draugr gear not any gear.
- What a thing is comes before its dash or colon. Books, tomes and recipes only when the post speaks of one.
- Rooms ("quiet chambers") and training are known by what is offered, not by a word in the talk. "Odds and ends" gives some of the merchant's own shelf; anything else that fits nothing gets no card.
- Merchants who whisper an offer go by the same rules. Items mods keep for themselves ("Test Crafting Points", "Dummy Coin") are off the market.

**The red number stands still** (`src/NoticesCore.h`)

- Something goes off it once you have seen it: the list beside your avatar or SkyBook's Notifications open for a moment, the post or whisper answered, or **Mark as read**. Opening the chatbox changes nothing any more. Quests beginning don't count.
- An invitation that runs out leaves a line that says so. The unread ones are kept with the save.
- It is no longer on the big portrait of your page, and no avatar frame covers it anywhere.

## 2.7.0

**People make up their own minds** (`src/Minds.cpp`, `oculory_minds.prompt`; World chat > Decisions). Friend requests, party invitations, whispers and purchases were drawn by chance: Oculory rolled the dice over pairs of people and asked the model to make one of them fit. In one long session that was 419 requests to the model for one friend request each. Now they decide themselves, many in one request.

- **Who has a turn** (`cmMinutes`, 8; `cmPeople`, 16): whoever has something to answer first, then those something has happened to since their last turn (they were answered, written about, liked, mocked, turned down), and a quarter of the places for the quiet ones. In a test with 250 people nobody was left out over 100 turns.
- **What they go by**: SkyrimNet's biography of each (summary and personality, and what they want in life until they have an aim here), their last posts and what those got, what else happened, friends and whom else they know, their points and a few wares, the day's quests and contests, and what they had in mind before. About 425 tokens a person and 900 besides.
- **What they may do**: a friend request, unfriend, block; answer a request or an invitation (yes, no, block); invite somebody to a party; whisper to somebody about something (the words are written in World chat's own turn, as before); buy, save for or wear something of the Flare shop; go for a quest or a contest; a post on a friend's page or a word back under one on theirs; a status, a few words about themselves, and an aim.
- **The rules stay the plugin's**: points, tiers and prices as for you, blocks, party sizes, at most so many of a kind at a time (`cmBusy`: calm, normal, busy), an invitation to you at most every `ptPlayerInviteMinutes`. What doesn't fit is left out. They do it over the next minutes, those near you with the device in hand.
- **What stays**: the aim, the ware they save for (bought once they have the points), the quest (they write or react more until it is done; contests take those who want to enter first). It is kept with the save, World chat's writers are told their own, and so is whoever you talk to in SkyrimNet, beside their SkyBook page.
- **Requests between NPCs wait for a real answer**: the one asked decides in their next turn, after five days it is taken back. Yours are answered at once, as before, now with their biography.
- **Status and about** on SkyBook pages and the card of a name. Yours: on your page, `/status words`, `/about words` (without words it is taken off).
- **World chat's writers get their biography** (`cmBios`) beside their speech style: about 250 tokens for each of up to three a turn. It helps most with people the model doesn't know from the game: added followers, townsfolk of other mods.
- It needs SkyrimNet. Gone: `sbFriendMinutes`, `sbFriendChance`, `ptGroupsMinutes`, `ptInviteChance`, and the friend picks made without SkyrimNet.
- `cmVariant`: a SkyrimNet row of its own for these turns. Settings profiles set `cmBios`, `cmMinutes` and `cmPeople` as well.

**World chat's turns, merged** (`wcMerge`, `wcThreadLines`; World chat > Activity > One turn writes)

Most of a request is the same whatever it is for: the channel, the rules, who is there. Measured on one long session, 88 turns wrote a single line of news, an ad or a god's word, and the talk came two and a half messages a turn. So calls that read the same now share a request, and calls somebody waits for keep one of their own.

| Lane | What is in it | How |
|---|---|---|
| You | your posts and whispers, answers to your requests, pictures just taken, contest entries, a moderator's case | a turn of its own, first |
| Reactions | likes, emojis, hype | their own small prompt, as before |
| The channel | new subjects, talk that goes on, what happens; news, ads, requests, gods | one turn writes a stretch of up to `wcThreadLines` messages, with up to three other things along |
| People | friends, parties, whispers, the shop, quests, pages | 16 people a request (above) |

- **A stretch of talk** (`src/ThreadCore.h`): one person fewer than messages, each with their biography. The model numbers its messages on from the channel's, so one can answer another (`re #21`); the plugin gives them their real numbers when they are posted. If one is left out as a repeat, what answered it goes too.
- **Riding along**: news, ads and gods are picked as before and wait for the next talk, two and a half minutes at most, then they bring it on. Each comes back as a line with a letter in front (`A| [News] ...`) and is read and checked by the same code as a turn of its own.
- **Dropped when it is old**: when you write, or something happens and more than 45 seconds of the talk are left, the rest is not posted. Whoever is typing already finishes.
- **Lookback**: a talk is given up to three older posts on what is being said or on what its writers are after, out of the last `snSmartBack`; news the last six headlines.
- **Reactions** don't wait for the end of a talk.
- **Pictures just taken** (`oculory_selfie_post.prompt`): about 2,000 tokens in place of 6,200, with who they are, the pictures, the moment and the last six posts.
- **Posts on friends' pages** (`sbWalls`) are written when somebody decides to, and answered the same way. Yours get their answer at once.
- In a simulation of the clock over 200 hours: 81 turns an hour became 36, with the same 150 messages an hour at the same intervals, and half the tokens for the channel.
- `wcMerge`: `off` a turn for everything, as before; `jobs` news and ads ride along; `full` both. The settings profile *Smart lookback, separate turns* differs from the first one in this alone.

## 2.6.6

**Posts as on Discord** (the chatbox, and World chat in Oculory's browser)

- **The bar over a post**: rest the pointer on one. Your three most used reactions, all of them (and hype), reply, forward, and more. On your own: edit. **Right click** opens the menu: the same, copy text or what is selected, whisper, report; on your own, edit and delete (asked once more). A click on a post no longer answers it, a right click no longer copies it.
- **Editing**: Edit, or Ctrl+Up on an empty line for your last post. Enter saves, Escape leaves it. It says *(edited)*, the replies that quote it follow, and whoever is told of the post is told what it says now. Deleted ones are gone from the channel and from what people are told.
- **Forward** sends a post on to World, Trade, party, faction or into a whisper, under your own words, with its writer's name on it.
- **Select words** with the mouse, over several posts too (double click: a word, third click: the post, Shift+click: up to there); Ctrl+C copies them, a drawn emoji as its code.
- **Marks**: `**bold**`, `*italic*`, `__underlined__`, `~~struck~~`, `` `code` ``, `||hidden until clicked||`, and `> ` in front for a quote. Select words in the line you type and a small bar does it for you (Ctrl+B, Ctrl+I, Ctrl+U too).
- **@** brings the people of the channel, whoever wrote last first. The one you take stands there by the name alone, in blue; a backspace takes the whole name. In posts too, the name stands without the @.
- **Pings** (`wcPing`): somebody calls you with @, answers a post of yours or whispers to you. The post stands out in gold, a sound rings (`wcPingVolume`), and while the chatbox and the browser are closed a card shows who it was and what they wrote (`wcPingCard`). Whoever *you* call or answer gets it on their device, which chimes if they are near. SKSE menu > Chatbox > Pop-ups and notices.
- What a reply answers stands above it on one line, as on Discord; the gear page's **What it answers** has the old block.
- **People know all of this** (`wcMarks` for the marks): they call each other with @, mark a word now and then, read what is passed on, and can be asked about it in a talk. Told of a post in a talk, a diary or on their device's screen, they get its words without the marks. A post they pass on must exist: words nobody wrote are left out.

**The line you type in**

- Laid out as Discord's: **+**, the channel, your words, and Oculory's own buttons: selfie, photo, snip, short, memes, emojis. The gear page's **Buttons fold into one** keeps them behind one button until the pointer is on it (the browser follows).
- **It attaches to the window**: drag it by its dots to any edge of the chat window and it clicks into place, moves and grows along. Drag it away and it stands on its own, as before.
- **+ > Share an Image...** posts a picture from your PC (JPG, PNG, BMP, GIF, TIFF, WebP where Windows can read it), chosen in Windows' own window. **Paste an Image**, or Ctrl+V, takes the one in the clipboard: a screenshot, a picture copied in a browser, a file copied in Explorer. SkyrimNet's vision row describes it; it waits in the line, and Enter posts it with your words. It is made anew from the pixels, at most 2560 of them: nothing of the file's own notes, its name or its folder is kept, and none of it is in the log. The picture goes to whatever model your vision row uses.
- **+ > Selfies** and **Photos**: yours, then everyone else's, to post or to answer with.

**Typing speed** (`wcTypeSpeed`, 50 to 200%): how fast NPCs type, over the pace each has of their own. The finger, the letters on their screen, the sounds and when the post appears go along; reading does not.

**Settings profiles** (SKSE menu > Profiles, and the gear page)

- Three ready made ones for how much of Oculory goes into prompts: **Smart lookback (default)**, **Fewest tokens** and **Everything, every time** (as before 2.6.5). Each shows what it would change before you use it, and the last change can be undone.
- Your own: keep the settings as they are under a name, update, rename and delete them. Keys, places on the screen and names you typed in are never touched. They are kept in `SKSE/Plugins/Oculory_Profiles.json`.

## 2.6.5

- **Only what the talk needs** (`snSmart`, on). What Oculory adds to SkyrimNet's prompts is chosen, no longer stacked:
  - *Talks*: the newest few of someone's posts, of what was written to them and of the channel, and beside those the older lines the talk touches: a name, a role ("the jarl of Solitude"), a thing or its kind ("a cheap weapon" finds the daggers). It looks through the last 500 posts (`snSmartBack`, 50 to 1,000), so older ones come up than before. Asked about the network, people get much more of it: the twelve newest lines and up to eight that match, longer. `src/RecallCore.h`, tested in `tests/live/recall.cpp`.
  - *Each with its day and time*: "today 2:05 PM", "yesterday 9:40 PM", "Loredas, 21st of Last Seed, 9:40 PM" (posts written from this version on; older ones have their day at most).
  - *Never twice*: a post that SkyrimNet's history already tells this person of is left out, also after a load; so is an offer posted again, and a post that stands there is not quoted again by its answers.
  - *In Oculory's own turns too*: when you write in World, a whisper, or party or faction chat, up to five older posts on it come along.
  - *Oculory's sites, when asked about*: the Lexicon's entry on how something works, the SkyBook page of up to two people the last words name, and Skyrim.net's front page (the quests, contests and special event with their hosts, how far they are themselves, the latest winners, the message of the day).
  - *Memories, diary pages, letters and plans*: their own newest posts and what was written to them, not the channel.
  - *SkyBook page*: one line of it, and the whole page when the talk is about it. *Who knows whom*: those the talk names, the close ones and a few more.
  - *History*: scrolling and browsing, and putting the device away for no reason that has to do with anybody, leave no event. What someone does on it right now is told live, as before.
  - *World knowledge*: the entry that is always there is shorter; the long ones come in subjects, so a talk gets the one it touches.
  - *World chat turns*: the people of that turn and twenty others by name instead of up to 400, the lore in short, eighteen of the Skyrim emojis (others every quarter of an hour), older pictures in their first words, two of the channel's own notices.
  - A turn reads 20 of the channel's lines by default (`wcPromptLines`, 30 before; a file still at 30 follows once).
  - `wcRecallOwn` and `wcRecallChannel` are the most of the newest that is given. Off = everything, as before.
- **Yes-or-no questions about one person** (put the device away? undress for selfies?) get who that person is, not their whole character sheet with inventory and quests.

## 2.6.4

- **The chatbox after a load is as it was.** A save's posts and whispers were put back in the order they were said only when every one of them had a time. Lines from before 2.0.4 have none, and since a save keeps up to a thousand posts, a long playthrough still had some: then all the whispers stood below all the posts, and they were all one saw. Such lines get their place before the first one with a time now, and whatever comes back is put in order, party and faction chat too.
- **The rest of the box is kept with the save**: what SkyrimNet and the game said, notifications and Oculory's own notes (the last 400), in their place between the posts. SkyrimNet's history, read after a load, adds only what is not there yet. It begins with the first save made with 2.6.4.
- Posts with a picture and no words were missing after a load. They come back.
- Where SkyrimNet keeps what came after the loaded save, the whispers of that time come back with the posts.
- **Oculory's World page: what you type goes to the channel you look at.** It went out as what the list beside the box said, Chat unless changed, whatever channel was open; so a line written in Party stood in World chat. The list is a button of Oculory's own now (the engine drew the old one white on white), and a pick there takes you to that channel. New lines come in while you write. `/p`, `/f`, `/1` to `/6` and the party's and friends' commands work there too; any other command, a `/w Name ...` above all, is held back and not posted for everyone to read. If you are in no party or no faction, it says so there.
- **Photos in the emoji panel.** A tab beside Memes with the pictures you took (photos, snips, selfies, the stills of your shorts), newest first, with a search in what they show: a click posts one with whatever is typed, as the reply when you are replying.
- **Quests count what you do.** Your own lines in party and faction chat were never counted, for quests or achievements. Your selfies and photos were counted as memes, never as selfies or photos. Quests for being hyped count how often, not what it was worth (one Spark finished the week's); new friends and new views count although an old friend or an earlier short has gone; gold you are paid for what you sell counts; answering somebody's WTB counts; leading a party that is already full counts; the shorts' quests are open to you since you can film. The page's numbers move while it is open.
- **People know their own SkyBook page** (`wcPageInTalks`, on): how many friends and who, standing, likes and hype, what is counted, achievements, pictures, shorts, work, a curse, and what friends wrote on it. In SkyrimNet's talks (`character_bio/7170_oculory_page`, decorator `oculory_page`), when you whisper to them, and when you name them in World and ask for something that stands there. Asked how many friends they have, they give the page's number.
- **Avatar rings sit where they belong on SkyBook**: on the Friends lists and cards they were drawn too small and to the left, on the big portrait they were cut off. A profile's likes, dislikes and hype said Today over the numbers of all time.

## 2.6.3

**Pictures**

- **Selfies in OStim scenes were taken from much too close.** Two things came together. OStim narrows the game's field of view to 45 degrees for its scenes (90 is usual), and Oculory's pictures were taken with whatever the game's was, so everything in them came out about two and a half times nearer: half a cheek. A picture has a field of view of its own now, whatever the game's is, for selfies, photos, eye pictures and a short's background alike. (The log says so once: `Pictures: the game's view is ... degrees`.)
- **The arm goes out.** The device was held for reading nearly where a selfie is taken from, so the arm had nowhere to go: a twitch, and back. In a scene people read with it near and low now, and for a selfie the arm goes as far out as it reaches, a little above the face and to its side, on the side with nobody between it and the face. The picture waits until the arm is there, and the arm stays out for another second. The hand stays the same from the first tap to the last. The lens sees as a phone's front camera does (70 degrees), upright to their face however they lie, with whoever is with them drawn into it; and it follows the face, which goes on moving. Where somebody is in front of the face from every side, no selfie is taken; it is looked at again later.
- **NR's passes do something.** Each pass after the first was given the same picture again, which for a still changes nothing: eight looked like one. Each works on the last one's picture now, so more passes are stronger. The setting starts anew at 2 (`nrRuns`, in place of `nrPasses`); from three or four on a picture can look painted. The log says how far each pass took the picture from the one that was shot.
- **Take a selfie and post it** (`TakeSelfieAndPost`, SkyrimNet's Actions v2, plugin API 22; with Selfies > They take pictures when asked). Ask somebody near you to take one, alone or with you, and to post it: it goes to World chat as soon as it is taken and described, with the words you agreed on, or their own. In a scene too (an NSFW one only where those may go in World chat).

**The buttons under your avatar**

- **Snip**: the same as the camera by the input line. Aim, take the picture, cut out the part you want.
- **Short**: films what you see, without the HUD, with Skyrim's sound, for up to 30 seconds (SkyTube shorts > Your own, at most, `wcShortsYours`); the open key stops it. It goes on SkyTube under your name, and its still into the chatbox: send it to World chat with a few words, and they become its title. It is filmed upright, the middle of your view.

**The chatbox**

- **A click on a post's words answers it**, with the post quoted above your line; **a right click copies them**. (Names and faces keep their own clicks, and so do a book of the Lexicon and other links in the words.) The quote shows what the post says, not only whose it is.
- **Other hotkeys off while typing** (The chatbox, `typeOnly`, on; the same switch is on the box's settings page). The box already took the keys out of the game's own input, but some mods ask Windows whether a key is down (SkyrimNet's hotkeys do), and overlays read the window's key messages: an x in a word was their hotkey too. While you type, they find no key pressed; another plugin that reads the game's keys before Oculory gets none either. All of it works again as soon as the box is closed and the keys are up. Alt+Tab, Alt+F4 and programs outside the game are left alone. A mod that looks these functions up by name while it runs is not reached.
- **Blocks** (Friends > Who blocks whom, `sbFriendShowBlocks`, and the box's Notices). People who can't stand each other block each other on SkyBook, seldom: with their answer to a friend request, or out of the blue between rivals and enemies. World chat shows it: "Hulda blocked Nazeem on SkyBook." A friendship ends with it, and for three weeks neither sends the other a request or whispers to them.
- The faces beside the posts stand in the middle between the window's edge and the words.

## 2.6.2

- **2.6.1 stopped the game whenever a save was loaded.** Clearing the last game's selfies before a load took a lock its own thread already had. Fixed.
- The whole plugin was searched for the same mistake (`tools/check/locks.py`, run it before a build), and two older ones are gone: `/friend add` to somebody who had already asked you, and a save whose chat journal is missing or damaged.
- What goes wrong while Oculory saves, loads or clears its data is written to the log now and no longer stops the game.

## 2.6.1

**Smooth again**

- **Quick pictures** (Pictures > Camera, `wcQuick`, `wcQuickFrames`). Where the hidden camera cannot be used (Community Shaders lights nothing in a second view of a frame), an NPC's picture stopped your view for 0.7 to 0.9 s and could flicker over the whole screen. Now it is two frames: one more frame of yours is drawn, and everything the effects, the upscaler and frame generation read of it is kept; two whole frames are drawn from the lens; the picture is taken as their effects would begin, and your own frame's data goes back in their place. Nothing has to settle before or after. The picture comes from before the upscaler, so it is enlarged and a little softer than a slow one; switch it off for those.
- **Stutters.** The turn in which people send friend requests held the game for about a third of a second with several hundred people in the channel, every 20 seconds or so. It is gone. The channel's list is made on a thread of its own and sent as what changed; it was the whole list to three pages each time somebody walked somewhere. Whatever holds the game's thread for 12 ms or more is now named in the log (`Slow: ...`).
- **The pages are quick.** The chatbox lays out the last 80 lines and brings the older ones as you scroll up (a thousand lines were laid out again at every reaction: 30 to 90 ms each time). Oculory's World page shows the newest 100 with a button for earlier ones (a third of a second a change before), and a closed browser draws nothing.
- **An invisible chatbox is fixed.** With several hundred posts and their reactions in a save, more was sent to the pages while they still loaded than Magelight keeps waiting for them (256 calls), and it dropped the rest, the one that shows the box among them. The box then took your typing but could not be seen until the game was started again. Nothing goes to a page now before it says it is there, a page asks again until it has been started, and a save's reactions travel together.
- **Windows' own cursor in the box** (The chatbox > Windows' own cursor, `typeWinCursor`). It moves at your monitor's rate, right with your hand, whatever the game's frame rate and with frame generation or without. Where Windows won't show it, the box draws its own as before, and the log says why.

**Clicks**

- **Names and faces.** A left click on a name in the chat puts `@Name` in your line, and so does the face beside the post now; Shift+click whispers and a right click opens the menu on both. The line you type in lights up for a moment. A click at the end of a quick move no longer misses, and Shift+click works while typing in the game.
- **In Oculory's browser** every name and face leads to that person's page, in posts, comments and World too. Clicks were lost when the page was drawn again between press and release.
- What the channel sends no longer ends the whisper you are writing or scrolls the chat back down while you read. The chatbox's **Notices** switches work.
- **Right click works while you type in the game.** The game numbers the right button 1 and a web page 2, so every right click on a name or a face arrived as a middle one, and the menu (whisper, invite, ignore, friend, report) never opened.

**Writing**

- **@ and two letters** bring a list of the people it could be, anywhere in a line and in every channel (those near you in Say). It grows upwards from the line with the best match at the bottom; the arrow keys go through it, Enter, Tab or a click takes one, Escape puts it away.
- **The up and down keys** go through the last 25 lines you sent, kept from one game to the next (`typed`). What you had begun to write waits below the newest.
- **Popcorn** (🍿) as an emoji and as a reaction, for you and for NPCs. It counts neither way: they sit back to watch.

**Pictures and people**

- **Your pictures are understood better.** The vision model is told who is in your cut and what they are (also when only a part of them is in it), and to leave light and angle out. Whoever comments goes by who is in it and by what you wrote with it. A remark on the light of a picture that has nothing wrong with it is left out.
- **The one you speak to answers**, also when an older post of theirs is still on its way.
- **The avatar scanner takes nearly everybody**, Valerica too. Scripts of their own no longer keep people out: Papyrus is never told that a copy exists. Each such copy is checked, and if one ever slipped through, the scanner goes back to leaving them out.
- **Asked for a picture, they take it** (Selfies > They take pictures when asked, `wcAskedPictures`). Two SkyrimNet actions (Actions v2, plugin API 22): `TakePhoto`, of a person or a thing near them, by name or whatever you look at, and `TakeSelfie`, alone or with somebody. They do it when they agree, within two minutes, as soon as they stand free. In first person your body is shown for the picture you are in.
- **NSFW selfies and photos have a storage of their own** (Selfies > NSFW selfies and photos): the folder `pictures/nsfw`, a limit of its own (`wcNsfwCount`), and whether they may go in World chat (`wcNsfwPost`) and show on SkyBook (`wcNsfwBook`). NSFW are those with somebody undressed in them or taken in a scene; the ones you have are moved there. None is taken with a child near.

**The device**

- **Nothing else in the hand.** A flagon, bread, a broom or whatever else somebody holds goes out of sight while their device is out and comes back after, wherever the animation hung it. 2.6.0 looked in five places for it and missed some. (A torch still keeps the device away, a shield on the arm stays.)
- **OStim scenes.** OStim flies the camera freely, and then the game does not make the call Oculory's work in each frame hung on: for as long as the scene went on, every device in Skyrim hung at a hand with no arm held up, and nobody took a picture. That work is now done as the world is drawn whenever the camera flies free (`tfc` and Photo Mode too).
- **The device in a scene** (Selfies > In scenes, `wcSceneArm`, needs NSFW). They hold it out before their face, on the side where nobody is, over the scene's animation. **Always** (the default): with the hand most out of the way, whatever it was doing. **When a hand is free**: only while one touches nobody. **Put away**: as before.
- **Selfies in scenes** are on with NSFW now (`wcSceneShots`; `wcSceneSelfies`, off by default, is no longer read), and in your own scenes too, with Quick pictures or the hidden camera.

## 2.6.0

- **A crash is fixed**: the game could stop a moment after somebody asked for something in Trade (WTB). It was there since 2.2.1.

**The device**

- **A real grip.** The device lies in the palm with the fingers round its edge and the thumb beside the glass, for the slate and for phones.
- **Hands no longer vanish** and leave the phone floating when you come close: a posed hand counts to what the game takes for the body's outline.
- **Hands full.** Whoever has a flagon, food, a broom, a drawn weapon or a torch in hand does not take the device out, and puts it away when they pick one up.
- **The slate** is dull grey bronze, without the grain and the mirror shine.
- **Its sounds are back**: every tap and swipe that is seen is heard, at any frame rate, and quieter with distance instead of gone.
- **EnaPoser's smartphone** (**Use EnaPoser's smartphone instead of the slate**), checked against its meshes: left-hand phones go by their own angle, so good poses are no longer put aside as "shows the screen to others" (`pose_hands.json` is looked at anew); the live screen's finger is in front of the glass, the picture fills the screen exactly, and its light is under the rear lens.

**Trade**

- **Cards for posts in people's own words** (World chat > Work, `dcPlain`). A post that sells something gets its card whoever wrote it: Oculory reads names, numbers and prices (`src/AdText.h`) and finds the things in the seller's own chest first, then among everything the game and your mods have. No model is asked. Where nothing in it exists ("decent stuff, DM me"), a merchant's card has some of what is really on their shelf.
- **Several things in one post** are a row of small buttons with an icon and the price. A click opens that thing's card under them, and **SOLD OUT** stands on the button when it is gone. Merchants' ready-made ads offer several things about half the time.
- **Requests** (WTB) have a card too: what is wanted, how many, what they pay. **Sell** takes it out of your pack, and never more than you have or they can pay.
- **Rooms and training.** **Rent** is the innkeeper's own renting: your gold, the bed yours for a day. **Train** opens the game's training menu with that trainer, its prices and its limit per level. Other work (rides, swords for hire) has **Whisper**.
- **Only in Trade, if you like** (`dcInWorld`, on; also on the chatbox's gear page as **Trade windows on posts**): switched off, a trade post seen in World is only its words, and its card is in the Trade channel. What is offered to you still shows.

**Skyrim.net and the chat**

- **The front page shows what is on**: who is on duty with avatars and what they can do, the quests of the day and the week with their hosts, the challenges open now, special events, the last winners, with buttons to their pages.
- **Message of the day** (`mdMotd`, `mdMotdSay`). Each morning of the game the Divine and the Prince on duty each have a word for everybody: on the front page, the moderators' page and in World. One request a game day.
- **Notices, switch by switch** (the chatbox's gear page, or World chat > Activity > Notices in World): friend requests and their answers, group invites, who left, rising flares, achievements, quests beginning, the message of the day, NPCs' whispers.
- **Pages no longer blink** in Oculory when a picture is taken or somebody posts: only what changed is drawn again.
- **The Flare shop's** cards no longer overlap and all have their background. **In the chat**, words no longer run under the avatars.

**Pictures**

- **Black selfies** (only hair, eyes and flames to be seen), with Community Shaders or an upscaler. The hidden camera now gives the game back its light for the second view, looks at each picture, and never posts an unlit one. When that happens it tries two other ways by itself (`hcWay`) and goes back to the old camera when none works (`hcUnlit`). **The second camera's test** tries all of them and says which gave a lit picture.
- **More people get a portrait** from the avatar scanner: scripts that do nothing by themselves no longer keep somebody out. Portraits that came out blank are found, put aside (`avatars/blank`) and taken again.
- **A short's folder** holds the film alone: its pictures are in `frames/` inside it. Shorts you have are tidied at the next start.
- **The cheese wheel** of a curse sits on the neck, not above it.

## 2.5.0

- **Quests** (World chat > Quests, `qsOn`). Each morning of the game a god, a Prince or a living dragon asks everybody for something, once a week for something bigger: 35 of the day, 15 of the week. The host picks from what can really be done that day (settings on, a trade for it around, not one just used) and announces it. You and the people of the channel race for it; whoever does it is paid 100 to 200 Flare points and 2 renown (500 to 1,000 and 10 for a week's). What you did before it was set does not count. Where only you can do a thing, a good day at their trade does for the others.
- **Challenges** (`chOn`): 50 contests with a deadline and one winner: memes, selfies, photos, shorts, captions, words. An answer to the host's post is an entry, one each (**Enter** on the post, `/enter your words`, or a picture). The channel likes and dislikes; the three best go to the host, with their pictures (`chVision`), who picks one, may overrule the crowd but must say why, and is not always kind to the others. Fewer than three entries: extended once, then called off with a complaint. NPCs brag, sulk, and remember it in SkyrimNet.
- **Special events** (`evOn`), every 3 to 10 game days: double Flare points, a sale, two factions against each other, a riddle, somebody in hiding, a dragon hunt, the best selfie or meme by the crowd alone, a Prince's wager, the most mudcrabs.
- **Champions.** Win or finish often for the same host and you are their champion, until somebody pleases them more. It stands on SkyBook.
- **The Hall of Echoes** (`skyrim.net/hall`): every winner with the picture or words, the score at the end, the host's verdict and the two who came next. Filters, who won most, who was robbed. Each has a code: write `H27` in World and it is a link with a preview, and whoever answers knows which one you mean; plain words ("yesterday's meme") work too. People comment there, on the newest most of all, and on an old one when it is brought up. Kept in `SKSE/Plugins/Oculory/hall`, one file for each playthrough, its pictures in `pictures/hall`; an older save hides later winners.
- **What cannot be bought.** 25 badges for the last step of an achievement, four frames for 15, 40, 90 and 160 steps, and wares for challenges won, a god's favour and special events: Flare > Only earned. What was reached before 2.5.0 is given after loading. Six new achievement ladders and three secrets.
- **Friends' pages.** Friends write on each other's pages on SkyBook, on yours too, and you on theirs; whoever's page it is answers (`sbWalls`).
- **The hidden camera** (Pictures > Camera, `hcOn`). NPCs' pictures are drawn off-screen, after your own frame and before anything of it is shown. Your view never jumps, nothing stands still, menus may be open, and several people take pictures at once (`hcPictures`, 3) or film (`hcShorts`, 1), up to 2,100 units (30 m) from you (`hcRange`).
  - How: the call that draws your view is wrapped and made once more with the camera at the NPC's lens; the frame buffer, colour, depth, motion vectors and the camera's matrices are kept before and put back after. One a frame at most. Its pixels are read some frames later on a worker, so nothing waits for them.
  - Each picture draws the world a second time, so that one frame takes about as long again. Pictures wait while the game runs below 30 frames a second (`hcFps`). At very high resolutions its copies take several hundred MB of the graphics card's memory, given back after two minutes without a picture.
  - **Finish** (`hcFinish`). Oculory's own: taken before the game's effects; your view is left alone, but with an upscaler the picture is only as large as the game really draws. The game's: effects and upscaler run for it too, which may leave a trace in your next frames.
  - Where the call is not found, after three failures in a row, or in Skyrim VR, pictures are taken as before. If the game stops while it draws, it is off at the next start, and says so.
  - Shorts at once share one recording of the game's sound, so two near each other hear one another.

## 2.4.0

- **The gods moderate World chat** (World chat > The moderators, `mdOn`). Each game day one Divine and one Daedric Prince are on duty, all 26 in turn (dragons are not among them). They step in when somebody posts the same thing over and over (four times, three with **Strict**), keeps after one person only to hurt them, or tells where somebody is who keeps it back. Quarrels, insults and boasts stay what the channel is for. The first time ends with a warning; whoever goes on within the week is cursed for a day (`mdHours`); from the third time it can be three hours of silence. Giving somebody's place away can bring a curse at once. The god on duty writes the message and the verdict in one go; the plugin decides how far they may go (`src/ModCore.h`), and settles it with ready words when no model answers.
- **Reporting** (`/report Name why`, the menu on a name, the button on a SkyBook page). The god reads what that person really wrote lately, and finds something in it or nothing.
- **An apology** in World halves what is left of a curse, or ends it.
- **80 curses**, at least three for each god (`src/CurseCore.h` has the book):
  - 38 on **words**, done by script to the finished message, so they cost no tokens and no model can forget them: cheese, backwards, alphabetical order, three footnotes, a bill, a mudcrab that writes along.
  - 12 on the **page**: an eye on the avatar that follows the pointer, an avatar that spoils by the hour, a target with an arrow for every post, tusks drawn on by somebody without talent, an engagement to a goat, an obituary.
  - 17 to be **seen** in the world: a dagger hilt in the back that everyone can see but them, a wheel of cheese for a head, a book that is overdue, a nest, a cloud with rain, a halo that slips.
  - The rest are **heard** or **happen**: chains, dogs, a bell; falling over nothing, sudden dances, sweeping, kneeling to whoever has more renown, and a chicken that stalks them all day and pecks.
  - Some have a worse form, for a second offence.
- **The game's own things.** The cheese, daggers, book, nest, spider eggs and price paper are Skyrim's models, with whatever textures you have installed: found by their file among the loaded forms, no plugin needed. Of Oculory's own are only plain shapes and lights (`tools/curses`).
- **Safe by design.** What is seen hangs on the loaded 3D alone and is never saved. Children are never cursed. Anyone with a part in a running quest, or essential or protected (your followers aside), only gets curses on words, pages and looks. Falls, dances and pecks wait for a calm moment: no scene, talk, fight, furniture, horse, water, drawn weapon or drop. No damage, no crime, no lasting change. The chicken is a ghost that nothing can hurt, and one left from an earlier session is taken away after loading.
- **You** are only warned, unless **You can be cursed too** is on (`mdYou`, off).
- **Everyone notices** (`snEventsCurses`). Warnings, curses and what they do go in SkyrimNet's history, and whoever talks near somebody cursed sees it for what it is: the hilt in the back, the cheese. The one with the hilt does not know until told. In World chat people know who is cursed, and tease.
- **The moderators' page** in Oculory (from the homepage, or `skyrim.net/moderators`): who is on duty, who is cursed or silenced and for what, what was done lately, and the book of all curses. A curse also stands on the card of a face or name and on SkyBook. The Lexicon has two new entries.
- **Try a curse** in the menu: on anyone of the channel, whatever they did, and take it off again.

## 2.3.0

- **Achievements** (World chat > Achievements, `lgOn`). 62 ladders and 40 secrets (68 and 43 since 2.5.0) for everyone of the channel and for you: what people post, how it is taken, friends, pictures, shorts and parties, what they sell, forge, brew, hunt or sing, and your dungeons, dragons, quests and words of power (what the game has counted so far counts). Steps are Bronze, Silver, Gold and Aetherium. Each gives Flare points and a little renown, and for good 0.1 to 1 % more of either (a secret 1 to 3 %), within limits you set. Gold and better, and whatever nobody had before, are news; people bring theirs up; writers know what they are close to. A SkyBook page has an **Achievements** tab with every ladder, the secrets found and Skyrim's most decorated. The catalogue is `SKSE/Plugins/Oculory/achievements.json`.
- **Taking part counts** (`lgActive`): friends, replies, pictures, shorts and their views, parties and the day's first post give points and a little renown, for everyone alike and at most 15 renown a day (`lgRenownDaily`).
- **Everyone has a living** (World chat > Work, `ecOn`). Sixteen trades work, buy and sell by the game's clock, wherever you are: ore goes to smiths, hides to tailors, meat to inns; prices follow what a town has; floods, wolves and lost carts make things scarce, and the Network says so. It is arithmetic in Oculory's own books: no shop or purse of the game is touched, and no request goes to the model. A SkyBook page shows someone's **work**, where, since when and what they did before; **Businesses** lists every shop, inn, mill and mine with who works there. Writers know how their own business goes.
- **SeverActions' Enterprises** (`ecEnterprises`). Whoever works for you or for another NPC has that job in Oculory too, with the date they were hired, read through SeverActions' published `sever_employment`. They join the channel, sell for the business in Trade, and the business has a page of its own.
- **What a business is called.** What the game calls its place (The Bannered Mare), also when you or another took it over. One in no such place gets a name from the model, once (`ecNames`). Yours: type one on its page, or press **Suggest a name**. SeverActions keeps a name for yours as well, but 4.9.6 lets no other mod read it. Oculory looks for `SAAPI_GetEnterpriseName` in its native API: as soon as a SeverActions has it, the name given there is the one shown here, follows every change, and replaces whatever Oculory had. The same goes for the date somebody was hired (`since` in `sever_employment`).
- **Trade, a channel of its own** (`wcTradeChannel`): the chatbox's Trade tab, /2 or /trade. World stays the one for everyone and everything else. Trade posts can show in World too (`wcTradeInWorld`).
- **Offer cards** (World chat > Work, `dcOn`). Whatever is for sale comes with a card on its post: the thing itself (its picture by Phantasm, as in SkyBook's shops), how many are left, the price, and **Buy**, **Haggle** and **Refuse**. With more than one the button asks how many and does the sum; Haggle asks for a price, then how many. The seller answers on the card, which changes where it stands: nothing new is posted. Others buy from it too, and when all are gone it greys out under a glowing SOLD OUT. Merchants sell from their real chest and makers the real thing (ore, pelts, wheat, blades, potions): your gold for the goods. A request (WTB) is answered with one, in Trade by name or in a whisper (**Deal** instead of Buy). No model writes any of it, haggling included (`src/OffersCore.h`), so trading costs no tokens; `dcWords` has it write the ads as before.
- **The card fits the window**: one row where there is width for it, the buttons under the thing where there isn't. The chat window has a least width and height, by the size of its text and avatars: a card stays whole, a post with its card fits, and no tab's name is cut. Larger text widens a window that is too small for it, and smaller text gives the room back. The type box now follows the window as it is resized.
- **You sell too** (`dcSell`): **Sell something** on the Trade tab, or **Offer Something** in the menu on a name, for all or for one, in Trade or in a whisper. People buy at what a thing is worth to them, with the purse they have, and haggle. Worn things, quest items and what you improved or enchanted are left out.
- **The offer window** (`dcPop`): an offer to you, or a bid for something of yours, also opens beside your avatar. `dcSide`: where you drag it (at first left of the avatar, right of it when there is no room), left, right, above or below.
- **Requests for work end in deals** (`dlOn`). Whoever asked and whoever answered settle it in a whisper: they haggle and agree on a price, or not; the work follows some hours or days later, and one in nine goes wrong, with a story to tell. **/deal** takes the last offer made to you.
- **Grudges and bounties** (`dlBeatings`, `dlBounties`). Someone cheated or mocked may hire a sellsword or a thief to give the other a beating: that one is laid up for some days and says so in World, not knowing who paid. Only on paper: nothing happens to them in the game, and never children, the gods or you. Bounties go on bandits. `dlDeaths` (off) lets one really die now and then: a named bandit far away, of no quest, no shop and no importance.
- **The Lexicon.** A guide to all of it, on Oculory: 34 entries begun by the Dwemer and kept by the gods, who write in the margins. Blue words lead to other entries, it can be searched, and what is switched off is not in it. People look things up in it too: when someone asks how something works or what is allowed, whoever answers has the entry (`src/Lexicon.cpp`, `tools/lexicon/make_lexicon.py`).
- **The gods quote it in chat** (`lxQuote`). When something said or done runs into an entry (spam, cruelty, a deal), a god who writes may quote it: the words turn blue, and a click opens the entry in a window over everything, with **See it in the Lexicon** for its page. Close, a click beside it or Escape shuts it. Whoever answers a question about the network may link to it as well, and so may you: `[[spam]]` or `[[spam|your own words]]`. The log, memories and voices get the plain words.
- **Where people are** (`plOn`). In World chat people used to know where everybody was: one model writes for several of them, and it was told each one's place. Now nobody knows it unless the person shows it, they are together, or it was said in the channel, and the place of someone who keeps it back is left out of the prompt altogether when others write in the same turn. SkyBook pages and the card on a name or face show the place, to everyone, to friends, or to nobody, as each person chose (innkeepers want to be found, thieves do not; now and then somebody changes it). Yours (`plShare`, friends at first): on your SkyBook page, on your avatar's card, or in the menu. Whoever travels with you never shows more than you do.
- **Doxxing** (`plDox`). Whoever tells World where somebody is who keeps it back, you included, loses 12 renown; the person shows their place to nobody for ten days and holds it against them; and a god soon warns them, quoting the Lexicon. Where somebody lives or works is no secret. `src/WhereCore.h` has the rules.
- **Longer history.** Each channel keeps its own last 1,000 lines (100 to 1,000, `historyLines`, in the menu and on the chatbox's gear page), and they come back with the save, party and faction chat too. NPCs can recall up to 250 of their own posts and of the channel's (100 before), and a World chat turn can read up to 250 lines (`wcPromptLines`, 30).
- **Where it all comes from.** The Dwemer built the network over some two thousand years, bargaining with gods and Princes for what it needed, and vanished; the gods have kept it since. World chat's prompt, the world knowledge and the Lexicon tell it alike. Nobody says what the gods get out of it, but now and then one of them speaks in World of their own deeds, shrines and champions (three in ten of their messages).
- **Bigger faces, thinner rings** in the chat by default: avatars at 200 %, their border at 10 %. Settings still at the old 100 % follow once.
- **Company for coin** (`ecNsfw`, off, needs `wcNsfw`): courtesans as a trade, grown-ups only, nothing described.

## 2.2.1

- **DLSS NR as soon as possible** (Pictures > Neural rendering, `nrAsap`, on). An NPC's picture is posted at once as taken, and NR goes over it right after, while you play, the newest first. **Wait between pictures** (`nrCooldown`, 0 to 60 s, 10) leaves the graphics card alone in between; none run during a fight. Off, NR waits until the game is paused or loading, as before. These two take the place of **When** (`nrWhen`).
- **Posted pictures show NR.** NR writes a picture's file over after it was posted, and the chat and Oculory went on showing the one they had loaded, while the menu showed the new one. They fetch the new one now.
- **Memes about more than the light.** Nearly every caption was about the lighting: the descriptions had to name each picture's flaws, and the prompt gave "me vs. this fort's lighting" as a sample, which came back word for word. A joke about the light is still fine, once among twelve posts with a picture; after one, the next writers are told it was just made, and a caption that makes it again is left out. The samples are gone, each turn gets another five of 52 ways a caption could go, and the last twelve captions are used up.
- **Livelier likes, dislikes and hype.** Reactions were rare (about one for every four posts) and never gathered: the prompt asked for few and told readers not to follow the crowd, and a post needed more than one reaction before anyone was shown it again, so one with a single like never came back. A post gets a second look from its first reaction on, within a minute or two and four times at most; people stack the emoji that is there or set their own beside it; the best and the worst post gather several. Readers can **hype** a post outright now (a boost was one like in fifty), rest two minutes after reacting instead of five, and **How freely** (Standing > Likes, dislikes and hype, `wcReactLevel`) sets few, normal or lots.
- **Whispers only with a reason.** Having met you, or living in the same town, was reason enough for a whisper, so they came out of nowhere and went between people with nothing to do with each other. Now there has to be an occasion from the last quarter of an hour: you wrote to or about them; someone wrote about you, and a person who knows you has something to say about it; or, between two NPCs, one named or answered the other and they know each other. Each occasion counts once, the same person waits half an hour, and the one picked may have nothing to say. **Merchants** never whisper an ad: only whoever just asked for a thing in World ("WTB ebony ingot", "anyone selling a healing potion?") hears from one who really has it in stock, with its real price, usually within a minute.
- **The salt shaker pours.** 🧂 is Oculory's own drawing now, tipped over with crystals of salt flying (each with 6 to 20 corners of its own), in the chat, Oculory and on live device screens (`tools/emoji/make_emoji.py`). It is a reaction too, a dislike: salty.
- **SkyTube as a real video site.** A menu (Home, Shorts, Trending, Friends, Liked shorts, the creators), a search over titles, names, places, words and tags, filter chips from the shorts' own tags, wide cards with the creator, views and age, and a shelf of new shorts. Each creator has a **channel** with their numbers, Latest, Popular and Oldest, and the friend button. The **player** fills the window's height, with like, dislike, sound and again beside it, what it is about, more from the same person and what is up next; the wheel over the picture or the arrow keys go on to the next. Dark and light, narrow windows too, and every page has its address (`skytube/@lydia`, `skytube/tag/whiterun`, `skytube/search?sweetroll`).
- **Replies as on Discord.** The arrow on a World post under the pointer answers it (in the chatbox and in Oculory's World chat): the type box shows whom, Escape drops it, and what goes out next is the reply, be it words, an emoji, a picture you took or a **meme**. The emoji panel has a **Memes** tab: everyone's meme pictures, with a search ("smug", "rage", a name); a click posts one, beside whatever is typed. A message of nothing but emojis (12 at most) is drawn big, on live device screens too. People do it as well: now and then a reply of theirs is an emoji alone, or one of their memes.
- **Mudcrabs.** Eighteen faces of one mudcrab, Oculory's own character: `:crabhappy:` `:crablol:` `:crabsad:` `:crabcry:` `:crabrage:` `:crabsmug:` `:crabthink:` `:crablove:` `:crabshock:` `:crabdead:` `:crabcozy:` `:crabclap:` `:crabparty:` `:crabyes:` `:crabno:` `:crabgold:` `:crabsleep:` `:crabsweat:`, in the emoji panel's Skyrim tab, in people's posts and on live device screens (`tools/emoji/crabs.py`). Oculory's World chat page draws all the Skyrim emojis now; it showed their codes.
- **People ask for things (WTB)** (World chat > Ads and requests, `wcAdsWanted`, on). Anyone of the channel may post that they want to buy something shops have right now, or need work done: a blade mended, a wound healed, a potion brewed, a bard, a guard, passage, a gown. A minute or two later someone answers: a merchant with the thing in stock, at its price, or a person of that trade who takes the work on, haggles or turns it down.
- **Taps heard when a finger lands.** In a phone pose from a pack, a three-second clip of typing went round while they wrote, over a pose that may tap once. The pose's own thumbs and fingers are watched now (`src/TapSense.h`): one sound for each that comes down on the screen, a key while they write, else a tap, and silence in between.
- **World knowledge.** A third SkyrimNet entry, "Oculory: how people use it", tells NPCs in a talk what the reactions mean, about hype, SkyBook friends, pictures and memes, and what is good manners in whispers. It says only what is switched on here.
- **Modern memes** (World chat > Writing, `wcModernMemes`, on). Six seven, let him cook, -1000 aura, he tryna ignore it, huss huss huss: 42 of them, each with a short guide: what it means, when and what for people use it in a message or a caption, and how they say it out loud. In half of the turns (`wcModernMemesChance`) the writers get four to pick from: none just used, none given lately, and first the ones the last messages call for (someone asks how many). At most one per answer, only where it fits, in Skyrim's terms, by who they are. They are in `SKSE/Plugins/Oculory/modern_memes.json`: add your own, it is read again when it changes.
- **Modern memes in talks too** (`wcMemeTalk`, off): the one speaking in a SkyrimNet talk has a few in mind in 15 of 100 answers (`wcMemeTalkChance`), and may say one if it fits, never in grief, danger or a tender moment (prompt part `user_final_instructions/0173_oculory_memes`, decorator `oculory_memes`).
- **No one lying down in memes.** A meme picture without a pose of its own shows the person as they are in the world, so someone asleep came out as a "hero pose" on their back. Only people on their feet are taken, no lying or sleeping idle is played, and the "sleep" meme is gone. Bad ones already taken: **Delete** or **Take theirs again**.

## 2.2.0

- **Arms, hair and capes no longer break into lines.** While an NPC held a device up, their arm was worked out from the arm of the frame before whenever the game had not animated them in between: in a paused game (the SKSE menu, for one), or out of view. Each turn multiplied the last one's rounding, and within a second or so the arm was no number at all. Physics (HDT-SMP) keeps hair and capes off the arms, so they went with it, and stayed broken. Now every frame starts from the animation's own arm, nothing is touched while the game is paused, a broken result is never used, and only the arms are refreshed, not the whole body. The selfie's arm has the same care.
  - Hair or a cape already broken in your game: `smp reset` in the console, or a reload.
- **The device goes with the body.** It was placed by where the game says the character stands and faces, smoothed; the drawn body parts from that when they turn, run, sit down or get up, so the arms came after it. It goes by the chest's own bones now, never more than three degrees or a centimetre behind, and hangs on the hand itself.
- **A better hold.** The hand is put round the device, not the device near the hand: the palm behind it, the fingers across its back, the thumb up the edge. The other hand's index finger, measured on each skeleton, touches the glass where it should; it used to overshoot. The device stays clear of the chest whatever its size, and the forearm takes its share of the wrist's turn. `tests/live/arm.cpp` runs the same code on a skeleton.
- **The red number is a list.** Click it beside the chatbox: friend requests and group invitations with Accept and Decline, whispers with Reply, answers and mentions with the post itself, and what you have read already below, dimmed. Escape or a click elsewhere closes it.
- **Covered faces are kept.** A blindfold, a mask, a helmet, a hat, glasses or a beard is part of the look and no longer a reason to throw an NPC's picture away. Selfies > **What covers a face** has a switch for each kind to refuse, all off.
- **Less of a stutter for a picture.** Its pixels are fetched without the game waiting for the graphics card (8 to 84 ms before, by how busy the card was). Your view still stands still for the frames of the picture itself, some fourteen, which shows when you move and not when you stand: the log says how long each time ("your view stood still for ..."). The second camera is what will end that.
- **Shorts no longer flicker, and are sharp.** What flickered: the "flash" effect sent a white flash twice a second to the end of the short; the person was cut out of Phantasm's plain backdrop by a colour guessed afresh for each frame from its corners, which a shoulder or a cape covers; frames half drawn or drawn while they were hidden were kept; torchlight changed their brightness from frame to frame; and SkyTube gave the picture's element a new file fifteen times a second, which could leave it empty for a moment.
  - Now: one soft flash; their own outline from Phantasm (1.4.0; before it, one colour for the whole short); frames that came wrong are left out (Oculory.log says how many); steady light; and the page draws a frame only once it is there, by the clock, in step with the sound.
  - 720 x 1280 for the MP4 and the page (576 x 1024 and 360 x 640 before), the MP4 at 8 Mbit/s, and the background at its full size with a softness of your choice (`wcShortsSoft`). Shorts already made stay as they are.
- **A photo and a selfie at once**, from two buttons under your avatar beside the chatbox (while the box is open). The photo is what you are looking at, whole. The selfie is you, head and shoulders, drawn by Phantasm as you look now, before what is behind you; it works in first person too. Both go in World chat's picture slot, are described, and the box opens again with what you had typed.
- **Open the folder** buttons in the menu for selfies, photos, eye pictures, your own pictures and shorts: Windows Explorer, the newest one picked out, where the files really are under Mod Organizer.
- **No typing on a screen shown to others.** Each of EnaPoser's phone poses is measured once it has settled: one whose screen looks away from their own face gives way to another, for reading, typing and selfies, and is not used again once seen twice (`pose_hands.json`).
- **Eyes in place in Phantasm's pictures.** In memes and portraits the eyeballs could sit too high and aside, with a dark gap under them, whatever the expression. Phantasm takes the game's current look (a glance down, a squint) off a face before it puts an expression on, and the game names such looks for faces it no longer redraws. Their face is held at rest while a picture is taken. Pictures already taken stay as they are: delete the bad ones in the menu and they are taken again.
- **Lips move in shorts.** The mood goes on their own face, which the film follows; Phantasm's expression held the mouth still.
- **`/r`** answers whoever really whispered to you last. The sample line on the box's settings page ("Lydia") counted as a whisper, so `/r` answered Lydia. At the space after `/r` (or `/reply`) the box turns to "Tell Name:" by itself.
- **Avatar sizes up to 300%**, for the chat's faces and your own.

## 2.1.9

- **A second camera, to try** (Pictures > Camera > **The second camera**; the hidden camera since 2.5.0). At that time your own camera jumps to an NPC's lens for each picture and the world stands still meanwhile. The test draws the world a second time within one frame, after yours, from in front of whoever is nearest to you; your camera is not seen to move and no frame of yours is held. The test says whether it can. Since 2.6.0 it goes through each way of beginning the second view (`hcWay`) and saves `second_camera_way_0.jpg` to `_2.jpg` and your own view beside the log.
  - It takes three goes in about five seconds: a view taken before the game's effects, one with them (tone mapping, the upscaler), and a run of twelve, as a short would need. Oculory.log then says what each cost the processor and the graphics card, and how much your own view changed from frame to frame before and after ("Second camera test: ..."). The two pictures are put beside the log, in the `Oculory` folder.
  - How: the call in `Main::DrawWorld` that draws your view (`Main::RenderPlayerView`) is wrapped, and called once more with the camera moved. The frame buffer, the main colour and depth, the motion vectors and the camera matrices the engine keeps between frames are kept before it and put back after it. It is hooked the first time the test is run, not before.
  - Save first. Not for Skyrim VR.
- **Distances in metres too.** Each setting in game units shows what it is in metres beside it: "210 units (3 m)", "200 units (2.86 m)" (70 units to a metre).

## 2.1.8

- **An NPC's picture never shows on your screen.** The game draws it from their lens, and the screen used to be held at the very end of the frame. Frame generation (DLSS's through Streamline, for one) makes its in-between frames from a copy of the scene taken before the HUD, so for a third of a second you saw the picture itself, without the HUD. Now it is taken out where the finished scene leaves the game's post-processing, and your own last view goes back into the frame right there. The HUD and Oculory's box stay on and live; only the world stands still for that moment.
  - Whether this works with your mods is looked at on the first frames of play (Oculory.log: "NPCs' pictures are taken out of the frame before it is shown"). Where it does not, NPCs take no pictures at all rather than one that shows: **Never show NPCs' pictures on your screen** (`wcPictureHidden`, on).
  - ReShade's depth of field is no longer switched off for a picture: the picture is taken before ReShade, which goes on over your own view.
  - A short's background takes three frames instead of ten.
- **The arms come up.** The arm that holds the device and the hand on its screen are moved from the shoulder: the elbow bent, the device in front of the chest, the screen to the face. The reach gave up without a word when the skeleton has nodes between the arm's bones, as extended skeletons (XPMSSE and what builds on it) do, so NPCs stood in their idle pose with only a hand turned round the device. The device is held a little higher and nearer the middle, and drifts a little, as a held one does.
- **Live screens are no longer black.** Each live screen has a texture object of its own now, with no file to load; two screens could end up on the engine's one shared black texture. The picture is on the glass as its surface and its glow.
- **One sound at a time from a device.** The typing was started again on every frame until the engine said it was playing, a dozen on top of each other. Now a device has one voice: a tap or a key is left out while the last sound still plays; the camera and "sent" cut in.
  - Typing is one key sound for each key the finger really hits (`key_*.wav`, six to each kind), not a clip that runs by itself.
  - They type slower: at most about four keys a second (six before), three when the hand moves without a live screen.
- **DLSS NR that could not start** kept one processor core busy while the game was paused, once pictures waited for a quiet moment. They are no longer queued then.

## 2.1.7

- **SkyrimNet knows why someone stopped.** Two more events of Oculory's own type (`oculory_activity`), each with what they were doing on the device:
  - **Interrupted**, by whom or what: a fight and with whom (theirs or yours), someone asking them to put it away for a talk, a telling-off at court and by whom, being knocked down, a fall, an alarm. "Lydia was interrupted while writing a post on their resonator: a fight broke out with a bandit".
  - **Put away by choice**, and why: to sleep, to work and at what, to swim or ride, to sneak (along with you), to have a weapon in hand, to give someone their full attention, to follow you, for a break, because they were done with it, or after seeing someone else told off. "Farkas was reading World chat on their resonator and decided to put it away to work at the forge".
  - Also for a selfie, a photo or a short that is cut short. The same reason for the same person at most once in two minutes, and not for a device that had only just come out. Settings (World chat > SkyrimNet): **Interrupted on the device** (`snEventsInterrupted`), **Put away by choice** (`snEventsPutAway`), both on.
- **They talk with the device in hand.** A talk no longer puts it away: not Skyrim's dialogue menu, not its scripted lines, not SkyrimNet's. They look up at whoever they talk to about half the time. A selfie under way goes on too; they only don't walk off to take one in the middle of a talk from the dialogue menu, or start a short whose sound the talk would be.
  - **Unless asked.** Tell them to put it away through SkyrimNet, and they do or refuse, whichever is like them (action `PutResonatorAway`). They may also choose to give someone their full attention. An NPC who minds ("look at me when I talk to you") tells another to put theirs away (action `AskToPutResonatorAway`).
  - **They may refuse.** Asked by you, their own reply decides. Asked by an NPC, the LLM decides from their character, who asks and what that person is to them, how it was asked, what they are in the middle of and what they have already answered (prompt `oculory_put_away`, on Oculory's LLM row). Someone who refuses keeps it in hand, says so if they had not answered yet, and it goes in SkyrimNet's history with the reason (`refused`, under **Interrupted on the device**); they are not asked again by the same person in that talk. With no answer from the LLM they go along with it.
  - It stays away until that talk is over: both quiet for 45 seconds of play, or 13 m apart.
  - The one speaking is told who is on their device, and what they are doing on it (prompt part `user_final_instructions/0172_oculory_device`, decorator `oculory_device`).
  - Setting: **Can be asked to put it away** (`wcTalkAway`, on). Needs SkyrimNet with Actions v2 (plugin API 22); without it a talk just goes on with the device in hand.
- **A phone's sounds.** Typing, the scroll tap, the camera and "sent" are new and softer. Each comes in four, picked at random; every one has its share in the menu, 25% by default (the device's sounds):
  - **Typing** (`wcTyping*`, rolled for each post) and **scroll taps** (`wcTap*`, rolled each time a device comes out): round, light or deep bubbles, or Android's keyboard.
  - **Camera** (`wcCamera*`, rolled for each picture): a recorded shutter, warm, soft or clear, or Android's camera.
  - **Sent** (`wcSent*`, rolled for each post): two warm notes, one soft note, the same lower, or two bubbles.
  - Only how the shares of one kind compare counts: 0 never comes up, 100 for one and 0 for the rest is always that one, and all four at 0 is silence.
  - **Hear them** plays one of each once the menu is closed. **Device sounds volume** now goes to 200%.
  - They are made from the Android Open Source Project's interface sounds (Apache License 2.0; `SKSE/Plugins/Oculory/Licenses/AOSP-sounds.txt`), in `Data/Sound/FX/Oculory/device`.

## 2.1.6

- **NPCs stay on their device.** World chat's people whose 3D is loaded have it out whenever nothing needs their hands: standing, sitting, walking, running, following you. It is a controlled animation, not an AI package: only their arms are Oculory's, so whatever package they run (a follower mod's too) goes on. One list puts it away: a fight (theirs or yours), a drawn weapon, you talking to them, a scene, sleep, work at a bench or a forge, water, a horse, sneaking, an alarm, a picture. Sitting down, a sprint or an animation puts it away only when it lasts. **Phone use** in the menu shows who is on theirs and what keeps the others' away.
- **The arm really comes up.** The arm that holds the device was set in an animation call most NPCs never go through, so the device hung at a lowered hand. It is now set once a frame, after the game's animation, for everyone holding one. They look at the screen, with a glance up now and then.
- **Automatic** (`wcAuto`, on). What they do on it follows what goes on around them, not timers: they read what they have not read yet for as long as that takes; look up who wrote it; go to the Flare shop when they have earned points; film a short where nobody has yet; take selfies while there is something new around them to take one with; react when the talk has settled over something new; send friend requests as they get to know each other. At court they are told off when they are seen at it; those who see it put theirs away too. The sliders for all that are gone from the menu while it is on.
- **Nothing unseen** (**Only with the device in hand**, `wcPhysical`, on). Everyone whose 3D is loaded posts, answers, reacts, whispers, shops and befriends with the device in hand, or not at all; a line put off for three minutes is dropped. In a talk they know World chat, whispers and party chat only as they were when they last looked, and SkyrimNet's note of a post goes only to those with their device out. People far off write as before.
- **What they do stands still while the game is paused.** Their time on the device and a shot under way were counted by the clock on the wall, so a menu left open used them up.
- **Screens that stayed black.** A live screen's texture was put behind the placeholder once; when the engine loaded or streamed that placeholder again, its own near-black picture was back for good. It is Oculory's own texture now, checked every frame, and the screens are brighter (**Live screen brightness**, `wcLiveBright`). The log says what is on the first few screens two seconds after they come on.
- **No more blink at a picture.** The game's menus were switched off for the frames an NPC's picture is read from, and Magelight UI draws every mod's HUD in that same pass, so all of it went too. Nothing is hidden now: the picture is the frame from just before the HUD is drawn (**Keep the HUD on**, `wcKeepHud`).
- **Pop-ups** (friend requests, group invitations; both off by default) in Oculory's own look, with the mouse: Left and Right or A and D choose, Enter or E answers, Escape leaves it for later, and the choice glows. They take no other key and never come up in a fight, a talk or a menu. The scanner's window takes the same keys, and its question after a load is off by default too.
- **Red numbers.** Whispers to you, answers and mentions, friend requests and invitations are counted on your avatar, on Oculory's SkyBook tab and on your page there, which has a **Notifications** tab. Whispers and posts are read when you open the chatbox, everything when you open your page.
- **"'s" at the front of a post.** "@Name's ..." lost the name when the @ was taken off a reply.

## 2.1.5

- **Live screens follow what the NPC does (phases 2 to 4).** The screen of a device in view shows what its holder is doing on it, in time with the hand: the post they write typed key by key on its keyboard (a slip and a backspace now and then) and sent as it goes out in World chat (or into party or faction chat, or a whisper); the post they react to scrolled to and held, the reaction bar opening and the emoji tapped as the reaction lands, its count going up (a boost picked from the hype sheet); the SkyBook page they look through, with that person's pictures (one opened full screen) and posts; the Flare shop, the item they look at and what they buy, their points going down; the camera open while they line up a selfie or a photo, the shutter, then the photo itself and a filter or two tried before they keep it; the SkyTube editor for a short they post (the filter picked, the title typed, the upload); and whispers and party lines sliding in as banners. A device that has just come out opens from its lock screen (the game's time and date, what came in) with a swipe up and its home screen. Drawn by Oculory from the game's own data; `tests/live/apps.cpp` films every screen with no game. Settings: **The screen follows what they do**, **Lock and home screens**.
- **The live screen on EnaPoser's phone.** With the phone as everyone's device (**Use EnaPoser's smartphone instead of the slate**), its screen panel ("Picture") shows the same live screen. The panel is measured once from its mesh (its vertices: which part of the texture it shows, its size and face, logged as `Live screens: EnaPoser's phone panel: ...`), so the picture fits it and the fingertip lands where the screen has it. Setting: **On EnaPoser's phone too**.
- **Reactions read the whole post.** A reply's quote is cut short and the post itself kept whole (all of it was cut at 220 characters, so a reader judged half a post); a post drawing attention is no longer also listed among the earlier ones; the party no longer reads every pass (each follower about every other one), and anyone who reacted rests five minutes unless a new post names them. **Row for reactions** (`wcReactVariant`) puts the reactions turn on a row of its own, for a fast model without thinking.
- **World chat: the player's whereabouts under a heading of its own.** Right after the speech styles, the "travelling with" lines read as the last writer's, and a writer far away wrote as if they were in your camp.
- **Selfies: retakes come back.** The guard on a shot (15 s) ran out during the tapping after it (about 10 s), so a retake was dropped as "never came back", and a menu that paused the game used it up too. It waits while the shot is under way. The sandbox's activity log now says why a selfie could not be taken.
- **The avatar scanner asks after a load again.** The plugins' records were read in the same second the ask fell due, so the first load of a session never asked. It waits for them now, and the log says why it does not ask (none or too few missing, the ask off, not a quiet moment).
- **No SkyrimNet row for a studio copy.** SkyrimNet keeps a row for every named actor near you, and each copy left one (an empty name with an id). The NPC's own name is now empty for the few seconds a copy of them is out (SkyrimNet leaves out an actor with no name), and put back when the copy is gone; never while that NPC is loaded somewhere. Rows earlier scans left stay in SkyrimNet's database. Setting: **No SkyrimNet row for a copy** (`stNoRows`).

## 2.1.4

- **Typing without a menu.** Enter opens the box on its own HUD view: Oculory takes the keyboard and the mouse from the game while you type (a hook on the game's input, checked before it is patched), so no menu opens, the health bar and other HUD stay, nothing is redrawn and the game goes on. The type box is a box of its own you drag, size and lock; the box draws its own cursor while you type, for dragging, buttons, the emoji panel and names. Where a menu has the cursor, or with **Type without leaving the game** off, the box takes the keyboard through Magelight's UI mode as before (for an input method, or to pause the game).
- **Who knows whom.** How each pair of people knows each other is kept with the save and added to as it happens (the game's relationships, guild, town, SkyrimNet's talks and shared events, travelling together, the network). World chat's writers know each other only that well; SkyBook profiles show it (Knows); SkyrimNet's talks (`character_bio/7160_oculory_ties`), party, faction and invite turns, whispers and the Sandbox use it.
- **SkyBook friends.** NPCs send each other friend requests and answer them as they would, shown in World chat if you like ("Friend request: Lydia > Mjoll the Lioness", then the answer); NPCs with a reason send you one; you send them from profiles, the name menu or `/friend add Name`. Friends show on profiles and count in who knows whom. Without SkyrimNet, requests and answers go by who knows whom.
- **Events in SkyrimNet's history.** Posts, whispers with you, reading the channel, selfies and photos, shorts and friendships of people near you are events of Oculory's own type, `oculory_activity`, so talks afterwards know them.
- **In step with SkyrimNet's history.** Oculory keeps a journal of each playthrough; when you load an older save and SkyrimNet keeps what came after it, World chat's posts, who knows whom and friends come back as they were too. Cleared, World chat is as the save has it.
- **Playthroughs and saves, told apart.** Each playthrough has an ID kept with its saves, and each save is a numbered point that says which one it goes on from (branches told apart), with the game's name for it, listed beside the journal. SkyrimNet or not.
- **SkyrimNet optional, found and followed.** Found at start (or later), its parts turn on by themselves; until then they are greyed out. Its settings page for Oculory has the SkyrimNet-facing switches, applied when changed there. A row with no model ("Model name is required") falls back to SkyrimNet's default model.
- **Sleeping and incapacitated NPCs stay off Oculory** (asleep, unconscious, bleeding out, paralysed, in a fight, held captive): no posts, reactions, whispers, selfies or party lines; your whisper waits until they can answer.
- **Device sounds within 3 m, fading**, and only from real finger touches in time with the live screens, in and out of the Sandbox. The Sandbox has a range of its own (2000) and works with SeverActions' waiting followers.
- **Live screens (phase 1).** An NPC's device shows the World feed live, scrolling with their fingertip.
- **The picture flash** is held until the box has redrawn; the chatbox's view swap waits for the compositor; the probe records the HUD.

## 2.1.3

- **A new slate.** A phone's width and shape (8 x 16.6; 12 x 17 before, wider than the phones it stands in for, so it went through the fingers round it). The screen fills the face to a thin, even border that follows the body's corners; the front camera and its light sit in an island at the top of the screen, and the back has a raised camera island with two lenses, a light and a sensor. The bronze is polished metal now (an environment map and a mask: it reflects), and the camera light in use glows. Photos on its screen are cut to the new screen's shape.
- **The slate no longer turns into the pose's phone.** After a selfie the slate went away while the pose still held EnaPoser's phone, and that phone was shown again at once. It stays hidden until the pose lets go of it.
- **Posted memes, kept and checked.** Each meme picture an NPC posts in World chat is copied to `pictures/posted` (with its preview), and kept when their own picture is deleted or taken again. The menu's pictures tab lists them under **Posted memes**, newest first, the ones not checked yet first: tick **Checked**, **Remove** a copy, or **Not again** to delete the NPC's own picture so it is not posted again (another is taken in its place).
- **The News avatar is a mudcrab** shouting the news through a brass megaphone held in its claw, the other claw raised (`tools/sigils`).
- **Phantasm 1.4.0.** Its API header is updated (no changes Oculory needed). The five meme pictures that are only a face (an eye roll, a wink...) stay off: they were to use a face hint expected in 1.4.0, which came without it, and taken without it they show no such face.
- **One download.** The PrismaUI download is not made for now; the plugin still draws through PrismaUI when its page is installed by hand.

## 2.1.2

- **Device sounds come from the device.** A sound made from a file has no output model, and the engine played it flat, at your character's head, whoever's device it was. Each one now goes through one of the game's 3D output models (HRTF first: placed left and right, before and behind), follows the hand holding the device and fades with distance; out of earshot it is not played. The log names the model at the first sound. Your own (the menu's test) stays flat.
- **Scrolling taps, typing types.** Scrolling plays a short tap (`slate_tap.wav`) every few seconds instead of 3.2 s of typing; only writing a post plays the typing, a little quieter (60%).
- **Fingers move on the screen.** Typing is about five keys a second, the finger lifting and gliding between keys; scrolling is swipes up and down with a tap now and then.
- **The sandbox holds.** In the Oculory Sandbox only a fight (theirs or yours, or a drawn weapon) or catching up with you (more than 2000 units apart, or a follower sprinting after you) ends a session. Animations, furniture, sitting down or getting up no longer put the device down; water, a horse, a scene, you talking to them or sleep pause it, however long, and it comes back after.
- **The chatbox does not redraw when it opens.** The space for the text field is always kept at the bottom; the hotkey shows the tabs and buttons over the top of the box and puts the cursor in the text field. Nothing moves.
- **The browser's hotkey closes it too.**
- **Party and faction chat** (from a report on the logs): invites written with "From"/"To" labels are read; party names are cleaned (no more parties called "->"); at most one invite a turn, and whether anyone invites at all is a roll (**Chance someone invites**, 35%), with you invited at most every 45 minutes (**You, at most every**); a member named short ("Hesta" for "Hesta the Tall") keeps their line; the prompts tell the model never to write for you.
- **Looping model answers are cut.** A run of the same sign is cut to three, a line of nothing but quote marks is dropped, the 400-byte cut never splits a sign, a stray quote or a leftover "’s " at the start goes, and a reply number ("re #4") is taken out after a leading @Name or a copied "(replying to ...)" note.
- **A one-time note** in the chatbox after the update: Oculory's LLM row is oculory_network; choose its model on SkyrimNet's AI > LLMs page.
- The avatar studio's background portraits no longer try the same person again after a failure in the same session (one failed five times in twelve minutes), and pick at random from who is missing.

## 2.1.1

- **The Oculory Sandbox** (Selfies > Sandbox). A short interruption (sitting down, getting up, a sprint to catch up, furniture or an idle marker taking them over) puts the device down for a moment; it comes back when they settle, and seated they keep it. Only an interruption over 12 s, or a fight, a drawn weapon, water, a horse, an OStim scene, you talking to them or sleep puts it away. Followers keep it out until you are 2000 units away and are picked from that far. The activity log names what ended a session.
- **Sounds** are asked for by their data-relative path (`Sound\FX\Oculory\...`) at priority 128, as the engine expects; 2.1.0 and before asked for `Data\Sound\...` at priority 0, which the game took but never played. The first plays of each are checked a moment later in the log.
- **DLSS NR in a quiet moment** (Pictures > Neural rendering, **When**). An NPC's picture is saved as taken, and NR goes over its file the next time the game is paused (a menu, the map, the inventory) or loading; it took the GPU for about a second per picture in play. **At once** is the old way. Your own pictures go through at once.
- **Frames before the picture: 10** (3 before). Temporal upscalers (DLSS, FSR, TAA) build each frame from earlier ones; right after the camera's jump to an NPC's lens the third frame was soft and low-res. A setting still at 3 is raised once.
- **Pose pictures** are aimed at the face (Phantasm's face aim, zoomed out), and every NPC picture (Pictures > Each NPC's pictures) is cut down to the figure: a square around it, found from its edges against the smooth backdrop and floor. The pose pictures taken before are deleted once and taken again.
- **Retake all** (Selfies > Each NPC's selfies): asks first, deletes that NPC's selfies and photos (not eye pictures), and they take as many new ones, at once if free near you, else first in line, with any subject.
- **The News avatar** is a painted emblem (`avatars/emblem_news.png`, from `tools/sigils`): a mudcrab shouting the news through a brass megaphone, one great claw raised (2.1.3; a herald's horn over a broadsheet before).
- **Avatars** (the gear page): **Avatar border** 0 to 300% (0: no ring) and **Flare on the border**: tiers 3 and up light the ring as their name (Resonant breathes, Harmonic to Ascendant have light running round it, Heartsung beats, Et'Ada turns through a prism; the last 40 lines move). **Text size** from 5.
- **Settings**: **Between sessions** 10 s to 1 h (seconds now, carried over from minutes), **Selfies per session** up to 25, the sandbox's **At once, at most** 0 to 50 or Unlimited, **Smack animations** a pick list of the idles named like a punch, kick, slap or shove.
- The portrait scanner's rows hold their circles in one column; the menu's picture tooltips wrap at a quarter of the screen.

## SkyTube shorts (2.1.0)

People of World chat near you film shorts on their device and post them to SkyTube, in Oculory's browser. (Selfies > Shorts, on; needs Phantasm 1.0.0+ and SkyrimNet.)

- **Who and when.** The Oculory Sandbox's last step may be a short (Selfies > Sandbox), at most one every 10 minutes (**One short every**). **Film one** in the menu has the nearest free person of World chat film one now.
- **Who films (Selfies > Shorts, Who films shorts and Factions).** Only the people of World chat in the ticked groups: by default jarls and their courts, guilds and factions, legends, notable townsfolk, followers, people you added, quest givers and the merchants and trainers who advertise. Unticked by default: everyday locals, people you have merely met, and guards (never, whatever their group, unless ticked). Each faction can be unticked too (its members then film none).
- **The plan.** The model plans it from who they are, where they are and what they posted lately (`oculory_short.prompt`, on Oculory's LLM row): a title, what they will say, up to three lines of words on screen with their times and styles (POV line, big words, caption box, neon, small), a filter (Plain, Old Scroll, Frostfall, Dwemer, Moonlit, Sanguine, Skooma, Ethereal, Noir, Sovngarde, Daedric, Apocrypha), up to three effects (handheld, slow push in, punch zoom on the punchline, beat flashes, letterbox, resonance glitch, sparkles, snow, embers), the face they pull and hashtags. Or nothing, if they would not film one now.
- **Filming.** The device comes out and they tap at it while the plan comes, then it comes up by the arm alone toward a lens before their face.
  - **The background** is a frame from that lens with them hidden (the camera hop selfies use), softened like a phone's portrait mode: the real place behind them, from where they hold the device, out of focus the way a phone's selfie camera blurs it. Standing, it is one frame that drifts in very slowly (people and flames behind them hold still, but blurred, as in portrait mode). Walking, a new frame is taken every 2.5 s (**A new background every**), each falling back as they walk away from it and crossfading into the next. Each new frame is one camera hop: your view holds still for three frames.
  - **They are filmed moving** by a Phantasm live view of them: their live bones (the arm holding the device, the face they pull), the place's own light, aimed at the face. About 15 pictures a second are cut out of the view's plain backdrop (only from its edges inward, so dark parts of the figure stay) and laid over the background.
  - **They say their piece out loud**, in their SkyrimNet voice, which you hear in the world. That comes from a SkyrimNet event of Oculory's own, `oculory_short_cue`, which makes them speak at once and is never stored, printed by `0171_oculory_short_cue.prompt`. The words SkyrimNet says they said become the captions.
  - **The sound:** while they film, Skyrim's own sound is recorded (Windows' per-process capture: only Skyrim, never Discord or music). So the short has their voice, the place around them and the timing of the moment, as a real phone would. It needs Windows 11 and them within earshot. On Windows 10, or with **Record Skyrim's sound** off, a short has captions and words on screen only.
  - **Walking shorts** (**Walking shorts**, on): the plan may have them film it walking, a walk-and-talk, when they are within 1500 units of you (**Walking only within**). The game draws and animates people in full only near you. They walk 10 to 14 m on (Actor.PathToReference, as selfie sessions walk) with the device held up by the arm alone, the lens kept before their face, in the walking animation. Too far from you mid-way, they stop and finish standing.
  - Afterwards they tap away at it for 8 to 12 seconds (posting it), then put it away.
- **The short.** Cut to what they said with a moment either side (5 to 25 s, **At most**), 15 frames a second, the filter and effects drawn in. Each short has a folder beside the page's pictures, `shorts/<id>/`:
  - `short.mp4`: H.264 with AAC sound, the words on screen and the captions drawn in, for watching or sharing outside the game (through Windows' Media Foundation; an N edition of Windows needs the Media Feature Pack).
  - `frames/`: the pictures SkyTube's page plays (`f0000.jpg`...), `thumb.jpg` and `short.json` (the plan, the captions with their times, who, where, when). Shorts made before 2.6.0 are tidied the same way at the first start.
  - Its sound for the game is `Data/Sound/FX/Oculory/shorts/<id>.wav` (in MO2's Overwrite).
  - **Kept:** at most 5 a person (**Each person at most**, 1 to 20) and 60 on SkyTube (**SkyTube holds at most**, 10 to 1000; 15 to 25 MB each). A new one past a limit takes the place of the lowest rated, else the oldest: first among that person's, then among all. The rating is their World post's likes, minus its dislikes, plus twice its boosts, plus three times your own vote on SkyTube (👍 or 👎 in the player). **Delete them** clears them all.
- **SkyTube** lists them with views and length, and plays one in a TikTok-style player: the frames at their rate, the words on screen and the captions over them, Newer / Older, sound on or off, from the start. The page has no sound of its own, so the plugin plays the short's sound at you while it shows (**Sound when played**). A person's SkyBook page gets a **Shorts** tab, Skyrim.net's home shows the newest, and with **Tell World chat** on they post about their new short in World chat with a still from it.

## The device on the move, slower selfies, the Oculory Sandbox, and selfies in scenes (2.0.9)

- **Selfies and photos take their time** (Selfies > Sessions, **Taking one**). The device comes out by the arm alone and they tap and slide through it for about **4 s** (**Before**), then line up for the selfie or photo and take it. Then the pose ends, the device comes down to their chest and they tap away at it for about **10 s** (**After**: the post), then put it away. Both vary a little each time; 0 skips them.
- **Two hands.** With the device at the chest, the other hand's index finger is on the screen: quick taps hopping about while they write, slow slides up and down with a tap now and then while they scroll. This goes for writing and reading in World chat by the arm alone, the sandbox, and before and after a selfie.
- **Oculory Sandbox** (Selfies > Sandbox, on). People near you with nothing to do spend a while on their device: standing idle or seated (an inn's table, a bench, a throne; not a workbench), not talking, fighting, eating or sleeping. Only the arm holds it, so their AI goes on and they may walk off with it.
  - In a few steps they **scroll World chat**, **look through someone's SkyBook page**, **browse the Flare shop** (and buy something now and then with the points they have), **chat** (World chat's next turn is told who is on their device, so they are likelier to write, and a post of theirs is typed there and then) and **upload** (a quick selfie session where they stand, its best posted).
  - With **Anyone, not only World chat's people** (on), a guard or an inn's patron scrolls too; only World chat's people post, shop and upload.
  - At most 3 at once, a look for someone free every 15 s, the same person again after 4 minutes.
  - SkyTube shorts are not made yet, so there is no short step.
- **In a jarl's hall** (Selfies > Sandbox, on). Someone on their device at court may be told off by the jarl or the jarl's housecarl: SkyrimNet gets a direct narration aimed at them and the scolder says it in their own words and voice. Then they put the device away. A jarl on their device gets a word from the housecarl or the steward instead. 60% of the time, once per hall every 3 minutes at most, for the jarls World chat knows by name.
  - **The smack.** A guard told off by someone standing close by gets a smack for it 20% of the time and lands on the floor (`PushActorAway`, force 3; a persistent event tells SkyrimNet). The base game has no punch or kick that plays outside combat, so by default the scolder jabs a finger at them (`IdlePointClose`). Put the event or idle editor id of a punch or kick animation you have in **Smack animations**; the first the scolder's animation graph takes plays.

- **The arm alone** (Selfies > The device on the move, **Holding it by the arm alone**: when they can't stop for a pose, by default). An NPC who is walking, running or sitting writes and reads in World chat without a pose: only their arm, shoulder to finger tips, comes up with the device in hand, and the rest of them goes on as the game animates it. They are not held where they stand. With **Always**, standing NPCs hold it this way too, in place of the phone or reading pose.
  - **With the body** (2.2.0). The device goes before their chest, by the bones of the chest itself, so it turns, runs, sits down and gets up with them; the hand is put round the device, and the device hangs on the hand.
  - It eases in over a third of a second and out over 0.3 s. Swimming, a mount, a weapon drawn, combat or sprinting put it away.
- **Selfies in scenes (OStim)** (Selfies > In scenes, NSFW only). In an OStim scene near you that has gone on a while (**Not before**, 25 s), now and then (**At most one per scene every**, 4 min) one of its NPCs takes a selfie with the others while the scene goes on.
  - **Which hand.** The hand that touches nobody: each hand's wrist and finger tips are measured against every other body in the scene (their bones and the middle of each limb) and their own body; the hand most clear of anything, more than 14 units, takes the device. When both are busy, nobody takes one, and the scene is looked at again a little later.
  - **The arm alone**, over the scene's animation: the device comes up toward a lens before their face (from their head's own direction, so it works lying down too), they and the others look into it, the picture is taken, and the device comes down to their chest while they look at it.
  - Who is in a scene comes from OStim's own events and `OThread.GetActors`. Until 2.6.0 your own scenes were left alone; since 2.6.1 they count too, where the picture leaves your view alone. The pictures are kept as NSFW and described as taken in an intimate moment with the others.

## Bigger pictures, and DLSS neural rendering on them (2.0.8)

- **Twice the size.** Eye pictures, photos and your picture button's cuts are kept at up to 2560 px wide (1280 before), selfies at up to 2048 px tall (1024), meme pictures at 1280 px (640), never larger than your screen gave. They are JPEG at quality 92 (86 to 88 before): above 90 the colour is kept at full resolution too. PNG would keep every pixel exactly but makes files several times larger for no difference you can see in a game picture, and every picture is loaded into the box and the browser. The vision row is still sent a copy at the old size (1280 / 1024 px): a vision model scales a picture down anyway, and a bigger one only costs it time.
- **DLSS neural rendering** (Pictures > **Neural rendering**, off by default, experimental). NVIDIA's DLSS NR (what NVIDIA calls DLSS 5's neural rendering) runs over the pictures Oculory takes itself: eye pictures, selfies, photos, your picture button and meme pictures, before they are saved and described. Phantasm already runs it over the pictures it draws (portraits, look pictures) when its own NR is on; it does not over a meme picture (it takes those before NR), and it has no way for another mod to hand it a picture. So Oculory has an NR of its own: `OculoryNR.dll` (in `SKSE/Plugins/Oculory`) is Phantasm's NR library (MIT) built under Oculory's name, and it runs from a private copy of the `nvngx_dlssnr.dll` your neural rendering mod installed (Skyrim Upscaler, Theo's Render Pipeline, Open Shaders), under `%LOCALAPPDATA%\Oculory\NR`. It needs an RTX card.
  - It starts while the game loads to its main menu, where the seconds its start can hold the game are loading time; turned on in play it starts then, and the game may stand still for a few seconds. It keeps several hundred MB of the game's memory for the session, and each picture takes a moment longer to post (its passes). A fault in NVIDIA's code is a crash to desktop.
  - Model (A, B, C), intensity, tone, structure, skin and passes (1 to 8) are its own settings, with Phantasm's defaults. **Library**: `auto`, a folder, or the library file. `Oculory.log` says which library it started from and how long each picture took, under "Neural rendering".
  - The device's screen shows the picture as taken; the saved one, and what the vision row reads, have been through NR.
  - Videos: Oculory takes none yet (SkyTube's shorts are not filmed yet); when it does, their frames go the same way.

## Use

| Key or action | What it does |
|---|---|
| Enter | Opens the box for typing (not in menus, the console or the dialogue menu) |
| Enter again | Sends the line. On an empty line it closes the box |
| Esc, or a click outside the box | Closes it |
| Drag the title bar | Moves the box |
| Drag the type box by its dots (⠿) or its background | Moves the line you type in, which is a box of its own by default (2.1.4); its right edge sets its width; the lock at its end keeps it where it is. The gear page's **Type box** puts it back in the window |
| Drag the bottom-right corner | Resizes the box |
| Gear icon | Opens the settings page inside the box: filters (NPC, You, Narration, Thoughts, Game, Ambient, Notices, System), text size, font, backdrop strength, timestamps, fading, clearing the log, and the Fertility Mode Reloaded options. With FMR, "Settings for" picks which tab or Split half the text and backdrop settings apply to. Click the gear again (X) to go back |
| Header tabs | **General** (the chat), **World** (World chat only, with World chat on) and, with FMR, **FMR** (the tracking report) and **Split** (both side by side) |
| Drag the line in Split | Resizes the two halves (it glows while you hover or drag it) |
| ⇄ on the Split line | Swaps the chat and FMR halves; each half keeps its size and settings |
| Up / Down | Recall lines you sent earlier |
| `@Name text` | Speak to a specific nearby NPC. Tab completes the name |
| `!text` or `/narrate text` | Narration that NPCs react to (SkyrimNet DirectNarration) |
| `/transform text` | Let SkyrimNet rewrite it as your character's speech (TransformDialogue) |
| `/1 text` (or `/chat`, `/world`) | Write in World chat as [Chat]. `/2` or `/trade` writes as [Trade], `/3` `/lfm` as [LFM], `/4` `/lfg` as [LFG], `/5` `/defense` as [Defense], `/6` `/guild` as [Guild]. Alone, each switches the box to World with that chat type; `/s` alone goes back to Say (`/s text` sends one line to SkyrimNet from World). Clicking the channel name left of the input switches between Say and World, and the World tab types in World [Chat] |
| `/w Name text` (or `/whisper`, `/t`, `/tell`) | Whisper to one person in World chat, as in WoW. A first name or the start of a name is enough (`/w balg hi`); Tab completes it. The box then stays on "Tell Name:" until you switch. `/w Name` alone opens the whisper |
| `/enter text` | Your entry for a contest of words that is on (2.5.0) |
| `/quests` | What the gods want today, and how far you are (2.5.0) |
| `/r text` (or `/reply`) | Answer whoever whispered to you last; the box turns to them at the space |
| `/who Name` | Who someone in World chat is: their role and group |
| Click a name or a face | Puts `@Name ` in your line, to answer that person in public in World (the box switches to World) |
| Shift+click a name or a face | Whisper to that person (names in World chat, whispers and NPC lines) |
| Right-click a name or a face | WoW's name menu: Whisper, Who Is, Mention (`@Name ` into your line), Ignore / Unignore |
| 📷 by the input, or Ctrl on its own with the box open | Post a picture to World: the box steps aside, aim the camera, press Enter (the open key) to take the screen, then drag to cut a part out (a click takes it all, Esc gives up). It waits by the input, pulsing while SkyrimNet describes it, then shows a green tick; type something or press Enter to post it |
| Close Photo Mode | Your newest Photo Mode photo goes to the picture slot by the input, described; open the box to post it |
| Rest the pointer on a picture in World | Shows what it shows (its description) |
| Click a picture in World | Opens it large with who posted it, its description, its reactions and a box to comment on it; Enter posts the comment to World, tied to the picture |
| Hover a World post, click the face | React with an emoji (👍 ❤️ 😂 🔥 🫡 👏 count as likes, 👎 😡 🤡 🧢 🧂 as dislikes, 😮 😢 🤔 🍿 neither) or hype it |

A plain line goes to the NPC under your crosshair. With nobody there, it goes to the last NPC who spoke to you within the last 3 minutes, if they are still close. Otherwise SkyrimNet picks who answers.

SkyrimNet has no public call for submitting a line through its own chat overlay. This box uses the same route the old ChatBox did: `SkyrimNetApi.RegisterDialogueToListener` plus `TriggerPlayerTTS` for your voice. SkyrimNet's own chat commands (`^` whisper, `&` group, `/think`, `/compose` and so on) are therefore not available here. SkyrimNet's own chat hotkey still opens its overlay when you need them.

## Settings

With **SKSE Menu Framework** installed, open its menu (its own hotkey) and pick one of Oculory's pages: **Chatbox**,
**World chat**, **Pictures**, **Selfies and photos** or **Standing**. Each page is split into tabs (World chat: Activity,
Writing, Network, People, Roster, Parties, Advanced), and each tab into headed sections of rows: a setting's name on the
left, its switch, slider or list on the right. Click a switch's name to flip it; rest the pointer on a row and the help
pane beside the settings says what it does. A setting that needs another is indented under it and greyed out while that
one is off. Every setting below is there, with the keys set by pressing them, and each change is saved at once and takes
effect at once (the UI host after a restart). The box's look (fonts, colours, filters, tabs) stays on its own gear page.
Without that mod the settings are edited in the file:

| Key in Oculory_Settings.json | Default | Meaning |
|---|---|---|
| `openKey` | 28 | DirectInput scancode of the open key (28 = Enter) |
| `pauseGame` | false | Pause the game while typing |
| `openInDialogue` | false | Allow opening in the dialogue menu (Enter also picks topics there) |
| `closeAfterSend` | true | Close the box after sending a line |
| `typeInGame` | true | 2.1.4: the box is typed into without a menu (Oculory takes the keys and the mouse; the HUD stays) |
| `typeMouse` | 100 | 2.1.4: the box's own cursor's speed while typing in the game, in percent (20 to 400) |
| `typeOnly` | true | 2.6.3: no other mod's hotkey works while you type in the box |
| `playerTTS` | true | Speak your line with SkyrimNet's player voice |
| `targetMaxDistance` | 2000 | How close the crosshair target, the last speaker or an `@Name` must be |
| `floatingMaxDistance` | 2500 | Ambient subtitles from farther away are not logged |
| `hideInMenus` | true | Hide the box in inventory, map, console and similar menus |
| `othersOnTop` | true | Let other UI draw over the box (see below) |
| `prefillHistory` | true | After loading a save, show SkyrimNet's last `prefillCount` lines |
| `historyLines` | 1000 | Lines kept in each channel (World, Trade, Party, Faction, whispers, the rest), 100 to 1000 |
| `captureGameSubtitles` | true | Log vanilla subtitles (read from the game's subtitle list, not the HUD) |
| `captureNotifications` | true | Log corner notifications |
| `logLevel` | info | `info`, or `debug` to also trace every Enter press (and why an open was refused), each send and its target, SkyrimNet's answer, and every captured line |
| `logActivity` | true | 2.0.4: `Oculory_activity.log` beside `Oculory.log`: what each NPC did, one line each (selfies and photos with the pose, the device at the shot and the outcome; posts, whispers, reactions, slate uses, party and faction lines, Flare purchases). New each session, 32 MB at most |
| `page` | | Layout, tabs, filters, colours (`palette`: `wow` or `classic`) and styles. The box writes these itself. `style.avatarSize` (50 to 300, %) sizes the faces beside World chat, party and faction posts and whispers; `style.yourAvatarSize` (50 to 300, %) sizes your avatar, beside the window or floating, with its bar and badge (2.0.3, **Avatars** on the gear page). `style.quoteRows` (1 to 6, 2) is how many lines of the post a reply's quote shows and `style.quoteFlare` (true) whether its writer's name keeps their flare (2.0.4, **Replies** on the gear page). Defaults: about a fifth of the screen wide, text size 11 (at 1080p; it scales with the screen height). Text size changes only the chat lines. `textOpacity` (0.2 to 1) and `textOutline` (0 to 1, a dark edge that keeps text readable over bright scenes) apply to the chat lines only, separate from the backdrop sliders (`bgIdle`, `bgFocus`) |

## World chat

Skyrim's notable people share a World channel in the box and use it like a World of Warcraft world chat: short lines,
banter, gossip, boasts, offers, questions and feuds. You can join in, and your followers read it and take part too.

**Where it shows.** World chat lines and whispers show in the General tab (the **World chat** and **Whispers** filters
on the gear page hide them there) and on their own in the **World** tab. Every name keeps one WoW class colour, yours
is in your colour, and the Daedric Princes and the Divines are in legendary orange.

**Chat types.** Everything is in the one World channel, but each message carries the chat type of its subject, as WoW
players keep to their channels, and a line reads `[Trade] [Name]: text`:

| Type | For |
|---|---|
| [Chat] | talk, banter, gossip, news, opinions, jokes, questions |
| [Trade] | buying, selling and services: WTS, WTB, training, rooms, rides, swords for hire |
| [LFM] | looking for more: recruiting for a task, a hunt, a dungeon or a job, asking around for someone who can help |
| [LFG] | looking for a group: someone who wants to join others or offers themselves (swords for hire post here) |
| [Defense] | attacks and threats: dragons, bandits, vampires, a town under siege, calls to arms |
| [Guild] | a guild or faction recruiting or speaking for itself |

The prompt tells everyone to use the type that fits the subject; merchants and services post in [Trade], quest givers
in [LFM] (or [Defense] or [Guild] when that fits). Lines saved by older versions show as [Chat].

**Writing in it.** Put `/1` (or `/chat`, `/world`) in front of a line for [Chat], `/2` `/trade` for [Trade], `/3`
`/lfm`, `/4` `/lfg`, `/5` `/defense`, `/6` `/guild`; or switch the box to World: open the World tab, type one of them
alone, or click the channel name left of the input. The box stays on that type until you switch. `/s` goes back to
Say (SkyrimNet as usual).

**Whispers.** `/w Name text` (or Shift+click the name) whispers to one person, as in WoW: `To [Name]: text` and
`[Name] whispers: text` in whisper pink. Only that person sees it and answers, privately, in a line or two. The box
stays on "Tell Name:" after a whisper, so you can go on; `/r` answers whoever whispered last. Anyone can be whispered,
also someone not in the channel. Whispering the dead gets WoW's "No player named ... is currently playing", and
whispering someone you ignore is refused. Whispers never reach World chat, and with "They remember the chat" on each
whisper becomes a memory for the one you whispered.

**What happens in the world.** World chat hears of a few things through SkyrimNet's events, each with its own switch
(SKSE Menu Framework > Oculory > World chat > Activity):
- **Your quests** (on): quests you take up, move on or end; misc tasks are left out.
- **Dragon souls** (on): each soul you absorb.
- **Deaths** (off, as a death is a spoiler): with it off, a member of the channel who dies only "left the channel"
  (in system yellow) and nobody talks of it. With it on, every notable death is announced the WoW Hardcore way, in
  red: `[Hardcore] Nazeem the level 9 Redguard Merchant has been slain by Uthgerd the Unbroken in Whiterun!` (level
  and race from the game; the occupation from their role, what they sell or teach, or their class), and talked about.

Each becomes a line in the recent happenings every turn sees (the last 12, saved with the game), and new ones get a
turn of their own, at most every 2 minutes: those it names answer first. Of your talks with NPCs it only notes who you
talked to (they join "met"); what is said, and NPCs talking among themselves, stay out.

**Network news.** The first comes 2 to 4 minutes after loading, then about every 8 minutes the Network itself posts a piece of harmless gossip about two people of the
channel who were not in the news lately, in blue: `[News] Maven Black-Briar was served watered-down mead at the Bee
and Barb, and she is furious!` Small, everyday and in character; it changes nothing in the game and gives away no
quest. After news those it names are the first to answer.

**Gods and Princes on mortals.** About every 15 minutes a Daedric Prince or a Divine in the channel speaks of one
mortal, true to their sphere: you, for a recent deed (a quest, a dragon soul), else someone the latest news or
happenings named, else anyone in the channel for what they are known for. Mortals may answer.

**Merchants and trainers.** Skyrim's merchants post WTS ads in World for an item from their actual stock at its value,
and trainers offer their skill and level, about every few minutes:

```
[Trade] [Lucan Valerius]: WTS Steel Battleaxe for 150 gold! heavier than my debts, sharper than Camilla's wit
[Trade] [Faendal]: Adept level Archery for reasonable fees in Riverwood! hit what u aim at, unlike Sven
```

Every unique NPC with a vendor faction that has a merchant chest can advertise, and every NPC whose class trains a
skill. The plugin reads the merchant chest the way SeverActions and SkyrimNet do: the first vendor faction that has
one. From the ten most valuable items it picks one at random and gives the model its name and value. Trainer levels
follow the game's skill tiers: up to 50 is Adept, up to 75 Expert, 90 Master. The model writes the line in the
trader's voice and chat style. If it gets the item, the price or the skill wrong, the plugin posts a plain ad
instead. Nobody dead or ignored advertises, and nobody twice in a row. Recent traders may answer when someone replies
to their ad; they show in the name menu (Who Is: "merchant at Riverwood Trader, Riverwood") and can be ignored. With
"Merchants, trainers and services" on (below), those of your hold are in the channel anyway. Item names keep their
special characters (é, ’, umlauts) and lose the sorting tags some mods add (`[IW]`, `{Potion}`).

**Services** advertise too:
- bards (Sven, Mikael, Lisette, Karita, Lurbuk, Talsgar the Wanderer) offering songs at their inn
- every innkeeper, found from the inn's location: rooms for 10 gold a night
- carriage drivers' rides to every hold
- stable masters' horses for 1000 gold
- Gjalund's boat to Solstheim for 250 gold
- swords for hire (Jenassa, Marcurio, Belrand, Vorstag, Stenvar) for 500 gold, unless already following you
- stewards' houses (Breezehome 5,000 to Proudspire Manor 25,000), until the house is yours
- Maramal's Amulets of Mara and weddings
- fences: any vendor that buys stolen goods, without saying where
- mill owners buying firewood

**Quest givers** of the hold you are in ask for help: "some lowlife broke into the Riverwood Trader and took our golden
claw...". They come from SkyrimNet's quest leads, which read each NPC's dialogue as the game would offer it now. So a
lead is only someone with a line that opens a quest you have not begun (no objective in your journal, not
completed), and whose dialogue conditions hold in your game; main quests are left out. Oculory checks the quest
itself too before it is announced. Each quest is announced at most twice a save and not twice within half an hour, and the count
is kept in your save. This needs SkyrimNet's Dialogue Actions on.

Ads and requests show in announcement blue, tag and text (the name keeps its colour), so they stand out from the
chatter. Settings: **Ads and requests** with **One about every** (default 6 minutes), and switches for **Merchants and
trainers**, **Services** and **Quest givers**.

**Mentions and hashtags.** Click a name to put `@Name ` in your line and answer that person in public; the one you
mention is picked to answer. NPCs do the same: `@Ulfric Stormcloak sharpen ur axe, not ur keyboard`, and they @ the
one they answer, not the one they talk about; several answers in a row never all start with the same @Name. A mention
shows in the same font and colour as that person's name, in bold. With **Hashtags** on they add a hashtag meme now and then (`#ulfricsucks`,
`#sweetrollgate`), shown in blue.

**Titles.** With **Titles before names** on (the default), names in World show a title in front, as WoW does:
`[Jarl Balgruuf the Greater]`, `[Arch-Mage Savos Aren]`, `[Harbinger Kodlak Whitemane]`, `[Steward Proventus
Avenicci]`, `[Housecarl Lydia]`, `[Lord Harkon]`. Jarls, stewards, housecarls, court wizards and thanes get theirs from
their place at court, and the heads of the guilds and orders (Arch-Mage, Harbinger, Guild Master, Nightingale, Keeper,
Headmaster, First Emissary, Justiciar, the Greybeards' Master, King in Rags Madanach as King) have their own. Clicking a
name still gives `@` and the name alone. Titles follow the game's start: a jarl replaced in the civil war keeps the
title.

**Emoji button.** The ☺ button at the end of the input opens a panel of emojis upwards: Skyrim (the box's 32 own
drawings, put in as `:code:`), Faces, Hands and Things (since 1.12.0 with ❤️ and 🫡 first, more hearts, 🧂 for salty,
🧢 for cap, 🚩, 🍿, 🗿, 🫠, 🥹, 🤌, 🫶, 🤷, 🤦 and others that were missing). Click one to put it at the caret; Shift+click to pick several
before the panel closes. Esc or a click elsewhere closes it.

**Picture button (1.12.0).** The camera beside the emoji button posts a picture of your game to World (Ctrl pressed and
let go on its own with the box open does the same, since 1.13.0; Ctrl+A, Ctrl+C and Ctrl+V still work). Click it and the
box steps aside so the camera moves again; a hint at the top of the screen says what to do. Aim, then press the open key
(Enter by default) to take the screen: the chat box is left out of it, the game's HUD is in it as you see it. The box
opens over the frozen screen: drag to cut out a part (as with Windows' Snipping Tool), click once to take it all, or
press Esc (or open any menu you would open yourself while aiming: one that pauses the game or shows the cursor, a
dialogue, the console) to give up. In 1.12.0 any menu did, invisible ones included, and Phantasm's (open while an NPC's
picture is taken) gave up nearly every aim at once; NPC pictures now also wait while you take yours. The picture then waits by the input, pulsing while SkyrimNet looks
at it, and gets a green tick when it is described; type a few words to go beside it, or just press Enter to post the
picture alone (Enter before the tick posts it as soon as it is ready). An amber "!" means no description came: it can
still be posted, but people only read that you posted a picture. Hover the waiting picture for its description, click it
to see it large, and click its × to take it off. The description is written by SkyrimNet itself, through the prompt
`oculory_describe_picture` with the picture in an `[ image ]` block (as SkyrimNet's OmniSight prompts carry theirs),
on the LLM row named in **LLM row for your pictures** (`vision` by default, SkyrimNet's own vision row; it needs a model
that sees images). Since 1.13.0 the description is told where and when you took it and who is in your cut (the people on
screen when you pressed the key, by name, left to right), and it is written about a real place: no "screenshot",
"character" or "mod". People in World read that description, answer it, react to it and remember it, as with the NPCs'
meme pictures. The cut is saved at up to 2560 px (2.0.8; 1280 before) as `player_snap_<time>.jpg` beside the meme pictures, with its
description in `snaps.json`. The screen is read from the game's swap chain on the next frame after you press the key
(its Present is hooked the first time you take a picture, and the hook does nothing at other times); HDR and 10-bit
screens are converted.

**Comments on pictures (1.13.0).** Click a picture in World to see it large: beside it are who posted it and their words,
what it shows, its reactions (react from there too) and a box to comment on it. Enter posts the comment to World with a
small quote of the picture in front (↪, its thumbnail, whose picture it was; click it to open the picture), and the
people of the channel read it as "(on Nazeem's picture: ...) your words". They comment on pictures too: the chat history
the model reads is numbered, and a message that starts with `re #4` is a comment on line 4 of it (most of all a
picture), shown with the same quote. Rest the pointer on any picture in World to read what it shows.

**Replies (2.0.4).** With **Reply to posts, not @Name** on (World chat > Writing), an NPC answering any post replies to it
with `re #N` rather than starting with @ and the name. The quote sits above their words in the Oculory chat style (on the
line in the WoW style): ↪, a small picture for a selfie, photo or meme, the writer's name in their flare (the plate behind
flare 6 to 10 dimmed 30% to read), and the post's own words, as many lines as **Lines of the post** on the box's gear page
(Replies) allows. Click it and the box scrolls to the post and lights it up; a click on the small picture opens the picture.
A reply's leading @ of the one it answers is taken off, and a message that starts with @Name right after that person's post
(among the last eight) becomes a reply to it. Any other @Name stays: it is for talking to someone in public.

**NPC whispers.** With **NPCs whisper to you** on (the default), someone whispers to you unasked only when there is an
occasion from the last quarter of an hour (2.2.1): you wrote to or about them in World, or someone wrote about you and a
person who knows you (a follower, a SkyBook friend, someone you met) has something to say about it that does not belong in
public. Each post is an occasion once, the same person whispers unasked at most every half hour, and the one picked may
have nothing to say. It is never about where you are, which only your followers and those close by know. **Merchants**
whisper an offer only to someone who just asked in World for a thing they really have in stock ("WTB ebony ingot", "anyone
selling a healing potion?"), with its name and price; any other whispered ad is dropped. Answer with Shift+click on the
name or `/r`. With **See NPCs whisper to each other** on (off by default), two NPCs who know each other whisper about what
one just wrote to or about the other: `[Galmar Stone-Fist] whispers to [Ulfric Stormcloak]: ...` and the answer, shown a
little faded. **Whispers at most every** (6 minutes) sets how often. Whispers become memories of those who whispered (with
**Memories** on).

**Asking someone to message the chat.** With **They message the chat when asked** on (the default), SkyrimNet's
action list gets **message world chat** (`MessageWorldChat`, offered on dialogue like SkyrimNet's own "deliver message"):
ask someone in a talk to message someone ("tell your mother how you are"), to post in World, or to post one of their
meme pictures ("post a picture of you on the chat"), and they do it, in their own words, through SkyrimNet's action
system (needs SkyrimNet's actions on). Since 1.12.0 it is a SkyrimNet Actions v2 action, `actions/messageworldchat.yaml`
in Oculory's bundle (category world, normal risk, no confidence threshold), carried out by Oculory's native handler
`Oculory.MessageWorldChat`, with three slots the model fills: `message`, `to` and `picture` (picked from that
person's own pictures, listed by the decorator `oculory_pictures`, their eye pictures included since 1.13.0: "post a
picture of what you see"). In 1.11.0 it was an old-style action that
SkyrimNet checked at medium risk: its action judge chose "none" over it nearly every time (0.22 to 0.28 against 0.76),
even when the NPC answered "I'll do it", and pictures could not be asked for at all. With SkyrimNet before plugin API 22
the old registration is still used.
A whisper to an NPC gets an answer from that NPC a little later. Whispers you asked for always show, even with **See
NPCs whisper to each other** off.

**Meme pictures (needs [Phantasm](https://www.nexusmods.com/skyrimspecialedition/mods/197470)).** People of the
channel who come near you get meme pictures taken of themselves: up to 12 each (**Pictures each**), picked at random
from a catalog of 138 (`SKSE/Plugins/Oculory/memes.json`: a pose from their own idles, an expression, a light,
a close-up or the whole figure, a camera swing and how close, and what it shows; since 1.11.0 also intense ones: rage,
horror, disbelief and ugly-crying filling the frame, side-eye and judging in profile, a maniac grin in firelight, a
thousand-yard stare, and gestures such as come at me, a fist pump, hands up, a contemptuous slow clap, waving for
attention, a meltdown, arms flung to the sky and an accusing finger). Since 1.17.0 the Poser Hotkeys pose packs you have
join them (**Pose-pack poses in the pictures**): Phantasm plays a pose's own animation file on its view of the NPC, so a
few V-signs, hearts, standing, kneeling and sitting poses, dances and ballet poses (picked each session) are pictures too.
Each pose's file is found through its pack's FNIS list (`meshes/actors/character/animations/<pack>/FNIS_<pack>_List.txt`,
which Nemesis and newer behavior engines read as well); poses with an animated object are left out. Phantasm draws them in its own studio, one at a time, with no
effect on the NPC in the world; Oculory saves each as a JPEG under the page's folder (`Magelight/Oculory/pictures`,
with `index.json`; pictures from before 1.10.0 are copied over from the old `PrismaUI/views/Oculory/pictures` once) and writes down what it shows. From then on, in about 45% of turns (**Offered
in**; twice as often when a follower writes, and followers are offered all their pictures), a turn's writers are told
which of their pictures they could post, and one of them posts the one whose face and pose match the feeling of the
message, with a caption in the same tone (no cheerful picture under grim news), or none if nothing matches: `[Chat] [Nazeem]:` and the picture, caption in meme letters; click it to see it large. Since 1.12.0 a picture can come with a few words, shown to the right of it, as people post an image with a line (`[pic:id|caption] words` in the model's answer). They do
this from anywhere, far away included. Only poses an NPC can play are taken (found by words in their idles' names), a
picture is not posted twice by its owner within 40 lines, and the model sees a posted picture as what it shows.
**Take them all again** forgets every picture so they are taken anew (after new outfits, say). **Pictures of each NPC**
in the menu shows everyone with pictures: pick a name to see their pictures (hover one for its description, click it to
see it at full size), delete one, or have theirs taken again. The menu shows a PNG copy of each (`pictures/thumbs`, 320
px since 1.11.0, 160 before); pictures taken before 1.10.0 have none and show their JPEG, or "no preview". New memes in
the catalog go to NPCs who still have room; **Take them all again** gives everyone a fresh draw that includes them. Without Phantasm
nothing is taken, and pictures already saved are still posted. The catalog can be edited: ids, poses (words in idle
names, or `file:<animation path>`), expressions (neutral, happy, sad, angry, afraid, surprised, puzzled, disgusted),
lights (studio, daylight, hearth, torchlight, moonlight, here), `turn` (degrees the camera swings around them, up to
90 either way), `zoom` (1 to 3 steps closer; 3 fills the frame with the face), `face` and `needsFace`, and the
descriptions. `face` is for a Phantasm `face` hint: morphs of the face's FaceGen .tri on top of the expression, as the
game's MFG sliders would set them (`LookUp:1,BigAah:0.8,BrowUpLeft:1,BrowUpRight:1`; `mood:1` for the expression at full
strength), so brows rise, eyes roll up, squint or shut and the mouth opens. It was expected in Phantasm 1.4.0, which came
without it, so every Phantasm so far ignores it and draws the expression alone. 21 memes use it, and five of them are
their face (an eye roll, a battle scream, a jaw on the floor, a wink, a long-suffering sigh: `needsFace`); those five are
not taken until a Phantasm build has the hint. Not possible
either way: a tongue out (no vanilla .tri has that morph) and finger signs (peace sign, horns, thumbs up: Skyrim has no
such animations; a pose or gesture pack's animation files can be named with `file:`).

**Eye pictures (1.13.0).** With **NPCs take pictures of what they see** on (the default), now and then while you roam
(at most one every **At most one every**, 5 minutes by default) a notable NPC of the channel near you (3 to 35 m away,
not fighting, not talking to you, no menu open) takes a picture of what is in front of their eyes, and keeps it: each
keeps their newest ones (**Kept per NPC**, 12), the oldest replaced when you are around them again. The picture is drawn
by the game itself from their eyes: for three frames the camera is put a hand's width in front of their head, looking
where they look (whom their head tracks, else their heading), with the HUD, the box and your first-person arms hidden,
and the third frame is kept (16:9 from the middle, at most 2560 px wide since 2.0.8, or the screen's own width if smaller; selfies 2048 px tall). No camera mode changes (no `tfc`). With **Hold
the screen while the camera is away** on (the default) none of those frames is shown, nor the two after, so the screen
just holds its last frame for about 80 ms; off, you see a flash of their view. SkyrimNet's vision row (**LLM row for
your pictures**) then describes it through `oculory_describe_eye`, told who took it, where and when, and who was in
front of them (people in their view and in their line of sight, left to right). Writers of a turn are offered up to three
of their newest eye pictures besides their meme pictures (`[pic:eye1]` is the latest), and the **message world chat**
action offers them too, so someone who was with you can post what they saw, from anywhere, later. They are kept as
`pictures/eye_<name>_<time>.jpg`, listed in `pictures/eyes.json`; **Delete the eye pictures** clears them. If the camera
does not follow three times in a row (another camera mod holding it), they wait half an hour.

**Undressed pictures (NSFW, 1.13.0 to 1.15.0)** are no longer taken: they took pieces off at random, out of your sight
and hidden from SkyrimNet. Those already taken stay in the bank (posted only while NSFW is on), and anything an older save
still has off is put back on when you load it. Undressing is now the NPC's own choice, for selfies (see below).

**Selfie sessions (1.15.0).** With **NPCs take selfies** on (the default), NPCs of the channel near you take selfies in
sessions of **Selfies per session** (8), **Between sessions** (5 minutes) apart, and keep them (**Kept per NPC**, 24;
`[pic:selfie1]` is the latest). A session starts or resumes only when both of these hold:

1. **They have time.** They have stood idle for **Free for at least** (20 seconds) in an idle or sandbox package: not
   walking, sitting, on a horse, swimming, fighting, holding a weapon, talking to you, sleeping, eating or in a scene's
   animation, and no child. For a follower, you must have stood still that long too.
2. **Something interesting is near**, that they have not had a selfie with lately.

Each selfie has a **subject**, found around them each time, best first:

- **Moments:** a place you just discovered or cleared, a wedding in the Temple of Mara, you in werewolf or Vampire Lord form.
- **Trophies** (**Trophy selfies**): a notable foe slain in the last 15 minutes, once the fight is over (no living foe
  within 40 m, out of combat for 10 seconds, you not sneaking): a dragon (kneeling beside it, EnaPoser's ObjPose 60), a
  dragon priest, a giant, a dungeon's boss (the last foe slain before the place counts as cleared), a named enemy, a troll
  and the like.
- **Realms:** the Soul Cairn, the Forgotten Vale, Apocrypha, Sovngarde, Blackreach.
- **Famous places**, by the location's or the cell's name: the Throat of the World, High Hrothgar, Sky Haven Temple,
  Ysgramor's Tomb, Dragonsreach, the Hall of the Elements, Labyrinthian, Castle Volkihar, Auriel's Chapel, Tel Mithryn and
  about fifty more.
- **Landmarks**, by name or by the model's file name (so mods that reuse the meshes count too): the Gildergreen, the
  Skyforge, the Eye of Magnus, an Elder Scroll, word walls, the thirteen standing stones and the All-Maker stones,
  wayshrines, Black Books, the Daedric shrines and statues, Auriel's shrines, the Aetherium forge, the Atronach Forge.
- **People:** someone of the channel standing near (side by side, both looking into the lens; **With followers and
  friends**), a notable NPC, a dragon at peace (Paarthurnax, Odahviing, Durnehviir) far behind them, and **Fan selfies
  with you** (followers, and others once your flare is Burnished or brighter; third person only).
- **Wildlife** at a distance: a mammoth or a giant that is not hostile.
- **The sky** (outdoors; **The sky**): the aurora, sunrise, sunset, Masser and Secunda; their back to it, the lens lower.
- **Points of interest** in dungeons and out: dragon bones and burial mounds, Lexicon pedestals, centurion dynamos,
  Blackreach's giant mushrooms, dragon-claw doors, Falmer shrines, thrones, shipwrecks, lighthouses, hot springs,
  waterfalls, statues.
- **Common things**, only when nothing better is in reach and never to start a session (**Common things as a last
  resort**): a forge, an anvil, an alchemy lab, an enchanter, a cooking pot.

Each NPC remembers what they have had a selfie with (kept in your save, next to the chat) and takes one with the same
subject again only after **Same subject again after** (7 game days). Common things count by kind: one forge covers every
forge. The menu's **Who has had what** lists it, and **Forget who had what** clears it.

Between selfies they walk to the next subject: the plugin places a marker beside it and asks the game's own pathing to
take them there (Actor.PathToReference, no plugin file), at most **They walk up to** (1500 units, about 20 m) from where
the session began and near you (a follower within about 11 m of you). They stop at a distance that suits its size and
turn their back to it, so it is behind them in the picture; beside a person, the same way as them. Since 1.16.0 a walk is
8 m at most (a subject farther off is taken where they stand, their back to it) and is given up after 3 seconds without
getting closer; after one failed walk the rest of the session is taken where they stand. Before a walk, and when a
session pauses or ends, the pose is taken back (and again over the next two seconds), so nobody walks about in a pose.
While a session runs, SkyrimNet sees them as busy ("taking selfies"). Every selfie goes in the same order: in position, anything they chose comes off, the pose,
the shot, a look at it on their device, back to their normal stance (`IdleForceDefaultState` and the AI's own idle stop,
sent again over two seconds), and dressed again once their undressed selfies are done.

A fight, a hit, a weapon drawn, sitting down, a talk with you, a busy package (sleeping, eating, guarding and the like),
moving off, or you walking away from a follower pauses the session (the pose, the face, the slate and any clothes are put
back at once). The selfies left are taken when they are free again with something new around them, without waiting for
**Between sessions**; paused for 30 minutes, the session ends. A follower may start one at once after a notable kill.

When a session ends, World chat gets a **selfies** turn once the descriptions are in: the NPC picks **Pictures per post**
(1 to 3) of them that go together for one post, with a caption and a few words. With **No signal in Oblivion and
Sovngarde** on, selfies taken in the Soul Cairn, Apocrypha or Sovngarde are posted when you are back in Tamriel, and the
post says where they were taken.

Every selfie is posed and taken one at a time:

- With **Poses** on (1.16.0), mostly a pose from the Poser Hotkeys pose packs you have
  (`SKSE/Plugins/PoserHotKeys/poserdata`), with the slate (or the phone) hovering in front of them, both hands free: the
  standing, kneeling and sitting groups, V-signs and hearts, dances, ballet and figures (EnaPoser alone has 381; chair,
  object, combat and lying groups are left out). Each NPC's last 40 are left out. The framing fits the pose: the upper
  body for V-signs and hearts, the whole figure for the rest, from the camera's angle of view.
- With **EnaPoser** (Nexus 123007) installed, **Held up instead** (25%) of selfies are one of its phone selfies (ObjPose
  58, 59 or 94), played by its animation event as Poser Hotkeys does; its phone is swapped for the resonance slate (each
  of its shapes hidden every frame, since the game shows an animation object again by its root).
- Before each selfie the hands (wrists, finger tips, forearms) are checked against the line from the lens to the face
  (2.0.5). With a hand in the way the lens goes 20 or 40 degrees round the face, or a little higher; with no clear angle
  another phone selfie is played, and a pose that keeps covering the face is not picked while others are clear.
- Otherwise the plugin snaps the pose itself for the frames that are drawn: the right arm reaches for the lens (two-bone
  IK on the NPC's own skeleton, so any body or race fits), and with **Hand gestures** the other hand makes a V-sign, a
  thumbs-up or a wave (finger bones bent toward the palm), or stays as it is. No animation file is used.

With **Faces** on, a face goes on: one from a Poser Hotkeys Plus face pack you have (`SKSE/Plugins/PoserHotKeys/FaceData`,
such as **Nuance**, Nexus 101948: its smile, grin, wink, smug, pouty, puckered and the like are picked), else Oculory's
own six. Faces are set the way MFG and Photo Mode set them and cleared after; the pack's own eye directions are replaced
by a look toward the lens. The head turns to the lens; then the camera goes to the lens (at the slate held up, or at arm's
length in front of the face, a little above and to the right; further out with someone beside them), looking back at them,
the same way as an eye picture, and the picture is kept upright (4:5). SkyrimNet's vision row describes it through
`oculory_describe_selfie`, told who took it, where, when, the face and gesture, who else is in view, and since 1.15.0
what it is of (its subject, by name, which the picture alone would not tell). A pose that is not taken within 4 seconds
of its time is given up, and none lasts longer than 12 seconds whatever happens. After the shot (1.16.0) they look at it
for a moment on their device, and the picture is on its screen (written as a texture to `Data/Textures/Oculory/shots`).
Since 1.17.0 the device clicks like a camera when it takes a picture (**Shutter sound**), and each NPC's last picture
stays on their slate's screen whenever they take it out, until the next one (**Last picture stays on the screen**; each
NPC's newest two textures are kept, 80 at most in all, and which is whose is kept with the save). Where it is dark (the
light level where they stand, the one sneaking uses, under **Dark below**, 30), a small light at the device comes on for
the picture (**Light on the device in the dark**): toward their face for a selfie, out the back for a photo; the vision row
is told it was lit by it. Since 2.0.0 the device meters it like a phone's auto flash (see [Pictures and the camera](#pictures-and-the-camera-200)),
and selfies and photos are kept as the device took them; only eye pictures are brightened in the dark (**Brighten dark eye pictures**).

**Photos (1.17.0).** In a session some pictures are photos of what caught the NPC's eye instead of selfies (**Photos too**),
for the reasons people take them: an animal that held still (65% of the time it is an animal), the sky (45%), a landmark to
remember (35%), a trophy (30%), the Dragonborn caught off guard (40%) or a friend (25%), and a meal on a table within six
metres (food is only ever a photo; one common thing a session, as before). **How often a photo** scales those chances.
They walk to a distance that fits what it is (8 m at most, as for selfies), face it, and hold the slate up in one of
EnaPoser's photo poses, or let it hover in front of their chest; the picture is taken from the back of the device toward it,
upright like a selfie. The vision row describes it through `oculory_describe_photo`: what it is of (by name), why they
took it, who else is in view, and that they are behind the device. Photos are kept and counted with the selfies (files
`photo_<name>_<time>.jpg`, marked "(photo)" in the menu) and posted with them: the post's prompt says which pictures are
photos. Inside dungeons (crypts, Dwemer ruins, Falmer hives, lairs, dens) **Selfies in dungeons** and **Photos in
dungeons** decide: with selfies off there, every picture is a photo; with both off, no session starts or goes on there. No NPC picture is taken while a menu, a
SKSE Menu Framework window, the chatbox in use or another mod's page is on screen. The vision row is told what they wear,
piece by piece, and that a dark patch is not bare skin.

**Undressed selfies (NSFW, 1.16.0).** With NSFW and **Undressed selfies (NSFW)** on, now and then (**Asked in** 35% of
sessions, **At most once every** game day per NPC, adults only) a session asks the NPC through SkyrimNet
(`oculory_undress_decision`, on the World chat's LLM row) whether they would take anything off for these selfies. It
gives their full character profile, where they are, the time, what the selfies are of, who is within earshot, whether you
are near or can see them, and what they wear piece by piece with the body slots each covers (30 head, 32 body, 33 hands,
37 feet, 49 pelvis outer, 52 underwear, 54 legs, 56 chest underwear and so on). Most of the time the answer is no; a yes
needs a reason that fits them, in a sentence, and says which pieces (by number, three at most) and for how many selfies (one
to four). The answer is asked for as the session starts; once they stand where the next selfie is taken (waiting up to 12 s
for it there), before the pose, those pieces come off by their slots, and what was in each is remembered with its enchantment and tempering.
SkyrimNet sees the unequip events and gets an event: what came off, which slots that bares, what is still on, and why.
Phantasm draws them as they are (the whole figure, on its own) and the vision row describes how they look
(`oculory_describe_look`); that goes to SkyrimNet as another event, and into the selfies' descriptions. The selfies come
within **Time for each undressed selfie** (60 s each); after the number they chose, or a pause, a fight, the time running
out or a load, everything goes back on in its own slot and SkyrimNet is told. Kept with the save while it lasts. Kept as `pictures/selfie_<name>_<time>.jpg` in `pictures/eyes.json`; **Delete
the selfies** clears them.

**The menu's selfie section (1.15.0).** **Selfies and eye pictures of each NPC**: pick someone, see their selfies, eye
pictures or both with what each is of, where and when it was taken and its description; click one for full size, delete
any. **Take a selfie session now** starts one with the nearest free NPC without the wait; **What is around me?** lists
what an NPC near you could take a selfie with there (dimmed: had lately).

**Several pictures in one post (1.15.0).** An NPC's own photos (eye pictures and selfies) may go several in one World
post, `[pic:selfie1,selfie2|caption]`: **Pictures per post: at least** (1) to **at most** (3), padded with their newest or
trimmed. Meme pictures still go one a post. The page shows the first full size and the others smaller beside it; in the
large view, the arrows (or the arrow keys) step through them.

**The resonance slate (1.14.0).** The device the world chat runs on, a Dwemer slate with a glowing glass face (2.1.3: a phone's
shape, the screen to a thin border all round with the front camera and its light in an island at its top, a rear camera
island with two lenses, a light and a sensor, dull grey bronze; the light in use glows). Nobody
carries it as an item: with **NPCs hold the slate while they write and read** on (the default), an NPC near you (within
**Within**, 2000 units) who writes a post takes it out a few seconds before the post appears and puts it away after, and
NPCs named in a post (and now and then someone else near) read it on theirs. Only free NPCs (as for selfies), two at a
time, each at most once a minute. The pose is the game's standing book-reading idle with the slate in place of the book
(where the book's middle is, its screen to the face, its size); with EnaPoser and **EnaPoser's phone poses for writing**
on, its standing phone poses instead. If no prop shows within a second and a half, the slate goes in the right hand. With
**Typing sounds**, soft taps play at the NPC while they write and a short chime when the post goes out. SkyrimNet sees
no equip events: the slate is only drawn. The mesh, textures and sounds are Oculory's own (made by the scripts in
`tools/slate`). With EnaPoser and **Use EnaPoser's smartphone instead of the slate**, its smartphone is the device
instead: NPCs write and read in its phone poses, and its selfie and photo poses keep their phone. Its screen is
see-through behind the camera overlay by design (its black panel has its material alpha at 0); with **Solid phone
screen** on (1.15.0), that panel is made opaque on the phones NPCs hold (in memory; while loaded it may apply to every
copy of that phone).

**How long they use it (2.0.3, Device time).** With **Auto: from what they do** on (the default), how long an NPC holds
the slate or phone follows what they do with it. Each NPC types and reads at a pace of their own, the same every game:
3.75 to 8 letters a second and 170 to 275 words a minute. Writing: taking it out (1 s), the letters typed, 0.7 s for
each emoji and 0.4 s for each tag or @name, 2.5 s for a picture and 1 s for each more, sending, then a 1.5 s glance at
the post (3 to 30 s in all). Reading: taking it out, the words, 2 s for each picture, a look at the reactions already
on it, the one they add (a like 0.8 s, an emoji 1.3 s), putting it away (2 to 25 s). Buying a Flare item: browsing the
shop, longer for dearer things. A selfie's or photo's framing takes 1.5 s, 0.6 s more for each person in it and 0.8 s
for the light to come on, never less than the pose needs to settle; they look at it 2 s after. **Time scale** (50 to
200%) scales all of it. Without Auto, **Each use** (2 to 30 s, 8 by default) is the time of every use, and a picture's
framing and review take 40% of it each. With **Posts wait for the writer** on, a post by an NPC you can see appears when
they finish typing it (the slate comes out first) and the rest of that exchange waits as long; people out of sight
post on time. An NPC near you who reacts to a post takes the device out to read it and reacts as they tap it. With
**Keep the pose until done** on, a reading or phone pose that ends before they are done (their AI moved on) is played
again, three times at most; then the slate stays in their hand until they finish. 2.0.2 put the slate away about half
a second in: the reading pose ended on its own, and a writer who took it out late put it away as the post appeared.

With EnaPoser and **Hold up the slate first (EnaPoser)**, a free NPC taking an eye picture holds up the
slate in one of its photo poses first, and the picture is taken from it.

**Photo Mode (1.14.0).** With powerofthree's **Photo Mode** (Nexus 91701) and **Your Photo Mode photos go to World chat**
on, when you close Photo Mode your newest photo from it (its `Photos` folder in `Documents\My Games\Skyrim Special
Edition`, or the game's screenshot folder) is put in World chat's picture slot and described; open the box, add words
and post it as with the picture button. Nothing of Photo Mode is called; only its photos are read.

**NPCs recall the world chat in a talk (1.13.0).** With **NPCs recall the world chat in a talk** on (the default), the
character bio of whoever is speaking in a SkyrimNet talk gets a part, `character_bio/7150_oculory_world_recall`, from
Oculory's decorator `oculory_world_recall`: what they wrote in World themselves (their last 50 posts are kept with the
save; **Their own posts**, 20 by default, go in, each with when it was and its chat type), what was written to or about
them lately, your whispers with them, and the channel's latest lines (**The channel's latest**, 15), which everyone with
a resonator reads. So whoever asked for help in World knows it when you come to them: in 1.12.0 an NPC who had posted
"women are being snatched, come to Bee and Barb" did not know it when asked there, as Oculory only stored a memory of
mixed lines that SkyrimNet did not pick. Their own thoughts get a shorter version. Saves from before 1.13.0 start from
what the log still holds.

**Who knows whom (2.1.4).** With **People know each other only as well as they really do** on (the default), Oculory
keeps, with the save, how each pair of people knows each other, and adds to it as things happen: the game's own
relationships and associations (family, lovers, friends, rivals, enemies), the same guild or order, the same town;
two NPCs talking in a SkyrimNet talk, and the events SkyrimNet remembers them in together (looked at every five
minutes for your followers and those near you); travelling together in your party; and, on the network, replies,
names in a post, reactions, whispers between NPCs and party chat. Each pair is a stranger, known only from the network,
known in person or close, with the day they first had to do with each other and a short note of each step up ("day
212: first met in person (they talked)"). It is told to everything that needs it: World chat's writers know each other
exactly that well; SkyBook's profile pages show it (**Knows**: a card on Posts and a tab of its own, grouped by how
well, with what changed); party, faction and invitation turns are told which members know each other; NPCs whisper to
people they know more often; the Oculory Sandbox mostly looks through the pages of people they know; and, with **Tell
it in SkyrimNet's talks** on, the one speaking in a SkyrimNet talk gets a part, `character_bio/7160_oculory_ties`, from
Oculory's decorator `oculory_ties`. The menu shows how many pairs this save keeps.

**SkyBook friends (2.1.4).** With **People have friends on SkyBook** on (the default), people on SkyBook have friends, as
on a social network. Every few minutes (**A turn every**, 5; **Chance a turn sends one**, 50%) a turn on Oculory's row
looks at the people who know each other and aren't friends yet, and may have one send another a friend request; the one
asked accepts or declines as they would, a minute or two later. World chat shows both as lines of the Network's own,
"Friend request: Lydia > Mjoll the Lioness" and "Mjoll the Lioness accepted Lydia's friend request." (**Show requests in
World chat**, **Show their answers in World chat**). NPCs with a reason (they travel with you, met you, whispered or wrote
with you) may send you one (**NPCs may send you requests**): answer in the chatbox's popup, on SkyBook (your page's
Friends tab, or a red count on your picture), or with `/friend accept Name` and `/friend decline Name`. You send them from
a profile's **Add friend**, the name menu or `/friend add Name`, and the one asked answers as they would, with a word of
their own; `/friend remove Name` (or a profile's Unfriend) takes someone off, `/friends` lists yours. Profiles show a
Friends card and tab. Friends count in who knows whom (friends on SkyBook, or only that), SkyBook friends of yours are
told so in World chat and whisper to you more, and the party, faction and invite turns know who of them are friends.
**Friends each keeps at most** (40) caps it.

**Events in SkyrimNet's history (2.1.4).** With **What people do on Oculory goes in SkyrimNet's history** on (World chat
> SkyrimNet), what people near you do on their resonator is an event of Oculory's own type, `oculory_activity`, in the
history of those near (and yours): posts in World, party and faction chat (with what a picture shows), whispers between
you and someone (heard by the two alone), reading the channel, looking through SkyBook or the Flare shop (once in three
minutes each), selfies and photos kept, SkyTube shorts filmed, friend requests and friendships. So a talk afterwards knows
that Lydia just posted, or that Serana took a selfie on the steps. Nobody reacts to them out loud (Posts come up in talk
does that). Each kind has its own switch.

**In step with SkyrimNet's history (2.1.4).** Load an older save and SkyrimNet asks whether to keep what came after it or
clear it. Cleared: World chat is as the save has it, as SkyrimNet is. Kept: with **Keep World chat in step with
SkyrimNet's history** on, World chat's posts, the NPCs' own posts, whispers, the NPCs met, who knows whom and SkyBook
friends come back as they were when you last played that playthrough, from Oculory's journal of it
(`Documents\My Games\Skyrim Special Edition\SKSE\Oculory\sessions`, one file per playthrough by SkyrimNet's save ID),
written every couple of minutes (**Journal written every**) and at each save, so a game that crashed before saving comes
back too. Who is dead goes by the save. The SkyrimNet tab says what the last load did.

**SkyrimNet, found and followed (2.1.4).** Oculory looks at what SkyrimNet there is when the game starts (its plugin API
and the calls Oculory uses; the SkyrimNet tab lists what this one lacks). SkyrimNet's own settings page for Oculory
(Settings > Plugins > Oculory) has Oculory's SkyrimNet-facing switches too (the events, recall, who knows whom in talks,
keeping in step with its history, posts coming up in talk, the MessageWorldChat action, SkyBook friends); with **Follow
SkyrimNet's settings page for Oculory** on, a switch changed there is applied here, in the game or between games (the first
time Oculory only notes them, so a choice made in Oculory's menu stands until you change it there). And when SkyrimNet
refuses Oculory's requests because its row has no model ("Model name is required"), **Use SkyrimNet's default model while
Oculory's row has none** sends them on SkyrimNet's default model for the rest of the game, with a line in the chat saying
so: choose a model for `oculory_network` on SkyrimNet's AI > LLMs page to give Oculory its own again.

**Posts come up in talk.** Now and then (**Posts come up in talk**, 20% by default, at most one in 90 seconds) a post
by you or by someone beside you is brought up out loud in ordinary SkyrimNet dialogue: the one who posted mentions it
to those around, or a follower or someone close by points out they saw it on their resonator; for your posts, one of
them brings it up with you. Needs SkyrimNet's plugin API 20 (SkyrimNet 1.5.0); 0% turns it off.

**Name colours.** Each name keeps one colour for good: the first time a name is seen its colour is chosen and saved in
`SKSE/Plugins/Oculory/people.json`, and the box uses it everywhere (the name, @mentions, the name menu), in every
save and every version. Edit a `color` there to give someone another.

**Badges.** Like a Discord server tag beside a name, members of a guild, a court or an order carry its badge: an emblem
(the order's sigil on a shaded plate in its colour: a roundel for guilds, a shield for holds and armies, a lozenge for the
great families, a hexagon for orders, a sunburst for the gods) and a short tag, in a glowing frame of its colour (COMP
the Companions, CoW the College of Winterhold, TG the Thieves Guild, DB the Dark Brotherhood, BARD the Bards College,
LGN the Legion, SONS the Stormcloaks, THLM the Thalmor, DAWN the Dawnguard, VOLK the Volkihar, GREY the Greybeards, BLDS
the Blades, FRSW the Forsworn, VIGL the Vigilants, SLVH the Silver Hand, EEC, the Silver-Blood, Black-Briar, Battle-Born
and Gray-Mane families, the Skaal, Telvanni, Redoran, the Psijics, the Orc strongholds, each hold's court, and the
Princes and the Nine). They come from the NPC's factions, their role (a jarl's court) and a list of the notable members.
In the lore, each order tunes its sigil into its members' resonators, so a badge cannot be claimed, only given. The
Thieves Guild and the Dark Brotherhood show theirs only to fellow members: you see them once you are one. Yours come from
the factions you are in (up to three; the first shows). Hover a badge for its name; Who Is names it. Switch: **Badges**.

**Flare.** Ten tiers, each with a title, set apart the way Discord's Nitro display name styles are: by an effect, not
by the name's colour (that stays the person's own). Each tier has its own mark before the name, evolving like the Nitro
badge, its own effect on the letters, and from Aetherium on a nameplate behind the name; the higher, the livelier. The
lore: the Dwemer lattice under Skyrim tunes itself to the voices it carries, so each time a name is spoken in the hum or
a deed is told of it, it resonates a little more and the name burns brighter in every resonator.

| Tier | Title | Score | Mark | Effect | Who starts there |
| --- | --- | --- | --- | --- | --- |
| 1 | Kindled | 20 | an ember | a warm under-glow | |
| 2 | Burnished | 50 | a bronze disc | a bronze toon edge | notable townsfolk talked about |
| 3 | Resonant | 100 | a tuning fork | silver neon, pulsing; the Dwemer glyphs wake | guild members of note |
| 4 | Harmonic | 180 | twin rings | embossed gold | courts, guild masters, the great families' heads |
| 5 | Crowned | 300 | a crown | gold neon, spaced letters | jarls, generals, the King in Rags |
| 6 | Aetherium | 480 | an Aetherium crystal | cyan neon on an Aetherium nameplate | Ulfric, Elisif, Tullius, Elenwen, Serana |
| 7 | Heartsung | 750 | a heart-gem | an ember heartbeat on an ember nameplate | the Emperor, Paarthurnax, Miraak, Ysgramor, Harkon, the Night Mother |
| 8 | Mythic | 1100 | a star-gem | a violet-gold glow on a starry nameplate, small capitals (the mortal limit) | demigods: Alduin, Tsun, Barbas |
| 9 | Ascendant | 1600 | a winged sun | a white-gold aura on a nameplate of moving rays | the Divines and the Princes |
| 10 | Et'Ada | 2200 | a prismatic star at each side | a prism aura on a moving prism nameplate | Akatosh, Hermaeus Mora, Molag Bal, Mehrunes Dagon, Sheogorath |

**Effect choices.** Each tier offers its own effects, as Discord lets you pick one: two plain styles up to Harmonic,
three moving ones from Crowned on, fancier the higher. NPCs get one of their tier's at random, kept for good with their
colour in `people.json`; you pick yours in the menu under Standing > **Tiers and renown** (**Your effect**). Only the last 40 lines move.

| Tier | Choices |
| --- | --- |
| 1 Kindled | Ember glow, Candle glow |
| 2 Burnished | Bronze edge, Copper glow |
| 3 Resonant | Silver neon, Frost neon |
| 4 Harmonic | Gilded, Twin tone |
| 5 Crowned | Gleam (a shine sweeps the name), Glint (a star flashes at its corner), Sparks |
| 6 Aetherium | Aether shine, Static (small cyan arcs), Crystal motes (drifting Aetherium dust) |
| 7 Heartsung | Heartbeat, Embers (sparks rising), Wildfire (embers and flickering flame) |
| 8 Mythic | Starfall (twinkling stars and a falling star), Violet storm (lightning arcs), Comet (a spark circling the name) |
| 9 Ascendant | Radiance (shine and glint), Golden storm (lightning and flashes), Halo (a halo above the name and a shine) |
| 10 Et'Ada | Prism (shine and sparks), Tempest (lightning all round, flashes and a quick shine), Cosmos (stars and two comets) |

**Blue broadcasts take a flare.** An ad from a merchant, trainer, service or quest giver rings out in the announcement
blue only if its writer's flare is at least **Blue broadcasts from flare** (2, Burnished, by default; 0 makes every ad
blue); below it the same post goes out as an ordinary [Trade] or [LFM] line. In the lore, a resonator must burn at
least Burnished to ring the hum's broadcast tone. Network news is not affected. Each ad adds to its writer's renown,
so a merchant who keeps advertising earns the blue in time.

A score is renown plus standing (the score of the tier one starts at; yours is twice your level). Renown never comes
from posting alone: it comes from reactions, hype and deeds (below), the same for you as for everyone, so you climb no
faster than the NPCs. Mortals stop at Mythic; the gods keep theirs.

**Reactions.** Like Discord, World posts carry emoji reactions under them, stacked with counts, and hype boosts. Since
1.13.0 the reaction is an emoji: 👍 ❤️ 😂 🔥 🫡 👏 count as likes (**resonance**, +1 renown to the writer), 👎 😡 🤡 🧢 🧂 as
dislikes (**dissonance**, -1), and 😮 😢 🤔 🍿 as neither (no renown either way). Each person gives one reaction to a post.
Hover a post with the box open and click the face at its right to react, or click a reaction under a post to give the
same (a second click on yours takes it back); hover a reaction to see who gave it. Yours are outlined in gold. The people of the channel react too: every few minutes
(**People react every**, sooner after you post) a short model turn (`oculory_world_reactions` on SkyrimNet's Prompts
page) reads the posts written since its last look (with a few before them, for context only) and a dozen people of the
channel (those the posts name first, then the writers, your party, others at random, now and then a god) and says who
likes, loves or dislikes which, each with a short reason from who they are, and with which emoji (😂 for funny, 🔥
impressive, 🫡 respect, 👏 well done, ❤️ a love, 😡 angry, 🤡 ridiculous, 🧢 a lie, 🧂 salty, 😮 😢 🤔 🍿 for a post that strikes
them without being good or bad for them). Agreeing with a post is never a reason to dislike it, and a warning about a
danger is not disliked for the danger. **How freely** (`wcReactLevel`) sets how many there are in all: few (one for two or
three posts), normal (about one a post) or lots (about two a post), never evenly: a good post, a shocking one or a stupid one
gathers a row, small talk and routine trade stay at zero unless the writer matters to the reader. A dislike needs a cause (it
insults or threatens them or theirs, is cruel, lies, undercuts their trade, is spam, or is a rival being smug), never just
dullness. The reactions come in one by one over the next
minutes. Nobody reacts to their own post. Switch: **Likes, dislikes and hype**.

**Attention (1.16.0).** As on a real feed, a post people react to gets noticed. Each reaction (a dislike too, and 😮 😢 🤔 🍿),
more for yours, and more again for a boost, adds to its heat, which halves every ten minutes. A post seen in an earlier
pass that is still warm comes back in the next reaction turn from its first reaction on, with a chance that grows with its heat (three posts at most, four times each),
marked "getting noticed", "drawing a crowd" or "everyone is talking about it", with its reactions so far and who gave
them (they never react twice); being shown spends some of its heat. It brings the next turn on within a minute or two, and people stack the
emoji that is already there or set their own beside it. Switch: **Reactions draw attention**.

**Hype.** Each day (in game) everyone is lent hype to boost posts with, more for a brighter flare: 50 without a flare,
then 100, 150, 200, 300, 400, 500, 650, 800, 1000 and 1200 at Et'Ada. Unspent hype does not carry over. Ten hype make
one renown for the post's writer. The boosts, plainest to flashiest, each with its own symbol and an effect that grows
with it: **Spark** 10 hype (+1), **Ember** 20 (+2, flickers), **Soul Gem** 50 (+5, glints), **Tonal Bolt** 100 (+10,
crackles), **Aetherium Star** 200 (+20, shines), **Thu'um** 500 (+50, a shout ring). Boosts stack under the post like
reactions. When a post stands out for someone they hype it from their own hype (2.2.1), a love usually brings a boost
too, and a like the likelier the more likes there are; at most one boost a day each (switch **They hype
posts they like**). Your hype left today is in the picker and the menu.

**Deeds.** What you, your followers and the channel's people do near you is told as Network news, with the renown it
earned, and reactions to that news credit whom it is about: notable foes slain, gathered for a minute into one piece of
news per person ("Lydia slew a frost troll and a giant in Bleak Falls Barrow (+10 renown)": a troll 4, a frost troll 5, a
giant 6, a dragon priest 12, a centurion 8, a bandit chief 3, a named enemy 5...; dragons are not foes here, they are
the Dragonborn's), quests finished (+5 for you, +3 each for the party with you), places cleared (+3, +2 each), and your
dragon souls (+4). Switch: **Deeds earn renown**. When a flare rises the Network says so in yellow ("Lydia's resonator now burns Burnished (flare
2).", at most one in 90 seconds, switch **Say when a flare rises**). Renown is kept with each save. The prompt tells
the model whose flare burns and who may send the ten Dwemer glyphs (the plugin takes them out of anyone else's message),
and the lore entry explains it all. Your glyphs are in the emoji picker's **Flare** tab, locked until your flare is
Resonant. In the menu, Standing > **Tiers and renown** shows your tier, a bar to the next, the ladder and the most renowned, and the
roster (World chat > **Roster**) has each NPC's flare and badge (sortable, searchable). Switch: **Flare**.

**Not the centre of the channel.** People bring you up only to answer a post of yours or over something you took part
in that they heard of (news of your deeds, a finished quest). Only your followers and those close by know where you are;
the rest are told they don't. A message that still names or @'s you in a turn that has nothing to do with you is left
out (logged as "brings you up for no reason"), unless a follower wrote it. Quests you take up or move on are not told to
the channel.

**Your panel.** On the General and World tabs a narrow panel sits at one end of the chat window, beside the text and
never over it, open or closed: your avatar in a ring of your tier's colour, your name with your flare's mark and effect,
your tier and a bar to the next, then what your posts got (likes, dislikes and hype, today and in all), your renown, your
hype left today and your badges. It updates as reactions come in. Switches: **Your panel in the chat window** (on by
default) and **Panel side** (right or left). Since 2.0.1 it floats outside the chat window by default (**Your avatar outside
the chat window**): drag it anywhere while the box is open, and the chat keeps the window's whole width; its card opens beside it.

**Cards on names.** With the box open, rest the pointer on a name in World for a moment and a card shows that person:
their avatar, their name in their flare, title and role, badge, tier, renown, and the likes, dislikes and hype their
posts got today and in all.

**Avatars.** With [Phantasm](https://www.nexusmods.com/skyrimspecialedition/mods/197470), Oculory takes a portrait of
you and of each of the channel's people who comes near you, once (head and shoulders on a transparent ground, taken
between meme pictures and only out of combat), and keeps it in `Magelight/Oculory/avatars`. Without one, the avatar is
a monogram in the person's colour. **Take the avatars again** retakes them (after a new haircut, say). Switch:
**Avatars (Phantasm)**.

**One channel for everyone; whispers are private.** World chat is a global channel that everyone with a resonator
reads, and you are one of them: it is not your feed. Anyone you talk to (a follower or anyone else) can bring up its
latest lines and what was written to or about them. A whisper is read by the two who whisper and no one else: your
whispers, and whispers to you, never reach anyone else. NPCs' whispers to each other show to you only with **See NPCs
whisper to each other**. (Before 2.0.0, **Followers see your world chat** also put your whispers in your followers'
recent events; it is gone.)

**Emojis where they belong.** Models hang one or two emojis on the end of most messages however they are told. The
plugin takes the model's emoji as a hint of which one and places it: about one message in three keeps one; an emoji of
a thing goes right after the sentence or the word that names it ("WTS Block training 🛡️ 500 gold", "I'll pay a premium
💰 for ebony"), and one the message never names is left out; a face or a gesture goes before the message (after the
@name) or after the sentence it reacts to, and at the end only now and then, never at the end of two posts in a row. Two
different emojis become one; three of the same laugh stay once a turn. A short message ("lmao 💀") keeps its emoji where
it is. News and Network lines have none.

**The name menu.** Right-click a name for Whisper, Who Is (their role, group, badge and flare), Mention (`@Name ` into your line)
and Ignore or Unignore. Shift+click a name to whisper them. Ignoring takes them out of the channel ("Name is now being ignored.") and puts
them on the Taken out or ignored list in the in-game menu.

**Who is in it.** By default:
- jarls and their courts (stewards, housecarls, court wizards, the great families)
- guilds and factions: their leaders and members (Companions, College of Winterhold, Thieves Guild, Dark Brotherhood,
  Bards College, Legion, Stormcloaks, Thalmor, Greybeards, Blades, Dawnguard, Volkihar, Silver Hand, Raven Rock)
- notable townsfolk: housecarls, the great families' kin, smiths, innkeepers, bards and the people Skyrim's stories
  keep coming back to (Lydia, Nazeem, Ysolda, Belethor, Mjoll, Erandur, Uthgerd, Viola Giordano and many more)
- the main quest, DLC and legends (Alduin, Paarthurnax, Odahviing, Miraak, Harkon, Valerica, Serana, Neloth, Frea, the
  heroes of Sovngarde, Lucien Lachance, the Night Mother, M'aiq, a few named dragons and others)
- all seventeen Daedric Princes and the Nine Divines (they post rarely)
- your followers while they follow you
- the last 40 unique NPCs you have talked to through SkyrimNet
- the merchants, trainers and services of the hold you are in (or of all Skyrim, or none): they change as you travel
- the quest givers of the hold you are in, while their quest is not begun (SkyrimNet's quest leads)

That is a few hundred people. Whoever dies leaves the channel. Each group can be switched off, anyone can be taken out
and restored, and anyone can be added: the NPC under your crosshair, or any name, even someone who is not in the game.
The in-game menu lists the whole roster in a table on the page (it scrolls with the menu) with a search box, filters by group and by status (in the channel, taken
out or ignored, dead) and sorting by any column (click its header).

The model gets the people with their roles. A big channel is listed by a sample ("People named in a prompt", 80),
the same for a quarter of an hour so a server's prompt cache keeps it; whoever is part of the talk (recent speakers,
followers, anyone named or whispered) is always named too, and anyone in the channel may write. For the people being
written to or about, it also gets their SkyrimNet speech style.

**When they talk.** A turn is one LLM call through SkyrimNet that writes up to "Messages at a time" lines, posted a few
seconds apart as people type. A turn starts:
- when you write: whoever is addressed answers
- when SkyrimNet reports something: a quest starts, moves on or ends, a notable person dies, you absorb a dragon soul.
  At most once per cooldown; what happens in between is talked about together
- on its own, about every few minutes (it waits while the game is paused)
- as a follow-up that keeps a conversation going, less likely each time

**How they write.** **WoW chat speak** (lol, gg, glhf, nm, brb, wts, lfg, noob, typos, caps, and gamer slang: poggers,
sadge, copium, kekw, monkaS, skill issue, git gud...), **Brainrot** (skibidi, rizz, gigachad, sigma, no cap, fr fr,
aura, cooked, rent free...), both together, or neither for plain words. Slang is for emphasis: most messages carry one
slang word or none, nobody ends every line with the same tag, and the stiff and proud use little. **Emojis** are for
emphasis too: one stands by the word or feeling it stresses, at the start, in the middle or after a punchline, and most
messages have none. Two messages in a row never both end with emojis (the box takes them off the second), and a pair of
different ones at the end keeps only the first. Ordinary ones plus 32 Skyrim emojis the box draws itself: `:sweetroll:` `:cheese:` `:fusrodah:` `:dragon:` `:skooma:`
`:septim:` `:arrowknee:` `:mudcrab:` `:horker:` `:dwemer:` `:mead:` `:nordhelm:` `:elderscroll:` `:soulgem:`
`:daedra:` `:nirnroot:` `:chicken:` `:bucket:` `:cabbage:` `:lute:` `:crown:` `:wabbajack:` `:mammoth:` `:giant:`
`:draugr:` `:wolf:` `:fang:` `:moons:` `:potion:` `:lockpick:` `:sword:` `:bow:`. **Text faces**: `¯\_(ツ)_/¯`,
`(╯°□°)╯︵ ┻━┻`, `( ͡° ͜ʖ ͡°)`, `ಠ_ಠ`, `(づ｡◕‿‿◕｡)づ`, `o7` and other kaomoji, now and then. SkyrimNet's universal
translator rewrites one NPC's spoken line at a time and offers no call to other plugins, so World chat has the model
write in the chosen style directly, in the same call that writes the messages.

**Pacing.** No turn's messages come all at once, and none at a fixed beat: they come at random intervals that add up
to the time until the next turn of their kind. An idle turn's posts, separate topics from different people, are spread
that way over the conversation timer (about 5 minutes), and nothing waits for them. Answers (to you, to a subject, or
to someone called out by @name) have their own timer, **Answers come over** (45 seconds; 0 = as soon as written),
whatever the topic timer says: one answer turn's messages are spread over it, the first soon when it answers you, and
more answers may follow after it. Each new topic has its chance of being answered (the "Conversations go on" chance;
news and a Prince's word 70%; calling someone out 80%), and an answer can lead to more, less likely each time. Your own
message never waits for answers still being posted. While the game is paused, the waiting posts wait too. Changing one
of the timers in the menu never makes the next one come later than it already would.

**Who is with you.** Each turn is told who travels with you (your followers, with the role they are known by) and the
named people close by. Followers write as companions on the road with you and with each other, not as strangers far
apart.

**Who writes each turn.** Left to itself the model keeps the same few people talking (the busiest of the last lines, or
the famous names with their catchphrases), so Oculory picks the writers of each turn (as many as the line limit):
whoever your line or the event names, or whoever the last line addresses (else one of the last writers, to answer it),
then people who have not written in the last 12 lines, from the whole channel, the Princes and the Divines seldom. The
prompt names them and nobody else writes; their SkyrimNet speech styles go with it. Whispers and ads are unchanged.

**No repeats.** The chat history goes to the model numbered, as already posted, with who has talked most lately, and
the prompt asks for something new in every message and for subjects to be let go after a few exchanges (after two
follow-ups in a row, someone starts something new). Famous lines (the Cloud District, an arrow to the knee) are kept
rare, and no slang word comes twice in one answer. The plugin also drops any message that repeats one of the last
80, word for word or nearly (most of the same words: 60% from the same person, 75% from anyone), before it is posted,
and a trade post whose first four words match a trade post in the last 40 lines (the same offer again from another
seller; ads excepted). Each person has one message at a time: a second line from them in one answer, or while their
last is still waiting to be posted or was posted after the turn was sent, is dropped (2.0.5).

**Special characters.** Names, places and items from the game are converted to UTF-8 when the game has them in its
own 8-bit encoding (Windows-1252), so apostrophes, accents and umlauts show as they should (Arcadia's Cauldron, not Arcadia�s Cauldron).

**The network in the world.**
- **They remember the chat**: each conversation (after a minute of quiet, or 12 lines) becomes a SkyrimNet memory for
  those who wrote in it and for your followers, and each whisper a memory for the one you whispered, so they can bring
  it up face to face.
- **Everyone knows the network exists**: a short SkyrimNet world knowledge entry (always in every NPC's prompt, about
  60 tokens) tells them that Skyrim has a world chat everyone knows and anyone can join. Copies left by earlier
  versions are removed.
- **With a lore reason for it**: the Dwemer machinery beneath Skyrim never stopped when the Dwemer vanished.
  Blackreach and the tonal works between the old Dwemer cities still hum, and Dwemer resonators, small brass devices
  found in the ruins, send words through that hum to every other resonator, or to a single one for a whisper.
  Resonators are common now, copied by smiths and sold by merchants, so anyone can join; scholars like Calcelmo and
  the College study them without fully understanding them.
  It is already there in a new game: nothing has to be found or done first. Told to those in the chat in every turn;
  for other NPCs it is a world knowledge entry that comes up when a talk touches on it (not in every prompt).
  (Resonators and the hum are this mod's invention, built from Skyrim's Dwemer lore.)

The world knowledge entries are named "Oculory: World chat", "Oculory: World chat lore" and "Oculory: how people use it" (2.2.1) and are removed when
switched off.

**Settings** are in SKSE Menu Framework's menu under **Oculory > World chat**, or in the file:

| Key in Oculory_Settings.json | Default | Meaning |
|---|---|---|
| `worldChat` | true | World chat on or off |
| `wcAmbientMinutes` | 5 | About how often new topics start on their own (0 = never); their messages come at random moments over that time |
| `wcReplyCooldown` | 45 | Seconds one answer turn's messages are spread over at random, before more answers may come; apart from the topic timer (0 = as soon as written) |
| `wcReplyToPlayer` | true | Answer you when you write in World |
| `wcReactToEvents` | true | Talk about what happens (the three below) |
| `wcEventQuests`, `wcEventDragonSouls` | true | Quests you finish (without deeds); dragon souls you absorb |
| `wcEventDeaths` | false | Deaths: Hardcore announcement and talk (spoilers); off: "X left the channel." only |
| `wcNews`, `wcNewsMinutes` | true, 8 | Network news about people in the channel, about every so many minutes |
| `wcDivineComments`, `wcDivineMinutes` | true, 15 | A Prince or a Divine speaks of a mortal, about every so many minutes |
| `wcNpcWhispers`, `wcNpcWhispersBetween`, `wcNpcWhisperMinutes` | true, false, 6 | NPCs whisper to you; NPCs whisper to each other (shown faded); about every so many minutes |
| `wcEventCooldown` | 2 | Minutes between event turns (0.5 to 15) |
| `wcMomentum` | 40 | Chance in % that a conversation goes on after a turn, lower each time |
| `wcMaxLines` | 3 | Messages one turn writes at most (1 to 6) |
| `wcAds` | true | Ads and requests in World |
| `wcAdMinutes` | 6 | About how often one is posted (0 = never) |
| `wcAdsTrade`, `wcAdsServices`, `wcAdsQuests` | true | Merchants and trainers; services; quest givers |
| `wcModernMemes`, `wcModernMemesChance` | true, 50 | 2.2.1: modern memes in posts and captions (`modern_memes.json`), and in how many of 100 turns |
| `wcMemeTalk`, `wcMemeTalkChance` | false, 15 | 2.2.1: and out loud in SkyrimNet's talks, in how many of 100 answers |
| `wcMarks` | true | 2.6.6: people mark a word now and then (bold, struck out, hidden until clicked...) |
| `wcWow`, `wcBrainrot`, `wcEmoji`, `wcAscii`, `wcHashtags` | true, false, true, true, true | How they write (`wcAscii`: text faces) |
| `wcNsfw` | false | **NSFW (adult talk)**: swearing, crude words, dirty jokes and adult subjects in World chat; off, they keep to Skyrim's mild curses. While it is on, children leave the channel |
| `wcTitles` | true | A title in front of a name in World: Jarl Balgruuf the Greater |
| `wcPictures`, `wcPictureCount`, `wcPictureChance` | true, 12, 45 | Meme pictures (with Phantasm); pictures each NPC gets; % of turns whose writers are offered theirs |
| `wcPhantasmPoses` | true | Pose-pack poses among the meme pictures (1.17.0) |
| `wcPhotos`, `wcPhotoShare` | true, 100 | Photos in selfie sessions; how often (% of each kind's own chance) |
| `wcSelfiesInDungeons`, `wcPhotosInDungeons` | true, true | Selfies and photos inside dungeons |
| `wcShutterSound`, `wcKeepPhoto` | true, true | The shutter's click; each NPC's last picture kept on their device's screen |
| `wcDeviceLight`, `wcDeviceLightLevel` | true, 30 | The device's light for pictures in the dark; the light level under which it is dark |
| `wcBadges`, `wcFlare`, `wcFlareNotices` | true | Badges beside names; flare tiers; a Network line when a flare rises |
| `wcAdFlare` | 1 | The flare an ad needs to go out as a blue broadcast (0 = every ad) |
| `wcFlareFx` | 1 | Your flare's effect: the 1st, 2nd or 3rd your tier offers |
| `wcReactions`, `wcReactMinutes` | true, 3 | Likes, dislikes and hype on World posts; how often the channel's people react (minutes) |
| `wcTradeChannel`, `wcTradeInWorld` | true, false | 2.3.0: Trade as a channel of its own; its posts in World too |
| `lgOn`, `lgPlayer`, `lgNews`, `lgBrag`, `lgGoals` | true | 2.3.0: achievements; yours too; the great ones as news; people bring theirs up; writers know what they are close to |
| `lgActive`, `lgRenownDaily` | true, 15 | 2.3.0: renown and points for taking part; renown from it and from achievements, at most a day each |
| `lgBonusMax`, `lgRenownBonusMax` | 50, 25 | 2.3.0: the most achievements add for good to Flare points and to renown, in percent |
| `ecOn`, `ecAds`, `ecTroubles`, `ecNews`, `ecEnterprises` | true | 2.3.0: everyone's work and the markets; makers sell and ask in Trade; things go wrong; news of it; SeverActions' jobs |
| `dlOn`, `dlBeatings`, `dlBounties`, `dlDeaths` | true, true, true, false | 2.3.0: deals; grudges in other hands; bounties on bandits; some really die |
| `dcInWorld` | true | 2.6.0: cards on trade posts show in World too; off: in Trade alone |
| `dcPlain` | true | 2.6.0: posts in people's own words get a card, requests, rooms and training too |
| `dcOn`, `dcWords`, `dcSell` | true, false, true | 2.3.0: offer cards; the model writes the ads' words; you may sell |
| `dcFavourites`, `dcStolen` | false | 2.8.0: favourites, and stolen things, in the list to sell from too |
| `dcPop`, `dcSide`, `dcPos` | true, "drag" | 2.3.0: the window for offers to you, and where: `drag`, `left`, `right`, `top`, `below` |
| `ecNames` | true | 2.3.0: a business in no named place gets a name from the model, once |
| `qsOn`, `chOn`, `evOn` | true | 2.5.0: quests, challenges and special events |
| `evMin`, `evMax` | 3, 10 | 2.5.0: game days between special events |
| `qsModel` | true | 2.5.0: the hosts choose and announce with the model; off: drawn, with ready words |
| `qsDragons` | all | 2.5.0: living dragons as hosts: `all`, `met` or `off` |
| `qsNews`, `qsNotices` | true | 2.5.0: winners in the news; a card under every post of a host about what they set (2.8.0; the plain facts in brackets in 2.7.1) |
| `qsDayMin`, `qsDayMax`, `qsWeekMin`, `qsWeekMax` | 1, 3, 1, 3 | 2.8.0: quests a day and a week, at least and at most (0 to 5) |
| `chDayMin`, `chDayMax`, `chWeekMin`, `chWeekMax` | 1, 3, 1, 3 | 2.8.0: challenges a day and a week, at least and at most (0 to 5); nobody hosts two at once |
| `qsMoods` | true | 2.8.0: how many there are, when they come and what they pay goes by the gods' tempers and moods; off: as many as the most |
| `qsHostPosts` | 2 | 2.7.1: a host's own posts a game day, at most (0 none) |
| `qsShare` | 40 | 2.7.1: of a hundred people who write in World, how many at most go for a quest or a contest on a game day (0 none) |
| `chEntries`, `chVision` | 6, true | 2.5.0: about how many NPCs take part; the host sees the pictures |
| `hallComments`, `hallPerDay`, `hallRecent`, `hallKeep` | true, 12, 3, 0 | 2.5.0: comments in the Hall of Echoes, how many a game day, how long a winner is of interest, winners kept (0 all) |
| `sbWalls`, `sbWallsDay` | true, 6 | 2.5.0: friends write on each other's pages, so many posts a game day |
| `hcOn`, `hcPictures`, `hcShorts` | true, 3, 1 | 2.5.0: the hidden camera; selfies and photos, and shorts, at once |
| `hcRange`, `hcFps`, `hcFinish` | 2100, 30, own | 2.5.0: how far from you, wait below so many frames a second, whose finish (`own` or `game`) |
| `wcQuick`, `wcQuickFrames` | true, 2 | 2.6.1: a picture in so many frames, taken before the effects; off: `wcHopFrames` of them |
| `typeWinCursor` | true | 2.6.1: Windows' own cursor while typing in the game |
| `hcWay`, `hcUnlit` | 0, "" | 2.6.0: how the hidden camera's view is begun (0 to 2, found by itself); the version in which no way gave a lit picture |
| `mdMotd`, `mdMotdSay` | true | 2.6.0: the message of the day; read out in World |
| `wcShowLeft` | true | 2.6.0: World says who left the channel |
| `mdOn`, `mdStrict` | true, false | 2.4.0: the gods on duty moderate World chat; sooner than usual |
| `mdCurses`, `mdYou` | "all", false | 2.4.0: curses: `off` (warnings only), `looks` (words, pages and looks), `all` (they also happen to people); you can be cursed and silenced too |
| `mdHours`, `mdEvery` | 24, 3 | 2.4.0: how long a curse lasts (game hours); about how many real minutes between falls, dances and pecks |
| `mdSounds`, `mdVolume` | true, 70 | 2.4.0: curses can be heard, how loud |
| `lxQuote` | true | 2.3.0: the gods quote the Lexicon in World chat |
| `plOn`, `plShare`, `plDox` | true, "friends", true | 2.3.0: SkyBook shows where people are; who sees yours (`public`, `friends`, `private`); telling a hidden place is doxxing |
| `ecNsfw`, `ecCourtesans` | false, [] | 2.3.0: company for coin (needs `wcNsfw`); who, by name |
| `wcPromptLines` | 20 | 2.3.0: how many of the channel's latest lines a World chat turn reads (10 to 250) |
| `wcAdsWanted` | true | 2.2.1: WTB posts and the answers to them |
| `wcReactLevel` | "normal" | 2.2.1: how freely people react: `few`, `normal` (about one a post), `lots` (about two) |
| `wcReactAttention` | true | A post people react to draws attention: shown again in the next reaction turns while warm (1.16.0) |
| `wcNpcHype` | true | People of the channel boost posts they like from their day's hype |
| `wcDeeds` | true | Deeds (foes slain, quests finished, places cleared, dragon souls) earn renown, told as news |
| `wcPanel`, `wcPanelSide` | true, "right" | Your panel at one end of the chat window; which end (right or left) |
| `wcPanelFloat`, `wcPanelPos` | true, {x: -1, y: -1} | 2.0.1: your avatar floats outside the chat window, where you drag it (screen fractions; x < 0 beside the window) |
| `obChat` | true | 2.7.2: the chatbox stays open to click and type in while Oculory is open |
| `obKey` | 0 | 2.0.1: Oculory's own key (a scan code; 0 none) |
| `wcLightMistakes`, `wcJudgePictures`, `wcDeviceLightAuto` | 15, true, true | 2.0.0: the device's metered light and how often it misjudges; NPCs judge their pictures |
| `wcDragonFaces` | true | 2.7.2: the dragons' portraits, painted from their own model files |
| `wcAvatars` | true | Avatars: a Phantasm portrait of you and of the channel's people near you |
| `stAsk`, `stAskOver` | false, 10 | The avatar scanner asks after a load, a rest or a fast travel when more than this many portraits can be taken |
| `stBackground` | false | Take one missing portrait now and then (one every 90 seconds at a quiet moment; switches SkyrimNet off for several seconds each time). 2.0.2: off by default, turned off once on the upgrade |
| `stCopies` | 4 | The scanner's copies at once (1 to 8; 2.0.4: up to 8, 4 by default) |
| `stPauseSkyrimNet` | true | 2.0.2: SkyrimNet's master switch and event processing are turned off while studio copies are out (a scan, or Take one now and then), and put back after (only what was on) |
| `stNoRows` | true | 2.1.5: the NPC's own name is empty while a studio copy of them is out (never while they are loaded), so SkyrimNet makes no row for the copy |
| `wcTalkChance` | 20 | % of posts by you or someone beside you that come up out loud in talk (0 = never) |
| `wcRemember`, `wcAware`, `wcLore` | true | Memories, world knowledge, the lore reason |
| `wcFamiliarity` | true | 2.1.4: Who knows whom: how each pair knows each other, kept with the save and added to as things happen (the game's relationships, guild, town, SkyrimNet talks and shared events, travelling together, replies, names, reactions, whispers, party chat); World chat's writers know each other only that well (by reputation, or as strangers, otherwise) and write from where they are; SkyBook profiles show it (Knows); party, faction and invitation turns, NPC whispers and the Sandbox's page browsing use it |
| `wcTiesInTalks` | true | 2.1.4: and the one speaking in a SkyrimNet talk knows it too (`character_bio/7160_oculory_ties`, decorator `oculory_ties`) |
| `wcPageInTalks` | true | 2.6.4: people know what stands on their own SkyBook page, with the numbers: in SkyrimNet's talks (`character_bio/7170_oculory_page`, decorator `oculory_page`), in whispers, and asked in World |
| `wcMerge` | full | 2.7.0: what one World chat turn does: `off`, `jobs` (news, ads and gods ride along with a talk), `full` (and a talk is a stretch of messages) |
| `wcThreadLines` | 5 | 2.7.0: messages in a stretch of talk, at most (3 to 8) |
| `cmOn` | true | 2.7.0: people decide for themselves (needs SkyrimNet) |
| `cmMinutes`, `cmPeople` | 8, 16 | 2.7.0: minutes between two such turns (0 none), and how many people decide in one |
| `cmBusy` | normal | 2.7.0: calm, normal or busy: how much comes of a turn |
| `cmShop`, `cmQuests`, `cmPages` | true | 2.7.0: they save for and buy things of the Flare shop, go for quests and contests, write a status and a few words about themselves |
| `cmBios` | true | 2.7.0: World chat's writers get their SkyrimNet biography |
| `cmVariant` | | 2.7.0: the SkyrimNet row for these turns (empty: Oculory's) |
| `sbFriends` | true | 2.1.4: SkyBook friends: NPCs send each other and you friend requests, you send them yours |
| `sbFriendToPlayer` | true | 2.1.4: NPCs with a reason may send you requests |
| `sbFriendShowRequests` | true | 2.1.4: World chat shows "Friend request: Sender > Receiver" |
| `sbFriendShowAnswers` | true | 2.1.4: World chat shows when one is accepted or declined |
| `sbFriendShowBlocks` | true | 2.6.3: World chat shows who blocks whom on SkyBook |
| `sbFriendMax` | 40 | 2.1.4: friends one person keeps at most |
| `snEvents` | true | 2.1.4: what people do on Oculory goes in SkyrimNet's history (`oculory_activity`); `snEventsPosts`, `snEventsDevice`, `snEventsPictures`, `snEventsShorts`, `snEventsFriends`, `snEventsCurses`, `snEventsInterrupted`, `snEventsPutAway` (all true) for each kind |
| `snSync` | true | 2.1.4: World chat kept in step with SkyrimNet's history when a save is loaded (the playthrough's journal) |
| `snJournalMinutes` | 2 | 2.1.4: the journal is written this often, and at each save |
| `snApplyPlugin` | true | 2.1.4: a switch changed on SkyrimNet's settings page for Oculory is applied |
| `snRowFallback` | true | 2.1.4: SkyrimNet's default model while Oculory's row has none |
| `wcCourts`, `wcFactions`, `wcNotables`, `wcLegends`, `wcDivines`, `wcFollowers`, `wcMet`, `wcQuestGivers` | true | Who is in it |
| `wcLocals` | 1 | Merchants, trainers and services in the channel: 0 none, 1 of your hold, 2 all of Skyrim |
| `wcPromptRoster` | 80 | Most people named in one prompt (20 to 400) |
| `wcAdded`, `wcRemoved` | [] | Names you added or took out |
| `wcVariant` | "" | Another SkyrimNet LLM row for Oculory's text (empty = its own, `oculory_network`) |
| `wcReactVariant` | "" | 2.1.5: the reactions turn on a row of its own (empty = Oculory's row); a row with no model falls back to Oculory's |
| `wcRefuseBlindfold`, `wcRefuseMask`, `wcRefuseHelmet`, `wcRefuseOrnament` | false | 2.2.0: NPCs' selfies and photos of people are not kept when a face in them wears a blindfold, a mask or veil, a helmet, hat or hood, or another ornament |
| `wcVisionRow` | "vision" | The SkyrimNet LLM row that describes your pictures (the picture button) and the NPCs' eye pictures; it needs a model that sees images |
| `snSmart` | true | 2.6.5: talks, memories and World chat turns get what they need of Oculory, not all of it |
| `snSmartBack` | 500 | 2.6.5: how many of the channel's posts are searched for those a talk touches (50 to 1000) |
| `wcRecall`, `wcRecallOwn`, `wcRecallChannel` | true, 20, 15 | NPCs recall the world chat in a talk: how many of their own last posts (up to 100, of 100 kept) and of the channel's latest lines (up to 100, of 120 kept) |
| `wcEyes`, `wcEyesMinutes`, `wcEyesCount`, `wcEyesHold` | true, 5, 12, true | Eye pictures: on, at most one every so many minutes, kept per NPC, the screen held while the camera is at their eyes |
| `wcEyesPoses` | true | With EnaPoser: a free NPC holds up the slate in a photo pose for an eye picture |
| `wcSelfies`, `wcSelfiesMinutes`, `wcSelfiesCount`, `wcSelfiesPerSession` | true, 5, 24, 8 | Selfies: on, minutes between sessions, kept per NPC, selfies per session |
| `wcSelfieIdleSeconds`, `wcSelfieSubjectDays`, `wcSelfieRoam` | 20, 7, 1500 | Seconds free before a session, game days before the same subject again (0 any time), how far they walk |
| `wcSelfieTrophies`, `wcSelfieSky`, `wcSelfieWithPlayer`, `wcSelfieFriends`, `wcSelfieCommon` | true | Subjects: trophies, the sky, selfies with you and photos of you, followers and friends, common things as a last resort |
| `wcSelfieYouShare` | 30 | 2.7.2: of a hundred pictures taken near you, how many have you in them |
| `wcYouInFirst` | true | 2.7.2: you are in people's pictures in first person too |
| `wcNoSignal` | true | Selfies in the Soul Cairn, Apocrypha and Sovngarde are posted back in Tamriel |
| `wcPostPicsMin`, `wcPostPicsMax` | 1, 3 | An NPC's own photos in one World post: at least, at most (memes stay one) |
| `wcSelfiePoses`, `wcSelfieGestures`, `wcSelfieFaces` | true, true, true | Pose packs' poses with the device hovering (else the snapped pose), the free hand's gesture, a face |
| `wcSelfieHeldChance` | 25 | With EnaPoser: % of selfies that are its phone selfies held up instead | Only with `wcHandsFreePoses` on: with it off (the default), every selfie is a phone selfie (2.0.4), and it is given up rather than taken with no device when no phone selfie will play |
| `wcPictureSize`, `wcPictureShape` | screen, screen | 2.8.0: pictures at the screen's own pixels, or `2560` or `1920` at most; the screen's shape, `upright` (selfies 4:5) or `classic` (selfies 4:5, photos 16:9) |
| `wcPictureExposure` | true | Dark selfies and eye pictures brightened |
| `wcNsfwSelfies` | true | With `wcNsfw` on: an NPC may choose to take something off for selfies, for a reason of their own |
| `wcUndressAskChance`, `wcUndressAskDays`, `wcUndressSeconds` | 35, 1, 60 | % of sessions that ask, at most once in so many game days per NPC, seconds for each undressed selfie |
| `wcSlate`, `wcSlateSound`, `wcSlateRange`, `wcSlatePoses` | true, true, 2000, true | The resonance slate while NPCs write and read: on, typing sounds, how far from you, EnaPoser's phone poses instead of the reading pose |
| `wcDevicePhone` | false | With EnaPoser: its smartphone is the device instead of the Dwemer slate (its phone poses for writing and reading, its phone kept in selfies) |
| `wcPhoneScreen` | true | With the smartphone as the device: its see-through screen made opaque on NPCs' phones |
| `wcDeviceLamp` | true | A small glowing lamp on the device while its light is on (hidden for the picture itself; 2.0.6) |
| `wcSlateVolume` | 100 | The device's sounds: typing, taps, sent and the camera (10 to 200%; 2.0.6) |
| `wcTypingRound`, `Light`, `Deep`, `Android`; `wcTapRound`, `Light`, `Deep`, `Android`; `wcCameraWarm`, `Soft`, `Clear`, `Android`; `wcSentMuted`, `Android`, `Velvet`, `Bubbles` | 25 each | 2.1.7: how often each sound comes up against the other three of its kind (0 to 100) |
| `wcSoundReach` | 210 | How far a device's sounds carry (game units; 3 m), fading to barely heard at the edge (2.1.4). They follow what the NPC does: a tap when the finger lands on the screen, typing while they type |
| `wcScreenBright` | 45 | How bright the slate's screen glows, by its own light only: the picture just taken (10 to 150%; 2.0.6; the live screens: `wcLiveBright`) |
| `wcLiveScreens` | true | Live screens: while an NPC scrolls World chat on the slate, its glass shows the World feed scrolling with their fingertip (2.1.4) |
| `wcLiveMax`, `wcLiveRange` | 4, 840 | Live screens at once at most, the nearest first (1 to 8); how far from the camera (game units; 30 frames a second within 2 m, 15 to 6 m, 4 beyond) |
| `wcLiveApps` | true | 2.1.5: the screen follows what they do (writing, reacting and boosting, SkyBook, the Flare shop, the camera and the photo, the SkyTube editor, banners); off: the feed while they scroll |
| `wcLiveIntro` | true | 2.1.5: a device just taken out opens from its lock screen and home screen |
| `wcLivePhone` | true | 2.1.5: EnaPoser's phone (with `wcDevicePhone`) gets the live screen on its panel too |
| `wcHoldRefresh` | true | While a picture is taken, the screen is held by presenting its last frame again, not by skipping presents (a stall that makes G-Sync and FreeSync displays flicker; 2.0.6) |
| `wcHoldExposure` | true | The game's eye adaptation stands still while the camera is at an NPC's lens, so your view does not come back too bright or dark after a picture (2.0.6) |
| `wcShorts`, `wcSandboxShorts` | true, true | SkyTube shorts; the sandbox's short step (2.1.0) |
| `wcShortsMinutes`, `wcShortsMaxSeconds` | 10, 25 | One short every so many minutes at the least; the longest a short is |
| `wcShortsYours` | 30 | 2.6.3: your own short at most, in seconds (5 to 40) |
| `wcShortsSound`, `wcShortsCaptions`, `wcShortsMp4`, `wcShortsPost` | true, true, true, true | Skyrim's sound recorded (Windows 11); captions; short.mp4; a word in World chat |
| `wcShortsKept`, `wcShortsPerNpc` | 60, 5 | On SkyTube at most (10 to 1000); a person's at most (1 to 20); the lowest rated makes room, else the oldest |
| `wcShortsWalking`, `wcShortsWalkRange`, `wcShortsBgEvery` | true, 1500, 2.5 | Walking shorts near you; how near; seconds between background frames while walking |
| `wcShortsGroups`, `wcShortsFactions` | {} | Who films: groups ticked (defaults in the text above; guards off), factions unticked |
| `wcShortsSoft` | 2 | 2.2.0: how soft a short's background is (0 to 12; 0 sharp) |
| `wcShortsVolume` | 100 | How loud SkyTube plays a short's sound |
| `wcShotLead`, `wcShotAfter` | 4, 10 | Seconds of tapping before a selfie or photo, and after it (2.0.9) |
| `wcAuto` | true | 2.1.6: what people do on their device follows what goes on around them. Off: the paces below count (`wcSandboxMax`, `wcSandboxAfter`, `wcSandboxShare`, `wcSandboxUploads`, `wcCourt...Chance`, `wcCourtMinutes`, `wcSelfiesSeconds`, `wcSelfiesPerSession`, `wcSelfieIdleSeconds`, `wcShotLead`, `wcShotAfter`, `wcSceneSelfie...`, `wcEyesMinutes`, `wcShortsMinutes`, `wcReactMinutes`, Device time) |
| `wcPhysical` | true | 2.1.6: everyone whose 3D is loaded does everything on Oculory with the device in hand, or not at all |
| `wcSandbox`, `wcSandboxEveryone`, `wcSandboxUploads` | true, false, true | People on their device in their free time; anyone near, not only World chat's people; uploads |
| `wcSandboxMax`, `wcSandboxAfter`, `wcSandboxShare` | -1, 3, 100 | At once (-1: no limit); seconds with nothing in the way before it comes out; how much of their free time (%) |
| `popFriend`, `popParty` | false, false | 2.1.6: pop-ups for friend requests and group invitations |
| `noticeBadges` | true | 2.1.6: the red numbers |
| `wcPing`, `wcPingWhispers`, `wcPingCard`, `wcPingVolume` | true, true, true, 60 | 2.6.6: called, answered or whispered to: on, whispers too, the card while the chatbox is closed, how loud (0 to 100, 0 none) |
| `wcPictureHidden` | true | 2.1.8: NPCs take pictures only where these can be kept off your screen; off, they always do, with the screen held as well as it can be |
| `wcKeepHud` | true | 2.1.6: the HUD stays on while an NPC takes a picture |
| `wcLiveBright` | 120 | 2.1.6: how bright a live screen glows (20 to 300%) |
| `wcTalkAway` | true | 2.1.7: an NPC may be asked to put their device away for a talk (`PutResonatorAway`, `AskToPutResonatorAway`); off, a talk always goes on with it in hand |
| `wcSandboxCourt`, `wcCourtScoldChance`, `wcCourtMinutes` | true, 60, 3 | Told off at court; how often; one per hall every so many minutes |
| `wcCourtSmackChance`, `wcCourtSmackForce`, `wcCourtSmackAnims` | 20, 3, "" | Guards: a smack; PushActorAway's force; animations tried for it |
| `wcArmHold` | "auto" | The device held by the arm alone: `auto` (walking, running, sitting), `always`, `off` (2.0.9) |
| `wcSceneShots` | true | Selfies in OStim scenes, yours too (needs `wcNsfw`; 2.6.1, in place of `wcSceneSelfies`) |
| `wcSceneArm` | "always" | 2.6.1: the device in a scene: `always` (held out over the animation), `free` (only a free hand) or `off` (put away; needs `wcNsfw`) |
| `wcNsfwCount`, `wcNsfwPost`, `wcNsfwBook` | 24, true, true | 2.6.1: NSFW selfies and photos: kept per NPC (in `pictures/nsfw`); whether they may go in World chat; whether they show on SkyBook |
| `wcAskedPictures` | true | 2.6.1: they take a photo or a selfie when asked in a talk (SkyrimNet's Actions v2) |
| `typed` | [] | 2.6.1: the last 25 lines sent from the chatbox, for its arrow keys |
| `wcSceneSelfieMinutes`, `wcSceneSelfieAfter` | 4, 25 | At most one per scene every so many minutes; not before the scene has gone on so many seconds |
| `nrAsap`, `nrCooldown` | true, 10 | 2.2.1: NR over a saved picture as soon as it can, in play too; seconds between two (0 to 60) |
| `nrEnabled` | false | Oculory's own DLSS neural rendering over the pictures it takes (2.0.8, experimental; needs `OculoryNR.dll` and a neural rendering mod's `nvngx_dlssnr.dll`) |
| `nrModel`, `nrIntensity`, `nrTone`, `nrStructure`, `nrSkin`, `nrRuns` | 1, 100, 100, 100, 100, 2 | NR's model (0 to 2: A, B, C), strengths (%) and passes (1 to 8; each over the last one's picture since 2.6.3, `nrPasses` before) |
| `nrLibrary` | "auto" | Where `nvngx_dlssnr.dll` comes from: `auto`, a folder, or the file |
| `nrUnsigned` | true | An unsigned copy of the library may be loaded directly |
| `probe` | true | `Oculory_probe.log`: the camera, the player, the menus and the input frame by frame around the moments a page takes the keyboard or an NPC takes a picture (2.0.7) |
| `uiHost` | auto | The UI framework: `auto` (the one whose page is installed), `magelight` or `prismaui`; read at start (2.0.6) |
| `wcReplies` | true | 2.0.4: an NPC answering a post replies to it (its quote above their words; a click finds the post); a leading @ of the one answered is taken off, and "@Name" right after that person's post becomes a reply. @Name is for talking to someone in public |
| `ptPace`, `ptPaceMin`, `ptPaceMax`, `ptCombatQuick` | true, 4, 15, true | 2.0.4: party and faction lines one by one, this many seconds apart (someone near takes the slate out first); in your party during a fight, a second or two apart |
| `wcOwnEmojis` | true | 2.7.1: people use the emojis you made, in posts and as reactions; off: only you do |
| `wcTypeSpeed` | 100 | 2.6.6: how fast NPCs type, 50 to 200% of the pace each has of their own (SKSE menu > Selfies and photos > The device) |
| `wcDeviceAuto`, `wcDeviceScale`, `wcDeviceSeconds` | true, 100, 8 | 2.0.3, Device time: how long NPCs use the device follows what they do with it (letters typed at each NPC's own pace, emojis, tags, pictures, words read, reactions; 3 to 30 s for a post, 2 to 25 s for reading), all scaled by `wcDeviceScale` (50 to 200%); without Auto, `wcDeviceSeconds` (2 to 30) for every use |
| `wcPostsWait` | true | 2.0.3: a post by an NPC you can see appears when they finish typing it; the rest of that exchange waits as long |
| `wcPoseHold` | true | 2.0.3: a reading or phone pose that ends before they are done is played again (three times at most), then the slate stays in their hand |
| `wcPhotoMode` | true | Photo Mode's newest photo goes to World chat's picture slot when it closes |

The chat, recent events, the NPCs you have met and who has died are kept in your save (SKSE co-save). A save brings back World chat as it was when it was saved, as SkyrimNet's memories are; what was posted after the last save is gone if you quit without saving. After a load the box shows the save's last 40 posts and its whispers in the order they happened, each at the time it was posted, under the line "World chat as it was when this game was saved" (2.0.5; saves from before 2.0.5 have no times until they are saved again).

**Its own LLM row.** Oculory has its own row on SkyrimNet's **AI > LLMs** page, `oculory_network` (2.0.8; it was
`oculory_world_chat`), so it can run on its own model and provider with its own temperature, token limit, timeout and
other settings, apart from NPC dialogue. Every text request of Oculory goes on it: World chat turns and whisper answers,
reactions (`oculory_world_reactions`), party and faction chat and invites (`oculory_party`) and undress decisions
(`oculory_undress_decision`). Pictures are described on the vision row instead (`wcVisionRow`). Until you change the row it uses SkyrimNet's base model; set it there. A short, warm setup suits it:
temperature around 0.9 to 1.1 (at 0 the chat repeats itself), no reasoning. Each request is a
system message that changes only with the settings and who is in the channel (so a local server's prompt cache keeps
it) and a user message with what changes every turn. To send World chat on another row instead, type that row's name
in SKSE Menu Framework > Oculory > World chat > Advanced. A SkyrimNet that does not know the row uses its default
config.

**Editing the prompt.** The prompt is in parts, each its own file, so each can be edited and restored on its own: on
SkyrimNet's **Prompts** page, open **submodules > oculory_world** and click a part to read or edit it. Deleting your
edit restores the default. The parts are 0100 intro, 0200 network (the lore), 0300 people, 0400 rules, 0500 chat
types, 0600 language (WoW, brainrot, using slang), 0700 emojis and text faces, 0800 output (the system message), and
1100 speech styles, 1200 scene, 1300 channel (the history), 1400 task (the user message). SkyrimNet's
**Settings > Plugins > Oculory** page only holds single-line values, so it has no fields; it points here.

**Needs** SkyrimNet with plugin API 8 or later (1.4.2 has it). The prompt is a SkyrimNet plugin bundle in this mod,
`SKSE/Plugins/SkyrimNet/external/community.oculory/` (template `prompts/oculory_world_chat.prompt` with its parts
in `prompts/submodules/oculory_world/`, LLM row `settings/Oculory.yaml`).

**Limits.** Roles are fixed: a jarl replaced in the civil war keeps the title until you take them out. The Princes and
Divines are names only, with no actor behind them. Every turn is an LLM call, so the interval and the follow-up chance
set how much World chat costs.

## Chat style

**Chat style** on the gear page sets how World chat and whispers look (since 1.17.0):

- **Oculory** (the default), the look of Oculory's World chat page: each post with its writer's face on the left (the
  Phantasm portrait the plugin keeps under `avatars/`, else their initials on their colour, ringed in their flare's
  colour), a tag for its chat type (Chat, Trade, LFM, LFG, Defense, Guild, Whisper, News, Hardcore), the name in its
  colour and the time, then the words below in a light ink, pictures under the words and reactions last.
- **WoW**, World of Warcraft's chat frame: `[Trade] [Name]: text` on one line, in the chat type's colour.

In both, each chat type has its own colour, tag and words alike: Trade rust, LFM teal, LFG sky blue, Defense red, Guild
green, News gold, whispers pink; plain Chat stays in the light ink.

Text in the box has a soft shadow around the letters (**Text shadow** on the gear page) instead of a hard outline, so it
reads over bright snow without looking jagged. **Font** adds **Book**, EB Garamond (shipped in `fonts/`, SIL Open Font
Licence).

## Colours

By default every line takes the colour of its World of Warcraft chat type, name and text alike, as WoW's chat frame
shows them. **Colours** on the gear page switches back to SkyrimNet's colours (**SkyrimNet**).

| Line | WoW chat type | Colour |
|---|---|---|
| NPC speaking, game dialogue, overheard lines | NPC say | light yellow `#FFFF9F` |
| You | say | white `#FFFFFF` |
| Narration | emote | orange `#FF8040` |
| Thoughts | NPC whisper | light pink `#FFB5EB` |
| Notifications, the box's own lines | system | yellow `#FFFF00` |
| Skill gains ("... increased to 34") | skill | blue `#5555FF` |
| Items added or removed | loot | green `#00AA00` |
| World chat | channel | peach `#FFC0C0` |
| Whispers | whisper | pink `#FF80FF` |
| Daedric Princes and the Divines | legendary | orange `#FF8000` |

Names in World chat and whispers keep their class colours in both.

## Emojis

World chat lines have their own emojis (see World chat above). Every other chat line starts with an emoji for its type: 🗣️ an NPC speaking, 💬 you, 🗨️ game dialogue, 💭 a thought, 📖 narration, 👂 an overheard line, 🔔 a notification, ⚙️ a message from the box itself. SkyrimNet's emotion tags in a line (`[emotion-contemplation]`, `[EMOTION_ANGER]`, `<|emotion:anger|>`) show as the emotion's emoji (🤔, 😠, ...), and its voice and sound tags (`[style-whispering]`, `[laughs]`, `[sighs]`) as 🤫, 😂, 😔 and so on. Hover an emoji for its name. Text in brackets that is not one of those tags (a name such as `[Bandit]`) stays as it is.

The settings page has one switch per element: spoken lines, thoughts, narration, ambient, notifications, system, emotions, and voice and sounds. With emotions or voice switched off, the tag's own text shows again. The switches apply at once, also to lines already in the log.

How emojis look depends on the emoji font Windows provides to the UI host (Segoe UI Emoji).

## Fertility Mode Reloaded

When `Fertility Mode.esm` is loaded, the header gets three tabs: **General**, **FMR** and **Split**. The FMR tab lists every woman FMR tracks, read from FMR's own tracking data every 2 seconds (the same data its MCM Tracking page shows). Nothing in FMR is changed.

Each entry shows the name and day, then the state and, where FMR has one, the father (pregnant) or who inseminated her. The list is sorted by rank, and each rank has its own colour and symbol:

| Symbol | Rank | Order inside the rank |
|---|---|---|
| ◉ rose | Pregnant (day = days pregnant) | furthest along first |
| ● green | Ovulating (an egg FMR still counts as alive), with the egg's remaining life | nearest first |
| ◆ amber | Ovulates today, or within the chosen number of days | soonest first |
| ◇ blue | Nearby (loaded and within the chosen distance) | nearest first |
| ○ | Everyone else (cycle, menstruating, recovering, with baby) | nearest first, then by name |

A ⊘ after the name means a contraception effect, ✚ a fertility effect. Names in blue are the player.

How FMR's ovulation works (and so what the report shows): the ovulation day is the middle of FMR's OvulationBegin–OvulationEnd setting (day 10 with FMR's defaults of 7–13). FMR checks every tracked woman once per game hour and releases one egg at its first check on that day ("X is ovulating"), so "Ovulates today" turns into "Ovulating" within about an hour. The egg lives EggLife days (FMR's default 2) and conception is only possible while it does. After that she shows "Egg expired" until her next menstruation clears it. If FMR's checks skip the ovulation day (sleeping or waiting across it), no egg is released that cycle and she shows "No ovulation this cycle".

Entries stack down a column. A new column appears each time the box is wide enough for one, and the list scrolls when it is longer than the box. In Split, drag the line between the halves to resize them, and click ⇄ on it to swap sides.

With **Labels** set to Emoji or Both (the default), states, father and insemination show as emojis too: 🤰 pregnant, 👶 with baby, 🩹 recovering, 🥚 ovulating, 🌕 ovulates today, ⏳ ovulates soon, 🩸 menstruating, 🥀 egg expired, 🚫 no ovulation this cycle, 🌙 cycle, 👨 father, 💦 inseminated by, ⏱️ egg life left, 📍 distance, 🛡️ contraception, 🧪 fertility. Text keeps the words only, Emoji the emojis only.

The settings page has the FMR options: **Tracking** (on by default when FMR is detected; off hides the FMR tabs and stops reading FMR), **Labels** (Text, Emoji or Both), **Ovulating soon within** (1 to 7 days) and **Nearby within** (10 to 200 m). "Settings for" sets text size, opacity, outline and font separately for General, FMR, the chat half of Split and the FMR half of Split, and the backdrop separately for each tab.

## Ultimate Immersion Toggle

With [Ultimate Immersion Toggle](https://www.nexusmods.com/skyrimspecialedition/mods/62117) installed, the box hides while that mod's hotkey has the UI hidden, and comes back with it. The box follows the mod's own on/off state, read from its script four times a second. Enter still opens the box while the UI is hidden, so you can type to SkyrimNet; it hides again when you close it. Turn this off with **Hide with Ultimate Immersion Toggle** on the settings page (`page.uit.hide`), which only shows when the mod is installed.

## SNSextras

While the SNSextras page is open (its settings, or adjusting an NPC's hair), the
box is hidden, and it comes back when the page closes. SNSextras (1.5.4 or later) announces its page with an SKSE message
(sender `SNSextras`, type `'SXPG'`, one bool); without it nothing changes.

## Other UI over the box (`othersOnTop`, on by default)

Magelight UI draws its pages over the finished game frame, so the game's own menus and ImGui windows
cannot be drawn over the box. With this on:

- Other mods' Magelight pages are drawn over the box (on Magelight its feed goes under other mods' HUD
  views too; their panels and popups are above it anyway). The box you are typing into stays on top.
- The box steps aside while another mod's menu is open (one that pauses the game, shows the cursor, is modal or takes
  menu controls: a SkyUI or UIExtensions menu, a mod's own menu, a message box), while a SKSE Menu Framework window is
  open, and while another mod's page has input. It comes back when they close. The vanilla full-screen menus follow
  `hideInMenus`; the dialogue menu and HUD menus (QuickLoot, TrueHUD) never move it. Enter does not open it then.

Off, the box stays where it is over everything, as before 1.2.5.

## Typing in the game (2.1.4)

With **Type without leaving the game** on (the default, Chatbox page), Enter opens the box without a menu: Oculory
takes the keyboard and the mouse out of the game's input itself while you type and gives them to the box, which is
drawn on the same HUD view as the log. So your health bar and other HUD stay up, nothing is swapped or redrawn, and the
game goes on. The mouse moves a cursor the box draws (its speed is **Its cursor's speed**): drag the box or the type box,
click the buttons, the emoji panel, names and pictures, scroll with the wheel. Ctrl+A, Ctrl+C, Ctrl+X and Ctrl+V work
with Windows' clipboard. A key already down when you open the box (running, an attack held) still lets go in the game;
the Enter that sends and the Escape that closes don't reach it. A menu that wants the cursor (a dialogue that starts, a
message box) closes the box; holding Escape for two seconds always does.

Where a menu already has the cursor (the dialogue menu with **Open it in the dialogue menu too**), or with the setting
off, the box takes the keyboard through Magelight's own UI mode as before. That way is also the one for typing with an
input method (Chinese, Japanese, Korean), which Oculory's own typing doesn't do, and the only one that can pause the
game. Keys another mod reads straight from Windows (not through the game) still reach it while you type. With PrismaUI
as the host the box always takes the keyboard through PrismaUI.

## The game's idle camera while typing

When the game is not paused while you type (the default), it gets no input from you, so after a while its idle camera
(auto-vanity: it starts circling your character) would take over. The box holds that camera off from the moment it
takes input until it closes, puts your character's camera back if it was already circling, and starts the idle
countdown over after.

## Known issue: the camera goes to third person and drifts while you type

If the camera zooms in and slowly turns on its own whenever the box or the browser takes the keyboard, and jumps back
when it lets go, another mod is switching the game's camera to third person each time a page takes the keyboard. One
modlist found it was Improved Camera SE together with the SOS - Improved Camera Sit Patch. The probe
(`Oculory_probe.log`) shows it as `camera state 0 (first person) -> 9 (third person)` right after the page's menus open.

## Known issue: one blink after another Magelight menu closes

With Magelight UI as the host, the box can blink once a second or two after another Magelight page that takes the mouse (SkyrimNet's chat, for example) closes. Magelight draws click-through pages in its menu pass while such a page is open and at the end of the frame otherwise, and for up to two frames after the switch neither path draws. Every click-through Magelight page blinks there, not only this one. Setting `"composite": "engine"` in `Documents\My Games\Skyrim Special Edition\SKSE\Magelight.json` keeps Magelight on one path and removes the blink; Magelight's own notes say that mode has not been tried with frame generation.

## Logs

`Documents\My Games\Skyrim Special Edition\SKSE\Oculory.log`.

**The probe (2.0.7).** `Oculory_probe.log` in the same folder (**The probe**, Chatbox > Advanced, on): a frame-by-frame
record around the moments a page takes or lets go of the keyboard (Enter, the box, the browser) and an NPC's picture moves
the camera, from 1.5 seconds before to 6 seconds after. One line per frame where something changed: the camera's state,
place, direction, field of view, third-person zoom and free rotation; the player's place, heading and first-person body;
the idle timer, the enabled controls, the input context and the menus. Between them go every menu opened or closed and every
animation event of the player, and a line when another plugin moved the camera after the game's camera update. Each record
ends with a summary; the log starts with the SKSE plugins loaded (names only).

**The activity log (2.0.4).** `Oculory_activity.log` in the same folder (**Activity log**, Chatbox > Advanced, on): one line for
each thing an NPC did with Oculory, with the time, new each session. Selfies, photos and eye pictures: the pose struck (EnaPoser's
phone selfie or a pose-pack pose, and whether the device went into a free hand), where the device was at the shot (held how,
hidden or shown, how far from each hand and the face, in cm), then kept (with the picture's file), not kept and why, or taken
again. World posts (`posted #12: "..."`) and whispers, reactions (`reacted 🫡 to #7 by Lydia: "..."`), boosts, the slate taken
out and put away (for how long, and why it ended), party and faction lines, and Flare purchases. Search it for a name to follow
someone, or for "HIDDEN" or "gave the selfie up" to find the poses that go wrong.

- **Always:** which UI host was picked, the SkyrimNet API version, page loads, a one-time line when SkyrimNet events, game subtitles and notifications first arrive, and every warning and error (including page errors, and SkyrimNet refusing a line). World chat logs each turn (why it started, how many messages came back), memories and world knowledge it writes, and who left the channel.
- **With `"logLevel": "debug"`** (Log: Detailed in the in-game menu): every open-key press and why it did not open, each line sent and to whom (crosshair, last speaker or `@name`), SkyrimNet's answer to each call, every captured line, page console output, and World chat lines dropped from a reply (and why).

## Building

Push the repository to GitHub. The `Build` workflow compiles the DLL on Windows and uploads a ready-to-install MO2 folder as the `Oculory-mod` artifact. Locally you need Visual Studio 2022 or later with C++, CMake, Ninja and vcpkg:

```
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
cmake --build build
```

The browser's page is built from its parts in `web/browser/` (markup, styles, scripts) by `python3 tools/browser/build.py`, which also copies the badges' sigils and the flare marks from the chat window's page so both draw names alike; `--check` fails when `dist/Magelight/Oculory/browser.html` is out of date. `tests/browser/test_browser.py` runs the page in Chromium with sample data (Playwright), and `tests/prompts/` renders World chat's prompts.

`ports/commonlibsse-ng` is Magelight UI's pinned CommonLibSSE-NG port (MinLL/CommonLibVR, MIT). It supports the 1.7.x address library.

## Licences

MIT for this mod. Vendored headers: Magelight UI API (MIT, `include/magelight`), PrismaUI API (`include/prismaui`, PrismaUI's licence for its API header), SkyrimNet plugin API (MIT, `include/skyrimnet`), SKSE Menu Framework API (MIT, `include/smf`), Phantasm API by Severause (MIT, `include/phantasm`), stb_image, stb_image_write and stb_truetype by Sean Barrett (public domain or MIT, `include/stb`), ReShade add-on API 6.0.0 by Patrick Mours (BSD 3-Clause, `include/reshade`). The Book font is EB Garamond by Georg Duffner and Octavio Pardo (SIL Open Font Licence 1.1, `dist/Magelight/Oculory/fonts/OFL-EBGaramond.txt`). The gods' sigils and emblems are Oculory's own drawing (`tools/sigils/`).

## Maintenance

`compat/` tracks every point where Oculory depends on another mod (SkyrimNet, Magelight UI, Fertility
Mode Reloaded, Ultimate Immersion Toggle, SKSE Menu Framework, ReShade), with labels (`SNC:...`) in the code. When one of them updates,
`compat/check.py` reports what changed and which files to revisit; see `compat/README.md`.
