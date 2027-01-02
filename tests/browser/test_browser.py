"""Oculory's browser page in a real browser engine (Playwright, Chromium), fed what the plugin feeds it.

Run from the repository: python3 tests/browser/test_browser.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
It checks that browser.html is built from web/browser, that every site draws without a script error, and that the
page sends the plugin the commands it should (ready, world, react, profile, shop, save, and Flare's flare, flareBuy,
flareEquip). Flare's catalogue is the real one (dist/SKSE/Plugins/Oculory/flare_shop.json), and people wear its wares.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-browser-'))
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
(WORK / 'pictures').mkdir(); (WORK / 'avatars').mkdir()
shutil.copytree(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'flare', WORK / 'flare')   # 2.9.9: the painted adornments
for f in (ROOT / 'dist' / 'Magelight' / 'Oculory' / 'avatars').glob('emblem_*.png'): shutil.copy(f, WORK / 'avatars' / f.name)   # and the emblems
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
backlog.append(line(10, 'Belethor', 'A :mudcrab: walked into my shop :skeever:', 'chat|id=10', 40))
init = {'player': 'Dragonborn', 'version': '2.0.0', 'page': {}, 'backlog': backlog, 'world': True, 'sn': True,
        'people': [{'name': 'Lydia', 'role': 'Housecarl', 'group': 'follower', 'title': 'Housecarl of Whiterun', 'badge': 'whiterun', 'flare': 2, 'tierName': 'Burnished', 'renown': 74, 'avatar': 'avatars/lydia.png', 'posts': 3},
                   {'name': 'Belethor', 'role': 'Merchant', 'group': 'notable', 'flare': 1, 'renown': 31, 'avatar': 'avatars/belethor.png'},
                   {'name': 'Serana', 'role': 'Vampire', 'group': 'follower', 'badge': 'volkihar', 'flare': 6, 'renown': 512, 'avatar': 'avatars/serana.png'},
                   {'name': 'Mjoll the Lioness', 'role': 'Adventurer', 'group': 'notable', 'badge': 'riften', 'flare': 3, 'renown': 120}],
        'pictures': {'Lydia': [{'f': 'demo0.jpg', 'k': 'selfie', 'd': 'Lydia in the barrow', 'at': 'Bleak Falls Barrow', 'id': 'selfie1'}, {'f': 'demo4.jpg', 'k': 'portrait', 'd': 'Lydia standing', 'id': 'pic1'}]},
        'key': {'mod': 1, 'code': 28}, 'pause': False}
CATALOG = json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'flare_shop.json').read_text(encoding='utf-8'))
LOOK = {i['id']: [i['style'], (i['colors'] + ['', ''])[0], (i['colors'] + ['', ''])[1], i['name']] for i in CATALOG['items']}
def cos(*ids): return {next(i['kind'] for i in CATALOG['items'] if i['id'] == x): LOOK[x] for x in ids}
init['people'][0]['cos'] = cos('frame_gold', 'adorn_ears_fox', 'name_ember', 'chat_parchment', 'badge_sweetroll')
init['people'][2]['cos'] = cos('frame_flames', 'adorn_horns', 'filter_soulgem', 'name_bloodmoon', 'chat_void', 'bg_apocrypha')
init['people'][1]['cos'] = cos('frame_dwemer', 'adorn_crown', 'name_gold', 'emoji_critters')
world = {'enabled': True, 'roster': [dict(p, color='#69ccf0') for p in init['people']], 'badges': {
    'whiterun': {'label': 'Court of Whiterun', 'tag': 'WHRN', 'color': '#e6c35c', 'secret': False},
    'volkihar': {'label': 'Volkihar Court', 'tag': 'VOLK', 'color': '#c2405a', 'secret': False},
    'riften': {'label': 'Court of Riften', 'tag': 'RIFT', 'color': '#c090d0', 'secret': False}},
    'you': {'flare': 3, 'badges': ['whiterun'], 'score': 128, 'next': 180, 'from': 100, 'name': 'Dragonborn', 'received': {'likes': 4, 'dislikes': 1, 'hype': 10}, 'cos': cos('frame_stars', 'adorn_halo', 'name_aurora')},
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
    # 2.0.0: name tags inside rows that style their spans and b's as blocks stay on one line (the flare mark, the name,
    # the badge as a compact pill)
    pg.locator('.view.on .tposts').scroll_into_view_if_needed(); pg.wait_for_timeout(150); shot(pg, '1b_home_talked.png')
    bad = pg.evaluate("""() => [...document.querySelectorAll('.view.on .ntag')].filter(t => {
        const kids = [...t.children].filter(k => k.offsetParent);
        if (kids.length < 2) return false;
        const b = t.querySelector('.bdg'), f = t.querySelector('.flr');
        const tops = kids.map(k => Math.round(k.getBoundingClientRect().top + k.getBoundingClientRect().height / 2));
        return (b && f && b.getBoundingClientRect().width > f.getBoundingClientRect().width * 1.5 + 80) || Math.max(...tops) - Math.min(...tops) > 30;
      }).map(t => t.textContent)""")
    if bad: errors.append('name tags stacked or stretched: ' + ', '.join(bad[:5]))
    pg.click('#menuBtn'); pg.wait_for_timeout(200); shot(pg, '5_settings.png')
    pg.fill('#url', 'skyrim.net/world'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300)
    shot(pg, '2_world.png')
    pg.fill('#wcIn', 'Hello World'); pg.press('#wcIn', 'Enter')
    pg.evaluate("a => window.cbAdd(a)", json.dumps(line(9, 'Dragonborn', 'Hello World', 'chat:you|id=9', 0)))
    pg.wait_for_timeout(300)
    pg.fill('#url', 'skyrim.net/skybook'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300)
    shot(pg, '3_book.png')
    pg.click('.view.on [data-act="rxpick"][data-id="2"]'); pg.wait_for_timeout(100)
    pg.click('#wcPick button >> text="\u2764\ufe0f"')   # 2.6.6: the chat's own
    pg.fill('.view.on .sc form[data-form="comment"][data-id="2"] input', 'Great shot'); pg.press('.view.on .sc form[data-form="comment"][data-id="2"] input', 'Enter')
    pg.click('.view.on img[data-go="lb:2:1"]'); pg.wait_for_timeout(200); shot(pg, '4_lightbox.png')
    pg.click('.view.on .lb [data-act="lbclose"]')
    pg.fill('#url', 'skyrim.net/skybook/lydia'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200)
    prof = {'name': 'Lydia', 'role': 'Housecarl', 'title': 'Housecarl of Whiterun', 'group': 'follower', 'badge': 'whiterun', 'flare': 2, 'renown': 74, 'standing': 20, 'received': {'likes': 3, 'dislikes': 0, 'hype': 5}, 'member': True, 'today': 22,
            'posts': [{'type': 'chat', 'text': 'Bleak Falls Barrow, done.', 'day': 22}, {'type': 'lfg', 'text': 'Anyone for Ustengrav?', 'day': 20}], 'pictures': init['pictures']['Lydia'],
            'knows': [{'name': 'Belethor', 'level': 3, 'how': 'both of Whiterun', 'since': 3, 'last': 21, 'notes': []},
                      {'name': 'Serana', 'level': 3, 'how': 'travelled together', 'since': 18, 'last': 22, 'notes': ['day 18: travelled together with Dragonborn']},
                      {'name': 'Mjoll the Lioness', 'level': 2, 'how': 'World chat only', 'since': 20, 'last': 20, 'notes': ['day 20: first in touch in World chat (a reply)']}]}
    pg.evaluate("a => window.obProfile(a)", json.dumps(prof)); pg.wait_for_timeout(300)
    assert pg.locator('.view.on .knows .kp').count() == 3, 'the Knows card lists whom Lydia knows'
    pg.click('.view.on .ptabs button:has-text("Knows")'); pg.wait_for_timeout(200); shot(pg, '6b_knows.png')
    assert pg.locator('.view.on .kh').count() == 2 and 'first in touch' in pg.inner_text('.view.on .pbody'), 'the Knows tab groups them and shows what changed'
    pg.click('.view.on .ptabs button:has-text("Posts")'); pg.wait_for_timeout(200)
    # 2.1.4: SkyBook friends: Lydia's friends on her page, the Add friend button, your requests on your page
    pg.evaluate("a => window.cbFriends(a)", json.dumps({'on': True, 'friends': [{'name': 'Serana', 'day': 20}], 'incoming': [{'id': 7, 'name': 'Belethor', 'day': 21}], 'outgoing': [], 'today': 22}))
    # 2.1.6: what waits for you, in red: the tab, your avatar, your page and its Notifications
    import time as _t
    pg.evaluate("a => window.cbNotices(a)", json.dumps({'n': 3, 'whispers': 1, 'posts': 1, 'friends': 0, 'requests': 1, 'invites': 0, 'list': [
        {'kind': 'whisper', 'who': 'Lydia', 'text': 'I am sworn to carry your burdens.', 'ms': _t.time() * 1000 - 300000, 'fresh': True},
        {'kind': 'post', 'who': 'Belethor', 'text': '@Dragonborn everything is for sale', 'ms': _t.time() * 1000 - 900000, 'fresh': True}]}))
    prof2 = dict(prof, friends={'list': ['Serana', 'Belethor', 'Dragonborn'], 'count': 3, 'you': ''})
    pg.evaluate("a => window.obProfile(a)", json.dumps(prof2)); pg.wait_for_timeout(300)
    assert pg.locator('.view.on .frgrid > div').count() == 3, 'the Friends card shows Lydia\'s friends'
    assert pg.locator('.view.on .ptabs button:has-text("Friends 3")').count() == 1, 'the Friends tab is there with its count'
    assert pg.locator('.view.on .mebtn .frbadge').inner_text() == '3', 'what waits for you shows on your avatar'
    assert pg.locator('.favn .frbadge').inner_text() == '3' and pg.locator('#me .frbadge').inner_text() == '3', 'and on the SkyBook tab'
    pg.click('.view.on .btns button:has-text("Add friend")'); pg.wait_for_timeout(100)
    pg.evaluate("a => window.obShop(a)", json.dumps({'name': 'Lydia', 'items': [{'id': 1, 'n': 'Glass Sword', 'price': 820, 'count': 1, 'f': 'demo1.jpg'}, {'id': 2, 'n': 'Soul Gem', 'price': 120, 'count': 3, 'f': ''}]})); pg.wait_for_timeout(200)
    shot(pg, '6_profile.png')
    pg.click('.view.on .ptabs button:has-text("Shop")'); pg.wait_for_timeout(200); pg.click('.view.on [data-act="surface"][data-s="velvet"]'); pg.wait_for_timeout(200); shot(pg, '11_shop.png')
    pg.click('.view.on .ptabs button:has-text("Posts")'); pg.wait_for_timeout(200)
    pg.click('.view.on .ptabs button:has-text("Pictures")'); pg.wait_for_timeout(200); shot(pg, '7_pictures.png')
    pg.fill('#url', 'skyrim.net/skybook/me'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200)
    pg.click('.view.on .ptabs button:has-text("Friends")'); pg.wait_for_timeout(200); shot(pg, '6c_friends.png')
    assert 'sent you a friend request' in pg.inner_text('.view.on .pbody'), 'your Friends tab shows the request'
    pg.click('.view.on .frb button:has-text("Accept")'); pg.wait_for_timeout(100)
    pg.fill('#url', 'skyrim.net/skybook/groups'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200); shot(pg, '8_groups.png')
    pg.fill('#url', 'skyrim.net/skybook/people'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200); shot(pg, '8b_people.png')
    pg.fill('#url', 'skyrim.net/skytube'); pg.press('#url', 'Enter'); pg.wait_for_timeout(200); shot(pg, '9_tube.png')
    state = {'points': 2400, 'owned': ['frame_stars', 'adorn_halo', 'name_aurora'], 'worn': {'frame': 'frame_stars', 'adorn': 'adorn_halo', 'name': 'name_aurora'},
             'fame': {'companions': 12, 'whiterun': 0}, 'history': [{'amount': 1000, 'why': 'welcome'}, {'amount': 250, 'why': '+10 renown'}, {'amount': -3000, 'why': 'bought Aetherial'}],
             'season': {'id': 'saturalia', 'name': 'Saturalia'}, 'perRenown': 25, 'perPost': 5, 'discount': 20}
    pg.click('#flareBtn'); pg.wait_for_timeout(200)
    pg.evaluate("a => window.obFlare(a)", json.dumps({'catalog': CATALOG, 'state': state, 'you': {'tier': 3, 'badges': ['companions']}})); pg.wait_for_timeout(400)
    shot(pg, '12_flare.png')
    pg.click('.view.on .flnav [data-go="fl:frame"]'); pg.wait_for_timeout(300); shot(pg, '13_flare_frames.png')
    pg.click('.view.on .flnav [data-go="fl:adorn"]'); pg.wait_for_timeout(300); shot(pg, '14_flare_adorn.png')
    pg.click('.view.on .flcard[data-id="adorn_ears_cat"]'); pg.wait_for_timeout(200); shot(pg, '15_flare_item.png')
    pg.click('.view.on .flm [data-act="flbuy"]'); pg.wait_for_timeout(100)
    pg.keyboard.press('Escape'); pg.wait_for_timeout(100)
    for v in ('name', 'chat', 'badge', 'bg', 'filter', 'emoji', 'faction', 'season', 'mine', 'history', 'how'):
        pg.click('.view.on .flnav [data-go="fl:%s"]' % v); pg.wait_for_timeout(120)
        shot(pg, '16_flare_%s.png' % v)
    pg.click('.view.on .flnav [data-go="fl:mine"]'); pg.wait_for_timeout(120)
    pg.click('.view.on .flcard[data-id="adorn_halo"]'); pg.wait_for_timeout(120)
    pg.click('.view.on .flm [data-act="flequip"]'); pg.wait_for_timeout(100)
    pg.fill('#url', 'skyrim.net/world'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300); shot(pg, '17_world_cosmetics.png')
    if not pg.query_selector('.view.on .cemo'): errors.append('the emoji pack was not drawn')
    if not pg.query_selector('.view.on .cosw .cos-fr svg'): errors.append('no Flare frame was drawn')
    if not pg.query_selector('.view.on .cn-ember'): errors.append('no Flare name effect was drawn')
    pg.fill('#url', 'skyrim.net/skybook/serana'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300); shot(pg, '18_profile_cosmetics.png')
    pg.mouse.move(800, 20); pg.mouse.down(); pg.mouse.move(700, 120); pg.mouse.up(); pg.wait_for_timeout(500)
    sent = pg.evaluate("() => window.__sent")
    shot(pg, '10_moved.png')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
cmds = [s.split('\x1f')[0] for s in sent]
problems = list(errors)
for want in ('ready', 'world', 'react', 'profile', 'shop', 'save', 'flare', 'flareBuy', 'flareEquip'):
    if want not in cmds: problems.append('never sent ' + want)
if '{"type":"chat","text":"Great shot","re":2}' not in [s.split('\x1f', 1)[1] for s in sent if s.startswith('world')]: problems.append('the comment was not sent as one')
if sent.count('shop\x1fLydia') > 1: problems.append('Lydia\'s shop was asked for %d times' % sent.count('shop\x1fLydia'))
if 'flareBuy\x1fadorn_ears_cat' not in sent: problems.append('the purchase was not sent as flareBuy adorn_ears_cat')
if 'flareEquip\x1f{"kind":"adorn","id":""}' not in sent: problems.append('taking off the halo was not sent')
if 'friend\x1f{"act":"add","name":"Lydia"}' not in sent: problems.append('Add friend was not sent: %r' % [x for x in sent if x.startswith('friend')])
if 'friend\x1f{"act":"accept","name":"Belethor"}' not in sent: problems.append('accepting Belethor\'s request was not sent')
print('\n'.join(problems) if problems else 'browser page: every site drew, %d commands sent' % len(sent))
sys.exit(1 if problems else 0)
