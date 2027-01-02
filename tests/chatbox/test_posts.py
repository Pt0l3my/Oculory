"""Posts as on Discord (2.6.6), in the chatbox while it types in the game, and on Oculory's World page.

Run from the repository: python3 tests/chatbox/test_posts.py [--shots DIR]
Needs: pip install playwright; playwright install chromium.
In both: the bar over a post and its menu; reactions, the most used first; answering, passing on, editing where the post
stands, deleting (asked twice); words selected over two posts and copied, a drawing as its code; marks drawn, a spoiler
opened by a click; @ brings the people, the one taken stands there by the name alone, a backspace takes the whole name, and
the @ goes with what is sent; a post that calls you stands out; the + and its four things; a picture from the PC waits,
is described and goes out with the words; the buttons folded into one. In the chatbox besides: the line you type in under the posts, or attached
to each edge of the window, going along with it; the settings profiles; the ping's card."""
import json, pathlib, shutil, subprocess, sys, tempfile, time
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
SHOTS = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else ''
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-posts-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
problems, errors = [], []
now = int(time.time() * 1000)
ROSTER = [dict(name=n, role='of the channel', group='notable', color='#c9a35a') for n in ('Ysolda', 'Lydia', 'Nazeem', 'Belethor', 'Farkas', 'Hulda', 'Ulfric Stormcloak')]
POSTS = [('Ysolda', 'anyone seen my tusk? **big** one, *slightly* used', 'chat|id=101'),
         ('Lydia', 'I am sworn to carry it :crabrage: somewhere', 'chat|id=102|re=101|rew=Ysolda|rwd=anyone%20seen%20my%20tusk%3F'),
         ('Dragonborn', 'it was a dragon, honest ||probably||', 'chat:you|id=103'),
         ('Nazeem', '@Dragonborn do you get up here often? ask @Ulfric Stormcloak', 'chat|id=104|re=103|rew=Dragonborn|rwd=it%20was%20a%20dragon'),
         ('Belethor', 'WTS a tusk, one owner', 'trade|id=105'),
         ('Farkas', 'lol Forwarded from Belethor: "WTS a tusk, one owner"', 'chat|id=106')]
BACK = [dict(id=i, cat='world', speaker=w, text=t, target=g, time=now - 60000 + i) for i, (w, t, g) in enumerate(POSTS, 1)]
PLUS = ['Share an Image...', 'Paste an Image', 'Selfies', 'Photos']
def want(ok, what):
    if not ok: problems.append(what)
def shot(pg, name):
    if SHOTS: pathlib.Path(SHOTS).mkdir(parents=True, exist_ok=True); pg.screenshot(path=str(pathlib.Path(SHOTS) / (name + '.png')))

with sync_playwright() as p:
    b = p.chromium.launch()
    # ---- the chatbox: keys and mouse as the plugin sends them
    pg = b.new_page(viewport={'width': 1600, 'height': 900}); pg.on('pageerror', lambda e: errors.append(str(e)))
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'index.html').as_uri()); pg.wait_for_timeout(250)
    call = lambda f, d='': (pg.evaluate("([f,a]) => window[f](a)", [f, d if isinstance(d, str) else json.dumps(d)]), pg.wait_for_timeout(40))
    call('cbInit', dict(settings={'tab': 'world', 'layout': {'x': .2, 'y': .08, 'w': .45, 'h': .7}, 'style': {'fontSize': 15}}, messages=BACK, player='Dragonborn', world=True, host='test', sn=True, role='feed'))
    call('cbWorld', dict(rev=1, enabled=True, reactions=True, mods=True, roster=ROSTER, you={'name': 'Dragonborn', 'hype': {'left': 50, 'daily': 50}}, trade={'on': False}))
    call('cbType', {'names': [], 'obKey': 0, 'mouse': 1.0}); pg.wait_for_timeout(250)
    sent = lambda c: [x.split('\x1f', 1)[1] for x in pg.evaluate("() => window.__sent") if x.startswith(c + '\x1f')]
    R = lambda s: pg.evaluate("s => { const r = document.querySelector(s).getBoundingClientRect(); return [r.left, r.top, r.right, r.bottom]; }", s)
    mid = lambda s: (lambda r: ((r[0] + r[2]) / 2, (r[1] + r[3]) / 2))(R(s))
    at = lambda x, y: dict(x=x / 1599, y=y / 899)
    K = dict(c=False, s=False, a=False)
    keys = lambda *k: call('cbKeys', list(k))
    key = lambda k, **m: keys(dict(K, t='key', k=k, **m))
    typed = lambda t: keys(*[dict(t='ch', c=c) for c in t])
    def move(x, y): keys(dict(t='pos', hw=True, **at(x, y)))
    def click(x, y, n=0): keys(dict(K, t='md', b=n, **at(x, y)), dict(K, t='mu', b=n, **at(x, y)))
    def drag(x, y, x2, y2): keys(dict(K, t='md', b=0, **at(x, y)), *[dict(t='pos', hw=True, **at(x + (x2 - x) * i / 8, y + (y2 - y) * i / 8)) for i in range(1, 9)], dict(K, t='mu', b=0, **at(x2, y2)))
    on = lambda i, dx=40: (lambda r: (r[0] + dx, r[1] + 8))(R('[data-wid="%d"] .txt' % i))
    val = lambda: pg.input_value('#input')
    raw = lambda: pg.evaluate("() => OcTags.raw(document.getElementById('input'))")
    menu = lambda: pg.evaluate("() => [...document.querySelectorAll('#postMenu .pmi .t')].map(e => e.textContent)")
    pick = lambda t: (pg.evaluate("t => [...document.querySelectorAll('#postMenu .pmi')].filter(e => e.firstChild.textContent === t)[0].click()", t), pg.wait_for_timeout(60))
    strip = lambda: pg.evaluate("() => { const c = document.getElementById('replyChip'); return c.offsetWidth ? c.innerText.replace(/\\s+/g, ' ') : ''; }")
    bar = lambda: pg.evaluate("() => [...document.querySelectorAll('#postBar.on .pb')].map(e => e.title.split(' ')[0])")

    move(*on(105)); want(bar() == ['React'] * 3 + ['Add', 'Reply', 'Forward', 'More'], 'the bar over a post: %r' % bar())
    move(*on(103)); want(bar()[4:] == ['Edit', 'Forward', 'More'], 'the bar over your own: %r' % bar()); shot(pg, 'bar')
    click(*on(105), 1); want(menu() == ['Add Reaction or Hype', 'Reply', 'Forward', 'Copy Text', 'Whisper to Belethor', 'Report Post'], 'the menu: %r' % menu()); shot(pg, 'menu')
    pick('Reply'); want('Belethor' in strip(), 'the answer: %r' % strip()); want(pg.evaluate("() => OcTags.plain('> @Lydia **big** *news* ||he dies|| 5 * 3 at a@b.c')") == 'Lydia big news \u2026 5 * 3 at a@b.c', 'a post in plain words'); typed('sold?'); key('Enter'); want(json.loads(sent('world')[-1]) == dict(type='trade', text='sold?', re=105), 'answered with %r' % sent('world')[-1])
    click(*on(105), 1); pick('Forward'); pick('World'); want(strip().startswith('Forward'), 'passing on: %r' % strip()); typed('look'); key('Enter'); want(json.loads(sent('world')[-1])['text'] == 'look Forwarded from Belethor: "WTS a tusk, one owner"', 'passed on as %r' % sent('world')[-1])
    click(*on(106), 1); pick('Forward'); pick('World'); key('Enter'); want(json.loads(sent('world')[-1])['text'] == 'Forwarded from Belethor: "WTS a tusk, one owner"', 'one passed on again keeps its writer: %r' % sent('world')[-1])
    move(*on(101)); pg.evaluate("() => document.querySelectorAll('#postBar .pb')[2].click()"); pg.wait_for_timeout(40); move(5, 5)
    want([json.loads(x)['e'] for x in sent('wcreact')] == ['\u2764\ufe0f'], 'a reaction from the bar: %r' % sent('wcreact')); move(*on(101)); want(pg.evaluate("() => document.querySelector('#postBar .pb').title") == 'React with \u2764\ufe0f', 'the most used one is not first')
    # editing and deleting
    key('ArrowUp', c=True); pg.wait_for_timeout(60); want(pg.locator('.peditin').count() == 1 and pg.input_value('.peditin') == 'it was a dragon, honest ||probably||', 'Ctrl+Up edits your last post'); shot(pg, 'edit')
    typed('!'); key('Enter'); want([json.loads(x) for x in sent('wcedit')] == [dict(id=103, text='it was a dragon, honest ||probably||!')] and pg.locator('.pedit').count() == 0, 'edited: %r' % sent('wcedit'))
    call('cbEdit', dict(BACK[2], text='it was a dragon!', target='chat:you|id=103|ed=1')); want('(edited)' in pg.inner_text('[data-wid="103"] .txt'), 'nothing says it was edited')
    click(*on(103), 1); pick('Delete Post'); want(not sent('wcdel'), 'deleted without asking'); pick('Click again to delete it'); want(sent('wcdel') == ['103'], 'deleted: %r' % sent('wcdel'))
    # words, marks, spoilers
    want(pg.evaluate("() => document.querySelector('[data-wid=\"101\"] .mb').textContent + document.querySelector('[data-wid=\"101\"] .mi').textContent") == 'bigslightly', 'marks are not drawn')
    x, y = on(101, 0); x2, y2 = R('[data-wid="102"] .semo')[2] + 4, on(102)[1]; drag(x + 1, y, x2, y2); shot(pg, 'words'); key('c', c=True)
    want(sent('clip')[-1:] == ['Ysolda: anyone seen my tusk? big one, slightly used\nLydia: I am sworn to carry it :crabrage:'], 'words over two posts: %r' % sent('clip')[-1:])
    call('cbAdd', dict(id=90, cat='world', speaker='Hulda', text='the cook ||did it||', target='chat|id=190', time=now)); pg.wait_for_timeout(60); hid = lambda: pg.evaluate("() => document.querySelector('[data-wid=\"190\"] .mspoil').classList.contains('on')")
    want(not hid(), 'a spoiler open from the start'); click(*mid('[data-wid="190"] .mspoil')); want(hid(), 'a click opens no spoiler')
    # calling
    want(pg.evaluate("() => [...document.querySelectorAll('[data-wid=\"104\"] .mention')].map(e => e.textContent)") == ['Dragonborn', 'Ulfric Stormcloak'], 'who is called stands there with the @'); want(pg.evaluate("() => document.querySelector('[data-wid=\"104\"]').classList.contains('tome') && !document.querySelector('[data-wid=\"105\"]').classList.contains('tome')"), 'a post that calls you does not stand out')
    typed('ask @'); pg.wait_for_timeout(60); want(pg.evaluate("() => document.querySelectorAll('#suggest > div').length") >= 6, '@ alone brings nobody'); typed('storm'); pg.wait_for_timeout(60); key('Enter'); typed('about it'); want(val() == 'ask Ulfric Stormcloak about it' and raw() == 'ask @Ulfric Stormcloak about it', 'called: %r, sent as %r' % (val(), raw()))
    want(pg.evaluate("() => document.querySelector('#ownMirror u.ot').textContent") == 'Ulfric Stormcloak', 'the name has no colour of its own'); shot(pg, 'called')
    for i in range(9): key('Backspace')
    want(val() == 'ask Ulfric Stormcloak', 'taken back: %r' % val()); key('Backspace'); want(val() == 'ask ', 'a backspace leaves %r of a name' % val()); key('Backspace')
    for i in range(3): key('Backspace')
    typed('hey @lyd'); pg.wait_for_timeout(60); key('Tab'); key('Enter'); want(json.loads(sent('world')[-1])['text'] == 'hey @Lydia', 'sent as %r' % sent('world')[-1]); key('ArrowUp'); want(val() == 'hey Lydia' and raw() == 'hey @Lydia', 'brought back: %r' % val()); key('ArrowDown')
    # marks in the line
    typed('so big'); key('ArrowLeft', s=True, c=True); key('b', c=True); want(val() == 'so **big**', 'Ctrl+B: %r' % val()); key('a', c=True); key('Backspace')
    # the +, a picture from the PC
    click(*mid('#plusBtn')); want(menu() == PLUS, 'behind the +: %r' % menu()); shot(pg, 'plus'); pick('Share an Image...'); want(sent('shareimg') == [''], 'Share sends nothing')
    want(pg.evaluate("() => [...document.querySelectorAll('#tbBtns .tbx')].filter(e => e.offsetWidth).map(e => e.id)") == ['selfieBtn', 'quickBtn', 'snapBtn', 'shortBtn', 'memeBtn', 'emoBtn'], 'the buttons of the line')
    # 2.8.3: a picture's description opens the studio, unless that is switched off: what was sent with it is the caption there, and is back in the line when the picture is not wanted
    call('cbSnap', dict(state='attach', file='player_snap_0.jpg', kind='photo')); typed('look at this'); key('Enter'); n = len(sent('world')); call('cbSnap', dict(state='ready', file='player_snap_0.jpg', desc='a cat'))
    want(pg.is_visible('#msCaption') and pg.input_value('#msCaption') == 'look at this' and val() == '' and len(sent('world')) == n, 'the studio has the caption %r, the line %r' % (pg.input_value('#msCaption'), val()))
    pg.evaluate("() => document.getElementById('msDiscardBtn').click()"); pg.wait_for_timeout(60); want(not pg.is_visible('#msCaption') and val() == 'look at this' and sent('snapdrop')[-1:] == ['player_snap_0.jpg'] and not pg.is_visible('#snapTray'), 'the words of a picture thrown away: %r' % val())
    key('Enter'); call('cbSnap', dict(state='saving')); typed('and this'); key('Enter'); want(val() == '', 'sent with a picture on its way: %r' % val()); call('cbSnap', dict(state='failed', why='no room')); want(val() == 'and this', 'the words of a picture that never came: %r' % val()); key('a', c=True); key('Backspace')
    call('cbMediaPrefs', dict(editor=False, **{k: 'chat' for k in ('selfie', 'photo', 'snip', 'short', 'meme', 'upload')}))
    # one of two is edited after it was sent: nothing goes out before the edited one is there, and then both do
    for f in ('player_snap_8.jpg', 'player_snap_9.jpg'): call('cbSnap', dict(state='attach', file=f))
    call('cbSnap', dict(state='ready', file='player_snap_8.jpg', desc='a cat')); typed('both'); key('Enter'); n = len(sent('world'))
    call('cbSnap', dict(state='accepted', file='player_snap_10.jpg', oldFile='player_snap_9.jpg', kind='photo', describing=True)); want(len(sent('world')) == n, 'sent before the edited picture was there: %r' % sent('world')[n:])
    call('cbSnap', dict(state='ready', file='player_snap_10.jpg', desc='a dog')); want([(x['text'], x['pics']) for x in map(json.loads, sent('world')[n:])] == [('both', ['player_snap_8.jpg', 'player_snap_10.jpg'])], 'the two pictures went out as %r' % sent('world')[n:])
    call('cbSnap', dict(state='attach', file='player_snap_1.jpg')); typed('look at this'); key('Enter'); n = len(sent('world')); call('cbSnap', dict(state='ready', file='player_snap_1.jpg', desc='a cat')); want(len(sent('world')) == n + 1 and json.loads(sent('world')[-1])['pic'] == 'player_snap_1.jpg' and json.loads(sent('world')[-1])['text'] == 'look at this', 'the picture went out as %r' % sent('world')[-1])
    call('cbSnap', dict(state='attach', file='player_snap_2.jpg')); call('cbSnap', dict(state='gone', file='player_snap_2.jpg')); want(not pg.is_visible('#snapTray'), 'a picture posted elsewhere still waits here')
    click(*mid('#plusBtn')); pick('Selfies'); call('cbPhotos', dict(photos=[dict(f='player_snap_3.jpg', t='player_snap_3.jpg', d='you', k='selfie'), dict(f='selfie_lydia_1.jpg', t='selfie_lydia_1.jpg', w='Lydia', d='at the gate', k='selfie'), dict(f='photo_1.jpg', w='Hulda', d='a tankard', k='photo')], more=False))
    want(pg.evaluate("() => [...document.querySelectorAll('#emoGrid .mm')].map(e => e.title)") == ['you', 'Lydia: at the gate'], 'the selfies: %r' % pg.evaluate("() => [...document.querySelectorAll('#emoGrid .mm')].map(e => e.title)")); key('Escape')
    # folded into one
    pg.evaluate("() => document.getElementById('tbFold').click()"); pg.wait_for_timeout(450); shown = lambda: pg.evaluate("() => [...document.querySelectorAll('#tbBtns .tbx')].filter(e => e.offsetWidth).map(e => e.id)")
    want(shown() == ['foldBtn'], 'folded: %r' % shown()); move(*mid('#foldBtn')); want('memeBtn' in shown() and 'foldBtn' not in shown(), 'under the pointer: %r' % shown()); move(5, 5); pg.wait_for_timeout(450); want(shown() == ['foldBtn'], 'folded again: %r' % shown()); pg.evaluate("() => document.getElementById('tbFold').click()")
    # attached to the window's edges, going along with it
    side = lambda: next((c[7:] for c in pg.evaluate("() => document.body.className").split() if c.startswith('tbdock-')), '')
    # 2.7.1: from the start it is the last row of the chat itself, under the posts, as wide as they are
    lg, ir, bx0 = R('#log'), R('#inputRow'), R('#box')
    want(side() == '' and not pg.evaluate("() => document.body.classList.contains('tbapart')") and lg[3] <= ir[1] + 1 and ir[3] <= bx0[3] and ir[0] >= bx0[0] and ir[2] <= bx0[2], 'the line is not under the posts: %r %r %r' % (lg, ir, bx0))
    you = R('#youPanel'); want(you[0] >= ir[2] - 1 or you[2] <= ir[0] + 1 or you[3] - you[1] == 0, 'it runs under your avatar: %r %r' % (you, ir))
    pg.evaluate("() => document.querySelector('#tbSeg [data-tb=dock]').click()"); pg.wait_for_timeout(120); want(side() == 'bottom', 'Attached does not attach it: %r' % side())
    grip = lambda: mid('#tbGrip')
    drag(*grip(), 1000, 780); want(side() == '', 'dragged away it is still attached: %r' % side())
    bx = R('#box'); drag(*grip(), bx[0] + 30, bx[1] - 18); want(side() == 'top' and abs(R('#inputRow')[3] - R('#box')[1]) < 3, 'on top: %r' % side())
    h = R('#head'); drag(h[0] + (h[2] - h[0]) * .6, h[1] + 8, h[0] + (h[2] - h[0]) * .6 + 90, h[1] + 98); want(R('#box')[1] > bx[1] + 60 and abs(R('#inputRow')[3] - R('#box')[1]) < 3 and abs(R('#inputRow')[0] - R('#box')[0]) < 3, 'it does not go along with the window')
    bx = R('#box'); drag(*grip(), bx[2] + 18, bx[3] - 60); want(side() == 'right' and abs(R('#inputRow')[0] - R('#box')[2]) < 3, 'at the right: %r' % side())
    # settings profiles
    pg.evaluate("() => document.getElementById('gear').click()"); want(sent('profiles') == [''], 'the gear asks for no profiles')
    call('cbProfiles', dict(list=[dict(name='Smart lookback (default)', note='', changes=[]), dict(name='Fewest tokens', note='', changes=[['a', 'b', 'c']])], now='Smart lookback (default)', last='', undo=False))
    pg.evaluate("() => document.getElementById('profNext').click()"); want(pg.inner_text('#profName') == 'Fewest tokens' and pg.inner_text('#profUse') == 'Use', 'the next profile'); pg.evaluate("() => document.getElementById('profUse').click()"); want(sent('profile') == ['Fewest tokens'], 'used: %r' % sent('profile')); shot(pg, 'gear'); pg.evaluate("() => document.getElementById('gear').click()")
    # a ping: only while the box is closed
    call('cbPinged', dict(who='Nazeem', text='@Dragonborn hello', where='World [Chat]')); want(pg.locator('#pings .ping').count() == 0, 'a card over the open box')
    call('cbType', '0'); call('cbPinged', dict(who='Nazeem', text='@Dragonborn hello', where='World [Chat]')); want(pg.inner_text('#pings .ping').split() == ['N', 'Nazeem', 'World', '[Chat]', 'Dragonborn', 'hello'], 'the card: %r' % pg.inner_text('#pings')); shot(pg, 'ping')

    # ---- Oculory's World page
    pg = b.new_page(viewport={'width': 1500, 'height': 900}); pg.on('pageerror', lambda e: errors.append('browser: ' + str(e)))
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'browser.html').as_uri()); pg.wait_for_timeout(250)
    call('obInit', dict(player='Dragonborn', version='t', page={}, backlog=BACK, world=True, sn=True, people=[], pictures={}, shorts=[], key=dict(mod=1, code=0, own=0), pause=False, quote=dict(rows=2, flare=True, style='discord', fold=False)))
    call('obShow', dict(world=True)); call('cbWorld', dict(rev=1, enabled=True, reactions=True, roster=ROSTER, you={'name': 'Dragonborn'}, boosts=[dict(id='spark', name='Spark', cost=10)], trade={'on': True}))
    pg.fill('#url', 'world'); pg.press('#url', 'Enter'); pg.wait_for_timeout(250)
    line = lambda i: '[data-post="%d"] .txw' % i
    item = lambda t: (pg.click('#wcMenu .mi:has(span:text-is("%s"))' % t), pg.wait_for_timeout(60))
    raw = lambda: pg.evaluate("() => OcTags.raw(document.getElementById('wcIn'))")
    pg.hover(line(105)); pg.wait_for_timeout(60); want(pg.locator('#wcBar button').count() == 7, 'browser: the bar'); shot(pg, 'browser_bar')
    pg.click(line(105), button='right'); want(pg.evaluate("() => [...document.querySelectorAll('#wcMenu .mi')].map(e => e.textContent)") == ['Add Reaction or Hype', 'Reply', 'Forward', 'Copy Text', 'Whisper to Belethor', 'Report Post'], 'browser: the menu'); item('Forward'); item('World')
    pg.fill('#wcIn', 'look'); pg.press('#wcIn', 'Enter'); want(json.loads(sent('world')[-1])['text'] == 'look Forwarded from Belethor: "WTS a tusk, one owner"', 'browser: passed on as %r' % sent('world')[-1])
    pg.click(line(104), button='right'); item('Reply'); pg.type('#wcIn', 'only @'); pg.wait_for_timeout(60); want(pg.locator('#wcSug button').count() >= 6, 'browser: @ alone brings nobody'); pg.type('#wcIn', 'far'); pg.press('#wcIn', 'Enter'); pg.type('#wcIn', 'does'); shot(pg, 'browser_called')
    want(pg.input_value('#wcIn') == 'only Farkas does' and raw() == 'only @Farkas does', 'browser: called: %r' % raw()); want(pg.inner_text('.octags') == 'only Farkas does' and pg.inner_text('.octags b') == 'Farkas', 'browser: the name has no colour of its own')
    call('cbAdd', dict(id=60, cat='world', speaker='Hulda', text='a new one', target='chat|id=160', time=now)); pg.wait_for_timeout(500); want(raw() == 'only @Farkas does', 'browser: a post that came in changed the line: %r' % raw())
    pg.press('#wcIn', 'Enter'); want(json.loads(sent('world')[-1]) == dict(type='chat', text='only @Farkas does', re=104), 'browser: answered with %r' % sent('world')[-1])
    pg.click('#wcIn'); pg.keyboard.press('Control+ArrowUp'); pg.wait_for_timeout(100); pg.keyboard.type('!'); pg.keyboard.press('Enter'); want([json.loads(x) for x in sent('wcedit')] == [dict(id=103, text='it was a dragon, honest ||probably||!')], 'browser: edited: %r' % sent('wcedit'))
    a, c = pg.locator(line(101)).bounding_box(), pg.locator(line(102) + ' .oemo').bounding_box(); pg.mouse.move(a['x'] + 1, a['y'] + 8); pg.mouse.down(); pg.mouse.move(c['x'] + c['width'] + 3, c['y'] + 8, steps=8); pg.mouse.up(); pg.keyboard.press('Control+c')
    want(sent('clip')[-1:] == ['Ysolda: anyone seen my tusk? big one, slightly used\nLydia: I am sworn to carry it :crabrage:'], 'browser: words over two posts: %r' % sent('clip')[-1:])
    pg.click(line(103), button='right'); item('Delete Post'); want(not sent('wcdel'), 'browser: deleted without asking'); item('Click again to delete it'); want(sent('wcdel') == ['103'], 'browser: deleted')
    pg.click(line(103) + ' .mspoil'); pg.wait_for_timeout(60); call('cbAdd', dict(id=61, cat='world', speaker='Hulda', text='another', target='chat|id=161', time=now)); pg.wait_for_timeout(500); want(pg.evaluate("s => document.querySelector(s).classList.contains('on')", line(103) + ' .mspoil'), 'browser: an open spoiler closed by itself')
    want(pg.evaluate("s => [...document.querySelectorAll(s)].map(e => e.textContent)", line(104) + ' .at') == ['Dragonborn', 'Ulfric Stormcloak'], 'browser: who is called stands there with the @')
    # 2.9.8: one menu at a time: the words of a post have the post's, its writer's name the page's, and so does the page beside them
    menus = lambda: pg.evaluate("() => [document.getElementById('wcMenu').offsetWidth ? 'post' : '', document.getElementById('ocCtxMenu') ? document.querySelector('#ocCtxMenu .oc-ctx-h').textContent : ''].join()")
    for where, which in ((line(105), 'post,'), ('.view.on [data-post="105"] .n', ',Belethor'), ('#wcIn', ','), (line(105), 'post,'), ('.view.on [data-act=chan][data-c=party]', ',Page')):
        pg.click(where, button='right'); pg.wait_for_timeout(60); want(menus() == which, 'browser: a right click on %s opens %r' % (where, menus()))
    pg.keyboard.press('Escape'); pg.wait_for_timeout(60); want(menus() == ',', 'browser: Escape leaves %r open' % menus())
    pg.click('[data-act=wcplus]'); want(pg.evaluate("() => [...document.querySelectorAll('#wcMenu .mi span:nth-child(2)')].map(e => e.textContent)") == PLUS, 'browser: behind the +'); shot(pg, 'browser_plus'); pg.click('#wcMenu .mi >> nth=0'); want(sent('shareimg') == [''], 'browser: Share sends nothing')
    call('cbSnap', dict(state='attach', file='player_snap_1.jpg')); pg.fill('#wcIn', 'look at this'); pg.press('#wcIn', 'Enter'); n = len(sent('world')); call('cbSnap', dict(state='ready', file='player_snap_1.jpg', desc='a cat')); want(len(sent('world')) == n + 1 and json.loads(sent('world')[-1]) == dict(type='chat', text='look at this', pic='player_snap_1.jpg', pics=['player_snap_1.jpg']), 'browser: the picture went out as %r' % sent('world')[-1]); want(pg.locator('.slot').count() == 0, 'browser: the slot is still full')
    call('cbSettings', dict(style=dict(quoteStyle='block'), typeBox=dict(fold=True))); pg.wait_for_timeout(500); want(pg.locator('.qd').count() == 0 and pg.locator('.quote').count() > 0, "browser: the chatbox's way of showing what is answered is not taken over")
    pg.mouse.move(5, 5); pg.wait_for_timeout(60); want(pg.evaluate("() => [...document.querySelectorAll('.tbtns .tbx')].filter(e => e.offsetWidth).length") == 1, 'browser: the buttons do not fold'); f = pg.locator('.tbtns .fold1').bounding_box(); pg.mouse.move(f['x'] + 8, f['y'] + 8); pg.wait_for_timeout(60); want(pg.evaluate("() => [...document.querySelectorAll('.tbtns .tbx')].filter(e => e.offsetWidth).length") == 6, 'browser: folded under the pointer')
    b.close()
for x in problems: print('PROBLEM', x)
for x in errors: print('ERROR', x)
print('posts as on Discord work in the chatbox and on the World page' if not problems and not errors else '%d problems, %d errors' % (len(problems), len(errors)))
sys.exit(bool(problems or errors))
