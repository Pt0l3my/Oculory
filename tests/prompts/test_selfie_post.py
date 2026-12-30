"""Renders oculory_selfie_post.prompt (somebody's post with the pictures they have just taken, 2.7.0) and checks what it says.
Usage: python3 -I tests/prompts/test_selfie_post.py PATH/TO/render   (build render.cpp as its header says)"""
import json, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
H = os.path.abspath(sys.argv[1])
TPL = os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "prompts", "oculory_selfie_post.prompt")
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


AD = {"who": "Lydia", "pictures": [{"id": "shot1", "description": "Lydia in front of a frozen lake"}, {"id": "shot2", "description": "a goat on a roof", "photo": True}], "min": 1, "max": 2, "taken_in": "", "when": "evening (8 PM)",
      "where": "outdoors", "travels": True}
BASE = {"player_name": "Dragonborn", "location": "Whiterun", "party": ["Lydia"], "player_share": "private", "bios": True, "profiles": [{"name": "Lydia", "uuid": 7}],
        "styles": {"wow": True, "brainrot": False, "emoji": True, "hashtags": False, "nsfw": False}, "skyrim_emojis": [{"code": "sweetroll", "meaning": "a sweetroll"}] * 18,
        "chat": [{"who": f"Hulda {i}", "text": f"line {i}", "tag": "Chat", "id": i} for i in range(1, 21)], "trigger": {"kind": "selfies", "text": "", "to": "Lydia", "ad": AD}}
check("a selfie post", BASE,
      want=["## Lydia\n<bio_summary profile of 7>\n<bio_personality profile of 7>\n<speech_style profile of 7>\n", "Travelling together right now: Lydia and Dragonborn. Where they are is nobody's business", "- Hulda 15: line 15\n", "- Hulda 20: line 20\n",
            "Lydia just took 2 pictures on their resonator", "- [pic:shot1] Lydia in front of a frozen lake\n- [pic:shot2] (a photo they took, they are not in it) a goat on a roof\n", "[Chat] Lydia: [pic:<ids>|<caption>]", "1 to 2 of the ids above",
            "It is evening (8 PM), outdoors. ", "A joke about the light", "No real swearing", "mostly lowercase", ":sweetroll: (a sweetroll)", "Write Lydia's one message now"],
      absent=["Hulda 14", "{{", "{%", "brainrot", "hashtag", "On their mind"])
check("somebody else, everything on", dict(BASE, bios=False, styles={"wow": False, "brainrot": True, "emoji": False, "hashtags": True, "nsfw": True}, plans=[{"who": "Lydia", "text": "what they are after: a day off"}],
                                           cursed=[{"name": "Lydia", "god": "Namira", "what": "Beggar: nobody lends her anything", "why": "", "chat": True, "writes": True}, {"name": "Nazeem", "god": "Namira", "what": "x", "why": "", "chat": True, "writes": False}],
                                           modern_memes=[{"line": "it is what it is", "means": "resignation", "how": "when nothing helps"}], meme_ideas=["a confession"], recent_captions=["never again"], light_ok=False,
                                           trigger={"kind": "selfies", "text": "", "to": "Lydia", "ad": dict(AD, travels=False, taken_in="Sovngarde", when="", where="")}),
      want=["brainrot slang", "No emojis.", "hashtag", "grown-up", "On their mind on the network these days: what they are after: a day off.\n", "Lydia is under a curse of Namira", "the curse is laid on it afterwards", "it is what it is: resignation. When: when nothing helps.",
            "in Sovngarde, where the resonance does not reach", "a confession", "\"never again\"", "somebody just made that joke"],
      absent=["bio_summary", "Travelling together", "Nazeem is under", "It is evening"])
check("emojis of your own", dict(BASE, own_emojis=[{"code": "sadfrog", "meaning": "a frog in tears", "kind": "a face"}] * 9), want=[":sadfrog: (a frog in tears) \n- "], absent=["{{", "{%"])
check("nothing in the channel yet", dict(BASE, chat=[], profiles=[]), absent=["The last posts in the channel", "## "])
print(f"{passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
