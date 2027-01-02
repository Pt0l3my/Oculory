"""The chatbox's sizes (2.7.1): the line you type in is the last row of the chat, under the posts; UI size and Input bar size each
have a slider of their own and leave the posts' text alone; the place of the line from before 2.7.1 is carried over.

Run from the repository: python3 tests/chatbox/test_sizes.py [--shots DIR]
Needs: pip install playwright; playwright install chromium."""
import json, os, pathlib, shutil, sys, tempfile
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
SHOTS = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else ''
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-sizes-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html', WORK / 'index.html')
problems, errors = [], []


def want(ok, what):
    if not ok: problems.append(what)


with sync_playwright() as p:
    b = p.chromium.launch()

    def page(settings, size=(1920, 1080)):
        pg = b.new_page(viewport={'width': size[0], 'height': size[1]})
        pg.on('pageerror', lambda e: errors.append(str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
        pg.goto((WORK / 'index.html').as_uri()); pg.wait_for_timeout(400)
        call = lambda f, d: (pg.evaluate("([f, a]) => window[f](a)", [f, json.dumps(d)]), pg.wait_for_timeout(80))
        call('cbInit', dict(settings=settings, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='single'))
        call('cbWorld', dict(enabled=True, on=True, roster=[dict(name='Lydia', role='housecarl', group='follower'), dict(name='Ysolda', role='trader', group='notable')], reactions=True, panel={'show': True}))
        for i in range(24): call('cbAdd', dict(id=900 + i, cat='world', speaker='Lydia' if i % 2 else 'Ysolda', target='chat|id=%d' % (900 + i), text='post number %d, about nothing in particular' % i, time=1))
        pg.evaluate("() => window.cbFocus('{}')"); pg.wait_for_timeout(200)
        return pg, call

    box = lambda pg, s: pg.evaluate("s => { const r = document.querySelector(s).getBoundingClientRect(); return [r.left, r.top, r.right, r.bottom, r.width, r.height]; }", s)
    size = lambda pg, s: pg.evaluate("s => parseFloat(getComputedStyle(document.querySelector(s)).fontSize)", s)
    tabs = lambda pg: size(pg, '.tab') / (1.05 if pg.evaluate("() => document.getElementById('head').classList.contains('tight')") else 1)   # (a full header closes its tabs up, in letters of 10.5 for 10)
    apart = lambda pg: pg.evaluate("() => document.body.classList.contains('tbapart')")

    def slide(pg, i, v):
        pg.evaluate("([i, v]) => { const e = document.getElementById(i); e.value = v; e.dispatchEvent(new Event('input')); e.dispatchEvent(new Event('change')); }", [i, v]); pg.wait_for_timeout(1150)   # (2.8.3: taken a second after the slider is let go)

    for res in ((1920, 1080), (3840, 2160), (1280, 720)):
        pg, call = page({'layout': {'x': .05, 'y': .3, 'w': .35, 'h': .5}}, res)
        at = '%dx%d: ' % res
        log, row, bx = box(pg, '#log'), box(pg, '#inputRow'), box(pg, '#box')
        want(not apart(pg) and log[3] <= row[1] + 1 and row[3] <= bx[3] + 1 and abs(row[0] - log[0]) < 12 * res[1] / 1080 + 2, at + 'the line is not the last row of the chat: %r %r' % (log, row))
        last = pg.evaluate("() => { const m = [...document.querySelectorAll('#log .msg')].filter(e => e.offsetHeight).pop().getBoundingClientRect(); return m.bottom; }")
        want(last <= row[1] + 1, at + 'the newest post runs under the line: %r %r' % (last, row))
        want(res[1] < 1000 or abs(row[5] / (40 * res[1] / 1080) - .6) < .12,   # (its letters are never under 11 px)
             at + 'it does not begin at 60 %%: %r' % row[5])
        text, tab, high = size(pg, '#log .msg .txt'), tabs(pg), row[5]
        slide(pg, 'uiSize', 140)
        want(abs(tabs(pg) / tab - 1.4) < .03, at + 'UI size leaves the tabs: %r' % tabs(pg)); want(abs(size(pg, '#log .msg .txt') - text) < .2, at + "UI size changes the posts' text"); want(abs(box(pg, '#inputRow')[5] - high) < 1.5, at + 'UI size changes the line')
        slide(pg, 'barSize', 100)
        want(box(pg, '#inputRow')[5] > high * (1.2 if res[1] < 1000 else 1.5) and abs(tabs(pg) / tab - 1.4) < .03 and abs(size(pg, '#log .msg .txt') - text) < .2, at + 'Input bar size: %r from %r' % (box(pg, '#inputRow')[5], high))
        bx = box(pg, '#box'); row = box(pg, '#inputRow'); want(row[3] <= bx[3] + 1 and row[2] <= bx[2] + 1 and box(pg, '#log')[3] <= row[1] + 1, at + 'at 100 % the line leaves the window')
        pg.wait_for_timeout(500)
        saved = [json.loads(s.split('\x1f', 1)[1]) for s in pg.evaluate("() => window.__sent") if s.startswith('settings\x1f')]
        want(saved and saved[-1]['style'].get('uiSize') == 140 and saved[-1]['typeBox'].get('size') == 100, at + 'the sizes are not saved: %r' % (saved[-1:] and (saved[-1]['style'], saved[-1].get('typeBox')),))
        if SHOTS: os.makedirs(SHOTS, exist_ok=True); pg.screenshot(path=os.path.join(SHOTS, 'sizes_%d.png' % res[1]))
        pg.close()

    # the smallest window still shows a post over the line
    pg, call = page({'layout': {'x': .1, 'y': .1, 'w': .01, 'h': .01}})
    log = box(pg, '#log'); want(log[5] > 100, 'the least window leaves no room for a post: %r' % log); pg.close()

    # what was set before 2.7.1: never dragged or at the bottom edge: under the posts now; a place of its own is kept
    for t, own in (({}, False), ({'apart': True, 'dock': 'bottom'}, False), ({'apart': True, 'dock': 'top'}, True), ({'apart': True, 'dock': '', 'x': .3, 'y': .7, 'w': .3}, True), ({'apart': False}, False)):
        pg, call = page({'typeBox': t}); want(apart(pg) is own, 'from before, %r: on its own %r' % (t, apart(pg))); pg.close()
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
for x in problems: print('PROBLEM', x)
for x in errors: print('ERROR', x)
print('sizes: the line under the posts, UI size and input bar size work' if not problems and not errors else '%d problems, %d errors' % (len(problems), len(errors)))
sys.exit(bool(problems or errors))
