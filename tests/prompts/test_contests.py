"""Render tests for quests, challenges and the Hall of Echoes (2.5.0): what the hosts are asked, verdicts, comments, entries and
what World chat's writers know of it all.
Usage: python3 -I tests/prompts/test_contests.py PATH/TO/render [--show]"""
import json, os, re, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
H = os.path.abspath(sys.argv[1])
P = os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "prompts")
tmp = tempfile.mkdtemp()
passed = failed = 0
def check(name, tpl, ctx, want=(), absent=()):
    global passed, failed
    p = os.path.join(tmp, "v.json"); json.dump(ctx, open(p, "w"))
    for trim in (False, True):
        r = subprocess.run([H, os.path.join(P, tpl), p] + (["trim"] if trim else []), capture_output=True, text=True, timeout=10)
        bad = [w for w in want if w not in r.stdout] + [a for a in (*absent, "{{", "{%", "ERROR", "\n\n\n\n") if a in r.stdout.replace("\r", "")]
        if r.returncode == 0 and not bad: passed += 1
        else:
            failed += 1; print("FAIL %s (trim=%s): %s\n%s\n---" % (name, trim, bad, r.stdout[-3000:]))
        if "--show" in sys.argv and trim: print("=====", name, "\n" + r.stdout)
OPT = [{"id": "likes", "name": "Well Liked", "what": "collect 3 likes"}, {"id": "friend", "name": "A New Face", "what": "make a friend on SkyBook"}]
SLOTS = [{"label": "QUEST", "host": "Mara", "kind": "divine", "what": "the quest of the day", "until": "until tomorrow", "themed": False, "options": OPT},
         {"label": "CHALLENGE", "host": "Sheogorath", "kind": "prince", "what": "the challenge of the day", "until": "until tomorrow", "themed": True, "options": [{"id": "meme", "name": "Meme of the Day", "what": "one meme each"}, OPT[0]]},
         {"label": "EVENT", "host": "Odahviing", "kind": "dragon", "what": "a special event", "until": "for 3 days", "themed": False, "options": OPT[:1]}]
check("hosts", "oculory_host.prompt", dict(slots=SLOTS, themes=["cabbages", "Meme of the Day"], happened=["A dragon was seen over Riverwood."], player_name="Dragonborn", nsfw=False),
      want=["QUEST: the quest of the day, set by Mara (one of the Divines), who picks whichever of these suits them best:\n- likes: Well Liked (collect 3 likes)\n- friend: A New Face (make a friend on SkyBook)\n",
            "CHALLENGE: the challenge of the day, set by Sheogorath (a Daedric Prince)", "It may have a theme that Sheogorath would think of", "EVENT: a special event, set by Odahviing (a dragon), who picks this one:",
            "Write exactly these lines and nothing else:\nQUEST: <id> | <Mara's announcement>\nQUEST WHY: <Mara's own reason, under 20 words, as a note to themselves>\nCHALLENGE: <id> | <theme, or none> | <Sheogorath's announcement>\nCHALLENGE WHY: <Sheogorath's own reason, under 20 words, as a note to themselves>\nEVENT: <id> | <Odahviing's announcement>\nEVENT WHY: <Odahviing's own", "never the title of the thing in front of it", "Whoever sets something is its host until it ends", "not to be used again: cabbages; Meme of the Day.", "- A dragon was seen over Riverwood.\n", "Nothing sexual."])
check("hosts, a quiet day", "oculory_host.prompt", dict(slots=SLOTS[:1], themes=[], happened=[], player_name="Dragonborn", nsfw=True), want=["QUEST: <id> | <Mara's announcement>"], absent=["What happened lately", "Themes of late", "Nothing sexual", "CHALLENGE", "theme"])
M = dict(divine="Stendarr", prince="Sheogorath", cursed=[{"who": "Nazeem", "curse": "speaks only in cheese", "god": "Sheogorath"}], happened=["A dragon was seen over Riverwood."], before=["Be kind to goats."], player_name="Dragonborn", nsfw=False)
check("message of the day", "oculory_motd.prompt", M, want=["The day's moderators: Stendarr for the Divines, Sheogorath for the Daedric Princes.\n", "\nLately in Skyrim:\n- A dragon was seen over Riverwood.\n", "- Nazeem: speaks only in cheese, by Sheogorath\n", "belong to their hosts, who announce them themselves: not a word about those", "not to be said again:\n- Be kind to goats.\n", "DIVINE: <Stendarr's message to everybody, under 30 words>\nPRINCE: <Sheogorath's message", "Nothing sexual."])
check("message of the day, a quiet one", "oculory_motd.prompt", dict(M, cursed=[], happened=[], before=[], nsfw=True), want=["DIVINE: <"], absent=["Lately in Skyrim", "Cursed now", "Asked of people", "said again", "Nothing sexual"])
E = [{"n": 1, "who": "Nazeem", "text": "", "caption": "when the cloud district calls", "shows": "Nazeem smirks.", "likes": 5, "dislikes": 2, "hype": 1}, {"n": 2, "who": "Hulda", "text": "so tired", "caption": "", "shows": "Hulda wipes a mug.", "likes": 3, "dislikes": 0, "hype": 0}]
V = dict(host="Sheogorath", kind="prince", name="Meme of the Day", what="one meme each", theme="mothers-in-law", judge="the funniest picture and caption together", week=False, medium="meme", picture="", count=5, entries=E, player_name="Dragonborn", nsfw=False)
check("verdict with pictures", "oculory_verdict.prompt", dict(V, imageDataUrl="data:image/jpeg;base64,QUJD"),
      want=["You are Sheogorath, a Daedric Prince, true to", "what counts is the funniest picture", 'on the theme "mothers-in-law". 5 took part', '\n1. Nazeem: caption "when the cloud district calls". It shows: Nazeem smirks. [5 likes, 2 dislikes, hyped 1 times]\n2. Hulda: "so tired". It shows: Hulda wipes a mug. [3 likes',
            "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]\n", "side by side", "WINNER: <the number>\n", "ON 1: <a sentence to Nazeem about it>\nON 2: <a sentence to Hulda about it>\nPOST: "], absent=["captions for:"])
check("verdict by words", "oculory_verdict.prompt", dict(V, imageDataUrl="", theme="", kind="dragon", host="Paarthurnax", medium="caption", picture="A goat on a roof."), want=["You are Paarthurnax, a dragon", "The picture they wrote captions for: A goat on a roof."], absent=["[ image ]", "side by side", "theme \"", "It shows"])
ONE = lambda who, **k: dict(dict(who=who, text="", caption="", shows="", likes=2, dislikes=0, hype=0, said=""), **k)
ENTRY = dict(code="H27", name="Meme of the Day (mothers-in-law)", week=False, event=False, medium="meme", host="Sheogorath", why="It made me drop my fork.", robbed="Hulda", count=6, ago="yesterday", winner=ONE("Nazeem", caption="she arrives", shows="Nazeem hides."),
             others=[ONE("Hulda", caption="and stays"), ONE("Hod", shows="Hod sighs.")], comments=[{"who": "Ysolda", "text": "rigged"}])
PEOPLE = [{"name": "Hulda", "role": "innkeeper", "why": "lost to it"}, {"name": "Ysolda", "role": "", "why": "came across it while browsing"}]
check("comments", "oculory_hall.prompt", dict(entry=ENTRY, people=PEOPLE, cited=True, player_name="Dragonborn", nsfw=False),
      want=["H27: Meme of the Day (mothers-in-law), a challenge of the day by Sheogorath, yesterday, with 6 taking part.", 'The winner is Nazeem, caption "she arrives". It shows: Nazeem hides. (2 likes, 0 dislikes).', "Sheogorath's verdict: It made me drop my fork.", "The crowd had liked Hulda's better.",
            'It beat Hulda: "and stays"\nIt beat Hod: Hod sighs.\n', "Comments so far:\nYsolda: rigged\n", "Somebody has just pointed at it in World chat. Who looks at it now:\n- Hulda, innkeeper (lost to it)\n- Ysolda (came across it while browsing)\n", "Hulda: <like, dislike or nothing> | <their comment"])
check("the first comments", "oculory_hall.prompt", dict(entry=dict(ENTRY, comments=[], robbed="", why="", others=[]), people=PEOPLE, cited=False, player_name="Dragonborn", nsfw=False), absent=["Comments so far", "verdict", "The crowd", "It beat", "just pointed"])

# friends on each other's pages
WALL = dict(owner="Hulda", owner_role="innkeeper", writer="Ysolda", writer_role="trader", tie="friend; last: day 12: friends on SkyBook", why="to tease them", answers="Hulda", thread=None, earlier=[dict(who="Hod", text="Good stew.", under=[dict(who="Hulda", text="It was leek.")])], happened=["It rained."], player_name="Dragonborn", nsfw=False)
check("you wrote on theirs", "oculory_wall.prompt", dict(WALL, writer="Dragonborn", writer_role="", thread=dict(who="Dragonborn", text="Morning!", under=[dict(who="Hulda", text="Is it?")])), want=["Already on it, oldest first:\nHod: Good stew.\n  Hulda: It was leek.\n", "Lately in Skyrim:\n- It rained.\n", "Dragonborn wrote on it now: Morning!\n  Hulda: Is it?\n", "Hulda answers. How they stand to each other: friend", "ANSWER: <what Hulda"], absent=["POST:", "They write", "bio_summary"])
check("you wrote on theirs, with who they are", "oculory_wall.prompt", dict(WALL, uuid=9, writer="Dragonborn", writer_role="", thread=dict(who="Dragonborn", text="Morning!", under=[])), want=["<bio_summary profile of 9>\n<bio_personality profile of 9>\n"])

# the part of World chat's prompt
Q = dict(name="Well Liked", host="Mara", what="collect 3 likes", week=False, until="until tomorrow, 5 in the morning", first=["Hulda"], done=3, else_work=False)
C = dict(name="Meme of the Day", host="Sheogorath", what="one meme each", theme="cabbages", week=False, until="until tomorrow", **{"in": ["Nazeem"]})
G = dict(quests=[Q, dict(Q, week=True, host="Meridia", what="clear 4 dungeons", first=[], done=0, else_work=True)], contests=[C], event=dict(Q, name="The Riddle of the Hum", host="Azura", what="a riddle", first=[], done=0), mine=[{"who": "Hod", "text": "2 of 3 for Well Liked"}])
R = [dict(code="H27", name="Meme of the Day", who="Nazeem", host="Sheogorath", robbed="Hulda"), dict(code="H26", name="One Star", who="Hod", host="Zenithar", robbed="")]
T = "submodules/oculory_world/1270_contests.prompt"
TH = lambda slot, name, what, **k: dict(dict(slot=slot, name=name, what=what, until="until tomorrow, 5 in the morning", reward="80 Flare points and 4 renown for everyone who does it", stand="nobody has done it yet", why=""), **k)
# 2.7.1: by who hosts it
G["hosts"] = [dict(name="Mara", kind="one of the Divines", things=[TH("quest of the day", "Well Liked", "collect 3 likes", stand="done so far by Hulda, Hod, Alvor and 1 more"), TH("quest of the week", "Kind Words", "write 20 kind answers", until="for 4 days")]),
              dict(name="Sheogorath", kind="a Daedric Prince", things=[TH("challenge of the day", "Meme of the Day", 'post a meme, on "cabbages"', reward="200 Flare points for the winner", stand="in it so far: Nazeem")]),
              dict(name="Paarthurnax", kind="a dragon", things=[TH("special event", "The Riddle of the Hum", "a riddle", reward="", stand="")])]
MOD = ["Stendarr", "Clavicus Vile"]
check("what is on", T, dict(render_mode="user", trigger={"kind": "ambient"}, games=G, hall_recent=R, day_moderators=MOD),
      want=["## Today's hosts\n", '- Mara (one of the Divines): the quest of the day, "Well Liked": collect 3 likes, until tomorrow, 5 in the morning; 80 Flare points and 4 renown for everyone who does it; done so far by Hulda, Hod, Alvor and 1 more; and the quest of the week, "Kind Words": write 20 kind answers, for 4 days; 80',
            '- Sheogorath (a Daedric Prince): the challenge of the day, "Meme of the Day": post a meme, on "cabbages", until tomorrow, 5 in the morning; 200 Flare points for the winner; in it so far: Nazeem.\n', '- Paarthurnax (a dragon): the special event, "The Riddle of the Hum": a riddle, until tomorrow, 5 in the morning.\n',
            "today's two moderators are Stendarr and Clavicus Vile. Whoever is asked who hosts, who the chat host is or whom to ask about quests names the hosts above.", "Hod has 2 of 3 for Well Liked.", "Flare points buy ornaments for a name", "Only a host says for certain",
            "H27, Meme of the Day: Nazeem (Sheogorath's pick; the crowd had wanted Hulda to win); H26, One Star: Hod. Writing the code, like H27, shows"], absent=["opened it", "has asked"])
check("no event", T, dict(render_mode="user", trigger={"kind": "player"}, games=dict(G, event=None, mine=[], contests=[], hosts=G["hosts"][:1]), hall_recent=[], hall=ENTRY), want=["Somebody means H27 in the Hall of Echoes", "won yesterday by Nazeem", "Sheogorath chose it: It made me drop my fork. The crowd had liked Hulda's better.", "Comments under it: Ysolda: rigged"], absent=["special event", "Latest winners", "two moderators"])
check("nothing on", T, dict(render_mode="user", trigger={"kind": "ambient"}), absent=["hosts", "Hall"])
check("for the system", T, dict(render_mode="system", trigger={"kind": "ambient"}, games=G, hall_recent=R, hall=ENTRY), absent=["hosts", "Hall"])
# "who is the chat host today?": in World, whispered, put to another god, by an NPC about a dragon's
AH = dict(host="Mara", kind="divine", about="who", asker="Dragonborn", thing='the quest of the day, "Well Liked": collect 3 likes, until tomorrow, 5 in the morning; 80 Flare points and 4 renown for everyone who does it', how="it is counted by itself", stand="", why="she misses being thanked", done="2 of 3", others=["Sheogorath", "Paarthurnax"])
check("who hosts, asked in World", T, dict(render_mode="user", trigger={"kind": "player"}, games=G, day_moderators=MOD, asked_host=AH),
      want=["Dragonborn has asked who hosts today. One of the messages is Mara's answer, before anybody else has a say: it is theirs to answer, as the quest of the day, \"Well Liked\": collect 3 likes", "was their own idea (their reason, which they may hint at: she misses being thanked). In Mara's own voice, but so plain that Dragonborn can go and do it",
            "and how (it is counted by itself).", "Dragonborn stands at: 2 of 3, which Mara knows and says.", "They mention who else hosts today: Sheogorath, Paarthurnax."])
check("whispered to a host", T, dict(render_mode="user", trigger={"kind": "whisper", "to": "Mara"}, games=G, asked_host=dict(AH, about="what", why="", done="", others=[])), want=["Dragonborn has asked about what the hosts have set. Mara answers: it is theirs"], absent=["One of the messages", "stands at", "who else hosts", "their reason"])
check("a dragon's quest, asked of another god", T, dict(render_mode="user", trigger={"kind": "player"}, games=G, asked_host=dict(AH, host="Paarthurnax", kind="dragon", about="what", first="Kynareth")), want=["Kynareth, who was asked, hosts nothing today and says whose it is, calling them with @Paarthurnax; Paarthurnax answers next: it is theirs"])
check("asked by somebody of the channel", T, dict(render_mode="user", trigger={"kind": "followup"}, games=G, asked_host=dict(AH, asker="Ysolda", done="done")), want=["Ysolda has asked who hosts today.", "Ysolda stands at: done"])
# a host's own word, as a turn and riding along
HA = dict(god="Mara", target="", deed="", self=False, host=True, kind="divine", thing=AH["thing"] + "; nobody has done it yet", why="she misses being thanked", occasion="nobody has done it yet: they ask what is keeping everyone", before=["Be liked, dears.", ""])
K = "submodules/oculory_world/1400_task.prompt"
check("a host's own word", K, dict(render_mode="user", player_name="Dragonborn", trigger=dict(kind="divine", to="Mara", text="", ad=HA), styles={}, whispers=[], speakers=["Mara"]),
      want=['Mara is one of today\'s hosts and has something to say about their own idea, unasked: the quest of the day, "Well Liked"', "What it is about this time: nobody has done it yet: they ask what is keeping everyone. Why they want this of all things today, which they stand by and may hint at: she misses being thanked.", "in other words:\n- Be liked, dears.\nWrite exactly one message, as\n[Chat] Mara: <true to Mara's sphere", "under 40 words"], absent=["about a mortal", "- \n", "a dragon"])
check("a dragon's own word", K, dict(render_mode="user", player_name="Dragonborn", trigger=dict(kind="divine", to="Paarthurnax", text="", ad=dict(HA, god="Paarthurnax", kind="dragon", why="", before=[])), styles={}, whispers=[], speakers=["Paarthurnax"]), want=["Paarthurnax, a dragon, is one of today's hosts"], absent=["Why they want", "Said about it"])
check("riding along", "submodules/oculory_world/1390_riders.prompt", dict(render_mode="user", player_name="Dragonborn", riders=[dict(k="A", kind="divine", to="Mara", ad=HA, about=[], labels=[], past=[])]), want=["A| [Chat] Mara: <true to Mara's sphere", "Mara is one of today's hosts", 'Said already, so something else now, in other words: "Be liked, dears.".', "No mortal answers it here."], absent=['""', "about a mortal"])
print(passed, "passed,", failed, "failed"); sys.exit(1 if failed else 0)
