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
            "Write exactly these lines and nothing else:\nQUEST: <id> | <Mara's announcement>\nCHALLENGE: <id> | <theme, or none> | <Sheogorath's announcement>\nEVENT: <id> | <Odahviing's announcement>\n", "not to be used again: cabbages; Meme of the Day.", "- A dragon was seen over Riverwood.\n", "Nothing sexual."])
check("hosts, a quiet day", "oculory_host.prompt", dict(slots=SLOTS[:1], themes=[], happened=[], player_name="Dragonborn", nsfw=True), want=["QUEST: <id> | <Mara's announcement>"], absent=["What happened lately", "Themes of late", "Nothing sexual", "CHALLENGE", "theme"])
M = dict(divine="Stendarr", prince="Sheogorath", cursed=[{"who": "Nazeem", "curse": "speaks only in cheese", "god": "Sheogorath"}], happened=["A dragon was seen over Riverwood."], asked=["Mara: make a friend on SkyBook"], before=["Be kind to goats."], player_name="Dragonborn", nsfw=False)
check("message of the day", "oculory_motd.prompt", M, want=["On duty today: Stendarr for the Divines, Sheogorath for the Daedric Princes.\n", "\nLately in Skyrim:\n- A dragon was seen over Riverwood.\n", "- Nazeem: speaks only in cheese, by Sheogorath\n", "- Mara: make a friend on SkyBook\n", "not to be said again:\n- Be kind to goats.\n", "DIVINE: <Stendarr's message to everybody, under 30 words>\nPRINCE: <Sheogorath's message", "Nothing sexual."])
check("message of the day, a quiet one", "oculory_motd.prompt", dict(M, cursed=[], happened=[], asked=[], before=[], nsfw=True), want=["DIVINE: <"], absent=["Lately in Skyrim", "Cursed now", "Asked of people", "said again", "Nothing sexual"])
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
check("a post on a page", "oculory_wall.prompt", WALL, want=["The page of Hulda, innkeeper.\n", "Already on it, oldest first:\nHod: Good stew.\n  Hulda: It was leek.\n", "Lately in Skyrim:\n- It rained.\n", "Ysolda, trader, writes on it now. Hulda to them: friend; last: day 12: friends on SkyBook. They write to tease them.\n", "POST: <what Ysolda writes", "ANSWER: <what Hulda writes under it"])
check("on yours", "oculory_wall.prompt", dict(WALL, owner="Dragonborn", owner_role="", answers="", earlier=[], happened=[]), want=["The page of Dragonborn.\n", "POST: "], absent=["ANSWER", "Already on it", "Lately"])
check("you wrote on theirs", "oculory_wall.prompt", dict(WALL, writer="Dragonborn", writer_role="", thread=dict(who="Dragonborn", text="Morning!", under=[dict(who="Hulda", text="Is it?")])), want=["Dragonborn wrote on it now: Morning!\n  Hulda: Is it?\n", "ANSWER: <what Hulda"], absent=["POST:", "They write"])

# the part of World chat's prompt
Q = dict(name="Well Liked", host="Mara", what="collect 3 likes", week=False, until="until tomorrow, 5 in the morning", first=["Hulda"], done=3, else_work=False)
C = dict(name="Meme of the Day", host="Sheogorath", what="one meme each", theme="cabbages", week=False, until="until tomorrow", **{"in": ["Nazeem"]})
G = dict(quests=[Q, dict(Q, week=True, host="Meridia", what="clear 4 dungeons", first=[], done=0, else_work=True)], contests=[C], event=dict(Q, name="The Riddle of the Hum", host="Azura", what="a riddle", first=[], done=0), mine=[{"who": "Hod", "text": "2 of 3 for Well Liked"}])
R = [dict(code="H27", name="Meme of the Day", who="Nazeem", host="Sheogorath", robbed="Hulda"), dict(code="H26", name="One Star", who="Hod", host="Zenithar", robbed="")]
T = "submodules/oculory_world/1270_contests.prompt"
check("what is on", T, dict(render_mode="user", trigger={"kind": "ambient"}, games=G, hall_recent=R),
      want=["- Mara's quest of the day: collect 3 likes, until tomorrow, 5 in the morning. Done by Hulda and others.\n", "- Meridia's quest of the week: clear 4 dungeons (for most people: a good day's work at their trade), until", "- A special event by Azura, The Riddle of the Hum: a riddle", '- Sheogorath\'s contest, Meme of the Day: one meme each, on "cabbages", until tomorrow. In it so far: Nazeem.\n',
            "Hod has 2 of 3 for Well Liked.", "H27, Meme of the Day: Nazeem (the crowd had wanted Hulda); H26, One Star: Hod. Writing the code, like H27, shows"], absent=["opened it"])
check("no event", T, dict(render_mode="user", trigger={"kind": "player"}, games=dict(G, event=None, mine=[], contests=[]), hall_recent=[], hall=ENTRY), want=["Somebody means H27 in the Hall of Echoes", "won yesterday by Nazeem", "Sheogorath chose it: It made me drop my fork. The crowd had liked Hulda's better.", "Comments under it: Ysolda: rigged"], absent=["special event", "Latest winners"])
check("nothing on", T, dict(render_mode="user", trigger={"kind": "ambient"}), absent=["What gods", "Hall"])
check("for the system", T, dict(render_mode="system", trigger={"kind": "ambient"}, games=G, hall_recent=R, hall=ENTRY), absent=["What gods", "Hall"])
print(passed, "passed,", failed, "failed"); sys.exit(1 if failed else 0)
