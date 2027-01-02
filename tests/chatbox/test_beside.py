"""The chatbox beside the open browser (2.7.2): its window is open to the pointer while the browser is up; the keyboard comes and
goes; a line sent leaves it open; Escape, an empty line and the Oculory button give the keyboard back; and in the browser the open
key outside a text field asks for it.

Run from the repository: python3 tests/chatbox/test_beside.py
Needs: pip install playwright; playwright install chromium."""
import json, pathlib, shutil, subprocess, sys, tempfile
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True, stdout=subprocess.DEVNULL)
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-beside-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
problems = []
def want(ok, what):
    if not ok: problems.append(what)
with sync_playwright() as p:
    b = p.chromium.launch()
    def page(file):
        pg = b.new_page(viewport={'width': 1600, 'height': 900})
        pg.on('pageerror', lambda e: problems.append(str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
        pg.goto((WORK / file).as_uri()); pg.wait_for_timeout(300)
        call = lambda f, d: (pg.evaluate("([f, a]) => window[f](a)", [f, d if isinstance(d, str) else json.dumps(d)]), pg.wait_for_timeout(80))
        def sent():
            s = pg.evaluate("() => window.__sent.splice(0)"); return [x.split('\x1f', 1) for x in s]
        return pg, call, sent
    # ---- the chatbox's page
    pg, call, sent = page('index.html')
    focus = lambda: pg.evaluate("() => document.activeElement && document.activeElement.id")
    has = lambda c: pg.evaluate("c => document.body.classList.contains(c)", c)
    init = lambda **box: call('cbInit', dict(settings={'layout': {'x': .6, 'y': .3, 'w': .35, 'h': .5}, 'typeBox': box}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input'))
    init(); want(not has('open') and pg.locator('#inputRow').is_visible() and pg.evaluate("() => getComputedStyle(document.getElementById('inputRow')).pointerEvents") == 'none', 'closed, its line stays in sight and takes no click')   # 2.8.2: Always show, from the start
    init(vis='auto')   # Auto hide: only while it is open
    call('cbWorld', dict(enabled=True, on=True, roster=[dict(name='Lydia', role='housecarl', group='follower')], reactions=True, panel=True, you={'name': 'Dragonborn', 'tier': 2, 'renown': 5, 'next': 10}))
    for i in range(8): call('cbAdd', dict(id=900 + i, cat='world', speaker='Lydia', target='chat|id=%d' % (900 + i), text='post number %d' % i, time=1700000000000 + i))
    want(not has('open') and pg.locator('#inputRow').is_hidden(), 'closed at first')
    call('cbBeside', dict(on=True, keys=False, clicks=True, names=[], typed=['once']))
    want(has('open') and has('beside') and has('nokeys') and pg.locator('#inputRow').is_visible(), 'beside the browser its line shows')
    want(focus() != 'input', 'and does not take the keyboard by itself')
    want('Click' in pg.get_attribute('#input', 'placeholder'), 'the line says how: ' + str(pg.get_attribute('#input', 'placeholder')))
    want(['painted', 'open'] in sent(), 'the plugin hears that it is drawn')
    under = lambda x, y: pg.evaluate('([x, y]) => { const e = document.elementFromPoint(x, y); return e ? e.nodeName : ""; }', [x, y])   # (what the UI framework asks before it gives a page the pointer)
    want(all(under(x, y) in ('', 'HTML', 'BODY') for x, y in ((200, 800), (400, 100), (700, 450), (1590, 890))) and under(1200, 500) not in ('', 'HTML', 'BODY'), 'the empty parts let the pointer through')
    pg.mouse.click(200, 800); pg.wait_for_timeout(60)
    want(has('open') and not any(s[0] == 'close' for s in sent()), "a click elsewhere is the browser's, and closes nothing")
    pg.click('#input'); call('cbBeside', dict(on=True, keys=True)); pg.wait_for_timeout(260)
    want(focus() == 'input' and not has('nokeys') and 'Click' not in pg.get_attribute('#input', 'placeholder'), 'a click brings the keyboard')
    pg.keyboard.type('hello there'); pg.keyboard.press('Enter'); pg.wait_for_timeout(60); s = sent()
    want(any('hello there' in x[1] for x in s if len(x) > 1 and x[0] in ('world', 'send')), 'the line is sent: %r' % s)
    want(has('open') and focus() == 'input' and not any(x[0] == 'close' for x in s), 'and stays for the next one')
    pg.keyboard.press('Escape'); pg.wait_for_timeout(60); want([x[0] for x in sent()].count('close') == 1, 'Escape gives it back, once')
    pg.keyboard.press('Enter'); pg.wait_for_timeout(60); want(any(x[0] == 'close' for x in sent()), 'and so does an empty line')
    pg.keyboard.type('half a sen'); call('cbBeside', dict(on=True, keys=False))
    want(focus() != 'input' and has('open') and pg.input_value('#input') == 'half a sen', 'what was begun waits in the line')
    call('cbBeside', dict(on=True, keys=True)); pg.wait_for_timeout(60); want(focus() == 'input' and pg.input_value('#input') == 'half a sen', 'and is there again')
    pg.evaluate("() => document.activeElement.blur()"); pg.keyboard.press('Escape'); pg.wait_for_timeout(60); want([x[0] for x in sent()].count('close') == 1, 'Escape with nothing in the line focused')
    # 2.7.2: the menu of a name: a portrait again, and of your own avatar: a picture of yours
    menu = lambda: pg.evaluate("() => [...document.querySelectorAll('#nameMenu .nmItem')].map(e => e.textContent)")
    pg.click('#log .msg .name >> nth=5', button='right'); pg.wait_for_timeout(80); want('New Portrait' in menu() and 'Whisper' in menu(), 'the menu of a name: %r' % menu())
    sent(); pg.click('#nameMenu .nmItem:has-text("New Portrait")'); pg.wait_for_timeout(60); want(['face', json.dumps(dict(act='again', name='Lydia'), separators=(',', ':'))] in sent(), 'a new portrait of Lydia is asked for')
    if pg.locator('#youPanel .rail').count():
        pg.click('#youPanel .rail', button='right'); pg.wait_for_timeout(80); m = menu()
        want(m == ['New Portrait', 'Choose a Picture...', 'Paste a Picture', 'Old Portrait Back', 'Cancel'], 'the menu of your avatar: %r' % m)
        sent(); pg.click('#nameMenu .nmItem:has-text("Choose")'); pg.wait_for_timeout(60); s2 = sent(); want(['face', '{"act":"pick","name":""}'] in s2 and not any(x[0] == 'close' for x in s2), 'and it does not close the box: %r' % s2)
    else: want(False, 'no panel of yours to click')
    call('cbBeside', dict(on=False)); want(not has('open') and not has('beside') and pg.locator('#inputRow').is_hidden(), 'closed with the browser')
    call('cbFocus', dict(names=[])); pg.wait_for_timeout(60); want(focus() == 'input', 'opened on its own as before')
    sent(); pg.mouse.click(200, 800); pg.wait_for_timeout(60); want(any(x[0] == 'close' for x in sent()), 'and a click elsewhere closes it, as before')
    call('cbBlur', ''); call('cbBeside', dict(on=True, keys=True, clicks=False)); pg.wait_for_timeout(60); sent()
    pg.mouse.click(200, 800); pg.wait_for_timeout(60); want(any(x[0] == 'close' for x in sent()), 'where a click cannot reach the browser, it gives the keyboard back')
    pg.close()
    # ---- the browser's
    pg, call, sent = page('browser.html')
    call('obInit', dict(player='Dragonborn', world=True, sn=True, history=100, backlog=[], time=1700000000000, key=dict(mod=1, code=28, own=0)))
    call('obShow', dict(people=[], world=True, chat=True)); sent()
    want('writes in the chatbox' in pg.inner_text('#keyhint'), 'the hint: ' + pg.inner_text('#keyhint'))
    pg.keyboard.press('Enter'); pg.wait_for_timeout(60); want(['chatbox', 'key'] in sent(), 'the open key asks for the box')
    pg.click('#menuBtn'); pg.wait_for_timeout(200); sent(); pg.keyboard.press('Enter'); pg.wait_for_timeout(60); want(['chatbox', 'key'] in sent(), 'after a button too')
    pg.click('#url'); pg.keyboard.press('Enter'); pg.wait_for_timeout(200); want(not any(x[0] == 'chatbox' for x in sent()), 'not from a text field')
    pg.evaluate("() => document.activeElement.blur()"); pg.keyboard.press('Shift+Enter'); pg.wait_for_timeout(60); s = sent()
    want(any(x[0] == 'close' for x in s) and not any(x[0] == 'chatbox' for x in s), 'with its modifier it closes, as before: %r' % s)
    pg.evaluate("() => { const w = document.querySelector('#win'); w.style.setProperty('--w', '900px'); w.style.setProperty('--h', '600px'); }"); pg.wait_for_timeout(60); sent()
    want(pg.evaluate('() => { const e = document.elementFromPoint(1500, 850); return e ? e.nodeName : ""; }') in ('', 'HTML', 'BODY'), 'the browser lets the pointer through beside its window')
    pg.mouse.click(1500, 850); pg.wait_for_timeout(60); want(not any(x[0] == 'chatbox' for x in sent()), 'a click outside: the host moves the keyboard')
    call('obShow', dict(people=[], world=True, chat=True, outside=True)); sent()
    pg.mouse.click(1500, 850); pg.wait_for_timeout(60); want(['chatbox', 'key'] in sent(), 'or the page asks for it, where the host cannot')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
for x in problems: print('PROBLEM', x)
print('beside the browser: the chatbox and the browser share the keyboard' if not problems else '%d problems' % len(problems))
sys.exit(bool(problems))
