"""Oculory's browser page in a real browser engine (Playwright, Chromium), fed what the plugin feeds it.

Run from the repository: python3 tests/browser/test_browser.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
It checks that browser.html is built from web/browser, that every site draws without a script error, and that the
page sends the plugin the commands it should (ready, world, react, profile, shop, save).
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-browser-'))
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
(WORK / 'pictures').mkdir(); (WORK / 'avatars').mkdir()
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'browser.html', WORK / 'browser.html')
def sample(path, w, h, col):
    im = Image.new('RGB', (w, h), col); d = ImageDraw.Draw(im)
    for i in range(8):
        x, y, r = (i * 97) % w, (i * 151) % h, 30 + i * 9
        d.ellipse([x - r, y - r, x + r, y + r], fill=tuple(min(255, c + 40 + i * 8) for c in col))
    im.save(path, quality=80)
for i, c in enumerate([(70, 60, 40), (40, 60, 80), (80, 40, 50), (50, 70, 50), (60, 50, 80)]):
    sample(WORK / 'pictures' / f'demo{i}.jpg', 819, 1024, c)
for n, c in [('lydia', (120, 90, 70)), ('belethor', (90, 70, 110)), ('serana', (60, 40, 60))]:
    sample(WORK / 'avatars' / f'{n}.png', 256, 256, c)
def shot(pg, name):
    if OUT:
        os.makedirs(OUT, exist_ok=True)
        pg.screenshot(path=os.path.join(OUT, name))
now = int(time.time() * 1000)
def line(i, who, text, target, dt):
    return {'id': i, 'cat': 'world', 'speaker': who, 'target': target, 'text': text, 'time': now - dt * 1000, 'old': True}
backlog = [
    line(1, '', 'Riften guards seized three crates of skooma at the docks. The Jarl has ordered an inquiry.', 'news|id=1', 900),
    line(2, 'Lydia', 'Bleak Falls Barrow, done. My Thane wanted a selfie with the draugr.', 'chat|id=2|pic=demo0.jpg|cap=me and the draugr|pd=Lydia in the barrow, torches either side.|more=demo1.jpg,demo2.jpg|mpd=The hall\u001eThe word wall', 600),
    line(3, 'Belethor', 'WTS soul gems, daggers, sweet rolls. Everything is for sale!', 'trade:ad|id=3', 500),
    line(4, 'Serana', '\U0001F624 [CAPTION: ME AND THE SQUAD] The Soul Cairn has terrible signal.', 'chat|id=4|pic=demo3.jpg|cap=|pd=Serana at night.', 300),
    line(5, 'Belethor', 'Find anything worth selling?', 'chat|id=5|re=2|rew=Lydia|ret=Bleak Falls Barrow, done.|rep=demo0.jpg', 200),
    line(6, 'Dragonborn', 'Nice one Lydia', 'chat:you|id=6', 100),
    line(7, 'Mjoll the Lioness', 'LFG Riften sewers. Bring a torch.', 'lfg|id=7', 60),
    line(8, 'Dragonborn', 'Secret whisper', 'to', 50),
]
backlog[7]['cat'] = 'whisper'
init = {'player': 'Dragonborn', 'version': '2.0.0', 'page': {}, 'backlog': backlog, 'world': True, 'sn': True,
        'people': [{'name': 'Lydia', 'role': 'Housecarl', 'group': 'follower', 'title': 'Housecarl of Whiterun', 'badge': 'whiterun', 'flare': 2, 'tierName': 'Burnished', 'renown': 74, 'avatar': 'avatars/lydia.png', 'posts': 3},
                   {'name': 'Belethor', 'role': 'Merchant', 'group': 'notable', 'flare': 1, 'renown': 31, 'avatar': 'avatars/belethor.png'},
                   {'name': 'Serana', 'role': 'Vampire', 'group': 'follower', 'badge': 'volkihar', 'flare': 6, 'renown': 512, 'avatar': 'avatars/serana.png'},
                   {'name': 'Mjoll the Lioness', 'role': 'Adventurer', 'group': 'notable', 'badge': 'riften', 'flare': 3, 'renown': 120}],
        'pictures': {'Lydia': [{'f': 'demo0.jpg', 'k': 'selfie', 'd': 'Lydia in the barrow', 'at': 'Bleak Falls Barrow', 'id': 'selfie1'}, {'f': 'demo4.jpg', 'k': 'portrait', 'd': 'Lydia standing', 'id': 'pic1'}]},
        'key': {'mod': 1, 'code': 28}, 'pause': False}
world = {'enabled': True, 'roster': [dict(p, color='#69ccf0') for p in init['people']], 'badges': {
    'whiterun': {'label': 'Court of Whiterun', 'tag': 'WHRN', 'color': '#e6c35c', 'secret': False},
    'volkihar': {'label': 'Volkihar Court', 'tag': 'VOLK', 'color': '#c2405a', 'secret': False},
    'riften': {'label': 'Court of Riften', 'tag': 'RIFT', 'color': '#c090d0', 'secret': False}},
    'you': {'flare': 3, 'badges': ['whiterun'], 'score': 128, 'next': 180, 'from': 100, 'name': 'Dragonborn', 'received': {'likes': 4, 'dislikes': 1, 'hype': 10}},
    'boosts': [{'id': 'spark', 'name': 'Spark', 'cost': 5}], 'reactions': True, 'showBadges': True}
react = {'id': 2, 'likes': ['Belethor', ''], 'dislikes': [], 'emojis': [{'e': '\U0001F44D', 'who': ['Belethor', '']}, {'e': '\U0001F602', 'who': ['Serana']}], 'myEmoji': '\U0001F44D', 'own': False}
errors, sent = [], []
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1600, 'height': 1000})
    pg.on('pageerror', lambda e: errors.append(str(e)))
    pg.on('console', lambda m: errors.append('console: ' + m.text) if m.type == 'error' else None)
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'browser.html').as_uri())
    pg.wait_for_timeout(300)
    pg.evaluate("a => window.obInit(a)", json.dumps(init))
    pg.evaluate("a => window.cbWorld(a)", json.dumps(world))
    pg.evaluate("a => window.cbReact(a)", json.dumps(react))
    pg.evaluate("() => window.obShow('{}')")
    pg.wait_for_timeout(400)
    shot(pg, '1_home.png')
    pg.click('#menuBtn'); pg.wait_for_timeout(200); shot(pg, '5_settings.png')
    pg.fill('#url', 'skyrim.net/world'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300)
    shot(pg, '2_world.png')
    pg.fill('#wcIn', 'Hello World'); pg.press('#wcIn', 'Enter')
    pg.evaluate("a => window.cbAdd(a)", json.dumps(line(9, 'Dragonborn', 'Hello World', 'chat:you|id=9', 0)))
    pg.wait_for_timeout(300)
    pg.fill('#url', 'skyrim.net/skybook'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300)
    shot(pg, '3_book.png')
    pg.click('.view.on [data-act="rxpick"][data-id="2"]'); pg.wait_for_timeout(100)
    pg.click('.view.on .rxpick button[data-e="\u2764\ufe0f"]')
    pg.fill('.view.on .sc form[data-form="comment"][data-id="2"] input', 'Great shot'); pg.press('.view.on .sc form[data-form="comment"][data-id="2"] input', 'Enter')
    pg.click('.view.on img[data-go="lb:2:1"]'); pg.wait_for_timeout(200); shot(pg, '4_lightbox.png')
    pg.click('.view.on .lb [data-act="lbclose"]')
    pg.fill('#url', 'skyrim.net/skybook/lydia'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200)
    prof = {'name': 'Lydia', 'role': 'Housecarl', 'title': 'Housecarl of Whiterun', 'group': 'follower', 'badge': 'whiterun', 'flare': 2, 'renown': 74, 'standing': 20, 'received': {'likes': 3, 'dislikes': 0, 'hype': 5}, 'member': True, 'today': 22,
            'posts': [{'type': 'chat', 'text': 'Bleak Falls Barrow, done.', 'day': 22}, {'type': 'lfg', 'text': 'Anyone for Ustengrav?', 'day': 20}], 'pictures': init['pictures']['Lydia']}
    pg.evaluate("a => window.obProfile(a)", json.dumps(prof)); pg.wait_for_timeout(300)
    pg.evaluate("a => window.obShop(a)", json.dumps({'name': 'Lydia', 'items': [{'id': 1, 'n': 'Glass Sword', 'price': 820, 'count': 1, 'f': 'demo1.jpg'}, {'id': 2, 'n': 'Soul Gem', 'price': 120, 'count': 3, 'f': ''}]})); pg.wait_for_timeout(200)
    shot(pg, '6_profile.png')
    pg.click('.view.on .ptabs button:has-text("Shop")'); pg.wait_for_timeout(200); pg.click('.view.on [data-act="surface"][data-s="velvet"]'); pg.wait_for_timeout(200); shot(pg, '11_shop.png')
    pg.click('.view.on .ptabs button:has-text("Posts")'); pg.wait_for_timeout(200)
    pg.click('.view.on .ptabs button:has-text("Pictures")'); pg.wait_for_timeout(200); shot(pg, '7_pictures.png')
    pg.fill('#url', 'skyrim.net/skybook/groups'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200); shot(pg, '8_groups.png')
    pg.fill('#url', 'skyrim.net/skytube'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200); shot(pg, '9_tube.png')
    pg.mouse.move(800, 20); pg.mouse.down(); pg.mouse.move(700, 120); pg.mouse.up(); pg.wait_for_timeout(500)
    sent = pg.evaluate("() => window.__sent")
    shot(pg, '10_moved.png')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
cmds = [s.split('\x1f')[0] for s in sent]
problems = list(errors)
for want in ('ready', 'world', 'react', 'profile', 'shop', 'save'):
    if want not in cmds: problems.append('never sent ' + want)
if '{"type":"chat","text":"Great shot","re":2}' not in [s.split('\x1f', 1)[1] for s in sent if s.startswith('world')]: problems.append('the comment was not sent as one')
if cmds.count('shop') > 1: problems.append('the shop was asked for %d times' % cmds.count('shop'))
print('\n'.join(problems) if problems else 'browser page: every site drew, %d commands sent' % len(sent))
sys.exit(1 if problems else 0)
