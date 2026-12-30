"""Renders oculory_party.prompt (parties and faction chat, 2.0.0) for each kind of turn and checks what it says.
Usage: python3 -I tests/prompts/test_party.py PATH/TO/render   (build render.cpp as its header says)"""
import json, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
H = os.path.abspath(sys.argv[1])
TPL = os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "prompts", "oculory_party.prompt")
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
            print(f"FAIL {name} (trim={trim}) rc={r.returncode} {r.stderr[:300]} missing/present: {bad}\n---\n{r.stdout[:2000]}\n---")


base = {"player_name": "Dragonborn", "nsfw": False}
members = [{"name": "Lydia", "role": "Housecarl", "faction": "Court of Whiterun"}, {"name": "Serana", "role": "", "faction": ""}]
check("party, the player's", dict(base, kind="party", party={"name": "Moon Hunters", "mine": True, "members": members},
                                  chat=[{"who": "Lydia", "text": "My Thane, the road is long."}], said="Who took my sweetroll?",
                                  where="Riverwood", when="in the evening"),
      want=["the party called Moon Hunters", "- Lydia: Housecarl (Court of Whiterun)\n", "Dragonborn leads this party; they travel together and are at Riverwood, in the evening.",
            "Lydia: My Thane, the road is long.\n", "Dragonborn just wrote: Who took my sweetroll?", "Name: message", "No real swearing"],
      absent=["swearing and slang come naturally"])
# 2.6.5: World's older posts on what was said
check("party, World had something on it", dict(base, kind="party", party={"name": "", "mine": True, "members": members}, chat=[], said="Any lumber left?",
      earlier=[{"when": "today 2:05 PM", "tag": "Trade", "who": "Hod", "text": "WTS lumber"}]),
      want=["What the open world channel had on this before (everyone here has read it):\n- today 2:05 PM, Hod: WTS lumber\nDragonborn just wrote: Any lumber left?"], absent=["{{", "{%"])
# 2.1.4: members asleep or out of it are named, and don't write
check("party, someone asleep", dict(base, kind="party", party={"name": "", "mine": True, "members": members}, chat=[], said="",
      away=[{"name": "Serana", "why": "asleep"}]), want=["In the party but not writing now: Serana (asleep). Others may mention it, nothing more.\n"])
check("party, NPCs'", dict(base, kind="party", party={"name": "", "mine": False, "members": members}, chat=[], said=""),
      want=["It is a party of their own, for company and talk", "Someone starts something new"], absent=["leads this party", "the party called"])
check("faction", dict(base, nsfw=True, kind="faction", faction={"label": "College of Winterhold", "leader": "Savos Aren",
                                                                "members": [{"name": "Tolfdir", "role": "Alteration teacher", "rank": "Master Wizard of the College of Winterhold"}]},
                      chat=[], said=""),
      want=["faction chat of the College of Winterhold", "- Tolfdir (Master Wizard of the College of Winterhold): Alteration teacher\n",
            "Savos Aren leads the faction", "Dragonborn is a member too.", "Never write a line for Dragonborn: they write their own.", "swearing and slang come naturally", "Nothing sexual ever involves a child."])
check("answer", dict(base, kind="answer", invitee={"name": "Mjoll the Lioness", "role": "Adventurer", "faction": ""},
                     party={"name": "", "members": members}, their_party=None),
      want=["Dragonborn has invited Mjoll the Lioness (Adventurer) to join their party, with Lydia, Serana.", "ACCEPT: <what they say", "DECLINE: <what they say"],
      absent=["in a party of their own already"])
check("answer, in another party", dict(base, kind="answer", invitee={"name": "Aela", "role": "", "faction": ""},
                                      party={"name": "Moon Hunters", "members": []}, their_party="Silver Blood"),
      want=["to join their party, Moon Hunters.", "Aela is in a party of their own already (Silver Blood); joining means leaving it."])
check("groups", dict(base, kind="groups", candidates=[{"name": "Brynjolf", "role": "Thief", "faction": "Thieves Guild", "party": ""},
                                                     {"name": "Vex", "role": "", "faction": "", "party": "Ratway Crew"}],
                     parties=[{"name": "Ratway Crew", "public": True, "members": ["Vex", "Delvin Mallory"]}], allow_player=True, allow_npcs=True, npc_max=5),
      want=["- Brynjolf: Thief (Thieves Guild)\n", "- Vex [in party Ratway Crew]\n", "- Ratway Crew (public): Vex, Delvin Mallory\n",
            "a party has at most 5 people", "may invite Dragonborn; then the answer is Dragonborn's to give", "write answer: open.",
            "INVITE | from: <name> | to: <name> | party: <a name, or none> |", "(and Dragonborn), or write NONE."], absent=["From > To", "or ->"])
check("groups, nobody invites the player", dict(base, kind="groups", candidates=[], parties=[], allow_player=False, allow_npcs=True, npc_max=5),
      want=["Nobody invites Dragonborn now.", "using only the names above, or write NONE."], absent=["Parties already formed", "(and Dragonborn)"])
# 2.1.4 (Who knows whom): how the members know each other
TIES = [{"a": "Lydia", "b": "Serana", "how": "know each other in person (travelled together)"}]
check("party, ties", dict(base, kind="party", party={"name": "", "mine": True, "members": members}, chat=[], said="", ties=TIES),
      want=["How they know each other:\n- Lydia and Serana: know each other in person (travelled together)\n",
            "Members not paired above know each other only from this party's chat"])
check("party, no ties", dict(base, kind="party", party={"name": "", "mine": False, "members": members}, chat=[], said=""), absent=["How they know each other", "not paired above"])
check("faction, ties", dict(base, kind="faction", faction={"label": "Companions", "leader": "Kodlak Whitemane", "members": [{"name": "Vilkas", "role": "", "rank": ""}, {"name": "Farkas", "role": "", "rank": ""}]},
                            chat=[], said="", ties=[{"a": "Vilkas", "b": "Farkas", "how": "close: Farkas is Vilkas's brother"}]),
      want=["Kodlak Whitemane leads the faction; members treat their leader as their station demands. \nHow they know each other:\n- Vilkas and Farkas: close: Farkas is Vilkas's brother\n"])
check("groups, ties", dict(base, kind="groups", candidates=[{"name": "Brynjolf", "role": "", "faction": "", "party": ""}, {"name": "Vex", "role": "", "faction": "", "party": ""}],
                           parties=[], allow_player=False, allow_npcs=True, npc_max=5, ties=[{"a": "Brynjolf", "b": "Vex", "how": "know each other only from the network, never met"}]),
      want=["Who of them already know each other:\n- Brynjolf and Vex: know each other only from the network, never met\n", "People invite those they know more readily than strangers"])
print(f"{passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
