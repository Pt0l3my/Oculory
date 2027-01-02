"""Render tests for Oculory's World chat prompt (and the Skyrim emoji list shared by the DLL and the page).
Usage: python3 -I tests/prompts/test_world_chat.py PATH/TO/render   (build render.cpp as its header says)"""
import copy, json, os, re, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
H = os.path.abspath(sys.argv[1])
PROMPTS = os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "prompts")
TPL = os.path.join(PROMPTS, "oculory_world_chat.prompt")
SUBDIR = os.path.join(PROMPTS, "submodules", "oculory_world")
SRC = open(os.path.join(ROOT, "src", "WorldChat.cpp"), encoding="utf-8").read()
PAGE = open(os.path.join(ROOT, "dist", "Magelight", "Oculory", "index.html"), encoding="utf-8").read()
tmp = tempfile.mkdtemp()

emojis = re.findall(r'\{ "([a-z]+)", "([^"]+)" \}', SRC[SRC.index("kSkyrimEmojis"):SRC.index("// wcLore")])
lore = re.search(r'kLore =\s*((?:"[^"]*"\s*)+);', SRC).group(1)
lore = "".join(re.findall(r'"([^"]*)"', lore))

BASE = {
    "player_name": "Dragonborn", "location": "Whiterun",
    "roster": [{"name": "Balgruuf the Greater", "role": "Jarl of Whiterun", "group": "court"},
               {"name": "Ulfric Stormcloak", "role": "Jarl of Windhelm", "group": "court"},
               {"name": "Lydia", "role": "travels with Dragonborn as a follower; housecarl of Whiterun", "group": "follower"},
               {"name": "Sheogorath", "role": "Daedric Prince of madness", "group": "divine"}],
    "roster_total": 4, "roster_more": [], "talkative": [], "followups": 0, "speakers": [],
    "followers": ["Lydia"], "profiles": [{"name": "Ulfric Stormcloak", "uuid": 12345678901234567}],
    "chat": [{"who": "Ulfric Stormcloak", "text": "skyrim belongs to the nords", "tag": "Chat"}, {"who": "Dragonborn", "text": "lol", "tag": "Trade"}],
    "events": ["Dragonborn absorbed the soul of a dragon."],
    "trigger": {"kind": "player", "text": "who wants to buy cheese", "to": "", "ad": {}}, "max_lines": 3, "whispers": [],
    "styles": {"wow": True, "brainrot": False, "emoji": True, "ascii": False},
    "skyrim_emojis": [{"code": c, "meaning": m} for c, m in emojis],
    "network": {"aware": True, "lore": True}, "lore_text": lore,
}

for m in BASE["roster"]:
    m["label"] = m["name"] + (" (" + m["role"] + ")" if m["role"] else "")

def ctx(**kw):
    c = copy.deepcopy(BASE)
    for k, v in kw.items():
        if isinstance(v, dict) and isinstance(c.get(k), dict): c[k].update(v)
        else: c[k] = v
    return c

passed = failed = 0
def check(name, c, want=(), absent=()):
    global passed, failed
    p = os.path.join(tmp, "v.json"); json.dump(c, open(p, "w"))
    for trim, nl in ((False, False), (True, False), (False, True), (True, True)):
        r = subprocess.run([H, TPL, p] + (["trim"] if trim else []) + (["nl"] if nl else []), capture_output=True, text=True, timeout=10)
        out = r.stdout
        bad = [s for s in want if s not in out] + [s for s in absent if s in out]
        # what changes every turn is in the user block, so the system block stays cacheable
        for vol in ("## Who some of them are, and how they speak", "The World channel so far", "Recent happenings", "Also in the channel and part", "Talked most lately"):
            if vol in out and "[ user ]" in out and out.index(vol) < out.index("[ user ]"):
                bad.append("in the system block: " + vol)
        if r.returncode == 0 and not bad: passed += 1
        else:
            failed += 1
            print(f"FAIL {name} (trim={trim}, nl={nl}) rc={r.returncode} missing/present: {bad}\n---\n{out[:3000]}\n---")

check("player turn", ctx(), want=["[ system ]\n", "\n[ user ]\n", "- Balgruuf the Greater (Jarl of Whiterun)\n- Ulfric Stormcloak (Jarl of Windhelm)\n",
      "(Daedric Prince of madness)\n", "\n## Who some of them are, and how they speak\n### Ulfric Stormcloak\n", "\n## Rules\n", "\n## Emojis\n",
      "\n## Output\n", "\nThe World channel so far (oldest first, newest last). All of it is already posted", "## Who some of them are, and how they speak\n", "never write for Dragonborn",
      'Dragonborn just wrote in World: "who wants to buy cheese"', "\n#1 [Chat] Ulfric Stormcloak: skyrim belongs to the nords\n#2 [Trade] Dragonborn: lol\n",
      "\n## Chat types\n", "- [Trade]: buying, selling", "- [LFM]: looking for more", "is always [Trade], never [Chat], even in the middle of a [Chat] conversation.\n", "\n[Type] Name: message\n", "Answers keep the chat type",
      "Never post a message that is already in the channel", "Subjects do not drag on", "Famous lines and catchphrases",
      "Spread the talk across the whole list", "a reply takes the type of the message it answers", "No slang word comes twice in one answer", "\n## Using slang\n", "poggers", "sadge", "copium",
      "Nobody else in the channel knows where Dragonborn is or what Dragonborn is doing.\n", "one voice among many here, not the centre of the channel", "absorbed the soul", "Write 1 to 3 messages", "followers (Lydia)",
      "<speech_style profile of 12345678901234567>", "Dwemer resonators", "carried by the Dwemer machinery beneath Skyrim", ":sweetroll: (a sweetroll)", "## Chat language: WoW", "lol, lmao"],
      absent=["Dragonborn is at Whiterun", "at Whiterun", "brainrot", "No modern slang", "No emojis.", "## Text faces", "more; those who matter", "Also in the channel", "Talked most lately", "RENDER ERROR"])
# 1.13.0: comments on a line of the log ("re #N"), only when there is a log
check("comment instruction", ctx(), want=['it starts with re #N (N that line\'s number above), then the words, as in "re #4 his face lmao".'])
check("no comment instruction on an empty log", ctx(chat=[]), absent=["re #N"])
# 2.0.4: with replies on, an answer to a post replies to it ("re #N") and @Name is for talking to someone
check("replies", ctx(replies=True), want=['replies to it: it starts with re #N (N that line\'s number above)', "never starts with @ or the name of the one it answers",
      "@Name calls someone (the name as in the list): their resonator chimes", "ask @Lydia, she was there"], absent=["To answer someone in particular, in public"])
check("replies off", ctx(replies=False), want=["To answer someone in particular, in public"], absent=["never starts with @ or the name"])
check("whisper", ctx(trigger={"kind": "whisper", "text": "meet me at the Bannered Mare", "to": "Ulfric Stormcloak"},
      whispers=[{"who": "Dragonborn", "text": "psst"}, {"who": "Ulfric Stormcloak", "text": "what do u want"}]),
      want=["This is a whisper, not World", "[Ulfric Stormcloak]: what do u want\n", 'Dragonborn just whispered to Ulfric Stormcloak: "meet me at the Bannered Mare"',
            "Only Ulfric Stormcloak answers", "\nUlfric Stormcloak: message\nwith nothing in front of the name: no chat type and no [Whisper] tag. Nobody else writes."], absent=["just wrote in World"])
SELL = {"service": "", "facts": "", "fallback": "", "must": "", "quest": "", "misc": False, "pitch": "", "line": "", "reply": "", "type": "sell", "name": "Lucan Valerius", "item": "Steel Battleaxe", "price": 150, "skill": "", "tier": "",
        "place": "Riverwood Trader", "area": "Riverwood", "where": "Riverwood"}
TRAIN = {"service": "", "facts": "", "fallback": "", "must": "", "quest": "", "misc": False, "pitch": "", "line": "", "reply": "", "type": "train", "name": "Faendal", "item": "", "price": 0, "skill": "Archery", "tier": "Adept",
         "place": "Faendal's House", "area": "Riverwood", "where": "Riverwood"}
check("merchant ad", ctx(trigger={"kind": "ad", "text": "", "to": "Lucan Valerius", "ad": SELL}),
      want=["Lucan Valerius advertises in World", "They sell Steel Battleaxe for 150 gold at Riverwood Trader, Riverwood.",
            "\n[Trade] Lucan Valerius: WTS Steel Battleaxe for 150 gold! <a short, catchy extra", "Nobody else writes."],
      absent=["They train", "just wrote in World"])
check("trainer ad", ctx(trigger={"kind": "ad", "text": "", "to": "Faendal", "ad": TRAIN}),
      want=["They train Archery up to Adept level in Riverwood.", "\n[Trade] Faendal: Adept level Archery for reasonable fees in Riverwood! <a short extra"],
      absent=["They sell", "WTS Steel"])
check("trainer ad, nowhere known", ctx(trigger={"kind": "ad", "text": "", "to": "Faendal", "ad": dict(TRAIN, place="", area="", where="")}),
      want=["They train Archery up to Adept level.", "[Trade] Faendal: Adept level Archery for reasonable fees! <"], absent=[" in !"])
check("trade channel, World's turn", ctx(trade_channel=True), want=["There are two public channels: World", "told to take it to Trade", "The World channel so far, with the last of Trade between (oldest first"], absent=["Everything is posted in the one World channel"])
check("trade channel, its own turn", ctx(trade_channel=True, for_trade=True), want=["The Trade channel so far, with the last of World between (oldest first"], absent=["The World channel so far"])
check("cards under trade posts", ctx(trade_cards=True), want=['names each thing by its plain, ordinary name with its price ("WTS iron dagger 12g'], absent=[])
check("one channel", ctx(), want=["Everything is posted in the one World channel"], absent=["take it to Trade", "Trade channel so far", "sets a card"])
check("work, goals and a brag", ctx(work=[{"who": "Ysolda", "line": "trader in Whiterun, for 6 years; doing well"}], goals=[{"who": "Farkas", "goals": ["Show-off (Silver): 21 of 25 selfies posted"]}],
      brag={"who": "Hulda", "name": "Open House", "what": "50 guests looked after", "tier": "Gold", "first": True}),
      want=["\nWhat they live from, as things stand today:\n- Ysolda: trader in Whiterun, for 6 years; doing well\nThis is their life", "\nClose to an achievement on Oculory", "- Farkas: Show-off (Silver): 21 of 25 selfies posted\nIt may",
            'Hulda has just earned the achievement "Open House" (Gold): 50 guests looked after, the first in all of Skyrim. One of the messages is Hulda\'s, and'])
check("no work, no goals", ctx(), absent=["What they live from", "Close to an achievement", "has just earned the achievement"])
json.dump(ctx(ask_jobs=[11, 12, 13], jobs_now={"11": {"kind": "retainer", "role": "blacksmith", "place": "Riverwood", "forPlayer": True}, "13": {"kind": "labor", "role": "miner", "place": "", "employer": "Gerdur", "since": 12}}), open(os.path.join(tmp, "j.json"), "w"))
r = subprocess.run([H, TPL, os.path.join(tmp, "j.json"), "trim"], capture_output=True, text=True, timeout=10)
if r.stderr.splitlines()[:3] == ['JOB|11|"blacksmith"|"Riverwood"|"retainer"|""|-1', 'JOB|12|""|""|""|""|-1', 'JOB|13|"miner"|""|"labor"|"Gerdur"|12'] and "blacksmith" not in r.stdout: passed += 1
else: failed += 1; print("FAIL jobs from SeverActions:", r.stderr[:400])
def ad(**kw):
    base = {"type": "sell", "name": "", "item": "", "price": 0, "skill": "", "tier": "", "place": "", "area": "", "where": "",
            "service": "", "facts": "", "fallback": "", "must": "", "quest": "", "misc": False, "pitch": "", "line": "", "reply": ""}
    base.update(kw)
    return base
check("ad: a worker's ware", ctx(trigger={"kind": "ad", "text": "", "to": "Hod", "ad": ad(type="sell", name="Hod", item="a load of seasoned planks", price=95, place="Riverwood", role="lumberjack", **{"for": "Dragonborn"}, firm="Dragonborn's Enterprises")}),
      want=["is a lumberjack who works for Dragonborn (Dragonborn's Enterprises) and sells for the business. They sell a load of seasoned planks for 95 gold"])
DEAL = lambda **kw: dict({"from": "Ysolda", "target": "Hod", "between": True, "answer": False, "why": "Ysolda wrote in World: \"WTB planks\" Hod answered.", "item": "", "price": 0, "where": ""}, **kw)
check("a deal over work", ctx(trigger={"kind": "npcwhisper", "text": "", "to": "Ysolda", "ad": DEAL(deal={"what": "the work asked for", "kind": "work", "low": 10, "high": 80, "victim": ""})}),
      want=["Ysolda and Hod settle something between themselves", "How it came to this: Ysolda wrote in World", "between 10 and 80 gold would be fair", "\nDEAL: <the gold agreed on, a number>\nNO DEAL\n", "Write their whispers now, taking turns"], absent=["Write the two whispers now"])
check("a grudge", ctx(trigger={"kind": "npcwhisper", "text": "", "to": "Ysolda", "ad": DEAL(deal={"what": "a beating for Nazeem", "kind": "beating", "low": 60, "high": 300, "victim": "Nazeem"})}),
      want=["Ysolda wants Hod to give Nazeem a beating for it: bruises and a lesson, nobody dies.", "others name a price between 60 and 300 gold."])
check("a god on their own account", ctx(trigger={"kind": "divine", "text": "", "to": "Meridia", "ad": {"god": "Meridia", "target": "Nazeem", "deed": "", "self": True}}), want=["and this time about themselves", "[Chat] Meridia: <the message, true to Meridia's sphere"], absent=["about a mortal: Nazeem"])
check("looked up", ctx(lexicon=[{"id": "spam", "title": "Spam", "brief": "The same message again and again."}]), want=["\nLooked up in the Lexicon, the network's own guide", "written as [[spam|words of their own]]", "\n- Spam (spam): The same message again and again.\n"])
check("a god quotes the Lexicon", ctx(lexicon_god={"who": "Stendarr", "entries": [{"id": "cruelty", "title": "Cruelty", "brief": "A sharp insult is part of the talk."}, {"id": "rules", "title": "Rules of conduct", "brief": "Quarrels are fine."}]}),
      want=["\nStendarr is one of those who keep the network", "\n- Cruelty (cruelty): A sharp insult is part of the talk.\n- Rules of conduct (rules): Quarrels are fine.\nWhere somebody's words", "as [[cruelty|two to five words"])
W = lambda name, **k: dict({"name": name, "where": "", "where_note": "", "with_player": False, "close": [], "in_person": [], "online": [], "know_of": [], "strangers": []}, **k)
check("where people are", ctx(places=True, writers_info=[W("Hulda", where="The Bannered Mare, Whiterun", where_note="their page shows it to everyone"), W("Lydia", where_note="they show nobody where they are, and do not say")], places_seen=["Ysolda (Whiterun)"]),
      want=["- Hulda is at The Bannered Mare, Whiterun (their page shows it to everyone), far from", "- Lydia (they show nobody where they are, and do not say), far from", "Shown to everyone on their pages: Ysolda (Whiterun).", "is doxxing"], absent=["Lydia is at"])
check("places switched off", ctx(writers_info=[W("Hulda", where="Whiterun")]), want=["- Hulda is at Whiterun, far from"], absent=["doxxing", "Where people are:"])
check("your place shown to all", ctx(places=True, player_share="public", location="Riverwood"), want=["'s page shows everyone where they are: Riverwood."], absent=["Nobody else in the channel knows where"])
check("your place shown to friends", ctx(places=True, player_share="friends", location="Riverwood"), want=["shows only their friends on SkyBook where they are (Riverwood)"], absent=["Nobody else in the channel knows where"])
check("your place shown to nobody", ctx(places=True, player_share="private", location="Riverwood", party=[]), want=["Nobody else in the channel knows where", "the party does not say where they are either."])
def judge(**kw):   # 2.4.0: a god on duty looks at a case
    ad = {"god": "Hermaeus Mora", "target": "Nazeem", "deed": "Nazeem has just told the whole channel where Lydia is.", "self": False, "reprimand": True, "kind": "doxxing", "lines": ["Lydia is asleep at Breezehome"], "before": 1,
          "can": [{"id": "footnotes", "what": "Every claim gets three footnotes"}, {"id": "overdue", "what": "A book floats behind them"}]}
    ad.update(kw); return ctx(trigger={"kind": "divine", "text": "", "to": "Hermaeus Mora", "ad": ad}, lexicon_god={"who": "Hermaeus Mora", "entries": [{"id": "whereabouts", "title": "Whereabouts", "brief": "People show where they are."}]})
check("a god judges", judge(),
      want=["Hermaeus Mora is one of the day's two moderators in World chat, and looks at this: Nazeem has just told the whole channel where Lydia is.\nWhat Nazeem wrote:\n- Lydia is asleep at Breezehome\n",
            "How often Nazeem was told off in the week before this: 1. Quarrels", "Write exactly two lines, as\n[Chat] Hermaeus Mora: <to Nazeem by name", "VERDICT: <nothing, or warning, or fine <25-500>, or renown <10-50>, or restrict <trade|lfm|guild|media> <2-24>, or apology, or redact, or probation <6-72>, or curse and the name of one below>", "- footnotes (Every claim gets three footnotes)\n- overdue (A book floats behind them)\n",
            "never repeats a place that was given away", "as [[whereabouts|"], absent=["speaks into the hum", "{{", "{%", "A report can be nonsense"])
check("a god judges, no curses", judge(can=[], lines=[], kind="report"), want=["VERDICT: <nothing, or warning, or fine <25-500>, or renown <10-50>, or restrict <trade|lfm|guild|media> <2-24>, or apology, or redact, or probation <6-72>>", "There is no curse yet this time; Hermaeus Mora may say", "A report can be nonsense"], absent=["The curses Hermaeus Mora can lay", "What Nazeem wrote", "{{", "{%"])
check("a god judges, the third time", judge(before=2), want=["VERDICT: <nothing, or warning, or fine <25-500>, or renown <10-50>, or restrict <trade|lfm|guild|media> <2-24>, or apology, or redact, or probation <6-72>, or curse and the name of one below, or silence>", "silence, for three hours, is for the worst"], absent=["{{", "no curse yet"])
check("a god in doubt", judge(doubt=True, can=[], before=0), want=["This one can be read two ways.", "the verdict is nothing"], absent=["{{", "{%"])
check("a god without a doubt", judge(), want=["VERDICT"], absent=["This one can be read two ways."])
def second(**kw):   # 2.7.2: a verdict of theirs looked at again
    return judge(**{**dict(kind="appeal", can=[], verdict="curse: Crooked Halo", reporter="Lydia", objection="she only said where she is herself", about="Lydia", waived=False, lines=["Lydia made me do it #riften"]), **kw})
check("a god looks again", second(), want=["Hermaeus Mora keeps order in World chat, and gave Nazeem this: curse: Crooked Halo. The reason then: ", "What Nazeem wrote:\n- Lydia made me do it #riften\nLydia objects: \"she only said where she is herself\"\nHermaeus Mora reads the lines again",
      "[Chat] Hermaeus Mora: <to Lydia by name", "VERDICT: <lifted, or stands>\nThe message fits"], absent=["{{", "{%", "one of the day's two moderators", "does not mind", "speaks into the hum"])
check("a god looks again, nobody minds", second(waived=True, lines=[]), want=["Lydia, whom it was about, does not mind. So it is lifted.\n", "VERDICT: <lifted>"], absent=["{{", "{%", "What Nazeem wrote"])
def entry(**kw):   # 2.5.0: somebody sends something in for a contest
    ad = {"who": "Hod", "contest": "insult3", "host": "Malacath", "name": "The Finest Insult", "what": "insult somebody here, with style", "judge": "wit over filth", "theme": "", "medium": "words", "week": False, "pictures": [], "picture": "", "picture_who": "", "others": [], "re": 9}
    ad.update(kw); return ctx(trigger={"kind": "entry", "text": "", "to": "Hod", "ad": ad})
check("an entry of words", entry(others=[{"who": "Nazeem", "text": "you smell of work"}]), want=["Malacath has set a contest, The Finest Insult: insult somebody here, with style. What counts: wit over filth. One entry each, and Hod sends theirs in now", "Sent in so far; theirs is nothing like these:\n- Nazeem: you smell of work\n",
      "Write exactly one message, as\n[Chat] Hod: <Hod's entry itself, under 30 words>", "Only the entry: no greeting"], absent=["[pic:", "{{", "{%", "The theme"])
check("an entry of a picture", entry(medium="meme", theme="cabbages", week=True, pictures=[{"id": "shot1", "file": "x.jpg", "description": "Hod stares at a log."}]), want=['The theme: "cabbages".', "Their pictures to choose from:\n- [pic:shot1] Hod stares at a log.\n", "[Chat] Hod: [pic:<one id>|<caption>]", "a joke that fits the theme."], absent=["{{", "{%", "x.jpg", "entry itself"])
check("a caption", entry(medium="caption", picture="A goat on a roof.", picture_who="Nazeem"), want=["The picture to caption (it is of Nazeem): A goat on a roof.\n"], absent=["{{", "{%"])
CURSED = [{"name": "Belethor", "god": "Sheogorath", "what": "Whatever they write becomes cheese", "why": "posting the same thing over and over", "chat": True, "writes": True}, {"name": "Hulda", "god": "Boethiah", "what": "A dagger hilt sticks out of their back all day", "why": "a report", "chat": False, "writes": False}]
check("cursed people", ctx(cursed=CURSED), want=["Under a curse right now, laid by the gods who keep the network", "- Belethor, by Sheogorath: Whatever they write becomes cheese (for: posting the same thing over and over). Write the message Belethor means to send, in plain words as always: the curse is laid on it afterwards.\n",
      "- Hulda, by Boethiah: A dagger hilt sticks out of their back all day (for: a report).\n", "Everyone knows of it"], absent=["Write the message Hulda", "{{", "{%"])
check("nobody cursed", ctx(cursed=[]), absent=["Under a curse"])
check("no god among the writers", ctx(), absent=["keep the network and write in its guide"])
check("a story", ctx(story={"who": "Nazeem", "text": "was thrown into a trough"}), want=["\nNazeem was thrown into a trough. One of the messages is Nazeem's, about that"])
check("ad: a need", ctx(trigger={"kind": "ad", "text": "", "to": "Hod", "ad": ad(type="buy", wares=[], works=[], need="ore for their work as blacksmith in Whiterun")}), want=["- ore for their work as blacksmith in Whiterun\nWrite exactly one message"], absent=["or work done by one of these"])
check("service ad", ctx(trigger={"kind": "ad", "text": "", "to": "Sven", "ad": ad(type="service", name="Sven", service="bard",
      facts="plays and sings at Sleeping Giant Inn: songs on request", place="Sleeping Giant Inn", area="Riverwood", where="Riverwood")}),
      want=["Sven advertises in World", "\nSven plays and sings at Sleeping Giant Inn: songs on request.\n", "\n[Trade] Sven: <a short, catchy ad",
            "Keep every price and name exactly as given."], absent=["They sell", "They train", "looking for help"])
check("wanted ad", ctx(trigger={"kind": "ad", "text": "", "to": "Ysolda", "ad": ad(type="buy", name="Ysolda", wares=[{"item": "Mammoth Tusk", "price": 150}, {"item": "Lute", "price": 100}], works=["a bard for a feast", "a healer"])}),
      want=["Ysolda wants something, and asks for it in World", "- to buy one of these: Mammoth Tusk (worth about 150 gold), Lute (worth about 100 gold)\n- or work done by one of these: a bard for a feast; a healer\nWrite exactly one message, as\n[Trade] Ysolda: WTB <",
            "Write Ysolda's one message now."], absent=["{{", "{%"])
check("answer to a request, an item", ctx(trigger={"kind": "ad", "text": "", "to": "Belethor", "ad": ad(type="answer", name="Belethor", asker="Ysolda", why='Ysolda wrote in World: "WTB mammoth tusk"', item="Mammoth Tusk", price=150, where="Whiterun")}),
      want=['Ysolda wrote in World: "WTB mammoth tusk"\nBelethor has it: Mammoth Tusk for 150 gold, at Whiterun. They answer in public', "[Trade] Belethor: <their answer to Ysolda in their own voice"], absent=["{{", "{%", "names a price between"])
check("answer to a request, work", ctx(trigger={"kind": "ad", "text": "", "to": "Danica Pure-Spring", "ad": ad(type="answer", name="Danica Pure-Spring", asker="Hulda", why='Hulda wrote in World: "WTB a healer"', low=10, high=120)}),
      want=["Danica Pure-Spring does that work, and answers in public: takes it on and names a price between 10 and 120 gold"], absent=["{{", "{%", "has it:"])
check("quest ad", ctx(trigger={"kind": "ad", "text": "", "to": "Lucan Valerius", "ad": ad(type="quest", name="Lucan Valerius", quest="The Golden Claw",
      pitch="We had a break-in. They only took the golden claw.", line="Maybe I can help.", reply="Bleak Falls Barrow, they went.", place="Riverwood", where="Riverwood")}),
      want=["Lucan Valerius of Riverwood posts in World looking for help", 'what the journal calls "The Golden Claw"',
            '"We had a break-in. They only took the golden claw." The offer of help: "Maybe I can help." Their answer: "Bleak Falls Barrow, they went."',
            "find them in Riverwood>", "No quest names", "never invent extra missing items", "\n[LFM] Lucan Valerius: <their request", "Use [Defense] instead"], absent=["They sell", "advertises in World"])
check("misc quest ad", ctx(trigger={"kind": "ad", "text": "", "to": "Ysolda", "ad": ad(type="quest", name="Ysolda", misc=True, pitch="I want a mammoth tusk.")}),
      want=['they would say: "I want a mammoth tusk."\n', "[LFM] Ysolda: <their request"], absent=["journal calls", "The offer of help", " in >"])
check("first whisper", ctx(trigger={"kind": "whisper", "text": "hi", "to": "Sheogorath"}), want=["Only Sheogorath answers"],
      absent=["Their whispers so far"])
check("event turn", ctx(trigger={"kind": "event", "text": "Kodlak Whitemane died.", "to": ""}),
      want=["Just now: Kodlak Whitemane died.", "Those it concerns"], absent=["just wrote in World"])
check("ambient turn, quiet channel", ctx(trigger={"kind": "ambient", "text": "", "to": ""}, chat=[], events=[], location=""),
      want=["World has been quiet", "(nothing yet)"], absent=["is at", "Recent happenings"])
check("ambient: separate new posts", ctx(trigger={"kind": "ambient", "text": "", "to": ""}, speakers=["Klimmek", "Ysolda"]),
      want=["Each writer posts something new of their own, on a subject of their own", "These are separate posts that come over the next minutes, not answers to each other.\n",
            "This time the messages come from Klimmek, Ysolda"])
check("followup", ctx(trigger={"kind": "followup", "text": "", "to": ""}, followups=1), want=["The conversation goes on", "Nothing already said is said again."],
      absent=["gone on long enough"])
check("long followup", ctx(trigger={"kind": "followup", "text": "", "to": ""}, followups=2), want=["This subject has gone on long enough"],
      absent=["The conversation goes on"])
check("hireling ad", ctx(trigger={"kind": "ad", "text": "", "to": "Jenassa", "ad": ad(type="service", name="Jenassa", service="hireling",
      facts="fights for whoever pays: 500 gold", place="The Drunken Huntsman", area="Whiterun", where="Whiterun")}),
      want=["\n[LFG] Jenassa: <a short, catchy ad"], absent=["[Trade] Jenassa"])
check("big channel", ctx(roster_total=230, roster_more=[{"name": "Nazeem", "role": "a Whiterun snob", "group": "notable", "label": "Nazeem (a Whiterun snob)"}],
      talkative=[{"name": "Galmar Stone-Fist", "count": 3}, {"name": "Ulfric Stormcloak", "count": 2}]),
      want=["- and 226 more; those who matter right now are named with the chat\n", "Also in the channel and part of this: Nazeem (a Whiterun snob).\n",
            "Talked most lately: Galmar Stone-Fist (3), Ulfric Stormcloak (2). At most one of them speaks now"])
check("picked writers", ctx(speakers=["Galmar Stone-Fist", "Klimmek", "Odahviing"]),
      want=["\nThis time the messages come from Galmar Stone-Fist, Klimmek, Odahviing: at most one message each, in any order, and nobody else.\nWrite the next messages now."])
check("news", ctx(speakers=["Maven Black-Briar", "Hulda"], trigger={"kind": "news", "text": "", "to": "", "ad": {}}),
      want=["The Network itself posts a news report", "about Maven Black-Briar or Hulda (one of them, or both together). Each is who the brackets say: never give them another title or trade.",
            "Never trivial, silly or petty", "\n[News] <the report, one or two sentences", "Nobody writes a message: only the news.\n"],
      absent=["This time the messages come from", "Write exactly one message, as\n[Chat]", "Adult scandal too"])
check("news with roles", ctx(speakers=["Mikael", "Maven Black-Briar"], speaker_labels=["Mikael (bard of the Bannered Mare)", "Maven Black-Briar (head of the Black-Briar family)"], trigger={"kind": "news", "text": "", "to": "", "ad": {}}),
      want=["about Mikael (bard of the Bannered Mare) or Maven Black-Briar (head of the Black-Briar family) (one of them, or both together). Each is who the brackets say"])
check("news, nsfw", ctx(speakers=["Maven Black-Briar"], styles={"nsfw": True}, trigger={"kind": "news", "text": "", "to": "", "ad": {}}),
      want=["a marriage breaking up or a divorce", "the gods (a shrine's miracle", "Adult scandal too", "Only between adults, never forced, never graphic."])
check("divine with a deed", ctx(trigger={"kind": "divine", "text": "", "to": "Sheogorath",
      "ad": {"god": "Sheogorath", "target": "Dragonborn", "deed": "Dragonborn absorbed the soul of Mirmulnir."}}),
      want=["Sheogorath speaks into the hum", "about a mortal: Dragonborn. What it is about: Dragonborn absorbed the soul of Mirmulnir.\n",
            "\n[Chat] Sheogorath: <a comment true to Sheogorath's sphere and manner", "that names or addresses Dragonborn, so everyone knows who is meant>",
            "Mortals do not answer in this message."],
      absent=["This time the messages come from"])
check("divine without a deed", ctx(trigger={"kind": "divine", "text": "", "to": "Mara", "ad": {"god": "Mara", "target": "Ysolda", "deed": ""}}),
      want=["about a mortal: Ysolda. About what Ysolda is known for, or has been up to.\n"])
check("network lines in the history", ctx(chat=[{"who": "", "text": "Nazeem left the channel.", "tag": "Channel"},
      {"who": "", "text": "Maven got watered-down mead and is furious!", "tag": "News"}, {"who": "Hulda", "text": "not my mead", "tag": "Chat"}]),
      want=["\n#1 [Channel] Nazeem left the channel.\n#2 [News] Maven got watered-down mead and is furious!\n#3 [Chat] Hulda: not my mead\n",
            "Lines marked [News], [Channel] or [Hardcore] are the Network's own announcements"])
check("no picked writers in a whisper", ctx(speakers=["Klimmek"], trigger={"kind": "whisper", "text": "hi", "to": "Ulfric Stormcloak"}),
      absent=["This time the messages come from"])
check("hashtags", ctx(styles={"hashtags": True}), want=["\n## Hashtags\nNow and then, not in every message, a hashtag meme", "#ulfricsucks"])
check("no hashtags", ctx(styles={"hashtags": False}), absent=["## Hashtags"])
check("emojis: emphasis only", ctx(), want=["\n## Emojis\nAn emoji is for emphasis, never decoration: it stands right after the word or the feeling it stresses, wherever that is in the message",
      "no two messages in a row end with one, and no pair of emojis tacked on at the end. The proud, the stiff and the old rarely use them. Ordinary ones (", ":sweetroll: ("])
# 2.1.4: who knows whom
FAM = [{"name": "Vilkas", "where": "Jorrvaskr, Whiterun", "with_player": False, "close": ["Farkas (brother)"],
        "in_person": ["Aela the Huntress (fellow Companions)"], "online": ["Ysolda"], "know_of": ["Balgruuf the Greater"],
        "strangers": ["Lydia (near them right now)", "Brynjolf"]},
       {"name": "Lydia", "where": "Dragonsreach, Whiterun", "with_player": True, "friend_of_player": True, "close": [], "in_person": [], "online": [], "know_of": [], "strangers": ["Vilkas"]}]
check("familiarity", ctx(writers_info=FAM, speakers=["Vilkas", "Lydia"]),
      want=["Who knows whom. Each writer below knows the others exactly this well", "- Vilkas is at Jorrvaskr, Whiterun, far from Dragonborn and the party. Close to: Farkas (brother). "
            "Knows in person: Aela the Huntress (fellow Companions). Knows only from the network (World, party or faction chat): Ysolda. Knows only by reputation: Balgruuf the Greater. "
            "Has never met: Lydia (near them right now), Brynjolf.\n", "- Lydia is at Dragonsreach, Whiterun, close to Dragonborn. Friends with Dragonborn on SkyBook. Has never met: Vilkas.\n",
            "Someone a writer has never met is a stranger to them", "everyone else writes from where they are"])
check("no familiarity", ctx(), absent=["Who knows whom"])
check("familiarity is in the user block", ctx(writers_info=FAM), want=["[ user ]"], absent=[])
check("party and nearby", ctx(party=["Lydia", "Mjoll the Lioness"], nearby=["Hulda", "Ysolda"]),
      want=["Travelling with Dragonborn right now, together in the same place (Whiterun): Lydia, Mjoll the Lioness. They are side by side on the road",
            "no asking where the other is. Nobody else in the channel is with them.\nAlso close to Dragonborn: Hulda, Ysolda.\nNobody else in the channel knows where Dragonborn is"])
# 2.1.5: the scene under its own heading, never read as the last speaker's
check("scene heading", ctx(party=["Lydia"]), want=["## Where Dragonborn is\nTravelling with Dragonborn right now"])
check("scene heading alone", ctx(), want=["## Where Dragonborn is\nNobody else in the channel knows where Dragonborn is"])
check("nearby only", ctx(nearby=["Hulda"]), want=["Also close to Dragonborn at Whiterun: Hulda.\nNobody else in the channel knows where Dragonborn is"])
check("no party, nobody near", ctx(), absent=["Travelling with", "Also close to", "Whiterun.", "On their resonators"])
# 2.0.9: who is on their device (Oculory Sandbox)
check("on device", ctx(nearby=["Hulda"], on_device=["Hulda (scrolling World chat)", "Ysolda (in the Flare shop)"]),
      want=["Also close to Dragonborn at Whiterun: Hulda.\nOn their resonators right now: Hulda (scrolling World chat), Ysolda (in the Flare shop). "
            "They have the channel open in front of them, so they are the likeliest to write, answer or react next.\nNobody else"])
check("on device empty", ctx(on_device=[]), absent=["On their resonators"])
OVER = 'Ysolda wrote in World: "Dragonborn still owes me a mammoth tusk"'
check("npc whisper to you", ctx(trigger={"kind": "npcwhisper", "text": "", "to": "Ysolda", "ad": {"from": "Ysolda", "target": "Dragonborn", "between": False, "why": OVER}},
      speakers=["Klimmek"], whispers=[{"who": "Ysolda", "text": "psst"}]),
      want=["This is a whisper, not World: Ysolda whispers privately to Dragonborn, unasked, and nobody else sees it.\nTheir whispers so far (newest last):\n[Ysolda]: psst\nWhat it is about: " + OVER + "\n",
            "Ysolda has something to say about that to Dragonborn alone", "never from where Dragonborn is or what Dragonborn is doing right now", "Never an offer of wares or services",
            "Write exactly one short message, as\nYsolda: message\n", "or could as well say it in World, write only: none", "Ysolda: message, or none. This replaces"],
      absent=["{{", "{%", "This time the messages come from", "has just that to sell"])
check("npc whisper, a merchant asked", ctx(trigger={"kind": "npcwhisper", "text": "", "to": "Belethor", "ad": {"from": "Belethor", "target": "Dragonborn", "between": False,
      "why": 'Dragonborn wrote in World: "WTB ebony ingot"', "item": "Ebony Ingot", "price": 150, "where": "Belethor's General Goods, Whiterun"}}),
      want=['Dragonborn wrote in World: "WTB ebony ingot"\nBelethor has just that to sell: Ebony Ingot for 150 gold, at Belethor\'s General Goods, Whiterun. They offer it', "Belethor: message. This replaces"],
      absent=["{{", "{%", "write only: none", ", or none", "Never an offer"])
check("npc whisper between", ctx(trigger={"kind": "npcwhisper", "text": "", "to": "Ysolda", "ad": {"from": "Ysolda", "target": "Klimmek", "between": True, "why": 'Klimmek wrote in World: "Ysolda overcharges"'}}),
      want=["Ysolda whispers privately to Klimmek, and nobody else sees it.\n", 'What it is about: Klimmek wrote in World: "Ysolda overcharges"\nYsolda has something to say about that to Klimmek alone',
            "Klimmek whispers back in their own way. Write exactly two short messages, as\nYsolda: message\nKlimmek: answer\n", "write only: none", "each as Name: message, or none."],
      absent=["{{", "{%", "unasked"])
check("npc whisper answer", ctx(trigger={"kind": "npcwhisper", "text": "", "to": "Valerica", "ad": {"from": "Valerica", "target": "Serana", "between": True, "answer": True, "why": ""}},
      whispers=[{"who": "Serana", "text": "Mother, how is the Soul Cairn treating you?"}]),
      want=["Serana whispered privately to Valerica, and nobody else sees it.\nTheir whispers so far (newest last):\n[Serana]: Mother, how is the Soul Cairn treating you?\n",
            "Valerica answers privately", "Write exactly one short message, as\nValerica: message\n", "Valerica: message. This replaces"], absent=["Write exactly two", "message, or none", "write only: none"])
check("pictures offered", ctx(pictures=[{"who": "Nazeem", "items": [{"id": "smug", "description": "Nazeem with a smug little grin, close up (gloating)"},
                                                                      {"id": "slow_clap", "description": "Nazeem slow-clapping (sarcastic approval)"}]},
                                       {"who": "Lydia", "follower": True, "items": [{"id": "rage_closeup", "description": "Lydia's face twisted in pure rage (rage)"}]}]),
      want=["\nPictures they could post: meme pictures of themselves, pictures they took of what they saw ([pic:eyeN]: real moments from their day, good for news, a warning, a brag or a laugh about where they are), and selfies they took on their slate ([pic:selfieN]: themselves, good for showing off, a mood, an outfit, where they are or who they are with). What each shows, and in brackets when it fits:\n- Nazeem: [pic:smug] Nazeem with a smug little grin, close up (gloating); [pic:slow_clap] Nazeem slow-clapping (sarcastic approval)\n",
            "- Lydia (travels with Dragonborn and loves posting these): [pic:rage_closeup] Lydia's face twisted in pure rage (rage)\nOne of them posts a picture this turn when one matches",
            "pick the one whose face and pose show the very feeling of the message", "if none of theirs matches, they post words only",
            "the writer's message starts with [pic:id|caption]: the caption goes on the picture in meme letters, under 10 words (or [pic:id] for none, better than a weak one), and anything after it is a chat message shown beside the picture",
            "never a poetic title for it"],
      absent=["Nazeem (travels with"])
check("whisper closing line", ctx(trigger={"kind": "whisper", "text": "hi", "to": "Ulfric Stormcloak"}),
      want=["Write Ulfric Stormcloak's whispered answer now: 1 or 2 lines, each as Ulfric Stormcloak: message (plus a single trailing MEET: <place> | <when> line ONLY if you just agreed to meet Dragonborn). This replaces the output format above"],
      absent=["Write the next messages now."])
check("news closing line", ctx(trigger={"kind": "news", "text": "", "to": ""}, speakers=["Hulda"]),
      want=["Write the one [News] line now. This replaces the output format above: one line only."], absent=["Write the next messages now."])
check("talk closing line", ctx(), want=["Write the next messages now."], absent=["This replaces the output format above"])
check("no pictures offered", ctx(), absent=["Meme pictures of themselves"])
FLARE_EMO = [{"code": "aetherium", "meaning": "an Aetherium shard: pride, triumph"}, {"code": "cog", "meaning": "a Dwemer cog: work, cleverness"}]
check("flare with glyphs", ctx(flare=[{"name": "Balgruuf the Greater", "tier": "Crowned"}, {"name": "Dragonborn", "tier": "Kindled"}],
      flared=["Balgruuf the Greater"], flare_emojis=FLARE_EMO),
      want=["\nFlare (renown that makes a name burn in the hum, ten degrees from Kindled to Et'Ada): Balgruuf the Greater (Crowned), Dragonborn (Kindled). It is earned",
            "\nOnly Balgruuf the Greater can send the Dwemer glyphs, written exactly as the code between colons: :aetherium: (an Aetherium shard: pride, triumph), :cog: (a Dwemer cog: work, cleverness). They are rare"])
check("flare without glyphs", ctx(flare=[{"name": "Dragonborn", "tier": "Kindled"}], flared=[], flare_emojis=[]),
      want=["Flare (renown that makes a name burn in the hum", "Dragonborn (Kindled)"], absent=["can send the Dwemer glyphs"])
check("no flare", ctx(), absent=["Flare (renown", "can send the Dwemer glyphs"])
check("mentions", ctx(), want=["- @Name calls someone: their resonator chimes and the message stands out for them. To answer someone in particular, in public, a message can start with @ and the name of the one it answers, as in the list (@Ulfric Stormcloak ...), or @Dragonborn to answer Dragonborn; to draw someone in, it can stand where the name would (ask @Lydia, she was there). Everyone sees just the name, in blue. Answering what someone said about another person, @ the one who said it, not the one it is about: talk about others by name, without @. Most messages need no @ at all, and several in a row never start with the same @Name."])
# 2.6.6: words marked, and posts passed on
check("marks", ctx(styles={"marks": True}), want=["\n## Marks\nWords can be marked: **bold**, *slanted*", "||hidden||", "Never for actions.\n", '\nA message that ends in Forwarded from Name: "words" passes on what Name wrote before'])
check("no marks", ctx(styles={"marks": False}), absent=["## Marks", "Forwarded from", "~~"])
check("no marks, replies", ctx(replies=True), want=["Forwarded from Name"], absent=["## Marks"])
check("text faces", ctx(styles={"ascii": True}), want=["\n## Text faces\n", "¯\\_(ツ)_/¯ (shrug)", "(╯°□°)╯︵ ┻━┻", "ಠ_ಠ", ":sweetroll:"])
# 2.7.1: emojis the player made
OWN = [{"code": "sadfrog", "meaning": "a frog in tears", "kind": "a face"}, {"code": "cart2", "meaning": "a carriage", "kind": "a thing"}]
check("emojis of your own", ctx(own_emojis=OWN), want=[". The channel has emojis of its own besides,", ":sadfrog: (a face: a frog in tears), :cart2: (a thing: a carriage). The mudcrabs are the network's favourite faces"])
check("no emojis of your own", ctx(own_emojis=[]), want=["). The mudcrabs are the network's favourite faces", "(re #4 :crabsmug:).\n"], absent=["emojis of its own besides"])
check("no emojis at all", ctx(own_emojis=OWN, styles={"emoji": False}), absent=[":sadfrog:"])
check("text faces, no emojis", ctx(styles={"ascii": True, "emoji": False}), want=["No emojis.", "## Text faces"], absent=[":sweetroll:"])
check("brainrot only", ctx(styles={"wow": False, "brainrot": True}), want=["## Chat language: brainrot", "skibidi", "soygoi", "## Using slang", "rent free"],
      absent=["## Chat language: WoW", "No modern slang"])
check("both languages", ctx(styles={"wow": True, "brainrot": True}), want=["## Chat language: WoW", "## Chat language: brainrot"])
check("plain language, no emojis", ctx(styles={"wow": False, "brainrot": False, "emoji": False}),
      want=["No modern slang", "No emojis."], absent=[":sweetroll:", "lol, lmao", "skibidi", "## Using slang", "## Text faces"])
check("no lore", ctx(network={"aware": True, "lore": False}), absent=["Dwemer resonators", "Dwemer machinery", "## The network"])
check("no profiles, no followers", ctx(profiles=[], followers=[]), absent=["## Who some of them are, and how they speak"], want=["none right now"])
# 2.7.0: SkyrimNet's biography of the writers (cmBios), and what they have made up their minds about
check("biographies", ctx(bios=True), want=["### Ulfric Stormcloak\n<bio_summary profile of 12345678901234567>\n<bio_personality profile of 12345678901234567>\nWhat they want in life:\n<bio_aspirations profile of 12345678901234567>\n<speech_style profile of 12345678901234567>\n"])
check("no biographies", ctx(bios=False), want=["<speech_style profile of 12345678901234567>"], absent=["bio_summary", "What they want in life"])
check("plans", ctx(plans=[{"who": "Nazeem", "text": "what they are after: to be seen above the market crowd; saving Flare points for Gilded Laurel"}]),
      want=["What is on their minds on the network these days", "- Nazeem: what they are after: to be seen above the market crowd; saving Flare points for Gilded Laurel\n"])
check("no plans", ctx(plans=[]), absent=["What is on their minds on the network"])
# 2.7.0 (wcMerge): a stretch of talk whose messages answer each other, and what rides along with it
talk = dict(thread=True, max_lines=5, first=3, replies=True, speakers=["Nazeem", "Hulda", "Lydia"], trigger={"kind": "ambient", "text": "", "to": "", "ad": {}})
rides = [{"k": "A", "kind": "news", "to": "", "ad": {}, "about": ["Nazeem"], "labels": ["Nazeem (merchant)", "Hulda (innkeeper)"], "past": ["The bridge at Riverwood is out."]},
         {"k": "B", "kind": "ad", "to": "Belethor", "ad": {"type": "buy", "need": "a cart horse", "wares": [{"item": "Iron Ingot", "price": 7}], "works": []}, "about": [], "labels": [], "past": []},
         {"k": "C", "kind": "divine", "to": "Sheogorath", "ad": {"target": "Nazeem", "deed": "He bought a hat."}, "about": [], "labels": [], "past": []}]
check("talk", ctx(**talk), want=["Write its next stretch, as it runs over the next minutes", "This time the messages come from Nazeem, Hulda, Lydia: at most two messages each", "the first message you write is #3, the second #4 and so on", "re #3 says who.",
      "Write the next 4 to 5 messages now.\n", "Write 1 to 5 messages"], absent=["separate posts", "Going out besides", "A|"])
check("talk with riders", ctx(**dict(talk, riders=rides)), want=["## Going out besides the talk", "A| [News] <the report", "about Nazeem (merchant) or Hulda (innkeeper) (each is who the brackets say", "Told already, so something else in every way: (1) The bridge at Riverwood is out.\n",
      "B| [Trade] Belethor: WTB <the thing", " a cart horse; to buy one of these: Iron Ingot (worth about 7 gold);", "C| [Chat] Sheogorath: <a comment true to Sheogorath's sphere", "What it is about: He bought a hat. No mortal answers it here.\n",
      "Write the next 4 to 5 messages now, and after them A| and B| and C|, each on its own line.\n"], absent=["Adult scandal"])
for kind, ad, want in (("ad", {"type": "answer", "why": "Hulda asked for a cook.", "asker": "Hulda", "low": 10, "high": 40}, "B| [Trade] Belethor: <their answer to Hulda in their own voice, under 25 words>\nHulda asked for a cook. Belethor does that work: takes it on and names a price between 10 and 40 gold"),
                       ("ad", {"type": "answer", "why": "Hulda asked for one.", "asker": "Hulda", "item": "Iron Pot", "price": 9, "where": "Whiterun"}, "Belethor has it: Iron Pot for 9 gold, at Whiterun. The item and the price exactly as given.\n"),
                       ("ad", {"type": "quest", "where": "Riverwood", "quest": "", "pitch": "Wolves again.", "line": "", "reply": ""}, "strictly what is described below, and that whoever helps should find them in Riverwood>\nBelethor of Riverwood looks for help. Asked in person, they would say: \"Wolves again.\" Stick strictly to those facts; never invent missing items, keys, or extra details. No quest names"),
                       ("ad", {"type": "service", "service": "hireling", "facts": "fights for 500 gold"}, "B| [LFG] Belethor: <a short, catchy ad in their own voice>\nBelethor fights for 500 gold. Every price"),
                       ("ad", {"type": "sell", "item": "Iron Pot", "price": 9, "place": "Belethor's General Goods", "area": "Whiterun", "role": ""}, "WTS Iron Pot for 9 gold! <a short, catchy extra in their own voice to draw buyers>\nTo be had at Belethor's General Goods, Whiterun. The item name"),
                       ("ad", {"type": "train", "skill": "Speech", "tier": "Expert", "where": "Whiterun"}, "B| [Trade] Belethor: Expert level Speech for reasonable fees in Whiterun! <a short extra"),
                       ("divine", {"self": True, "target": "Nazeem", "deed": ""}, "B| [Chat] Belethor: <the message, true to Belethor's sphere")):
    check("rider " + kind + " " + str(ad.get("type", "")), ctx(**dict(talk, riders=[rides[0], dict(rides[1], kind=kind, ad=ad)])), want=[want, "after them A| and B|, each on its own line."])
check("riders with a short talk", ctx(**dict(talk, thread=False, max_lines=3, riders=rides[:1])), want=["at most one message each", "Write the next messages now, and after them A|, each on its own line.\n"], absent=["the first message you write is"])
check("talk goes on", ctx(**dict(talk, followups=1, trigger={"kind": "followup", "text": "", "to": "", "ad": {}})), want=["The talk goes on: write its next stretch", "before it has run dry"], absent=["gone on long enough"])
check("talk goes on too long", ctx(**dict(talk, followups=2, trigger={"kind": "followup", "text": "", "to": "", "ad": {}})), want=["the subject has gone on long enough"])
check("talk about an event", ctx(**dict(talk, trigger={"kind": "event", "text": "A dragon was seen over Whiterun.", "to": "", "ad": {}})), want=["Just now: A dragon was seen over Whiterun.\nWrite how World takes it"])
check("talk, what was before", ctx(**dict(talk, earlier=[{"when": "3 days ago", "tag": "Chat", "who": "Hulda", "text": "the roof leaks"}])), want=["Before all of these, on what is talked about now or on somebody's mind", "- 3 days ago, [Chat] Hulda: the roof leaks\n"])
# 1.12.0: the NSFW switch (off by default: no key at all is off too)
check("nsfw off", ctx(), want=["## Keep it decent", "by Ysmir"], absent=["## An adults' channel"])
check("nsfw on", ctx(styles={"nsfw": True}), want=["## An adults' channel", "Nothing sexual ever involves a child."], absent=["## Keep it decent"])
check("nsfw on, plain language", ctx(styles={"wow": False, "brainrot": False, "nsfw": True}), want=["## Chat language\n", "## An adults' channel"])

# The Skyrim emojis the prompt offers are the ones the page draws.
_sky = PAGE[PAGE.index("var SKYRIM = {"):]
page_codes = set(re.findall(r"^\s+([a-z]+): '<svg", _sky[:_sky.index("\n  };")], re.M))
dll_codes = {c for c, _ in emojis}
if dll_codes == page_codes and len(dll_codes) >= 12: passed += 1
else:
    failed += 1
    print("FAIL emoji lists differ: DLL only", sorted(dll_codes - page_codes), "page only", sorted(page_codes - dll_codes))
# The flare glyphs and the badge sigils: the plugin's lists and the page's drawings agree.
_src = open(os.path.join(ROOT, "src", "WorldChat.cpp"), encoding="utf-8").read()
_fl = _src[_src.index("kFlareEmojis[] = {"):]
dll_flare = set(re.findall(r'"([a-z]+)"', _fl[:_fl.index("};")]))
_pf = PAGE[PAGE.index("var FLARE_EMOJI"):]
page_flare = set(re.findall(r"^\s+([a-z]+): '<svg", _pf[:_pf.index("\n  };")], re.M))
_fsrc = open(os.path.join(ROOT, "src", "Flare.cpp"), encoding="utf-8").read()
dll_badges = set(re.findall(r'^\s+\{ "([a-z]+)", "[^"]+", "[A-Za-z]+", (?:true|false),', _fsrc, re.M))
_pb = PAGE[PAGE.index("var BADGE_ICON"):]
page_badges = set(re.findall(r"^\s+([a-z]+): '<svg", _pb[:_pb.index("\n  };")], re.M))
for what, a, b in (("flare glyphs", dll_flare, page_flare), ("badge sigils", dll_badges, page_badges)):
    if a == b and len(a) >= 10: passed += 1
    else:
        failed += 1
        print("FAIL", what, "differ: DLL only", sorted(a - b), "page only", sorted(b - a))

SETTINGS = open(os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "settings",
                             "Oculory.yaml"), encoding="utf-8").read()
declared = re.findall(r"^  - name: ([a-z0-9_]+)$", SETTINGS, re.M)
sent = re.search(r'constexpr auto kVariant = "([^"]+)"', SRC).group(1)
if declared == [sent]: passed += 1
else:
    failed += 1
    print("FAIL the LLM row the DLL uses", sent, "is not the one settings/Oculory.yaml declares", declared)

# A starting temperature for a new row (1.11.0), and nothing else of the row (max tokens, endpoint, key, model stay
# SkyrimNet's base config).
paths = re.findall(r'^      path: "([^"]+)"$', SETTINGS, re.M)
temp = re.search(r'path: "llm.temperature"\n(?:      .*\n)*?      defaultValue: ([0-9.]+)', SETTINGS)
if [x for x in paths if x.startswith("llm.")] == ["llm.temperature"] and temp and float(temp.group(1)) == 1.0: passed += 1
else:
    failed += 1
    print("FAIL settings/Oculory.yaml should seed only llm.temperature 1.0:", paths, temp and temp.group(1))
# 2.1.4: Oculory's SkyrimNet-facing switches there are the ones SnLink.cpp reads, no more and no fewer
LINK = open(os.path.join(ROOT, "src", "SnLink.cpp"), encoding="utf-8").read()
linked = set(re.findall(r'\{ "(oculory\.[A-Za-z]+)", "[A-Za-z]+", \'[bi]\' \}', LINK))
if linked and linked == {x for x in paths if x.startswith("oculory.")}: passed += 1
else:
    failed += 1
    print("FAIL settings/Oculory.yaml's oculory.* fields and SnLink.cpp's links differ:", sorted(linked ^ {x for x in paths if x.startswith("oculory.")}))

# Each part prints in one block only: every file checks render_mode.
for f in sorted(os.listdir(SUBDIR)):
    body = open(os.path.join(SUBDIR, f), encoding="utf-8").read()
    mode = "system" if f[0] == "0" else "user"
    if f.endswith(".prompt") and f'render_mode == "{mode}"' in body: passed += 1
    else:
        failed += 1
        print("FAIL", f, "does not check render_mode ==", mode)

# The reactions prompt (oculory_world_reactions.prompt): posts and readers in, "Name: like N" lines out.
TPL_R = os.path.join(PROMPTS, "oculory_world_reactions.prompt")
RCTX = {"player_name": "Dragonborn",
        "posts": [{"n": 1, "who": "Ulfric Stormcloak", "about": [], "badge": "Stormcloaks", "flare": "Aetherium", "type": "Chat",
                   "text": "Skyrim belongs to the Nords", "likes": 2, "dislikes": 1},
                  {"n": 2, "who": "The Network", "about": ["Lydia"], "badge": "", "flare": "", "type": "News",
                   "text": "Lydia slew a frost troll in Bleak Falls Barrow (+5 renown).", "likes": 0, "dislikes": 0},
                  {"n": 3, "who": "Belethor", "about": [], "badge": "", "flare": "", "type": "Trade", "text": "WTS everything", "likes": 0, "dislikes": 0}],
        "readers": [{"name": "Galmar Stone-Fist", "role": "Stormcloak housecarl", "badge": "Stormcloaks", "flare": "Heartsung"},
                    {"name": "Nazeem", "role": "", "badge": "", "flare": ""}]}
def check_r(name, c, want=(), absent=()):
    global passed, failed
    p = os.path.join(tmp, "r.json"); json.dump(c, open(p, "w"))
    for trim, nl in ((False, False), (True, False), (False, True), (True, True)):
        r = subprocess.run([H, TPL_R, p] + (["trim"] if trim else []) + (["nl"] if nl else []), capture_output=True, text=True, timeout=10)
        bad = [x for x in want if x not in r.stdout] + [x for x in absent if x in r.stdout]
        if r.returncode == 0 and not bad: passed += 1
        else:
            failed += 1
            print(f"FAIL {name} (trim={trim}, nl={nl}) rc={r.returncode} missing/present: {bad}\n---\n{r.stdout[:2500]}\n---")
check_r("reactions", RCTX,
        want=["\n#1 Ulfric Stormcloak [Stormcloaks]: Skyrim belongs to the Nords (2 likes, 1 dislikes so far)\n",
              "\n#2 [News] The Network (about Lydia): Lydia slew a frost troll in Bleak Falls Barrow (+5 renown).\n",
              "\n#3 [Trade] Belethor: WTS everything\n",
              "\n- Galmar Stone-Fist, Stormcloak housecarl [Stormcloaks]\n", "\n- Nazeem\n", "Readers (Dragonborn is not among them):",
              "Name: like N | reason\nName: love N | reason\nName: dislike N | reason\nName: hype N | reason\n", "If nobody would react, answer only: none",
              "about every second post gets one or two", "about as many reactions as there are posts, unevenly spread", "a reader reacts to two posts at most", "How reactions gather:", "New posts in World:", "[ system ]", "[ user ]",
              "for a like \U0001F602 (funny)", "Agreeing with a post is never a reason to dislike it"],
        absent=["{{", "{%", "Earlier in World"])
# 2.7.1: reactions with emojis the player made
check_r("reactions, emojis of your own", dict(RCTX, own_reactions=[{"code": "sadfrog", "meaning": "a frog in tears", "counts": "neither"}, {"code": "toadking", "meaning": "a proud toad", "counts": "a like"}, {"code": "boo", "meaning": "a ghost", "counts": "a dislike"}]),
        want=["counts neither way. The channel has emojis of its own, which do as well", "colons: :sadfrog: (a frog in tears; counts neither way), :toadking: (a proud toad; for a like), :boo: (a ghost; for a dislike). For example: Lydia: "], absent=["{{", "{%"])
check_r("reactions, none of your own", dict(RCTX, own_reactions=[]), want=["counts neither way. For example: Lydia: "], absent=["emojis of its own"])
# 2.2.1: how freely people react (Reactions, How freely), and who has hype left
check_r("reactions, few", dict(RCTX, level="few"), want=["an ordinary one gets none", "about one reaction for every two or three posts", "Now and then a post earns one."], absent=["{{", "{%", "a whole row"])
check_r("reactions, lots", dict(RCTX, level="lots"), want=["most posts get one or two", "about two reactions for every post", "a reader reacts to three posts at most"], absent=["{{", "{%"])
check_r("reactions, hype left", dict(RCTX, readers=[dict(RCTX["readers"][0], hype=True), dict(RCTX["readers"][1], hype=False)]),
        want=["\n- Galmar Stone-Fist, Stormcloak housecarl [Stormcloaks] (hype)\n- Nazeem\n"])
# 1.12.0: the posts before the new ones, for context only (no numbers, never reacted to)
check_r("reactions with earlier posts", dict(RCTX, earlier=[{"n": 0, "who": "Lydia", "about": [], "badge": "", "flare": "", "type": "Chat",
                                                        "text": "anyone seen my sword", "likes": 0, "dislikes": 0},
                                                       {"n": 0, "who": "Belethor", "about": [], "badge": "", "flare": "", "type": "Trade",
                                                        "text": "selling a sword", "likes": 1, "dislikes": 0}]),
        want=["Earlier in World (context only, do not react to these):\nLydia: anyone seen my sword\n[Trade] Belethor: selling a sword\n\nNew posts in World:\n#1 "],
        absent=["{{", "{%", "#0"])

# The picture description prompt (oculory_describe_picture.prompt): the player's snip in an [ image ] block.
TPL_D = os.path.join(PROMPTS, "oculory_describe_picture.prompt")
def check_d(name, c, want=(), absent=()):
    global passed, failed
    p = os.path.join(tmp, "d.json"); json.dump(c, open(p, "w"))
    for trim, nl in ((False, False), (True, False), (False, True), (True, True)):
        r = subprocess.run([H, TPL_D, p] + (["trim"] if trim else []) + (["nl"] if nl else []), capture_output=True, text=True, timeout=10)
        bad = [x for x in want if x not in r.stdout] + [x for x in absent if x in r.stdout]
        if r.returncode == 0 and not bad: passed += 1
        else:
            failed += 1
            print(f"FAIL {name} (trim={trim}, nl={nl}) rc={r.returncode} missing/present: {bad}\n---\n{r.stdout[:2500]}\n---")
DCTX = {"imageDataUrl": "data:image/jpeg;base64,QUJD", "player_name": "Dragonborn", "nsfw": False}
check_d("describe picture", DCTX,
        want=["[ system ]", "[ end system ]", "[ user ]", "Dragonborn took this picture and posted it in the chat.",
              "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]\n[ end user ]", "say so in a few neutral words without detail"],
        absent=["{{", "{%", "say plainly if it shows nudity"])
check_d("describe picture nsfw", dict(DCTX, nsfw=True), want=["say plainly if it shows nudity, gore or anything adult"],
        absent=["neutral words without detail"])
check_d("describe picture no nsfw key", {k: v for k, v in DCTX.items() if k != "nsfw"}, want=["neutral words without detail"])
# 2.6.6: a picture from the player's own PC: it was not taken in Skyrim, and is not described as if it was
check_d("describe a shared picture", dict(DCTX, shared=True), want=["Dragonborn posted this picture in the chat.\n\nDescribe what it shows in one or two sentences, under 70 words:\n- first what it is", "it was not taken in Skyrim and can be anything",
        "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]\n[ end user ]", "neutral words without detail"], absent=["{{", "{%", "took this picture", "use Skyrim's own words", 'never "screenshot"', "as a picture of a real place"])
check_d("a picture of the game is not a shared one", dict(DCTX, shared=False), want=["as a picture of a real place and real people.", "use Skyrim's own words"], absent=["posted this picture in the chat", "can be anything"])
# 1.13.0: where, when and who is in the cut; in-world words only
check_d("describe picture with place and people", dict(DCTX, place="Bee and Barb, Riften", time="in the evening, in the rain", people=["Keerava", "Talen-Jei"]),
        want=["Dragonborn took this picture at Bee and Barb, Riften in the evening, in the rain and posted it in the chat.",
              "People in it, from left to right: Keerava, Talen-Jei.", 'never "screenshot", "image", "game", "character"'],
        absent=["{{", "{%"])
# 2.6.1: who is in it is known, a part of them too; and nothing about its light
check_d("describe picture of a part of somebody", dict(DCTX, people=["Hulda (a Nord woman; their face is not in it)"]),
        want=["left to right: Hulda (a Nord woman; their face is not in it).", "say whose picture it is, by name", "not a word about light, shadow"], absent=["{{", "{%"])
TPL_D, PICTURE = os.path.join(PROMPTS, "oculory_describe_emoji.prompt"), TPL_D   # 2.7.1: what an emoji the player made means
check_d("describe an emoji", {"imageDataUrl": "data:image/jpeg;base64,AAAA", "nsfw": False}, want=["\nname: one word", "\nmeaning: what it shows", "\nkind: one of faces", "without detail.\n[ image ]\ndata:image/jpeg;base64,AAAA\n[ end image ]"], absent=["{{", "{%"])
check_d("describe an emoji nsfw", {"imageDataUrl": "data:image/jpeg;base64,AAAA", "nsfw": True}, want=["what can be seen of them.\n[ image ]\n"], absent=["without detail"])
for n, more in ((2, "in one row."), (6, "the second row under the first.")):   # 2.8.0: several on one sheet
    check_d("describe %d emojis" % n, {"imageDataUrl": "data:image/jpeg;base64,AAAA", "nsfw": False, "count": n},
            want=["You are shown %d small pictures" % n, "from left to right, " + more, "\nFor each of the %d, a line with its number alone" % n, "exactly these three lines:\nname: one word", "\n[ image ]\n"], absent=["{{", "{%", "This is the emoji"])
TPL_D = PICTURE
check_d("describe picture of nobody", DCTX, want=["not a word about light, shadow"], absent=["the people listed above are the ones in it"])

# The character bio part (submodules/character_bio/7150_oculory_world_recall.prompt): what the speaker recalls of World.
TPL_D_SAVE = TPL_D
TPL_D = os.path.join(PROMPTS, "submodules", "character_bio", "7150_oculory_world_recall.prompt")
RECALL = "What Keerava wrote in the world chat themselves, oldest first:\n- [today, LFM] Women are being snatched. Come to Bee and Barb.\n"
check_d("recall full", {"render_mode": "full", "actorUUID": 7, "npc_name": "Keerava", "recall": RECALL},
        want=["### Keerava in the World Chat\n", "- [today, LFM] Women are being snatched. Come to Bee and Barb."], absent=["{{", "{%"])
check_d("recall stable split", {"render_mode": "full", "stable_split": True, "actorUUID": 7, "npc_name": "Keerava", "recall": RECALL},
        want=["## Keerava in the World Chat\n"], absent=["### "])
# 2.6.5: a memory, a diary page or a letter (no stable_split) gets its own, shorter recall
check_d("recall for a memory", {"render_mode": "full", "actorUUID": 7, "npc_name": "Keerava", "recall": RECALL + "- the channel\n", "recall_memory": RECALL}, want=["### Keerava in the World Chat\n", "snatched"], absent=["the channel"])
check_d("recall in a talk", {"render_mode": "full", "stable_split": True, "actorUUID": 7, "npc_name": "Keerava", "recall": RECALL + "- the channel\n", "recall_memory": RECALL}, want=["the channel"])
check_d("recall thoughts", {"render_mode": "thoughts", "actorUUID": 7, "npc_name": "Keerava", "recall": RECALL}, want=["### Keerava in the World Chat"])
check_d("recall other modes", {"render_mode": "dialogue_target", "actorUUID": 7, "npc_name": "Keerava", "recall": RECALL},
        absent=["World Chat", "snatched"])
check_d("recall empty", {"render_mode": "full", "actorUUID": 7, "npc_name": "Keerava", "recall": ""}, absent=["World Chat"])
# 2.1.4 (Who knows whom): character_bio/7160_oculory_ties: whom the speaker knows and how, as Oculory keeps it
TPL_D = os.path.join(PROMPTS, "submodules", "character_bio", "7160_oculory_ties.prompt")
TIES = "- Close to: Farkas (brother)\n- Knows in person: Aela the Huntress (fellow Companions)\n- Knows only from the resonance network (World, party or faction chat), never met in person: Ysolda\n"
check_d("ties full", {"render_mode": "full", "actorUUID": 7, "npc_name": "Vilkas", "ties_text": TIES},
        want=["### Whom Vilkas knows\n- Close to: Farkas (brother)\n", "never met in person: Ysolda\nSomeone Vilkas knows only from the network is a name and some messages, not a face."],
        absent=["{{", "{%"])
check_d("ties stable split", {"render_mode": "full", "stable_split": True, "actorUUID": 7, "npc_name": "Vilkas", "ties_text": TIES}, want=["## Whom Vilkas knows\n"], absent=["### "])
check_d("ties thoughts", {"render_mode": "thoughts", "actorUUID": 7, "npc_name": "Vilkas", "ties_text": TIES}, want=["### Whom Vilkas knows"])
check_d("ties other modes", {"render_mode": "dialogue_target", "actorUUID": 7, "npc_name": "Vilkas", "ties_text": TIES}, absent=["Whom Vilkas", "Farkas"])
check_d("ties empty", {"render_mode": "full", "actorUUID": 7, "npc_name": "Vilkas", "ties_text": ""}, absent=["Whom Vilkas"])
# 2.6.4: character_bio/7170_oculory_page: their own SkyBook page
TPL_D = os.path.join(PROMPTS, "submodules", "character_bio", "7170_oculory_page.prompt")
PAGE = "- Friends on SkyBook: 41 (Dragonborn, Farkas and 39 others)\n- Standing: Flare 5 (Crowned), 212 renown and standing\n"
check_d("page for a memory", {"render_mode": "full", "actorUUID": 7, "npc_name": "Vilkas", "page_text": PAGE}, absent=["SkyBook"])
check_d("page in thoughts", {"render_mode": "thoughts", "actorUUID": 7, "npc_name": "Vilkas", "page_text": PAGE},
        want=["### Vilkas's own SkyBook page\n- Friends on SkyBook: 41 (", "standing\nVilkas knows this page. Asked about it, Vilkas tells it as it stands here"], absent=["{{", "{%"])
check_d("page stable split", {"render_mode": "full", "stable_split": True, "actorUUID": 7, "npc_name": "Vilkas", "page_text": PAGE}, want=["## Vilkas's own SkyBook page\n"], absent=["### "])
check_d("page other modes", {"render_mode": "dialogue_target", "actorUUID": 7, "npc_name": "Vilkas", "page_text": PAGE}, absent=["SkyBook"])
check_d("page empty", {"render_mode": "full", "actorUUID": 7, "npc_name": "Vilkas", "page_text": ""}, absent=["SkyBook"])
check("their page in a whisper", ctx(trigger={"kind": "whisper", "text": "how many friends do you have", "to": "Ulfric Stormcloak"}, pages=[{"name": "Ulfric Stormcloak", "text": PAGE}]),
      want=["Ulfric Stormcloak's own SkyBook page, as it stands now:\n- Friends on SkyBook: 41 (", "unasked, they do not bring it up.\n\nThis is a whisper, not World"], absent=["{{", "{%"])
EARLIER = [{"when": "yesterday 9:40 PM", "tag": "Trade", "who": "Hod", "text": "WTS lumber"}, {"when": "", "tag": "Chat", "who": "Gerdur", "text": "the wheel is stuck"}]
check("older posts on what you bring up", ctx(trigger={"kind": "player", "text": "what about the mill?", "to": ""}, earlier=EARLIER),
      want=["on what Dragonborn brings up now", "- yesterday 9:40 PM, [Trade] Hod: WTS lumber\n- [Chat] Gerdur: the wheel is stuck\nThe lines so far:\n"], absent=["{{", "{%"])
check("no older posts", ctx(), absent=["The lines so far", "brings up now"])
check("no page, nothing said of one", ctx(pages=[]), absent=["own SkyBook page"])
# 2.1.7: user_final_instructions/0172_oculory_device: who is on their device, and who may be asked to put it away
TPL_D = os.path.join(PROMPTS, "submodules", "user_final_instructions", "0172_oculory_device.prompt")
def dev(**kw):
    d = {"doing": "", "away_for": "", "own": False, "asked_by": "", "refused": "", "why": "", "can_ask": True, "can_tell": True, "others": []}; d.update(kw)
    return {"render_mode": "full", "npc": {"UUID": 7}, "npc_name": "Vilkas", "device": d}
FARKAS = [{"name": "Farkas", "doing": "writing a post on their resonator", "refused": False, "why": ""}]
check_d("device in hand", dev(doing="reading World chat on their resonator"),
        want=["- Vilkas is reading World chat on their resonator, and can talk without putting it away", "- If someone asks Vilkas to put it away, that is a request and not an order: Vilkas complies or refuses"],
        absent=["{{", "{%", "close by", "Most people"])
check_d("device near", dev(others=FARKAS), want=["- Farkas is close by, writing a post on their resonator.", "Vilkas may tell them to put it away and listen."],
        absent=["{{", "{%", "- Vilkas is", "a request and not an order", "asked them to"])
check_d("device put away, asked", dev(away_for="Dragonborn"), want=["- Vilkas has put their resonator away for this talk, because Dragonborn asked."], absent=["{{", "full attention", "can talk without"])
check_d("device put away, own choice", dev(away_for="Aela", own=True), want=["for this talk, to give Aela their full attention."], absent=["asked."])
check_d("device, nobody may ask", dev(doing="reading World chat on their resonator", others=FARKAS, can_ask=False, can_tell=False), want=["Vilkas is reading", "Farkas is close by"], absent=["If someone asks", "may tell them"])
check_d("device, just asked", dev(doing="reading World chat on their resonator", asked_by="Aela"), want=["- Aela just asked Vilkas to put it away. Vilkas complies or refuses"], absent=["{{", "If someone asks", "refused"])
check_d("device, refused", dev(doing="reading World chat on their resonator", refused="Aela", why="he is not done reading"), want=["- Aela asked Vilkas to put it away, and Vilkas refused: he is not done reading. It stays in hand."], absent=["{{", "If someone asks"])
check_d("device, turned down", dev(others=[dict(FARKAS[0], refused=True, why="he is busy")], can_tell=False), want=["- Farkas is close by, writing a post on their resonator. Vilkas asked them to put it away, and they refused: he is busy."], absent=["{{", "may tell them"])
# and whether someone an NPC asked does it (oculory_put_away.prompt)
TPL_D = os.path.join(PROMPTS, "oculory_put_away.prompt")
PCTX = {"npc_name": "Farkas", "npc_uuid": 42, "asker": "Vilkas", "asker_uuid": 7, "tie": "brother", "said": "Look at me when I talk to you.", "reply": "",
        "doing": "writing a post on their resonator", "place": "Jorrvaskr", "time": "in the evening", "player_name": "Dragonborn", "player_near": False}
check_d("put away", PCTX, want=["## Farkas\n<bio_summary profile of 42>\n<bio_personality profile of 42>\n<bio_relationships profile of 42>\n<bio_occupation profile of 42>", "Farkas is at Jorrvaskr in the evening, writing a post on their resonator.",
        'Vilkas (brother) just asked Farkas to put the resonator away, saying: "Look at me when I talk to you."', '{"puts_away": true, "why": ""}', "Does Farkas put it away?", "[ system ]", "[ end user ]"],
        absent=["{{", "{%", "answered", "close enough"])
check_d("put away, answered", dict(PCTX, reply="In a moment.", player_near=True), want=['Farkas answered: "In a moment."', "They have already answered.", "Dragonborn is close enough to see it."], absent=["{{"])
check_d("put away, bare", dict(PCTX, tie="", said="", place="", time="", doing=""), want=["Farkas is out in Skyrim.", "Vilkas just asked Farkas to put the resonator away.\n"], absent=["{{", "()", "saying"])
TPL_D = os.path.join(PROMPTS, "submodules", "user_final_instructions", "0172_oculory_device.prompt")
check_d("device none", {"render_mode": "full", "npc": {"UUID": 7}, "npc_name": "Vilkas", "device": ""}, absent=["Resonators"])
check_d("device other modes", dict(dev(others=FARKAS), render_mode="dialogue_target"), absent=["Resonators", "Farkas"])
check_d("device no npc", {"render_mode": "full", "npc_name": "Vilkas", "device": ""}, absent=["Resonators", "ERROR"])
# 2.2.1: user_final_instructions/0173_oculory_memes: a few memes the speaker may quote out loud
TPL_D = os.path.join(PROMPTS, "submodules", "user_final_instructions", "0173_oculory_memes.prompt")
MEMES_TEXT = "- \"fairs\": fair enough; I give you that. When: as a one-word answer that gives in.\n"
check_d("memes in a talk", {"render_mode": "full", "npc": {"UUID": 7}, "npc_name": "Vilkas", "memes_text": MEMES_TEXT},
        want=["**Memes Vilkas has seen on the network lately:**\n- \"fairs\": fair enough", "gives in.\nVilkas may let one slip into this answer"], absent=["{{", "{%"])
check_d("memes in a talk, none", {"render_mode": "full", "npc": {"UUID": 7}, "npc_name": "Vilkas"}, absent=["Memes", "ERROR"])
check_d("memes, other modes", {"render_mode": "thoughts", "npc": {"UUID": 7}, "npc_name": "Vilkas", "memes_text": MEMES_TEXT}, absent=["Memes", "fairs"])
# 2.4.0: user_final_instructions/0174_oculory_curses: the curses to be seen where they talk
TPL_D = os.path.join(PROMPTS, "submodules", "user_final_instructions", "0174_oculory_curses.prompt")
def cursed(me=None, others=(), **kw):
    m = {"what": "", "god": "", "unaware": False, "unseen": False}; m.update(me or {})
    return {"render_mode": "full", "npc": {"UUID": 7}, "npc_name": "Vilkas", "curses_near": {"me": m, "others": list(others)}, **kw}
HILT = {"name": "Farkas", "god": "Boethiah", "what": "A dagger hilt sticks out of their back all day, and everyone can see it but them"}
check_d("a curse near", cursed(others=[HILT]), want=["**Curses of the gods, plain to see", "- Farkas, close by, is cursed by Boethiah: A dagger hilt sticks out of their back all day, and everyone can see it but them.\n", "- Vilkas cannot miss it"], absent=["{{", "{%", "Vilkas is cursed"])
check_d("cursed, unaware", cursed(dict(HILT, unaware=True)), want=["- Vilkas has a dagger hilt sticking out of their back and has not noticed"], absent=["{{", "is cursed by", "cannot miss it"])
check_d("cursed, on the network", cursed({"what": "Everything they post is backwards", "god": "Sheogorath", "unseen": True}), want=["on the network only, not here: Everything they post is backwards. It is on their mind, and they speak normally."], absent=["{{", "knows it and bears"])
check_d("cursed, seen", cursed({"what": "Their head is a wheel of cheese", "god": "Sheogorath"}), want=["- Vilkas is cursed by Sheogorath: Their head is a wheel of cheese. Vilkas knows it and bears it"], absent=["{{", "network only"])
check_d("no curse near", {"render_mode": "full", "npc": {"UUID": 7}, "npc_name": "Vilkas"}, absent=["Curse", "ERROR"])
check_d("curses, other modes", cursed(others=[HILT], render_mode="dialogue_target"), absent=["Farkas", "ERROR"])
check_d("curses, no npc", {"render_mode": "full", "npc_name": "Vilkas"}, absent=["Curse", "ERROR"])
TPL_D = TPL_D_SAVE

# The eye picture prompt (oculory_describe_eye.prompt): what an NPC saw.
TPL_D_SAVE = TPL_D
TPL_D = os.path.join(PROMPTS, "oculory_describe_eye.prompt")
ECTX = {"imageDataUrl": "data:image/jpeg;base64,QUJD", "npc_name": "Lydia", "place": "Breezehome, Whiterun", "time": "in the morning",
        "people": ["Dragonborn (close)", "Belethor (far off)"], "player_name": "Dragonborn", "nsfw": False}
check_d("describe eye", ECTX,
        want=["This is what Lydia saw at Breezehome, Whiterun in the morning.", "In front of them, from left to right: Dragonborn (close), Belethor (far off).",
              "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]\n[ end user ]", "neutral words without detail"],
        absent=["{{", "{%", "Nobody they know"])
check_d("describe eye, nobody, no place", dict(ECTX, people=[], place="", time=""),
        want=["This is what Lydia saw.", "Nobody they know is in front of them."], absent=["{{", "{%", " at ."])
check_d("describe eye nsfw", dict(ECTX, nsfw=True), want=["say plainly if it shows nudity"])

# 1.14.0: the selfie prompt (oculory_describe_selfie.prompt)
TPL_D = os.path.join(PROMPTS, "oculory_describe_selfie.prompt")
SCTX = {"imageDataUrl": "data:image/jpeg;base64,QUJD", "npc_name": "Lydia", "place": "Breezehome, Whiterun", "time": "in the morning",
        "people": ["Dragonborn (close)"], "face": "wink", "gesture": "vsign", "posed": False, "undressed": "", "player_name": "Dragonborn", "nsfw": False}
check_d("describe selfie", SCTX,
        want=["This is a selfie Lydia took at Breezehome, Whiterun in the morning.", 'They were pulling a face they would call "wink" and making a V sign with their other hand.',
              "Behind or beside them, from left to right: Dragonborn (close).", "their resonator, the glowing Dwemer slate the world chat runs on",
              "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]\n[ end user ]", "neutral words without detail"],
        absent=["{{", "{%", "off for", "say so plainly"])
check_d("describe selfie, gesture only", dict(SCTX, face="", gesture="thumbsup", people=[]),
        want=["They were giving a thumbs-up."], absent=["pulling a face", "Behind or beside", "{{"])
check_d("describe selfie, wave with face", dict(SCTX, gesture="wave"), want=['would call "wink" and waving.'])
check_d("describe selfie, nothing", dict(SCTX, face="", gesture="", people=[], place="", time=""),
        want=["This is a selfie Lydia took.\n"], absent=["They were", " at .", "{{"])
check_d("describe selfie, phone", dict(SCTX, device="phone"), want=["their resonator, a sleek phone-like Dwemer device, to post"], absent=["glowing Dwemer slate"])
# 2.0.9: a selfie in a scene (OStim)
check_d("describe selfie, scene", dict(SCTX, scene="Aela", subject="with Aela, in the middle of a private moment", nsfw=True),
        want=["They took it in the middle of an intimate moment with Aela, holding their resonator up in one free hand",
              "They took it with Aela, in the middle of a private moment:"], absent=["{{", "{%"])
check_d("describe selfie, no scene", SCTX, absent=["intimate moment"])
check_d("describe selfie nsfw undressed", dict(SCTX, nsfw=True, undressed="Vampire Armor (body)", wearing="Vampire Boots",
                                               look="She stands in her boots alone, a dark tattoo across her ribs."),
        want=["They are wearing: Vampire Boots.", "They took off Vampire Armor (body) for these selfies. How they look like that: She stands in her boots alone, a dark tattoo across her ribs.",
              "a dark, blurry or skin-toned patch is not bare skin", "where the list leaves them bare, say so plainly, nudity included"],
        absent=["neutral words without detail", "{{"])
# 1.16.0: what they really wear (no nudity made up in a dark picture), the hovering device of a posed selfie
check_d("describe selfie, wearing", dict(SCTX, wearing="Steel Plate Armor, Steel Plate Boots", style="posed"),
        want=["They are wearing: Steel Plate Armor, Steel Plate Boots.", "hovered in front of them on its own, by Dwemer levitation",
              "nobody is undressed unless the list leaves them bare", "neutral words without detail"],
        absent=["wearing nothing", "took off", "{{"])
check_d("describe selfie, wearing nothing", dict(SCTX, wearing=""), want=["They are wearing nothing at all."])
check_d("describe selfie, wearing unknown", SCTX, absent=["They are wearing", "list above", "hovered"])
# 1.15.0: what a selfie is of
check_d("describe selfie with a subject", dict(SCTX, subject="with the Gildergreen behind them", subject_kind="landmark"),
        want=["They took it with the Gildergreen behind them: that is what the selfie is about, and its name, which the picture alone would not tell you, goes in the description.",
              "what is behind them (by the name given above, if one is)"], absent=["{{"])
check_d("describe selfie, no subject", SCTX, absent=["They took it"])
TPL_D = TPL_D_SAVE

# 1.15.0: a selfie session's post (several pictures in one post)
SHOTS = [{"id": "shot1", "file": "selfie_lydia_1.jpg", "description": "Lydia grinning in front of the Gildergreen"},
         {"id": "shot2", "file": "selfie_lydia_2.jpg", "description": "Lydia kneeling beside a slain frost troll"},
         {"id": "shot3", "file": "photo_lydia_3.jpg", "description": "The aurora over the peaks", "photo": True}]
check("selfies turn", ctx(trigger={"kind": "selfies", "text": "", "to": "Lydia", "ad": {"who": "Lydia", "pictures": SHOTS, "min": 1, "max": 3, "taken_in": ""}}),
      want=["Lydia just took 3 pictures on their resonator (selfies, and photos of what caught their eye), and shares some in World as people post a photo dump. What each shows:\n- [pic:shot1] Lydia grinning in front of the Gildergreen\n- [pic:shot2] Lydia kneeling beside a slain frost troll\n- [pic:shot3] (a photo they took, they are not in it) The aurora over the peaks\n",
            "Write exactly one message, as\n[Chat] Lydia: [pic:<ids>|<caption>] <a few words in their own voice beside the pictures>\n<ids> are 1 to 3 of the ids above, comma-separated",
            "Nobody else writes.", "Write Lydia's one message now. This replaces the output format above: one line only."],
      absent=["Write the next messages now.", "where the resonance does not reach", "This time the messages come from"])
# 2.0.4: the caption fits the moment: the time and place given, no poetic titles
check("selfies turn, the moment", ctx(trigger={"kind": "selfies", "text": "", "to": "Lydia", "ad": {"who": "Lydia", "pictures": SHOTS, "min": 1, "max": 3, "taken_in": "",
      "when": "at night (3 AM)", "where": "indoors, at Fort Dawnguard"}}),
      want=["It is at night (3 AM), indoors, at Fort Dawnguard. The caption goes on the first picture", "Never a poetic title or a name for the picture", "under 8 words"])
check("selfies turn, one each, from the Soul Cairn", ctx(trigger={"kind": "selfies", "text": "", "to": "Serana", "ad": {"who": "Serana", "pictures": SHOTS[:1], "min": 1, "max": 1, "taken_in": "Soul Cairn"}}),
      want=["Serana just took 1 picture on their resonator (selfies, and photos of what caught their eye) in Soul Cairn, where the resonance does not reach, and posts them now that they are back in Tamriel", "<ids> are 1 of the ids above"],
      absent=["1 pictures", "1 to 1", "a photo they took"])
PICS = [{"who": "Lydia", "follower": True, "items": [{"id": "selfie1", "description": "a selfie"}, {"id": "selfie2", "description": "another"}]}]
# 2.2.1: another handful of ways a caption could go, the last ones not to be told again, and the light joked about only now and then
IDEAS = dict(meme_ideas=["a petty grudge against a neighbour, told as a great war", "a very small victory celebrated far too much"], recent_captions=["sworn to carry THIS", "my thane did what"])
for what, extra in (("pictures", dict(pictures=PICS)), ("selfies", dict(trigger={"kind": "selfies", "text": "", "to": "Lydia", "ad": {"who": "Lydia", "pictures": SHOTS, "min": 1, "max": 3, "taken_in": ""}}))):
    check(what + ": ideas for the caption", ctx(**extra, **IDEAS),
          want=["as a start and not as words to copy: a petty grudge against a neighbour, told as a great war; a very small victory celebrated far too much. Take the one",
                'used up: "sworn to carry THIS", "my thane did what".', "A joke about the light or the photo itself is fine when that is the funniest thing about it"],
          absent=["{{", "{%", "ignore the lighting", "this fort's lighting", "still cute"])
    check(what + ": no ideas given", ctx(**extra), want=["A joke about the light or the photo itself is fine"], absent=["as a start and not as words", "used up", "somebody just made that joke"])
    check(what + ": the light was just joked about", ctx(**extra, light_ok=False), want=["Not about the light, the angle or how the picture was taken this time"], absent=["is fine when that is the funniest"])
# 2.2.1: a reply may be an emoji alone, or a meme alone
check("replies, an emoji alone", ctx(replies=True, styles={"emoji": True}), want=["Now and then the whole reply is one emoji, or up to three, when that says it all: re #4 \U0001F480 (it shows big). Everyone sees"])
check("replies, no emojis", ctx(replies=True, styles={"emoji": False}), want=['as in "re #4 not a chance". Everyone sees'], absent=["it shows big"])
check("replies, a meme alone", ctx(replies=True, pictures=PICS), want=["The best use of a meme is often as the answer to someone: re #N [pic:id|caption], with no words after it."])
# 2.2.1: modern memes: how to use them in the system part, the turn's handful with a guide each near the end
MEMES_ALL = json.load(open(os.path.join(ROOT, "dist", "SKSE", "Plugins", "Oculory", "modern_memes.json"), encoding="utf-8"))["memes"]
assert len({m["id"] for m in MEMES_ALL}) == len(MEMES_ALL) and all(m["line"] and m["means"] and m["post"] and m["spot"] for m in MEMES_ALL)
assert all(w == w.lower() for m in MEMES_ALL for w in m["spot"] + m.get("cue", []))
for m in MEMES_ALL:
    assert not any(m[k].endswith(".") for k in ("means", "post", "say") if k in m), m["id"]
SOME = [{"line": m["line"], "means": m["means"], "how": m["post"]} for m in MEMES_ALL[:4]]
check("modern memes", ctx(styles={"wow": True, "memes": True}, modern_memes=SOME),
      want=["\n## Modern memes\nPeople here know the memes of the day.", "Modern memes for this turn, if one truly fits", "- six seven: means nothing at all", "- fairs: fair enough"], absent=["{{", "{%"])
check("modern memes, none this turn", ctx(styles={"wow": True, "memes": True}), want=["## Modern memes"], absent=["Modern memes for this turn"])
check("modern memes, plain otherwise", ctx(styles={"wow": False, "brainrot": False, "memes": True}, modern_memes=SOME), want=["No modern slang apart from the memes below."])
check("modern memes off", ctx(styles={"wow": False, "brainrot": False}), want=["No modern slang."], absent=["## Modern memes", "memes below"])
check("several own pictures in a post", ctx(pictures=PICS, pics_min=1, pics_max=3),
      want=["at most one post with pictures this turn", "Their own photos (eye pictures and selfies) may go several in one post, as a photo dump: [pic:selfie1,selfie2|caption], 1 to 3 of them that go together; a meme picture always goes alone."])
check("one picture a post", ctx(pictures=PICS, pics_min=1, pics_max=1), absent=["photo dump"])
check("exactly two a post", ctx(pictures=PICS, pics_min=2, pics_max=2), want=["[pic:selfie1,selfie2|caption], 2 of them that go together"])

# 1.16.0: posts drawing attention come back in the reactions pass
check_r("reactions with a post drawing attention", dict(RCTX, posts=RCTX["posts"] + [{"n": 4, "who": "Lydia", "about": [], "badge": "", "flare": "", "type": "Chat",
        "text": "I am sworn to carry your burdens", "likes": 4, "dislikes": 1, "attention": "drawing a crowd", "reactions": "\U0001F44D3 \U0001F602\u0031",
        "reacted": ["Dragonborn", "Nazeem"]}]),
        want=["\n#4 Lydia: I am sworn to carry your burdens (drawing a crowd: \U0001F44D3 \U0001F602" + "1; already reacted: Dragonborn, Nazeem)\n",
              "a post marked as getting noticed, drawing a crowd or talked about is one people are reacting to right now"],
        absent=["{{", "{%", "4 likes, 1 dislikes so far"])

# 1.16.0: whether an NPC would take anything off for their selfies (oculory_undress_decision.prompt)
TPL_D_SAVE2 = TPL_D
TPL_D = os.path.join(PROMPTS, "oculory_undress_decision.prompt")
UCTX = {"npc_name": "Serana", "npc_uuid": 42, "player_name": "Dragonborn", "place": "Castle Volkihar", "time": "at night", "subject": "at Castle Volkihar",
        "pieces": [{"id": 1, "name": "Vampire Royal Armor", "slots": "32 body (the main outfit: torso and hips)"},
                   {"id": 2, "name": "Vampire Boots", "slots": "37 feet"}],
        "near": ["Lydia"], "player_near": True, "player_sees": True, "follower": True}
check_d("undress decision", UCTX,
        want=["Almost always the answer is no.", "## Serana\n<bio_summary profile of 42>\n<bio_personality profile of 42>\n<bio_relationships profile of 42>\n<bio_occupation profile of 42>", "Serana is at Castle Volkihar at night, taking selfies at Castle Volkihar.",
              "Serana travels with Dragonborn. Dragonborn is right there and can see them.", "Others within earshot: Lydia.",
              "1. Vampire Royal Armor: covers 32 body (the main outfit: torso and hips)\n2. Vampire Boots: covers 37 feet\n",
              '{"take_off": [], "reason": "", "selfies": 1}', "[ system ]", "[ user ]"],
        absent=["{{", "{%", "Nobody else is around"])
check_d("undress decision, alone", dict(UCTX, near=[], player_near=False, player_sees=False, follower=False, place="", time="", subject=""),
        want=["Serana is out in Skyrim, taking selfies.", "Nobody else is around."], absent=["travels with", "can see them", "is nearby", "{{"])
# and how they look after (oculory_describe_look.prompt)
TPL_D = os.path.join(PROMPTS, "oculory_describe_look.prompt")
LCTX = {"imageDataUrl": "data:image/jpeg;base64,QUJD", "npc_name": "Serana", "off": "Vampire Royal Armor", "wearing": "Vampire Boots", "nsfw": True}
check_d("describe look", LCTX,
        want=["This is Serana, who just took off Vampire Royal Armor. They still wear: Vampire Boots.", "Say plainly what is bare, nudity included.",
              "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]"], absent=["{{", "{%", "neutral words"])
check_d("describe look sfw", dict(LCTX, nsfw=False), want=["say so in a few neutral words without detail"], absent=["Say plainly"])
TPL_D = TPL_D_SAVE2

# 2.1.0: what an NPC's SkyTube short will be (oculory_short.prompt)
TPL_D_SAVE4 = TPL_D
TPL_D = os.path.join(PROMPTS, "oculory_short.prompt")
KCTX = {"npc_name": "Lydia", "npc_uuid": 42, "player_name": "Dragonborn", "place": "Breezehome, Whiterun", "time": "in the evening",
        "people": ["Dragonborn", "Ysolda"], "recent": ["anyone seen my sword"], "nsfw": False,
        "filters": [{"id": "plain", "look": "as it is"}, {"id": "noir", "look": "black and white, hard contrast"}],
        "effects": [{"id": "handheld", "look": "a shaky handheld feel"}],
        "styles": [{"id": "pov", "look": "a line across the top"}]}
check_d("short plan", KCTX,
        want=["[ system ]", "[ end system ]", "[ user ]", "[ end user ]", "## Lydia\n<full profile of 42>",
              "Lydia is at Breezehome, Whiterun in the evening, resonator in hand, about to film a short.", "Around them: Dragonborn, Ysolda.",
              "What Lydia posted in the world chat lately:\n- anyone seen my sword\n", "- plain: as it is\n- noir: black and white, hard contrast\n",
              "- handheld: a shaky handheld feel\n", "- pov: a line across the top\n", "Keep it free of adult content.",
              '{"title": "", "say": "", "text": [{"text": "", "style": "", "from": 0, "to": 3}], "filter": "plain", "effects": [], "mood": "happy", "tags": []}',
              '{"skip": "why"}', "Plan Lydia's short."],
        absent=["{{", "{%", "Adult content is allowed"])
check_d("short plan, may walk", dict(KCTX, can_walk=True),
        want=["- walk: true to film it walking along, talking into it as they go", '"tags": [], "walk": false}'], absent=["{{", "{%"])
check_d("short plan, no walking", KCTX, absent=["- walk:", '"walk": false'])
check_d("short plan, alone, nsfw", dict(KCTX, people=[], recent=[], place="", time="", nsfw=True),
        want=["Lydia is out in Skyrim, resonator in hand", "Nobody else is around.", "Adult content is allowed when it truly fits the person."],
        absent=["posted in the world chat lately", "Keep it free"])
TPL_D = TPL_D_SAVE4

# 1.17.0: a photo an NPC took (oculory_describe_photo.prompt), the device's light in a selfie
TPL_D_SAVE3 = TPL_D
TPL_D = os.path.join(PROMPTS, "oculory_describe_photo.prompt")
PCTX = {"imageDataUrl": "data:image/jpeg;base64,QUJD", "npc_name": "Lydia", "place": "Whiterun", "time": "in the evening", "people": ["Nazeem (close)"],
        "subject": "of a sweetroll", "subject_kind": "food", "why": "it looked too good not to", "light": True, "device": "slate", "player_name": "Dragonborn", "nsfw": False}
check_d("describe photo", PCTX,
        want=["This is a photo Lydia took of a sweetroll at Whiterun in the evening. Lydia is not in it: they are behind the resonator.",
              "They took it because it looked too good not to.", "In view, from left to right: Nazeem (close).", "the resonator's small light lit what is close",
              "the glowing Dwemer slate", "in a few neutral words without detail", "[ image ]\ndata:image/jpeg;base64,QUJD\n[ end image ]"],
        absent=["{{", "{%", "selfie"])
check_d("describe photo, bare", dict(PCTX, people=[], why="", light=False, subject="", place="", time="", nsfw=True),
        want=["This is a photo Lydia took. Lydia is not in it", "nudity included"], absent=["because", "In view", "small light", "named above"])
TPL_D = os.path.join(PROMPTS, "oculory_describe_selfie.prompt")
check_d("describe selfie, light", dict(SCTX, light=True), want=["It was dark: their resonator's small light lit their face."])
# 2.0.0: the device meters its light and misjudges it now and then; flawed pictures are described, not rejected
check_d("describe selfie, light too strong", dict(SCTX, light=True, light_miss="strong"),
        want=["flared far too bright", "A picture that is only badly taken is kept", "its light, angle or sharpness only when that is the striking or funny thing about it"], absent=["small light lit their face", "the light blew"])
check_d("describe selfie, light too weak", dict(SCTX, light=True, light_miss="weak"), want=["came on too faint"], absent=["flared", "failed to come on"])
check_d("describe selfie, light misfired", dict(SCTX, light=False, light_miss="off"), want=["failed to come on: the picture may be very dark"], absent=["small light lit"])
check_d("describe selfie, no light", dict(SCTX, light=False), absent=["It was dark", "flared", "too faint"])
# 2.2.0: what covers a face is no reason to reject, unless the player refuses it
check_d("describe selfie, covered faces are kept", SCTX, want=["never something in the way: a blindfold, a mask"], absent=["not wanted in these pictures", "{{", "{%"])
check_d("describe selfie, refused ones", dict(SCTX, refuse=["a blindfold", "a helmet, a hat or a hood"]),
        want=["reject it when Lydia wears a blindfold, or a helmet, a hat or a hood."], absent=["{{", "{%"])
TPL_D = os.path.join(PROMPTS, "oculory_describe_photo.prompt")
check_d("describe photo, covered faces are kept", PCTX, want=["never something in the way: a blindfold"], absent=["not wanted in these photos"])
check_d("describe photo, refused ones", dict(PCTX, refuse=["a blindfold"]), want=["reject it when the person it is of wears a blindfold."], absent=["{{", "{%"])
TPL_D = os.path.join(PROMPTS, "oculory_describe_photo.prompt")
check_d("describe photo, light too strong", dict(PCTX, light_miss="strong"), want=["washed out and glaring", "A photo that is only badly taken is kept"], absent=["small light lit"])
check_d("describe photo, light misfired", dict(PCTX, light=False, light_miss="off"), want=["the photo may be very dark"])
check_d("describe photo, judged", dict(PCTX, judge=True, fussy="careless"), want=["KEEP, or RETAKE:", "though they hardly care how a picture looks", "write only the description and the last line"])
check_d("describe photo, not judged", PCTX, absent=["KEEP, or RETAKE", "and the last line"])
check_d("describe photo, light up", dict(PCTX, light_fix=1), want=["with the light turned up"])
TPL_D = os.path.join(PROMPTS, "oculory_describe_selfie.prompt")
check_d("describe selfie, judged fussy", dict(SCTX, judge=True, fussy="fussy"), want=["KEEP, or RETAKE:", "they are fussy about their pictures", "when the moment matters more than the picture"])
check_d("describe selfie, judged", dict(SCTX, judge=True), absent=["fussy about", "hardly care"])
check_d("describe selfie, light down", dict(SCTX, light=True, light_fix=-1), want=["with the light turned down"])
TPL_D = TPL_D_SAVE3
TPL_D_SAVE4 = TPL_D
TPL_D = os.path.join(PROMPTS, "oculory_firm_name.prompt")
FIRM = {"owner": "Hod", "town": "", "trades": ["lumberjack", "farmer"], "staff": [{"name": "Gerdur", "role": "lumberjack", "place": "Riverwood"}, {"name": "Frodnar", "role": "farmer", "place": ""}], "not_these": []}
check_d("a business's name", FIRM, want=["Owner: Hod\nWhat they do: lumberjack, farmer\nPeople: Gerdur (lumberjack, Riverwood), Frodnar (farmer)\nThe name:"], absent=["Where:", "Not one of these"])
check_d("a business's name, another", dict(FIRM, town="Riverwood", not_these=["The Split Log"]), want=["Where: Riverwood\nWhat", "Not one of these: The Split Log\nThe name:"])
TPL_D = TPL_D_SAVE4
print(f"{passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
