"""Where people are (2.3.0): the card on a face or name and your own avatar's card in the chatbox (index.html), the line on a
SkyBook page (browser.html), and choosing who sees yours on both.

Run from the repository: python3 tests/chatbox/test_places.py [--shots DIR]
Needs: pip install playwright; playwright install chromium.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-places-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
now = int(time.time() * 1000)
AT = {'Hulda': {'share': 'public', 'place': 'The Bannered Mare, Whiterun'}, 'Lydia': {'share': 'private', 'place': ''}, 'Farkas': {'share': 'friends', 'place': ''}, 'Ysolda': {'share': 'friends', 'place': 'Riverwood'}}
SAY = {'Hulda': 'The Bannered Mare, Whiterun', 'Lydia': 'Keeps to themselves where they are', 'Farkas': 'Shows friends where they are', 'Ysolda': 'Riverwood'}
ROSTER = [{'name': n, 'role': 'Townsfolk', 'group': 'local', 'at': a} for n, a in AT.items()] + [{'name': 'Stendarr', 'role': 'god of mercy', 'group': 'divine'}]
LINES = [dict(id=i + 1, cat='world', speaker=n, text='A fine day.', target='chat|id=%d' % (i + 11), time=now) for i, n in enumerate([*AT, 'Stendarr'])]
problems = []
def want(ok, what):
    if not ok: problems.append(what)
with sync_playwright() as p:
    b = p.chromium.launch()
    def page(name, size):
        pg = b.new_page(viewport=size); pg.on('pageerror', lambda e: problems.append(name + ': ' + str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}"); pg.goto((WORK / name).as_uri()); pg.wait_for_timeout(400); return pg
    def call(pg, f, d): pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]); pg.wait_for_timeout(150)
    def sent(pg, cmd): return [s.split('\x1f', 1)[1] for s in pg.evaluate("() => window.__sent") if s.startswith(cmd + '\x1f')]
    def shot(pg, n):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, n + '.png'))
    pg = page('index.html', {'width': 1920, 'height': 1080})
    call(pg, 'cbInit', dict(settings={'tab': 'world', 'layout': {'x': 0.02, 'y': 0.4, 'w': 0.28, 'h': 0.5}}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input', open=True, history=300))
    pg.evaluate("() => window.cbFocus('{}')")
    you = {'name': 'Dragonborn', 'flare': 3, 'at': {'share': 'friends', 'place': 'Riften'}}
    call(pg, 'cbWorld', dict(enabled=True, roster=ROSTER, you=you, panel={'show': True, 'float': True, 'pos': {'x': 0.6, 'y': 0.4}})); call(pg, 'cbMany', {'messages': LINES})
    for n, words in SAY.items():
        pg.mouse.move(1500, 100); pg.wait_for_timeout(80); pg.locator('#log .wav[data-name="%s"]' % n).first.hover(); pg.wait_for_timeout(500)
        t = pg.inner_text('#nameCard'); want(n in t and words in t, 'the card on %s\'s face says %r' % (n, t)); shot(pg, 'card_' + n)
    pg.mouse.move(1500, 100); pg.locator('#log .wav[data-name="Stendarr"]').hover(); pg.wait_for_timeout(500)
    want(pg.locator('#nameCard .pplace').count() == 0, 'a god is somewhere')
    pg.locator('#youPanel .av').first.hover(); pg.wait_for_timeout(500)
    want('Riften' in pg.inner_text('#youCard') and pg.inner_text('#youCard .pshare .on') == 'Friends', 'your card says ' + pg.inner_text('#youCard')); shot(pg, 'you')
    pg.locator('#youCard .pshare button', has_text='Nobody').click(); want(sent(pg, 'place') == ['private'] and pg.inner_text('#youCard .pshare .on') == 'Nobody', 'your choice: %s' % sent(pg, 'place'))
    call(pg, 'cbYou', dict(you, at={'share': 'public', 'place': 'Riften'})); want(pg.inner_text('#youCard .pshare .on') == 'Everyone', 'the menu\'s choice does not reach your card')
    pb = page('browser.html', {'width': 1500, 'height': 950})
    call(pb, 'obInit', dict(player='Dragonborn', world=True, sn=True, backlog=LINES)); call(pb, 'obShow', dict(people=[], world=True)); call(pb, 'cbWorld', dict(enabled=True, roster=ROSTER, you=you))
    for n, words in SAY.items():
        call(pb, 'obGo', {'at': 'p:' + n}); call(pb, 'obProfile', dict(name=n, posts=[], role='Townsfolk', at=AT[n])); pb.wait_for_timeout(200)
        want(words in pb.inner_text('.view.on .plc') and pb.locator('.view.on .plc button').count() == 0, n + '\'s page says ' + pb.inner_text('.view.on .plc'))
    shot(pb, 'page')
    call(pb, 'obGo', {'at': 'book:@you'}); call(pb, 'obProfile', dict(name='Dragonborn', posts=[], you=you, at=you['at'])); pb.wait_for_timeout(200); shot(pb, 'page_you')
    want('Riften' in pb.inner_text('.view.on .plc') and pb.inner_text('.view.on .plc .on') == 'Friends', 'your page says ' + pb.inner_text('.view.on .plc'))
    pb.locator('.view.on .plc button', has_text='Everyone').click(); want(sent(pb, 'place') == ['public'], 'your page sent %s' % sent(pb, 'place'))
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
print('\n'.join(problems) if problems else 'where people are: cards, pages and your own choice')
sys.exit(1 if problems else 0)
