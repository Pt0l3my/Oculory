"""Renders oculory_friends.prompt (SkyBook friends, 2.1.4) for each kind of turn and checks what it says.
Usage: python3 -I tests/prompts/test_friends.py PATH/TO/render   (build render.cpp as its header says)"""
import json, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
H = os.path.abspath(sys.argv[1])
TPL = os.path.join(ROOT, "dist", "SKSE", "Plugins", "SkyrimNet", "external", "community.oculory", "prompts", "oculory_friends.prompt")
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


base = {"player_name": "Dragonborn"}
pairs = [{"a": "Ysolda", "b": "Carlotta Valentia", "how": "both of Whiterun"}, {"a": "Brynjolf", "b": "Vex", "how": "fellow Thieves Guild"}]
check("pick", dict(base, kind="pick", pairs=pairs, player_candidates=[{"name": "Lydia", "why": "travels with Dragonborn"}], allow_player=True),
      want=["SkyBook", "Who knows whom (not friends on SkyBook yet):\n- Ysolda and Carlotta Valentia: both of Whiterun\n- Brynjolf and Vex: fellow Thieves Guild\n",
            "People with a reason to befriend Dragonborn:\n- Lydia: travels with Dragonborn\n", "write answer: open.",
            "REQUEST | from: <name> | to: <name> | answer: accept, decline, block or open | why: <a few words>", "(and Dragonborn as to), or write NONE."],
      absent=["Nobody sends Dragonborn", "{{", "{%"])
check("pick, not to the player", dict(base, kind="pick", pairs=pairs, player_candidates=[], allow_player=False),
      want=["Nobody sends Dragonborn a request now.", "using only the names above, or write NONE."], absent=["People with a reason", "(and Dragonborn"])
check("answer, known", dict(base, kind="answer", who={"name": "Lydia", "role": "Housecarl", "faction": "Court of Whiterun"}, **{"from": "Dragonborn"},
                            how="travels with Dragonborn", friends=3),
      want=["Dragonborn sent Lydia (Housecarl, Court of Whiterun) a friend request on SkyBook. Lydia knows Dragonborn: travels with Dragonborn. Lydia has 3 friends on SkyBook.",
            "ACCEPT: <what they say, in their voice>", "DECLINE: <what they say, in their voice>"], absent=["REQUEST |"])
check("answer, a stranger", dict(base, kind="answer", who={"name": "Nazeem", "role": "", "faction": ""}, **{"from": "Dragonborn"}, how="", friends=0),
      want=["Dragonborn sent Nazeem a friend request on SkyBook. Nazeem doesn't know Dragonborn beyond the name."], absent=["Nazeem ("])
print(f"{passed} passed, {failed} failed")
sys.exit(1 if failed else 0)
