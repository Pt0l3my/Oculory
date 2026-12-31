"""A picture opened from the chatbox (2.8.0): it has the whole screen, whole at first, closer with the wheel and a click,
moved by dragging; the lists show small copies, and one that has none is shown itself; and all of it with the game's own
mouse, too (the page draws the pointer then).

Run from the repository: python3 tests/chatbox/test_fullview.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
"""
import json, os, pathlib, shutil, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-fullview-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html', WORK / 'index.html')
(WORK / 'pictures' / 'small').mkdir(parents=True); (WORK / 'pictures' / 'fresh').mkdir()
def picture(path, w, h, color='#3a5a72'):
    im = Image.new('RGB', (w, h), color); d = ImageDraw.Draw(im)
    for i in range(0, h, 100): d.rectangle((0, i, w, i + 48), fill='#6d8a4a' if i // 100 % 2 else '#a8763a')
    d.rectangle((0, 0, w - 1, h - 1), outline='#ff2020', width=6); im.save(WORK / 'pictures' / path, quality=80)
picture('photo_hulda_1.jpg', 3840, 1620); picture('small/photo_hulda_1.jpg', 900, 380, '#222222')
picture('fresh/1_photo_hulda_1.jpg', 3840, 1620, '#5a3a72'); picture('selfie_hod_2.jpg', 1638, 2048); picture('meme_1.png', 640, 640)   # an old one without a small copy, and a meme
problems = []
def want(ok, what):
    if not ok: problems.append(what)
now = int(time.time() * 1000)
LINES = [dict(id=1, cat='world', speaker='Hulda', text='The view from up here', target='chat|id=11|pic=photo_hulda_1.jpg|pd=The plains below Whiterun, late in the day.', time=now), dict(id=2, cat='world', speaker='Hod', text='Me', target='chat|id=12|pic=selfie_hod_2.jpg|pd=Hod, squinting.', time=now),
         dict(id=3, cat='world', speaker='Sven', text='', target='chat|id=13|pic=meme_1.png|cap=WHEN THE MEAD IS GONE|pd=A sad bard.', time=now)]
with sync_playwright() as p:
    b = p.chromium.launch()
    for W, H in ((1920, 1080), (2560, 1080), (900, 1400)):
        pg = b.new_page(viewport={'width': W, 'height': H}); pg.on('pageerror', lambda e: problems.append(str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}"); pg.goto((WORK / 'index.html').as_uri()); pg.wait_for_timeout(300)
        call = lambda f, d: (pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]), pg.wait_for_timeout(120))
        def shot(n):
            if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, '%d_%s.png' % (W, n)))
        call('cbInit', dict(settings={'tab': 'world', 'layout': {'x': 0.02, 'y': 0.2, 'w': 0.28, 'h': 0.6}}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input', open=True, history=300, names=[]))
        pg.evaluate("() => window.cbFocus('{}')"); call('cbWorld', dict(enabled=True, roster=[{'name': n, 'role': '', 'group': 'local'} for n in ('Hulda', 'Hod', 'Sven')], you={'name': 'Dragonborn', 'flare': 3})); call('cbMany', {'messages': LINES}); pg.wait_for_timeout(300)
        srcs = pg.evaluate("() => [...document.querySelectorAll('#log .memepic img')].map(i => i.getAttribute('src'))")
        want(srcs == ['pictures/small/photo_hulda_1.jpg', 'pictures/selfie_hod_2.jpg', 'pictures/meme_1.png'], 'the chat shows %s' % srcs)
        call('cbPicNew', {'photo_hulda_1.jpg': '1_photo_hulda_1.jpg'}); s = pg.evaluate("() => document.querySelector('#log .memepic img').getAttribute('src')"); want('fresh/1_photo_hulda_1.jpg' in s or 'small/1_photo' in s, 'a picture written over is shown as %s' % s)
        pg.wait_for_timeout(200); s = pg.evaluate("() => document.querySelector('#log .memepic img').naturalWidth"); want(s == 3840, 'no small copy of the new one: it is shown itself: %s' % s)
        def at(): return pg.evaluate("""() => { const v = document.getElementById('picView'), f = v.querySelector('.memepic.big').getBoundingClientRect(), a = v.querySelector('.pvpan').getBoundingClientRect(), s = v.querySelector('.picside').getBoundingClientRect(), i = v.querySelector('.memepic.big img');
            return { x: f.left, y: f.top, w: f.width, h: f.height, aw: a.width, ah: a.height, sx: s.left, sy: s.top, src: i.getAttribute('src'), nw: i.naturalWidth, nh: i.naturalHeight }; }""")
        shown = lambda: pg.evaluate("() => document.getElementById('picView').classList.contains('on')")
        pg.evaluate("() => { const l = document.getElementById('log'); l.scrollTop = l.scrollHeight; }")
        def openit(k): pg.locator('#log .memepic').nth(k).scroll_into_view_if_needed(); pg.locator('#log .memepic').nth(k).dispatch_event('mousedown', {'button': 0}); pg.wait_for_timeout(250)
        openit(1); a = at(); shot('selfie')
        want(shown() and a['src'] == 'pictures/selfie_hod_2.jpg' and a['nw'] == 1638, 'opened: %s' % a)
        want(a['x'] >= 0 and a['y'] >= 0 and a['x'] + a['w'] <= a['aw'] + 1 and a['y'] + a['h'] <= a['ah'] + 1 and max(a['w'] / a['aw'], a['h'] / a['ah']) > 0.93, 'not whole and large at first (%dx%d): %s' % (W, H, a))
        want(abs(a['w'] / a['h'] - a['nw'] / a['nh']) < 0.01, 'out of shape: %s' % a)
        want(a['sy'] > a['h'] * 0.8 if W < H else a['sx'] >= a['aw'] - 1, 'the words are not beside it: %s' % a)
        # the wheel: closer at the pointer; dragged; whole again with a click
        cx, cy = a['x'] + a['w'] * 0.7, a['y'] + a['h'] * 0.3; pg.mouse.move(cx, cy)
        for _ in range(4): pg.mouse.wheel(0, -100)
        pg.wait_for_timeout(60); c = at(); want(c['w'] > a['w'] * 2.2, 'the wheel does not bring it closer: %s' % c)
        want(abs((cx - c['x']) / c['w'] - 0.7) < 0.1 or c['w'] < c['aw'], 'the spot under the pointer moves away: %s' % ((cx - c['x']) / c['w']))
        pg.mouse.down(); pg.mouse.move(cx - 60, cy + 45, steps=5); pg.mouse.up(); d = at(); want(abs(d['y'] - c['y'] - 45) < 3 and shown() and abs(d['w'] - c['w']) < 2, 'dragging: %s, then %s' % (c, d))
        pg.mouse.click(cx, cy); pg.wait_for_timeout(60); want(abs(at()['w'] - a['w']) < 2, 'a click does not show it whole again'); pg.mouse.click(cx, cy); pg.wait_for_timeout(60); want(at()['w'] > a['w'] * 1.5, 'a click does not bring it closer'); shot('near')
        want(not any(x.startswith('close') for x in pg.evaluate("() => window.__sent")), 'the box closed under it')
        pg.keyboard.press('Escape'); pg.wait_for_timeout(80); want(not shown() and pg.evaluate("() => document.body.classList.contains('open')"), 'Escape closes the picture alone')
        openit(2); shot('meme'); want('WHEN THE MEAD IS GONE' in pg.inner_text('#picView') and at()['src'] == 'pictures/meme_1.png', 'the caption: ' + pg.inner_text('#picView'))
        pg.fill('#picComment', 'Poor Sven'); pg.press('#picComment', 'Enter'); want(json.loads(pg.evaluate("() => window.__sent").pop().split('\x1f', 1)[1]) == {'type': 'chat', 'text': 'Poor Sven', 're': 13} and not shown(), 'a comment: %s' % pg.evaluate("() => window.__sent")[-1:])
        openit(0); a = at(); want(a['src'].endswith('photo_hulda_1.jpg') and 'small' not in a['src'], 'the picture itself is opened: %s' % a['src']); shot('photo')
        pg.mouse.click(a['aw'] / 2, a['y'] / 2 if a['y'] > 24 else 4); pg.wait_for_timeout(80); want(not shown(), 'a click beside it closes it: %s' % a)
        # a reaction from the view: its panel is over the picture
        openit(1); pg.locator('#picView .rxadd').click(); pg.wait_for_timeout(80); r = pg.evaluate("() => { const e = document.getElementById('rxPick'), r = e.getBoundingClientRect(), t = document.elementFromPoint(r.left + r.width / 2, r.top + 8); return { on: r.width > 20, top: e.contains(t) }; }"); want(r == {'on': True, 'top': True}, 'the reactions: %s' % r); shot('react')
        pg.keyboard.press('Escape'); pg.keyboard.press('Escape'); pg.wait_for_timeout(60)
        # typed and pointed at in the game: the page's own pointer
        pg.evaluate("() => { window.cbBlur(''); window.cbType('{}'); }"); pg.wait_for_timeout(60); openit(1); a = at(); keys = lambda l: (pg.evaluate("l => window.cbKeys(JSON.stringify(l))", l), pg.wait_for_timeout(50))
        px, py = (a['x'] + a['w'] / 2) / (W - 1), (a['y'] + a['h'] / 2) / (H - 1)
        keys([dict(t='pos', x=px, y=py)]); keys([dict(t='wh', d=-1), dict(t='wh', d=-1)]); c = at(); want(c['w'] > a['w'] * 1.4, 'the game\'s wheel: %s' % c)
        keys([dict(t='md', b=0, x=px, y=py)]); keys([dict(t='pos', x=px, y=py + 0.05)]); keys([dict(t='mu', b=0, x=px, y=py + 0.05)]); d = at(); want(abs(d['y'] - c['y']) > 10 and shown(), 'dragged in the game: %s, %s' % (c, d))
        keys([dict(t='key', k='Escape')]); want(not shown(), 'Escape in the game')
        pg.close()
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
print('\n'.join(problems) if problems else 'a picture from the chatbox: the whole screen, closer, dragged, commented on')
sys.exit(1 if problems else 0)
