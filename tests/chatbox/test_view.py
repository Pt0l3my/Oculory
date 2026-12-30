"""The browser's picture view (2.7.2): the whole picture at first, whatever its shape; closer with a click, the buttons or
Ctrl and the wheel; then it scrolls and can be dragged; and it stays as it is when the page is drawn anew.

Run from the repository: python3 tests/chatbox/test_view.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-view-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'browser.html', WORK / 'browser.html')
def picture(name, w, h):
    im = Image.new('RGB', (w, h), '#3a5a72'); d = ImageDraw.Draw(im)
    for i in range(0, h, 100): d.rectangle((0, i, w, i + 48), fill='#6d8a4a' if i // 100 % 2 else '#a8763a'); d.text((10, i + 10), str(i), fill='white')
    d.rectangle((0, 0, w - 1, h - 1), outline='#ff2020', width=8)
    im.save(WORK / name, quality=80)
picture('tall.jpg', 1638, 2048); picture('wide.jpg', 2560, 1080); picture('long.jpg', 500, 3000); picture('little.jpg', 200, 160)
problems = []
def want(ok, what):
    if not ok: problems.append(what)
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1500, 'height': 820})
    pg.on('pageerror', lambda e: problems.append(str(e)))
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'browser.html').as_uri()); pg.wait_for_timeout(300)
    call = lambda f, d: (pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]), pg.wait_for_timeout(180))
    def shot(name):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, name + '.png'))
    now = 1700000000000
    lines = [dict(id=5, cat='world', speaker='Ysolda', text='Look at this!', target='chat|id=5|pic=tall.jpg', time=now),
             dict(id=6, cat='world', speaker='Hulda', text='And this', target='chat|id=6|pic=wide.jpg', time=now), dict(id=7, cat='world', speaker='Hod', text='Long', target='chat|id=7|pic=long.jpg', time=now),
             dict(id=8, cat='world', speaker='Belethor', text='Small', target='chat|id=8|pic=little.jpg', time=now)]
    call('obInit', dict(player='Dragonborn', world=True, sn=True, history=100, backlog=lines, time=now))
    call('obShow', dict(people=[dict(name=n, role='', group='local', renown=2, flare=1) for n in ('Ysolda', 'Hulda', 'Hod', 'Belethor')], world=True))
    call('obGo', {'at': 'tab:world'})
    go = lambda v: (pg.evaluate("v => { const x = document.createElement('i'); x.dataset.go = v; document.querySelector('#page .view.on').appendChild(x); x.click(); x.remove(); }", v), pg.wait_for_timeout(250))
    pg.evaluate("""() => { document.querySelectorAll('img').forEach(i => 0); }""")
    base = pg.evaluate("() => { const i = document.querySelector('#page .view.on img.pic'); return i ? i.getAttribute('src') : ''; }")
    want(base.endswith('.jpg'), 'no pictures in World chat: ' + base)
    if '/' in base:   # where the page looks for pictures
        d = WORK / pathlib.PurePosixPath(base).parent; d.mkdir(parents=True, exist_ok=True)
        for f in WORK.glob('*.jpg'): shutil.copy(f, d / f.name)
    def at():
        return pg.evaluate("""() => { const im = document.querySelector('.lb.on .im'), i = im.querySelector('img'), p = im.querySelector('.pan'), a = im.getBoundingClientRect(), r = i.getBoundingClientRect();
          return { W: a.width, H: a.height, x: r.left - a.left, y: r.top - a.top, w: r.width, h: r.height, nw: i.naturalWidth, nh: i.naturalHeight, sx: p.scrollLeft, sy: p.scrollTop, big: p.classList.contains('big'), mx: p.scrollWidth - p.clientWidth, my: p.scrollHeight - p.clientHeight, L: a.left, T: a.top }; }""")
    for post, name in ((5, 'tall'), (6, 'wide'), (7, 'long'), (8, 'little')):
        go(f'lb:{post}:0'); pg.wait_for_timeout(200); a = at(); shot(f'1_{name}')
        want(a['nw'] > 0, name + ': not drawn')
        want(a['x'] >= 0 and a['y'] >= 0 and a['x'] + a['w'] <= a['W'] + 1 and a['y'] + a['h'] <= a['H'] + 1, f'{name}: cut off {a}')
        want(abs(a['w'] / a['h'] - a['nw'] / a['nh']) < 0.02, f'{name}: out of shape')
        want(not a['big'] and max(a['w'] / a['W'], a['h'] / a['H']) > (0.9 if name != 'little' else 0.2), f'{name}: too small {a}')
        want(abs((a['x'] * 2 + a['w']) - a['W']) < 3 and abs((a['y'] * 2 + a['h']) - a['H']) < 3, f'{name}: not in the middle')
        pg.click('.lb.on [data-act="lbclose"]'); pg.wait_for_timeout(60)
    go('lb:5:0'); a = at()
    pg.mouse.click(a['L'] + a['W'] / 2, a['T'] + a['H'] * 0.3); pg.wait_for_timeout(80); c = at(); shot('2_closer')
    want(c['w'] > a['w'] * 1.5 and c['big'] and c['my'] > 100, f'a click brings it closer {c}')
    before, after = (a['H'] * 0.3 - a['y']) / a['h'], (a['H'] * 0.3 - c['y']) / c['h']
    want(abs(before - after) < 0.02, f'the spot clicked stays where it is: {before:.3f} {after:.3f}')
    pg.mouse.move(a['L'] + a['W'] / 2, a['T'] + a['H'] / 2); pg.mouse.wheel(0, 200); pg.wait_for_timeout(200); w = at()
    want(w['sy'] > c['sy'] + 50, f'the wheel scrolls it: {c["sy"]} {w["sy"]}')
    pg.mouse.wheel(0, 5000); pg.wait_for_timeout(250); w = at()
    want(abs(w['y'] + w['h'] + 16 - w['H']) < 4, f'down to its end {w}')
    pg.mouse.down(); pg.mouse.move(a['L'] + a['W'] / 2, a['T'] + a['H'] / 2 + 150, steps=5); pg.mouse.up(); pg.wait_for_timeout(80); g = at()
    want(abs(w['sy'] - g['sy'] - 150) < 4 and g['w'] == w['w'], f'dragged {w["sy"]} {g["sy"]}, and not a click')
    pg.evaluate("a => window.cbAdd(a)", json.dumps(dict(id=9, cat='world', speaker='Hod', text='Meanwhile', target='chat|id=9', time=now))); pg.wait_for_timeout(500); k = at()
    want(abs(k['sy'] - g['sy']) < 2 and k['w'] == g['w'], f'a new post leaves it as it is {g} {k}')
    pg.click('.lb.on [data-act="lbzoom"][data-a="1"]'); pg.wait_for_timeout(60); want(at()['w'] > k['w'] * 1.2, 'the + button')
    for _ in range(20): pg.click('.lb.on [data-act="lbzoom"][data-a="1"]')
    want(at()['w'] < a['nw'] * 4.2, 'no end to it')
    pg.click('.lb.on [data-act="lbzoom"][data-a="0"]'); pg.wait_for_timeout(60); want(abs(at()['h'] - a['h']) < 2, 'the whole again')
    pg.keyboard.down('Control'); pg.mouse.move(a['L'] + 300, a['T'] + 300); pg.mouse.wheel(0, -100); pg.keyboard.up('Control'); pg.wait_for_timeout(80); want(at()['w'] > a['w'] * 1.2, 'Ctrl and the wheel')
    pg.keyboard.press('Escape'); pg.wait_for_timeout(80)
    want(pg.locator('.lb.on').count() == 0 and not any('close' == s.split('\x1f')[0] for s in pg.evaluate('() => window.__sent')), 'Escape closes the picture first')
    go('lb:5:0'); want(not at()['big'], 'opened again: the whole')
    pg.evaluate("() => { document.querySelector('#win').style.setProperty('--w', '700px'); window.dispatchEvent(new Event('resize')); }"); pg.wait_for_timeout(200); n = at(); shot('3_slim')
    want(n['y'] >= 0 and n['y'] + n['h'] <= n['H'] + 1 and n['x'] + n['w'] <= n['W'] + 1, f'a slim window: cut off {n}')
    want(pg.evaluate("() => { const a = document.querySelector('.lb.on aside').getBoundingClientRect(); return a.width > 300 && a.height > 80; }"), 'a slim window: the words under it')
    b.close()
print('PROBLEMS:' if problems else 'the picture view: all right')
for x in problems: print(' -', x)
sys.exit(1 if problems else 0)
