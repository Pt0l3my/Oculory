"""The chatbox page (index.html) in a real browser engine (Playwright, Chromium), fed what the plugin feeds it.

Run from the repository: python3 tests/chatbox/test_chatbox.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
It checks that the page draws World, party and faction lines without a script error, that the party commands and the
invite answer go to the plugin, and that Flare's wares (2.0.0) are drawn: frames, adornments and tints on portraits,
name and chat effects, bought badges, an emoji pack and a card's background.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-chatbox-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html', WORK / 'index.html')
(WORK / 'avatars').mkdir()
for n, c in [('lydia', (120, 90, 70)), ('tolfdir', (90, 80, 110)), ('dragonborn', (70, 90, 80))]:
    im = Image.new('RGB', (256, 256), c); d = ImageDraw.Draw(im)
    d.ellipse([78, 40, 178, 150], fill=tuple(min(255, v + 60) for v in c)); d.rectangle([48, 170, 208, 256], fill=tuple(max(0, v - 30) for v in c))
    im.save(WORK / 'avatars' / f'{n}.png')
CATALOG = json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'flare_shop.json').read_text(encoding='utf-8'))
LOOK = {i['id']: (i['kind'], [i['style'], (i['colors'] + ['', ''])[0], (i['colors'] + ['', ''])[1], i['name']]) for i in CATALOG['items']}
def cos(*ids): return {LOOK[x][0]: LOOK[x][1] for x in ids}
def shot(pg, name):
    if OUT:
        os.makedirs(OUT, exist_ok=True)
        pg.screenshot(path=os.path.join(OUT, name))
now = int(time.time() * 1000)
errors, sent = [], []
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 2560, 'height': 1600})
    pg.on('pageerror', lambda e: errors.append(str(e)))
    pg.on('console', lambda m: errors.append('console: ' + m.text) if m.type == 'error' else None)
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'index.html').as_uri() + '?demo')
    pg.wait_for_timeout(1600)
    pg.evaluate("a => window.cbInit(a)", json.dumps({'settings': {}, 'messages': [], 'player': 'Dragonborn', 'world': True, 'host': 'test', 'sn': True, 'role': 'input', 'open': True}))
    pg.evaluate("() => window.cbFocus(JSON.stringify({}))")
    pg.evaluate("a => window.cbWorld(a)", json.dumps({'enabled': True, 'roster': [
        {'name': 'Lydia', 'role': 'Housecarl', 'group': 'follower', 'color': '#69ccf0', 'party': 'Moon Hunters', 'avatar': 'avatars/lydia.png', 'flare': 2,
         'cos': cos('frame_gold', 'adorn_ears_fox', 'name_ember', 'chat_parchment', 'badge_sweetroll', 'bg_snowfall')},
        {'name': 'Tolfdir', 'role': 'Teacher', 'group': 'faction', 'color': '#abd473', 'badge': 'college', 'rank': 'Master Wizard', 'avatar': 'avatars/tolfdir.png', 'flare': 4,
         'cos': cos('frame_runes', 'adorn_halo', 'filter_frost', 'name_frost', 'chat_frost', 'emoji_critters')},
        {'name': 'Brynjolf', 'role': 'Thief', 'group': 'faction', 'color': '#c79c6e', 'cos': cos('frame_flames', 'adorn_horns', 'name_madness', 'chat_void')}],
        'badges': {'college': {'label': 'College of Winterhold', 'tag': 'CoW', 'color': '#6aa6ff'}},
        'you': {'flare': 6, 'badges': ['college'], 'score': 520, 'next': 750, 'name': 'Dragonborn', 'avatar': 'avatars/dragonborn.png',
                'cos': cos('frame_stars', 'adorn_crown', 'name_aurora', 'chat_starfall', 'badge_shout', 'bg_aurora')},
        'panel': {'show': True, 'side': 'right'}, 'reactions': True}))
    pg.evaluate("a => window.cbParty(a)", json.dumps({'on': True, 'name': 'Moon Hunters', 'public': True, 'members': [{'name': 'Lydia'}], 'size': 2, 'max': 5, 'over': False,
                                                       'invite': {'id': 3, 'from': 'Brynjolf', 'back': True, 'party': ''}}))
    for i, (cat, who, text, target) in enumerate([
            ('world', 'Lydia', 'Bleak Falls done. My Thane wants a selfie.', 'chat|id=9'),
            ('world', 'Tolfdir', 'A :mudcrab: wandered into the Arcanaeum :skeever:', 'chat|id=10'),
            ('world', 'Brynjolf', 'Lad, I have a job for you.', 'chat|id=11'),
            ('world', 'Dragonborn', 'Nice one, Lydia', 'chat:you|id=12'),
            ('party', 'Lydia', 'My Thane, the road is long.', 'p:1|n=Moon Hunters|mine'),
            ('faction', 'Tolfdir', 'The Eye has been humming again.', 'f:college|n=College of Winterhold')]):
        pg.evaluate("a => window.cbAdd(a)", json.dumps({'id': 500 + i, 'cat': cat, 'speaker': who, 'target': target, 'text': text, 'time': now, 'old': False}))
    pg.wait_for_timeout(300)
    pg.click('.tab[data-tab="world"]'); pg.wait_for_timeout(300)
    shot(pg, '1_world.png')
    checks = pg.evaluate("""() => ({
        frame: !!document.querySelector('.msg .wav.cosw .cos-fr svg'), adorn: !!document.querySelector('.msg .wav .cos-ad svg'),
        tint: !!document.querySelector('.msg .wav.cf-frost'), name: !!document.querySelector('.msg .cn-ember'), chat: !!document.querySelector('.msg .txt.cc-parchment'),
        badge: !!document.querySelector('.msg .cbadge svg'), emoji: document.querySelectorAll('.msg .cemo').length,
        you: !!document.querySelector('.msg .wname.you.cn-aurora') })""")
    for k, v in checks.items():
        if not v: errors.append('Flare ware not drawn: ' + k)
    pg.click('.tab[data-tab="party"]'); pg.wait_for_timeout(200); shot(pg, '3_party.png')
    pg.click('#ptInvite button'); pg.wait_for_timeout(100)
    pg.click('.tab[data-tab="world"]'); pg.wait_for_timeout(200)
    pg.evaluate("() => { const n = [...document.querySelectorAll('.msg .wname[data-name=\"Lydia\"]')].filter(e => e.offsetParent)[0]; if (n) n.dispatchEvent(new MouseEvent('mouseover', { bubbles: true })); }")
    pg.wait_for_timeout(600); shot(pg, '2_card.png')
    bg = pg.evaluate("() => { const c = document.getElementById('nameCard'); return c ? c.style.background : 'no card' }")
    if 'gradient' not in bg: errors.append('the name card has no Flare background (%s)' % bg[:40])
    pg.click('.tab[data-tab="faction"]'); pg.wait_for_timeout(200)
    pg.fill('#input', '/p hello party'); pg.press('#input', 'Enter')
    pg.fill('#input', '/f hello faction'); pg.press('#input', 'Enter')
    pg.fill('#input', '/invite Brynjolf'); pg.press('#input', 'Enter')
    shot(pg, '4_faction.png')
    sent = pg.evaluate("() => window.__sent")
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
cmds = [s.split('\x1f')[0] for s in sent]
problems = list(errors)
for want in ('party', 'faction', 'partycmd', 'partyAnswer'):
    if want not in cmds: problems.append('never sent ' + want)
print('\n'.join(problems) if problems else 'chatbox page: World, party and faction lines and Flare wares drew, %d commands sent' % len(sent))
sys.exit(1 if problems else 0)
