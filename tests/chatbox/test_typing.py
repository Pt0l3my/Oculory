"""Typing in the game (2.1.4): the chatbox's HUD view takes the box and the keys the plugin sends it.

Run from the repository: python3 tests/chatbox/test_typing.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
The page is loaded as Magelight's HUD view ("feed"); cbType opens the box there, cbKeys brings keys, characters, the
clipboard and the mouse as Typing.cpp sends them. It checks that typing, editing, the history and sending work, that
the type box on its own can be dragged and locked with the page's own cursor, that a click reaches a button, and that
cbType "0" gives the view back to the log.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-typing-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html', WORK / 'index.html')
problems, errors = [], []


def shot(pg, name):
    if OUT:
        os.makedirs(OUT, exist_ok=True)
        pg.screenshot(path=os.path.join(OUT, name))


def keys(pg, *items):
    pg.evaluate("a => window.cbKeys(a)", json.dumps(list(items)))
    pg.wait_for_timeout(30)


def ch(c): return {'t': 'ch', 'c': c}
def key(k, ctrl=False, shift=False): return {'t': 'key', 'k': k, 'c': ctrl, 's': shift, 'a': False}


with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1920, 'height': 1080})
    pg.on('pageerror', lambda e: errors.append(str(e)))
    pg.on('console', lambda m: errors.append('console: ' + m.text) if m.type == 'error' and 'ERR_FILE_NOT_FOUND' not in m.text else None)
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'index.html').as_uri())
    pg.wait_for_timeout(800)
    pg.evaluate("a => window.cbInit(a)", json.dumps({'settings': {}, 'messages': [], 'player': 'Dragonborn', 'world': True, 'host': 'test', 'sn': True, 'role': 'feed'}))
    pg.wait_for_timeout(200)
    sent = lambda: pg.evaluate("() => window.__sent.slice()")
    clear = lambda: pg.evaluate("() => { window.__sent.length = 0; }")
    val = lambda: pg.evaluate("() => document.getElementById('input').value")

    # the HUD view opens the box itself
    pg.evaluate("a => window.cbType(a)", json.dumps({'names': ['Lydia'], 'obKey': 0, 'mouse': 1.0}))
    pg.wait_for_timeout(250)
    st = pg.evaluate("() => ({ open: document.body.classList.contains('open'), feed: document.body.classList.contains('feed'), own: document.body.classList.contains('own'),"
                     " apart: document.body.classList.contains('tbapart'), row: getComputedStyle(document.getElementById('inputRow')).position })")
    if not (st['open'] and not st['feed'] and st['own'] and not st['apart'] and st['row'] == 'relative'):   # 2.7.1: under the posts
        problems.append('cbType did not open the box on the HUD view with the line under the posts: %r' % st)

    keys(pg, ch('H'), ch('e'), ch('l'), ch('l'), ch('o'), ch(' '), ch('w'), ch('o'), ch('r'), ch('l'), ch('d'))
    if val() != 'Hello world': problems.append('typing gave %r' % val())
    keys(pg, key('Backspace', ctrl=True))
    if val() != 'Hello ': problems.append('Ctrl+Backspace gave %r' % val())
    keys(pg, key('Home'), ch('>'), key('End'), ch('x'), key('ArrowLeft'), key('ArrowLeft', shift=True), key('Delete'))
    if val() != '>Hellox': problems.append('Home, End, arrows and Delete gave %r' % val())
    keys(pg, key('a', ctrl=True), key('c', ctrl=True))
    if '\x1f'.join(['clip', '>Hellox']) not in sent(): problems.append('Ctrl+A, Ctrl+C sent no clip: %r' % sent()[-3:])
    keys(pg, {'t': 'paste', 'c': 'Fus Ro Dah'})
    if val() != 'Fus Ro Dah': problems.append('pasting over the selection gave %r' % val())
    mirror = pg.evaluate("() => { const m = document.getElementById('ownMirror'); return { shown: getComputedStyle(m).display, text: m.textContent, caret: !!m.querySelector('i.oc'),"
                         " hidden: document.getElementById('input').classList.contains('ownfield') }; }")
    if mirror['shown'] != 'block' or mirror['text'] != 'Fus Ro Dah' or not mirror['caret'] or not mirror['hidden']:
        problems.append('the caret is not drawn over the field: %r' % mirror)
    shot(pg, 'typing_1.png')
    clear()
    keys(pg, key('Enter'))
    out = [s for s in sent() if s.startswith('send\x1f') or s.startswith('world\x1f')]
    if not out or 'Fus Ro Dah' not in out[0]: problems.append('Enter sent %r' % sent())
    if val() != '': problems.append('the field kept %r after sending' % val())
    keys(pg, key('ArrowUp'))
    if val() != 'Fus Ro Dah': problems.append('the history (ArrowUp) gave %r' % val())

    # 2.7.1: on its own (it begins under the posts)
    pg.evaluate("() => { window.cbSettings(JSON.stringify({ typeBox: { apart: true, v: 2, dock: '', x: 0.3, y: 0.7, w: 0.35 } })); }"); pg.wait_for_timeout(120)
    # the page's own cursor: drag the type box by its grip, lock it, then it stays
    g = pg.evaluate("() => { const r = document.getElementById('tbGrip').getBoundingClientRect(), row = document.getElementById('inputRow').getBoundingClientRect();"
                    " return { x: r.left + r.width / 2, y: r.top + r.height / 2, left: row.left, top: row.top }; }")
    pg.evaluate("() => { }")
    keys(pg, {'t': 'move', 'dx': g['x'] - 960, 'dy': g['y'] - 540})   # the cursor starts in the middle
    cur = pg.evaluate("() => { const c = document.getElementById('vcur'); return { on: c.className, x: parseFloat(c.style.left), y: parseFloat(c.style.top) }; }")
    if cur['on'] != 'on' or abs(cur['x'] - g['x']) > 1 or abs(cur['y'] - g['y']) > 1: problems.append('the cursor is not where the mouse took it: %r vs %r' % (cur, g))
    clear()
    keys(pg, {'t': 'md', 'b': 0}, {'t': 'move', 'dx': 300, 'dy': -200}, {'t': 'mu', 'b': 0})
    pg.wait_for_timeout(400)
    row = pg.evaluate("() => document.getElementById('inputRow').getBoundingClientRect().toJSON()")
    if abs(row['left'] - (g['left'] + 300)) > 2 or abs(row['top'] - (g['top'] - 200)) > 2: problems.append('dragging the type box left it at %r (from %r)' % (row, g))
    saved = [json.loads(s.split('\x1f', 1)[1]) for s in sent() if s.startswith('settings\x1f')]
    if not saved or 'typeBox' not in saved[-1] or abs(saved[-1]['typeBox']['x'] * 1920 - row['left']) > 2: problems.append('the type box\'s place was not saved: %r' % saved[-1:])
    lk = pg.evaluate("() => { const r = document.getElementById('tbLock').getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; }")
    c = pg.evaluate("() => ({ x: parseFloat(document.getElementById('vcur').style.left), y: parseFloat(document.getElementById('vcur').style.top) })")
    keys(pg, {'t': 'move', 'dx': lk['x'] - c['x'], 'dy': lk['y'] - c['y']}, {'t': 'md', 'b': 0}, {'t': 'mu', 'b': 0})
    if not pg.evaluate("() => document.body.classList.contains('tblocked')"): problems.append('the lock did not lock the type box')
    g2 = pg.evaluate("() => { const r = document.getElementById('tbGrip').getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; }")
    keys(pg, {'t': 'move', 'dx': g2['x'] - lk['x'], 'dy': g2['y'] - lk['y']}, {'t': 'md', 'b': 0}, {'t': 'move', 'dx': 200, 'dy': 100}, {'t': 'mu', 'b': 0})
    row2 = pg.evaluate("() => document.getElementById('inputRow').getBoundingClientRect().toJSON()")
    if abs(row2['left'] - row['left']) > 1 or abs(row2['top'] - row['top']) > 1: problems.append('the locked type box moved')
    shot(pg, 'typing_2.png')

    # a click on a button: the emoji panel opens above the type box
    e = pg.evaluate("() => { const r = document.getElementById('emoBtn').getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; }")
    c = pg.evaluate("() => ({ x: parseFloat(document.getElementById('vcur').style.left), y: parseFloat(document.getElementById('vcur').style.top) })")
    keys(pg, {'t': 'move', 'dx': e['x'] - c['x'], 'dy': e['y'] - c['y']}, {'t': 'md', 'b': 0}, {'t': 'mu', 'b': 0})
    emo = pg.evaluate("() => { const p = document.getElementById('emoPick'), r = p.getBoundingClientRect(), row = document.getElementById('inputRow').getBoundingClientRect();"
                      " return { on: p.classList.contains('on'), above: r.bottom <= row.top + 1 || r.top >= row.bottom - 1 }; }")
    if not emo['on'] or not emo['above']: problems.append('the emoji button did not open its panel by the type box: %r' % emo)
    shot(pg, 'typing_3.png')
    keys(pg, key('Escape'))   # the panel first
    if pg.evaluate("() => document.getElementById('emoPick').classList.contains('on')"): problems.append('Escape left the emoji panel open')
    clear()
    keys(pg, key('Escape'))
    if 'close\x1f' not in sent(): problems.append('Escape did not ask to close: %r' % sent())

    # the plugin ends it: the view shows the log again
    pg.evaluate("() => window.cbType('0')")
    pg.wait_for_timeout(150)
    end = pg.evaluate("() => ({ open: document.body.classList.contains('open'), feed: document.body.classList.contains('feed'), own: document.body.classList.contains('own'),"
                      " cur: document.getElementById('vcur').className, mirror: getComputedStyle(document.getElementById('ownMirror')).display })")
    if end['open'] or not end['feed'] or end['own'] or end['cur'] or end['mirror'] != 'none': problems.append('cbType "0" did not give the view back to the log: %r' % end)
    keys(pg, ch('z'))
    if val().endswith('z'): problems.append('keys still typed after typing ended')

    # 2.1.6: a SkyBook friend request waiting. Pop-ups off (the default): none, with the box open or not
    req = lambda **k: json.dumps(dict({'on': True, 'pop': True, 'friends': [], 'incoming': [{'id': 4, 'name': 'Ysolda', 'day': 3}], 'outgoing': [], 'today': 3}, **k))
    ask = lambda: pg.evaluate("() => { const p = document.getElementById('ask'); if (!p) return { on: false, text: '', sel: [] }; const bs = [...p.querySelectorAll('button')];"
                              " return { on: p.className === 'on', text: p.textContent, sel: bs.map(b => b.classList.contains('sel')), at: bs.map(b => { const r = b.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; }),"
                              " glow: bs.length ? getComputedStyle(bs[0]).boxShadow : '', cur: document.getElementById('vcur').className }; }")
    curat = lambda: pg.evaluate("() => [parseFloat(document.getElementById('vcur').style.left), parseFloat(document.getElementById('vcur').style.top)]")
    pg.evaluate("a => window.cbType(a)", json.dumps({'mouse': 1.0}))
    pg.evaluate("a => window.cbFriends(a)", req(pop=False)); pg.wait_for_timeout(100)
    if ask()['on']: problems.append('a pop-up shows though pop-ups are off')
    # on, with the box open: answered with a click of the box's own cursor
    clear()
    pg.evaluate("a => window.cbFriends(a)", req()); pg.wait_for_timeout(100)
    pop = ask()
    if not pop['on'] or 'Ysoldasent you a friend request.' not in pop['text']: problems.append('the friend request pop-up is not shown: %r' % pop)
    if 'ask\x1f1' not in sent(): problems.append('the page did not ask for the pop-up input: %r' % sent())
    c = curat()
    keys(pg, {'t': 'move', 'dx': pop['at'][0][0] - c[0], 'dy': pop['at'][0][1] - c[1]}, {'t': 'md', 'b': 0}, {'t': 'mu', 'b': 0})
    if 'friendAnswer\x1f{"name":"Ysolda","accept":true}' not in sent(): problems.append('Accept on the friend pop-up sent %r' % sent())
    if ask()['on']: problems.append('the answered pop-up stays')
    pg.evaluate("() => window.cbType('0')")

    # with the box closed: nothing until the plugin gives it the input, then the keys, the glow and the mouse
    r9 = [{'id': 9, 'name': 'Lydia', 'day': 3}]
    pg.evaluate("a => window.cbFriends(a)", req(incoming=r9)); pg.wait_for_timeout(100)
    if ask()['on']: problems.append('the pop-up shows without the input')
    pg.evaluate("a => window.cbAsk(a)", json.dumps({'on': True, 'keys': True, 'mouse': 1.0})); pg.wait_for_timeout(250)
    pop = ask()
    if not pop['on'] or pop['sel'] != [True, False, False] or pop['cur'] != 'on' or '196, 84' not in pop['glow']: problems.append('the pop-up with the input is not right: %r' % pop)
    shot(pg, 'ask.png')
    keys(pg, key('Enter'))
    if not ask()['on']: problems.append('a key pressed as the pop-up came up answered it')
    keys(pg, key('ArrowRight'))
    if ask()['sel'] != [False, True, False]: problems.append('Right did not move the glow: %r' % ask()['sel'])
    keys(pg, key('ArrowLeft'), key('ArrowLeft'))
    if ask()['sel'] != [False, False, True]: problems.append('Left did not go round: %r' % ask()['sel'])
    c = curat()
    keys(pg, {'t': 'move', 'dx': pop['at'][1][0] - c[0], 'dy': pop['at'][1][1] - c[1]})
    if ask()['sel'] != [False, True, False]: problems.append('the button under the mouse does not glow: %r' % ask()['sel'])
    pg.wait_for_timeout(500); clear()
    keys(pg, key('Enter'))
    if 'friendAnswer\x1f{"name":"Lydia","accept":false}' not in sent() or 'ask\x1f0' not in sent(): problems.append('Enter on Decline sent %r' % sent())
    pg.evaluate("a => window.cbAsk(a)", json.dumps({'on': False}))
    # Escape: later, and not again
    pg.evaluate("a => window.cbFriends(a)", req(incoming=[{'id': 10, 'name': 'Farkas', 'day': 3}]))
    pg.evaluate("a => window.cbAsk(a)", json.dumps({'on': True, 'keys': True})); pg.wait_for_timeout(100); clear()
    keys(pg, key('Escape'))
    if ask()['on'] or any(x.startswith('friendAnswer') for x in sent()): problems.append('Escape did not leave it for later: %r' % sent())
    pg.evaluate("a => window.cbAsk(a)", json.dumps({'on': False}))
    if pg.evaluate("() => document.getElementById('vcur').className"): problems.append('the cursor stays after the pop-up')

    # 2.2.0: /r answers the last real whisper: not the settings page's sample ("Lydia"), and it switches at the space
    pg.evaluate("a => window.cbAdd(a)", json.dumps({'id': 9001, 'cat': 'whisper', 'speaker': 'Farkas', 'target': 'from', 'text': 'got a minute?', 'time': 1767000000000}))
    pg.evaluate("a => window.cbAdd(a)", json.dumps({'id': 9002, 'cat': 'whisper', 'speaker': 'Ysolda', 'target': 'from', 'text': 'still have that tusk?', 'time': 1767000001000}))
    pg.evaluate("a => window.cbAdd(a)", json.dumps({'id': 9003, 'cat': 'whisper', 'speaker': 'Belethor', 'target': 'npc:Lydia', 'text': 'psst', 'time': 1767000002000}))
    pg.evaluate("() => window.cbSettings(JSON.stringify({}))")   # (draws the sample again)
    pg.evaluate("a => window.cbType(a)", json.dumps({'names': ['Lydia'], 'obKey': 0, 'mouse': 1.0}))
    pg.wait_for_timeout(200)
    pg.evaluate("() => { const i = document.getElementById('input'); i.value = ''; i.focus(); }")
    keys(pg, ch('/'), ch('r'))
    label = lambda: pg.evaluate("() => document.getElementById('mode').textContent")
    if label() != 'Tell Ysolda:': problems.append('/r is for %r, not for who whispered last' % label())
    keys(pg, ch(' '))
    if val() != '' or label() != 'Tell Ysolda:': problems.append('"/r " did not switch the box to the whisper: %r %r' % (val(), label()))
    clear(); keys(pg, ch('y'), ch('e'), ch('s'), key('Enter'))
    if not any('whisper' in x and 'Ysolda' in x and 'yes' in x for x in sent()): problems.append('/r did not whisper the answer: %r' % sent())
    pg.evaluate("a => window.cbType(a)", json.dumps({'names': ['Lydia'], 'obKey': 0, 'mouse': 1.0}))
    pg.wait_for_timeout(100)

    # what waits, in red on the avatar
    pg.evaluate("a => window.cbNotices(a)", json.dumps({'n': 3, 'whispers': 2, 'posts': 0, 'friends': 0, 'requests': 1, 'invites': 0}))
    nb = pg.evaluate("() => { const b = document.querySelector('#youPanel .nbadge'); return b && [b.textContent, b.title]; }")
    if nb != ['3', '2 whispers, 1 friend request \u00b7 click to see']: problems.append('the red number on the avatar: %r' % nb)
    pg.evaluate("() => window.cbNotices(JSON.stringify({ n: 0 }))")
    if pg.evaluate("() => !!document.querySelector('#youPanel .nbadge')"): problems.append('the red number stays at none')

    # the type box in the window again
    pg.evaluate("() => { window.cbSettings(JSON.stringify({ typeBox: { apart: false } })); }")
    if pg.evaluate("() => document.body.classList.contains('tbapart')"): problems.append('the type box stayed on its own with apart off')
    b.close()

shutil.rmtree(WORK, ignore_errors=True)
problems = errors + problems
print('\n'.join(problems) if problems else 'typing in the game: keys, editing, history, sending, the cursor, dragging and locking the type box work')
sys.exit(1 if problems else 0)
