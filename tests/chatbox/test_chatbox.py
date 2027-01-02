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
(WORK / 'avatars').mkdir(); (WORK / 'pictures').mkdir()
shutil.copytree(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'flare', WORK / 'flare')   # 2.9.9: the painted adornments
for f in (ROOT / 'dist' / 'Magelight' / 'Oculory' / 'avatars').glob('emblem_*.png'): shutil.copy(f, WORK / 'avatars' / f.name)   # the painted emblems the page names (2.1.1: News)
Image.new('RGB', (819, 1024), (110, 80, 60)).save(WORK / 'pictures' / 'demo.jpg')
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
                                                       'invite': {'id': 3, 'from': 'Brynjolf', 'back': True, 'pop': True, 'party': ''}}))
    for i, (cat, who, text, target) in enumerate([
            ('world', 'Lydia', 'Bleak Falls done. My Thane wants a selfie.', 'chat|id=9'),
            ('world', 'Tolfdir', 'A :mudcrab: wandered into the Arcanaeum :skeever:', 'chat|id=10'),
            ('world', 'Brynjolf', 'Lad, I have a job for you.', 'chat|id=11'),
            ('world', 'Dragonborn', 'Nice one, Lydia', 'chat:you|id=12'),
            ('world', 'Lydia', 'Bleak Falls, the view', 'chat|id=13|pic=demo.jpg|pd=Lydia on the barrow steps.'),
            ('world', 'Brynjolf', 'Fine view, lass :sweetroll:', 'chat|id=14|re=13|rew=Lydia|ret=Lydia%20on%20the%20barrow%20steps.|rep=demo.jpg|rwd=Bleak%20Falls%2C%20the%20view'),
            ('world', 'Tolfdir', 'Indeed, they are curious creatures.', 'chat|id=15|re=10|rew=Tolfdir|ret=x|rep=|rwd=A%20%3Amudcrab%3A%20wandered%20into%20the%20Arcanaeum%20%3Askeever%3A%20and%20it%20would%20not%20leave%20for%20an%20hour%20no%20matter%20what%20anyone%20tried%2C%20not%20even%20Urag'),
            ('party', 'Lydia', 'My Thane, the road is long.', 'p:1|n=Moon Hunters|mine'),
            ('faction', 'Tolfdir', 'The Eye has been humming again.', 'f:college|n=College of Winterhold')]):
        pg.evaluate("a => window.cbAdd(a)", json.dumps({'id': 500 + i, 'cat': cat, 'speaker': who, 'target': target, 'text': text, 'time': now, 'old': False}))
    pg.wait_for_timeout(300)
    pg.click('.tab[data-tab="world"]'); pg.wait_for_timeout(300)
    shot(pg, '1_world.png')
    # 2.1.1: opening the box moves nothing: the input row's place is kept while closed, the header comes over the top
    where = lambda: pg.evaluate("""() => { const v = [...document.querySelectorAll('#log .msg')].filter(e => e.offsetParent); const l = v[v.length - 1];
        const r = l ? l.getBoundingClientRect() : { top: 0, bottom: 0 }, b = document.getElementById('box').getBoundingClientRect();
        return { top: Math.round(r.top), bottom: Math.round(r.bottom), boxH: Math.round(b.height), head: getComputedStyle(document.getElementById('head')).visibility }; }""")
    opened = where()
    pg.evaluate("() => window.cbBlur('')"); pg.wait_for_timeout(250)
    closed = where()
    pg.evaluate("() => window.cbFocus(JSON.stringify({}))"); pg.wait_for_timeout(250)
    if abs(opened['bottom'] - closed['bottom']) > 1 or opened['boxH'] != closed['boxH'] or closed['head'] != 'hidden' or opened['head'] != 'visible':
        errors.append('opening the box moved the lines or the box: open %r, closed %r' % (opened, closed))
    checks = pg.evaluate("""() => ({
        frame: !!document.querySelector('.msg .wav.cosw .cos-fr svg'), adorn: !!document.querySelector('.msg .wav .cos-ad svg'),
        tint: !!document.querySelector('.msg .wav.cf-frost'), name: !!document.querySelector('.msg .cn-ember'), chat: !!document.querySelector('.msg .txt.cc-parchment'),
        badge: !!document.querySelector('.msg .cbadge svg'), emoji: document.querySelectorAll('.msg .cemo').length,
        you: !!document.querySelector('.msg .wname.you.cn-aurora') })""")
    for k, v in checks.items():
        if not v: errors.append('Flare ware not drawn: ' + k)
    # 2.0.0: your avatar floats outside the box (wcPanelFloat), and a drag moves it and saves its place
    fl = pg.evaluate("""() => { const p = document.getElementById('youPanel'), b = document.getElementById('box').getBoundingClientRect(), r = p.getBoundingClientRect();
        return { outside: p.parentNode.id === 'screen', shown: r.width > 0 && r.height > 0, apart: r.left >= b.right - 1 || r.right <= b.left + 1, x: r.left + r.width / 2, y: r.top + 12 }; }""")
    if not (fl['outside'] and fl['shown'] and fl['apart']): errors.append('the floating avatar is not outside the box: %r' % fl)
    before = len(pg.evaluate("() => window.__sent"))
    pg.mouse.move(fl['x'], fl['y']); pg.mouse.down(); pg.mouse.move(fl['x'] + 60, fl['y'] + 40, steps=6); pg.mouse.up(); pg.wait_for_timeout(200)
    if not any(s.startswith('panelPos') for s in pg.evaluate("() => window.__sent")[before:]): errors.append('dragging the floating avatar saved no place')
    shot(pg, '1c_float.png')
    # 2.0.4: a reply's quote above it: the picture's thumbnail, the name, the post's words in two lines at most; a click
    # lights up the post it answers
    q = pg.evaluate("""() => { const qs = [...document.querySelectorAll('.msg .quote')].filter(e => e.offsetParent);
        const t = qs[1] && qs[1].querySelector('.qtext'), lh = t ? parseFloat(getComputedStyle(t).lineHeight) : 0;
        return { n: qs.length, thumb: !!(qs[0] && qs[0].querySelector('img.qthumb')), words: qs[0] ? qs[0].querySelector('.qtext').textContent : '',
                 emoji: qs[1] ? qs[1].querySelectorAll('.cemo, .semo, svg, img').length : 0, lines: t && lh ? Math.round(t.getBoundingClientRect().height / lh) : 0,
                 named: !!(qs[0] && qs[0].querySelector('.wname.qname')) }; }""")
    if not (q['n'] == 2 and q['thumb'] and 'Bleak Falls' in q['words'] and q['named'] and 1 <= q['lines'] <= 2):
        errors.append('the reply quotes did not draw as expected: %r' % q)
    pg.evaluate("() => { const qs = [...document.querySelectorAll('.msg .quote')].filter(e => e.offsetParent); qs[1].dispatchEvent(new MouseEvent('mousedown', { bubbles: true, button: 0 })); }")
    pg.wait_for_timeout(150)
    if not pg.evaluate("() => !!document.querySelector('.msg.hlpost[data-wid=\"10\"]')"): errors.append('a click on a quote did not light up the post it answers')
    shot(pg, '1e_quotes.png')
    # 2.0.3: the gear page's avatar sizes: the faces in the chat and your avatar grow with them
    size = lambda: pg.evaluate("() => ({ chat: Math.max(0, ...[...document.querySelectorAll('.msg .wav')].map(e => e.getBoundingClientRect().width)), you: document.querySelector('#youPanel .rail .av').getBoundingClientRect().width })")
    small = size()
    pg.evaluate("() => { const a = document.getElementById('avSize'), y = document.getElementById('youSize'); a.value = 300; a.dispatchEvent(new Event('input')); y.value = 200; y.dispatchEvent(new Event('input')); }")
    pg.wait_for_timeout(200)
    big = size()
    if not (big['chat'] > small['chat'] * 1.35 and big['you'] > small['you'] * 1.8): errors.append('the avatar size sliders did not resize the avatars: %r -> %r' % (small, big))
    shot(pg, '1d_avatars.png')
    pg.evaluate("() => { const a = document.getElementById('avSize'), y = document.getElementById('youSize'); a.value = 100; a.dispatchEvent(new Event('input')); y.value = 100; y.dispatchEvent(new Event('input')); }")
    # 2.1.1: the ring's thickness (Avatar border), its flare (Flare on the border), the News avatar's painted emblem
    pg.evaluate("a => window.cbAdd(a)", json.dumps({'id': 590, 'cat': 'world', 'speaker': 'the Network', 'target': 'news|id=40', 'text': 'Jarl Balgruuf has declared a bounty.', 'time': now, 'old': False}))
    pg.wait_for_timeout(200)
    ring = lambda: pg.evaluate("""() => ({ rw: getComputedStyle(document.documentElement).getPropertyValue('--rw').trim(), fl: document.body.classList.contains('avfl'),
        none: document.body.classList.contains('noring'), tier: !!document.querySelector('.msg .wav.afl4'),
        anim: (() => { const e = document.querySelector('.msg .wav.afl4'); return e ? getComputedStyle(e, '::before').animationName : ''; })(),
        news: (document.querySelector('.msg.wt-news .wav.net img') || {}).src || '' })""")
    r0 = ring()
    if not (r0['rw'] in ('11', '11.00') and r0['fl'] and r0['tier'] and r0['anim'] == 'avTurn' and r0['news'].endswith('avatars/emblem_news.png')):
        errors.append('avatar ring, flare or News emblem not as expected: %r' % r0)
    pg.evaluate("() => { const a = document.getElementById('avRing'); a.value = 250; a.dispatchEvent(new Event('input')); }")
    pg.wait_for_timeout(150); shot(pg, '1f_rings.png')
    r1 = ring()
    if r1['rw'] not in ('27.5', '27.50'): errors.append('Avatar border did not thicken the ring: %r' % r1)
    pg.click('#gear'); pg.wait_for_timeout(150)
    pg.evaluate("() => document.getElementById('avFlareToggle').click()"); pg.wait_for_timeout(100)
    if ring()['fl']: errors.append('Flare on the border did not turn the flare off')
    pg.evaluate("() => { document.getElementById('avFlareToggle').click(); const a = document.getElementById('avRing'); a.value = 0; a.dispatchEvent(new Event('input')); }")
    pg.wait_for_timeout(100)
    r2 = ring()
    if not (r2['none'] and not r2['fl']): errors.append('Avatar border at 0 left a ring: %r' % r2)
    pg.evaluate("() => { const a = document.getElementById('avRing'); a.value = 100; a.dispatchEvent(new Event('input')); }")
    pg.click('#gear'); pg.wait_for_timeout(150)
    if pg.evaluate("() => document.getElementById('fontSize').min") != '5': errors.append('the text size does not go down to 5')
    # a picture opened large, then a click away from the box: the picture closes, the box keeps the input (2.0.0)
    pg.click('.msg:visible .memepic'); pg.wait_for_timeout(300); shot(pg, '2b_picture.png')
    before = len(pg.evaluate("() => window.__sent"))
    pg.mouse.click(2400, 1500); pg.wait_for_timeout(200)
    after = pg.evaluate("() => window.__sent")[before:]
    if any(s.startswith('close') for s in after): errors.append('a click away from an open picture closed the box')
    if pg.evaluate("() => document.getElementById('picView').classList.contains('on')"): errors.append('a click away did not close the picture')
    pg.click('.tab[data-tab="party"]'); pg.wait_for_timeout(200); shot(pg, '3_party.png')
    pg.click('#ask button'); pg.wait_for_timeout(100)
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
    # the avatar scanner (2.0.0): the ask, a run with portraits coming in, the results; keys answer it
    pg.evaluate("a => window.cbScan(a)", json.dumps({'state': 'ask', 'total': 47}))
    pg.wait_for_timeout(150); shot(pg, '5_scan_ask.png')
    pg.keyboard.press('y')
    pg.evaluate("a => window.cbScan(a)", json.dumps({'state': 'run', 'total': 47, 'done': 3, 'ok': 2, 'fail': 1, 'working': ['Vilkas', 'Farkas'],
        'rows': [{'name': 'Lydia', 'state': 'ok', 'avatar': 'avatars/lydia.png'}, {'name': 'Tolfdir', 'state': 'ok', 'avatar': 'avatars/tolfdir.png'},
                 {'name': 'Whiterun Guard', 'state': 'fail', 'why': 'its 3D never loaded'}]}))
    pg.wait_for_timeout(300); shot(pg, '6_scan_run.png')
    # 2.1.1: a long list (it scrolls) keeps every circle inside its row, and the circles line up in one column
    many = [{'name': 'Person %d' % i, 'state': 'ok', 'avatar': 'avatars/lydia.png'} for i in range(30)]
    pg.evaluate("a => window.cbScan(a)", json.dumps({'state': 'run', 'total': 474, 'done': 30, 'ok': 30, 'fail': 0,
        'working': ['Ysolda', 'Adrianne Avenicci', 'Belethor'], 'rows': many + [{'name': 'Whiterun Guard', 'state': 'fail', 'why': 'its 3D never loaded'}]}))
    pg.wait_for_timeout(300); shot(pg, '6b_scan_long.png')
    geo = pg.evaluate("""() => [...document.querySelectorAll('#scanBox .row')].map(r => {
        const c = r.querySelector('img, .ph').getBoundingClientRect(), b = r.getBoundingClientRect();
        return [b.top, b.bottom, c.top, c.bottom, Math.round(c.left)]; })""")
    if any(c_top < r_top - 0.5 or c_bot > r_bot + 0.5 for r_top, r_bot, c_top, c_bot, _ in geo): errors.append('a scanner circle spills out of its row')
    if len({g[4] for g in geo}) != 1: errors.append('the scanner circles are not in one column (%s)' % sorted({g[4] for g in geo}))
    pg.evaluate("a => window.cbScan(a)", json.dumps({'state': 'done', 'total': 47, 'done': 47, 'ok': 44, 'fail': 3, 'rows': [{'name': 'Lydia', 'state': 'ok', 'avatar': 'avatars/lydia.png'}]}))
    pg.wait_for_timeout(150); shot(pg, '7_scan_done.png')
    pg.keyboard.press('Enter')
    if pg.evaluate("() => document.getElementById('scanBox').className") == 'on': errors.append('the scanner window stayed open after OK')
    # 2.0.8: the swap waits for the page: the typing view says when the open box is drawn, a covered feed hides
    # everything, and an uncovered feed says when it has drawn again
    if 'painted\x1fopen' not in pg.evaluate("() => window.__sent"): errors.append('the typing view never said the open box was drawn')
    pg.evaluate("() => window.cbCover('1')"); pg.wait_for_timeout(100)
    if pg.evaluate("() => getComputedStyle(document.getElementById('box')).visibility") != 'hidden': errors.append('a covered feed still shows the box')
    before = len(pg.evaluate("() => window.__sent"))
    pg.evaluate("() => window.cbCover('0')"); pg.wait_for_timeout(200)
    if pg.evaluate("() => getComputedStyle(document.getElementById('box')).visibility") == 'hidden': errors.append('an uncovered feed still hides the box')
    if 'painted\x1fidle' not in pg.evaluate("() => window.__sent")[before:]: errors.append('the uncovered feed never said it had drawn again')
    # 2.3.0: Trade has a tab of its own: World leaves its posts out (yours stay), and each channel keeps its own last lines
    pg.evaluate("a => window.cbWorld(a)", json.dumps({'enabled': True, 'roster': [], 'trade': {'on': True, 'inWorld': False}, 'history': 100, 'you': {'name': 'Dragonborn'}}))
    pg.evaluate("a => window.cbMany(a)", json.dumps({'messages': [{'id': 9000 + i, 'cat': 'world', 'speaker': 'Ysolda' if i % 2 else 'Hulda', 'text': 'WTS thing %d' % i, 'target': ('trade%s|id=%d' % (':you' if i == 3 else '', 9000 + i)), 'time': now} for i in range(8)]
        + [{'id': 9100 + i, 'cat': 'world', 'speaker': 'Farkas', 'text': 'talk %d' % i, 'target': 'chat|id=%d' % (9100 + i), 'time': now} for i in range(140)]}))
    seen = """() => { const r = {trade: 0, talk: 0}; document.querySelectorAll('#log .msg').forEach(e => { if (e.style.display !== 'none') r[e.classList.contains('wt-trade') ? 'trade' : 'talk']++; }); return r; }"""
    pg.evaluate("() => document.querySelector('.tab[data-tab=world]').click()"); pg.wait_for_timeout(100)
    w = pg.evaluate(seen)
    if w['trade'] != 1 or not 90 <= w['talk'] <= 120: errors.append('World shows %s' % w)
    pg.evaluate("() => document.querySelector('.tab[data-tab=trade]').click()"); pg.wait_for_timeout(100)
    w = pg.evaluate(seen); shot(pg, '8_trade.png')
    if w['trade'] != 8 or w['talk']: errors.append('Trade shows %s' % w)
    if 'Trade' not in pg.evaluate("() => document.getElementById('input').placeholder"): errors.append('the Trade tab does not write to Trade')
    def inside(): return pg.evaluate("""() => { const h = document.getElementById('head').getBoundingClientRect(); return [...document.querySelectorAll('#head .tab, #head .icon')].filter(e => e.offsetParent).every(e => { const r = e.getBoundingClientRect(); return r.right <= h.right + 1 && r.left >= h.left - 1 && r.width > 14 && e.scrollWidth <= e.clientWidth + 1; }); }""")
    if not inside(): errors.append('the header spills out of the box with five tabs')
    pg.evaluate("a => window.cbInit(a)", json.dumps({'settings': {'fmr': {'enabled': True}, 'tab': 'trade'}, 'fmr': True, 'messages': [], 'player': 'Dragonborn', 'world': True, 'trade': {'on': True}, 'role': 'input', 'open': True}))
    pg.wait_for_timeout(150); shot(pg, '9_tabs.png')
    if not inside(): errors.append('the header spills out of the box with seven tabs')
    pg.evaluate("() => { const h = document.getElementById('histLines'); h.value = 250; h.dispatchEvent(new Event('change')); }")
    if 'history\x1f250' not in pg.evaluate("() => window.__sent"): errors.append('the history slider told nobody')
    pg.evaluate("a => window.cbWorld(a)", json.dumps({'enabled': True, 'roster': [], 'trade': {'on': False}, 'you': {'name': 'Dragonborn'}}))
    if pg.evaluate("() => document.querySelector('.tab[data-tab=trade]').offsetParent !== null"): errors.append('the Trade tab shows with the channel off')
    sent = pg.evaluate("() => window.__sent")
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
cmds = [s.split('\x1f')[0] for s in sent]
problems = list(errors)
for want in ('party', 'faction', 'partycmd', 'partyAnswer', 'scanAnswer', 'scanClose', 'painted'):
    if want not in cmds: problems.append('never sent ' + want)
if 'scanAnswer\x1fyes' not in sent: problems.append('Y did not answer the scanner with yes')
print('\n'.join(problems) if problems else 'chatbox page: World, party and faction lines and Flare wares drew, %d commands sent' % len(sent))
sys.exit(1 if problems else 0)
