"""Renders oculory_minds.prompt (what people decide for themselves, 2.7.0) and checks what it says.
Usage: python3 -I tests/prompts/test_minds.py PATH/TO/render   (build render.cpp as its header says)"""
import json, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
H = os.path.abspath(sys.argv[1])
TPL = os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "prompts", "oculory_minds.prompt")
tmp = tempfile.mkdtemp()
passed = failed = 0


def check(name, c, want=(), absent=()):
    global passed, failed
    p = os.path.join(tmp, "v.json")
    json.dump(c, open(p, "w"))
    for trim in (False, True):
        r = subprocess.run([H, TPL, p] + (["trim"] if trim else []), capture_output=True, text=True, timeout=10)
        bad = [s for s in want if s not in r.stdout] + [s for s in absent if s in r.stdout]
        if r.returncode == 0 and not bad:
            passed += 1
        else:
            failed += 1
            print(f"FAIL {name} (trim={trim}) rc={r.returncode} {r.stderr[:300]} missing/present: {bad}\n---\n{r.stdout[:6000]}\n---")


ALL = {"friends": True, "friends_you": True, "whisper": True, "whisper_you": True, "invite": True, "invite_you": True, "shop": True, "pages": True, "walls": True, "quests": True}


def person(n, name, **more):
    p = {"n": n, "name": name, "role": "", "faction": "", "uuid": 100 + n, "flare": "", "renown": 0, "points": 0, "wears": [], "aim": "", "wish": "", "quest": "", "did": [], "status": "",
         "status_old": 0, "about": "", "news": [], "waiting": [], "friends": [], "friends_more": 0, "knows": [], "party": "", "you": "", "you_friend": False, "wares": []}
    p.update(more)
    return p


NAZEEM = person(1, "Nazeem", role="merchant", faction="Court of Whiterun", flare="Kindled", renown=35, points=420, wears=["Emberglow"], aim="to be seen above the market crowd", wish="Gilded Laurel",
                quest="Well Liked (1 of 3)", did=["b"], status="Do you get to the Cloud District?", status_old=2, about="A man of means.",
                news=['they wrote in World chat: "The market smells today." (1 like, 2 dislikes: Ysolda \U0001F44E)', "Ysolda turned down their friend request on SkyBook"],
                waiting=[{"from": "Belethor", "what": "a friend request", "how": "both of Whiterun", "why": "he smells money"}, {"from": "Mikael", "what": "an invitation to a party, Lute Crew", "how": "a stranger to them", "why": ""}],
                pages=[{"who": "Hulda", "text": "You still owe for the mead."}], friends=["Hulda"], friends_more=3, knows=[{"name": "Ysolda", "how": "both of Whiterun"}, {"name": "Sven", "how": "only from the network"}], party="(unnamed)", you="has met Dragonborn", you_friend=True,
                wares=[{"k": "a", "name": "Gilded Laurel", "kind": "portrait frame", "price": 900, "state": "later"}, {"k": "b", "name": "Old Portrait", "kind": "portrait filter", "price": 400, "state": "can"},
                       {"k": "c", "name": "Frostbite", "kind": "name effect", "price": 0, "state": "own"}])
BASE = {"player_name": "Dragonborn", "hour": "14:00", "nsfw": False, "busy": 1, "may": ALL,
        "games": [{"k": "a", "name": "Well Liked", "host": "Dibella", "what": "collect 3 likes", "until": "until tomorrow, 6 in the morning", "reward": "80 Flare points and 4 renown for everyone who does it", "contest": False},
                  {"k": "b", "name": "Meme of the Day", "host": "Sheogorath", "what": "the funniest meme", "until": "for an hour yet", "contest": True}],
        "people": [NAZEEM, person(2, "Hulda", uuid=0)]}
check("everything", BASE,
      want=["N | answer | name | yes, no or block | why", "N | friend | name | why", "N | whisper | name | what about", "N | invite | name |", "N | buy | letter", "N | save | letter", "N | quest | letter", "N | status |", "N | about |", "N | aim |", "N | page | name |",
            "About a third of them do nothing this time", "- Dragonborn is one of the people there: nobody decides for Dragonborn, and only those who know Dragonborn may turn to them (a friend request, a whisper, an invitation), when they have a reason to.\n",
            "No real swearing", "It is 14:00 in Skyrim.\n", "a) Well Liked, by Dibella: collect 3 likes, until tomorrow, 6 in the morning; 80 Flare points and 4 renown for everyone who does it\nb) Meme of the Day, by Sheogorath: the funniest meme, for an hour yet (a contest)\n", "- Of a hundred people about 40 go for a quest or a contest on a day",
            "### 1. Nazeem (merchant; Court of Whiterun)\n<bio_summary profile of 101>\n<bio_personality profile of 101>\nWAITING FOR",
            "WAITING FOR THEIR ANSWER:\n- a friend request from Belethor (both of Whiterun): he smells money\n- an invitation to a party, Lute Crew from Mikael (a stranger to them)\n",
            "Lately:\n- they wrote in World chat: \"The market smells today.\" (1 like, 2 dislikes: Ysolda", "- Ysolda turned down their friend request on SkyBook\n",
            "On their page, without a word back yet:\n- Hulda: You still owe for the mead.\nAfter on the network: to be seen above the market crowd\nGoing for: Well Liked (1 of 3)\nHas done, or is in: b\nFriends: Hulda and 3 more\nKnows, not a friend there: Ysolda (both of Whiterun), Sven (only from the network)\n",
            "And Dragonborn: has met Dragonborn, friends there\nIn a party: (unnamed)\n", 'Status: "Do you get to the Cloud District?" (2 days old). About: "A man of means."\n',
            "Flare: Kindled, 420 points; wears Emberglow; saves for Gilded Laurel\n  a) Gilded Laurel, portrait frame, 900 points (not enough yet)\n  b) Old Portrait, portrait filter, 400 points\n  c) Frostbite, name effect: owns it, not worn now\n",
            "### 2. Hulda\nAfter on the network: nothing yet (they need an aim)\nFriends: none yet\nStatus: none. About: none\nFlare: 0 points\n", "Write what these 2 people do now"],
      absent=["{{", "{%", "profile of 0", "Whispers go to"])
check("no aim yet: what they want in life", dict(BASE, people=[person(1, "Hulda")]), want=["<bio_personality profile of 101>\nWhat they want in life:\n<bio_aspirations profile of 101>\nAfter on the network: nothing yet"])
less = dict(ALL, whisper=False, invite=False, shop=False, pages=False, quests=False, friends_you=False)
check("whispers to the player alone, no shop", dict(BASE, may=less, games=[], busy=0, nsfw=True),
      want=["- Whispers go to Dragonborn alone.\n", "- Invitations go to Dragonborn alone.\n", "may turn to them (a whisper, an invitation)", "It is a quiet place"],
      absent=["N | buy", "N | quest", "N | status", "Flare: ", "Status: ", "Quests and contests", "No real swearing"])
none = {k: False for k in ALL}
check("nothing but aims", dict(BASE, may=none, games=[], busy=2), want=["N | aim |", "nobody decides for Dragonborn.\n", "It is a lively place"],
      absent=["N | page", "N | answer", "N | friend", "N | whisper", "N | invite", "Friends: ", "Whispers go to", "Nobody whispers", "Whoever is asked"])
check("no whispers to the player", dict(BASE, may=dict(ALL, whisper_you=False)), want=["- Nobody whispers to Dragonborn.\n", "(a friend request, an invitation)"])
print(f"{passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
