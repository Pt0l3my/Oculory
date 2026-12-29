"""The Lexicon quoted in chat (2.3.0): the blue words in the chatbox (index.html) and on Oculory's pages (browser.html), and
the window they open: its text, its links, the button to the entry's page, closing it by button, beside it and with Escape.

Run from the repository: python3 tests/chatbox/test_lexicon.py [--shots DIR]
Needs: pip install playwright; playwright install chromium.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-lexicon-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
LEX = json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'lexicon.json').read_text(encoding='utf-8'))
entry = lambda i: next(({k: e[k] for k in ('id', 'title', 'chapter', 'text', 'notes') if k in e} for e in LEX['entries'] if e['id'] == i), {'id': i})
now = int(time.time() * 1000)
LINES = [dict(id=1, cat='world', speaker='Nazeem', text='Do you get to the Cloud District very often?', target='chat|id=11', time=now),
         dict(id=2, cat='world', speaker='Stendarr', text='Mercy, Nazeem, though what the rules say on repetition is plain. Nine times today.', target='chat:divine|id=12|lex=spam~what the rules say', time=now),
         dict(id=3, cat='world', speaker='Sheogorath', text='Cheese for all, and :salt: for him.', target='chat:divine|id=13|lex=emojis~a word that was cut', time=now)]
problems = []
def want(ok, what):
    if not ok: problems.append(what)
with sync_playwright() as p:
    b = p.chromium.launch()
    def page(name, size):
        pg = b.new_page(viewport=size); pg.on('pageerror', lambda e: problems.append(name + ': ' + str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}"); pg.goto((WORK / name).as_uri()); pg.wait_for_timeout(400); return pg
    def call(pg, f, d): pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]); pg.wait_for_timeout(120)
    def sent(pg, cmd): return [s.split('\x1f', 1)[1] for s in pg.evaluate("() => window.__sent") if s.startswith(cmd + '\x1f')]
    def shot(pg, n):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, n + '.png'))
    def window(pg, name, links, opened):
        up = lambda: pg.locator('.lexpop').count() == 1
        want(links.count() == 2, name + ': %d blue words' % links.count())
        want(links.first.inner_text() == 'what the rules say' and 'rgb(111, 183, 242)' in links.first.evaluate("e => getComputedStyle(e).color"), name + ': the words are not blue')
        links.first.click(); pg.wait_for_timeout(60)
        want(up() and sent(pg, 'lexEntry')[-1:] == ['spam'], name + ': the click asked for %s' % sent(pg, 'lexEntry'))
        call(pg, 'cbLexEntry', entry('spam')); t = pg.inner_text('.lexpop'); shot(pg, name + '_open')
        want('Spam' in t and 'See it in the Lexicon' in t and '[[' not in t and entry('spam')['text'][:20] in t, name + ': the window says ' + t[:200])
        r = pg.locator('.lexpop .c').bounding_box(); v = pg.viewport_size
        want(r['x'] >= 0 and r['y'] >= 0 and r['x'] + r['width'] <= v['width'] and r['y'] + r['height'] <= v['height'], name + ': the window leaves the screen: %s' % r)
        pg.locator('.lexpop button', has_text='Close').last.click(); want(not up(), name + ': Close leaves it open')
        links.first.click(); pg.mouse.click(4, 4); want(not up(), name + ': a click beside it leaves it open')
        links.first.click(); n = len(sent(pg, 'close')); pg.keyboard.press('Escape'); pg.wait_for_timeout(60); want(not up() and len(sent(pg, 'close')) == n, name + ': Escape')
        links.first.click(); inner = pg.locator('.lexpop .b a.lexref')
        if inner.count():
            inner.first.click(); pg.wait_for_timeout(60); to = sent(pg, 'lexEntry')[-1]; call(pg, 'cbLexEntry', entry(to)); want(to != 'spam' and entry(to)['title'] in pg.inner_text('.lexpop .h'), name + ': a link in the window leads to ' + to)
        pg.locator('.lexpop button.go').click(); pg.wait_for_timeout(150); want(not up() and opened(), name + ': the button to its page')
        links = pg.locator('a.lexref')
    pg = page('index.html', {'width': 1920, 'height': 1080})
    call(pg, 'cbInit', dict(settings={'tab': 'world', 'layout': {'x': 0.02, 'y': 0.55, 'w': 0.28, 'h': 0.35}}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input', open=True, history=300))
    pg.evaluate("() => window.cbFocus('{}')"); call(pg, 'cbWorld', dict(enabled=True, roster=[{'name': 'Stendarr', 'role': 'god of mercy', 'group': 'divine'}], you={'name': 'Dragonborn'}, panel={'show': False}))
    call(pg, 'cbMany', {'messages': LINES})
    window(pg, 'chatbox', pg.locator('#log a.lexref'), lambda: len(sent(pg, 'lexOpen')) == 1)
    want('lex=' not in pg.inner_text('#log') and 'a word that was cut' in pg.inner_text('#log'), 'chatbox: words that are not in the line get no link')
    pb = page('browser.html', {'width': 1500, 'height': 950})
    call(pb, 'obInit', dict(player='Dragonborn', world=True, sn=True, backlog=LINES)); call(pb, 'obLexicon', dict(chapters=LEX['chapters'], entries=[entry(e['id']) for e in LEX['entries']])); call(pb, 'obShow', dict(people=[], world=True))
    call(pb, 'obGo', {'at': 'tab:world'}); pb.wait_for_timeout(300)
    window(pb, 'browser', pb.locator('.view.on .log a.lexref'), lambda: 'lexicon' in pb.inner_text('#status').lower() and pb.locator('.view.on .lx h1').count() == 1)
    call(pb, 'obGo', {'at': 'lex:spam'}); pb.wait_for_timeout(200); want(pb.inner_text('.view.on .lx h1') == 'Spam', 'the chatbox\'s button leads to ' + pb.inner_text('.view.on .lx h1')); shot(pb, 'browser_page')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
print('\n'.join(problems) if problems else 'the Lexicon in chat: blue words, the window and the way to its page')
sys.exit(1 if problems else 0)
