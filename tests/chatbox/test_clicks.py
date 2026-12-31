"""Clicks, and the pages' work between them (2.6.1).

Run from the repository: python3 tests/chatbox/test_clicks.py
Needs: pip install playwright; playwright install chromium.
In the chatbox: a left click on a name or a face puts @Name into the line, Shift+click whispers, a right click opens the
menu; a right click on a post's words opens its menu, which copies and answers; @ suggests names; the arrow keys bring back what was sent; Windows' cursor (hw) and clicks that carry their own place; only the last lines are laid out and the rest come when
you scroll up; a push of what changed reaches the names it is about, keeps a whisper a whisper and leaves your reading
place alone; a page that missed a push asks for all of it; the notices' switches hide what they say.
In the browser: names and faces lead to their page wherever they stand, also while the page keeps being drawn again; a
closed browser draws nothing; earlier lines come when asked for.
"""
import json, pathlib, shutil, subprocess, sys, tempfile, time
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-clicks-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
problems, errors = [], []
now = int(time.time() * 1000)
PEOPLE = ['Ysolda', 'Hulda', 'Lydia', 'Nazeem', 'Belethor', 'Farkas', 'Gerdur', 'Hod', 'Mikael', 'Sven', 'Faendal', 'Alvor']
person = lambda n, **k: dict(dict(name=n, role='of the channel', group='notable', color='#aabbcc'), **k)
ROSTER = [person(n) for n in PEOPLE] + [person('Citizen %d' % i) for i in range(300)]
LINES = [dict(id=i, cat='world', speaker=PEOPLE[i % 12], text='line %d of the day' % i, target='chat|id=%d' % (100 + i), time=now - 900000 + i * 100) for i in range(400)]
WORLD = dict(rev=1, enabled=True, history=1000, roster=ROSTER, you={'name': 'Dragonborn'}, shows={'friends': True}, trade={'on': False}, panel={'show': True, 'float': True, 'pos': {'x': .8, 'y': .8}})


def want(ok, what):
    if not ok: problems.append(what)


with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1920, 'height': 1080})
    pg.on('pageerror', lambda e: errors.append('chatbox: ' + str(e)))
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'index.html').as_uri()); pg.wait_for_timeout(500)
    call = lambda fn, d='': (pg.evaluate("([f,a]) => window[f](a)", [fn, d if isinstance(d, str) else json.dumps(d)]), pg.wait_for_timeout(40))
    sent = lambda k: [s.split('\x1f', 1)[1] for s in pg.evaluate("() => window.__sent.slice()") if s.startswith(k + '\x1f')]
    val = lambda: pg.evaluate("() => document.getElementById('input').value")
    # the plugin's answer got lost (a page still loading): the page asks again until it is started, and shows itself then
    want(len(sent('ready')) == 1 and pg.evaluate("() => document.getElementById('box').offsetHeight") == 0, 'the page did not ask to be started')
    pg.wait_for_timeout(3300); want(len(sent('ready')) == 2, 'the page asked %d time(s) to be started' % len(sent('ready')))
    call('cbInit', dict(settings={'tab': 'world', 'layout': {'x': .3, 'y': .2, 'w': .35, 'h': .5}}, messages=LINES, player='Dragonborn', world=True, host='test', sn=True, role='feed'))
    want(pg.evaluate("() => document.getElementById('box').offsetHeight") > 100, 'the box does not show')
    call('cbReact', dict(all=[dict(id=490 + i, likes=['Hulda'], dislikes=[], boosts=[0] * 6, boostedBy=[[]] * 6, emojis=[dict(e='\U0001F44D', who=['Hulda'])], mine=0, myEmoji='', myBoosts=[0] * 6) for i in range(5)]))
    want(pg.locator('#log .rx.emo').count() >= 5, 'the reactions sent together do not show')
    call('cbWorld', WORLD)
    laid = lambda: pg.evaluate("() => [...document.querySelectorAll('#log > .msg')].filter(e => e.offsetHeight).length")
    want(60 <= laid() <= 120, 'lines laid out: %d of 400' % laid())
    call('cbType', {'names': [], 'obKey': 0, 'mouse': 1.0}); pg.wait_for_timeout(200)

    def at(sel, text=None):   # the last one in view
        return pg.evaluate("""([s, t]) => { const L = document.getElementById('log').getBoundingClientRect(); const l = [...document.querySelectorAll('#log ' + s)].filter(e => { const r = e.getBoundingClientRect(); return r.height && r.top > L.top && r.bottom < L.bottom && (!t || e.dataset.name === t); });
            const r = l[l.length - 1].getBoundingClientRect(); return { x: (r.left + r.width / 2) / (innerWidth - 1), y: (r.top + r.height / 2) / (innerHeight - 1), who: l[l.length - 1].dataset.name }; }""", [sel, text])

    def click(a, button=0, **mods):
        k = dict(c=False, s=False, a=False); k.update(mods)
        call('cbKeys', [dict(t='pos', x=.01, y=.01, hw=True), dict(k, t='md', b=button, x=a['x'], y=a['y']), dict(k, t='mu', b=button, x=a['x'], y=a['y'])])

    n = at('.wname.name'); click(n); want(val() == '@%s ' % n['who'], 'a click on a name gave %r' % val())
    want(pg.evaluate("() => document.getElementById('vcur').className") == '', "the page draws a cursor beside Windows'")
    f = at('.wav[data-name]'); click(f); want(val().endswith('@%s ' % f['who']) and val().count('@') == 2, 'a click on a face gave %r' % val())
    click(f, 0, s=True); want('Whisper to ' + f['who'] in pg.evaluate("() => document.getElementById('input').placeholder"), 'Shift+click on a face does not whisper')
    # a push of what changed: the whisper stays one, the name follows
    call('cbWorld', dict(after=1, rev=2, some=[person('Hulda', color='#ff0000', flare=3)]))
    want('Whisper to ' + f['who'] in pg.evaluate("() => document.getElementById('input').placeholder"), "a push ended the whisper being written")
    want(pg.evaluate("() => getComputedStyle([...document.querySelectorAll('#log .wname.name')].filter(e => e.dataset.name === 'Hulda').pop()).color") == 'rgb(255, 0, 0)' or
         pg.evaluate("() => [...document.querySelectorAll('#log .wname.name')].filter(e => e.dataset.name === 'Hulda').pop().className.indexOf('flare3') > 0"), "Hulda's name did not change")
    call('cbWorld', dict(after=2, rev=3, gone=['Nazeem']))
    call('cbKeys', [dict(t='key', k='Escape', c=False, s=False, a=False)])
    call('cbWorld', dict(after=9, rev=10, some=[person('Hulda')])); want(sent('worldFull') == [''], 'a missed push was not noticed: %r' % sent('worldFull'))
    call('cbType', {'names': [], 'obKey': 0, 'mouse': 1.0})
    click(at('.wname.name'), 1); want(pg.locator('.nmItem').count() >= 4, 'a right click on a name opens no menu')   # (the game's right button is 1)
    m = pg.evaluate("() => [...document.querySelectorAll('.nmItem')].map(e => e.textContent)"); want('Whisper' in m and 'Mention' in m, 'the menu says %r' % m)
    pg.locator('.nmItem', has_text='Who Is').dispatch_event('click'); want(len(sent('whois')) == 1 and pg.locator('.nmItem').count() == 0, 'Who Is asked for %r' % sent('whois')); click(at('.wname.name'), 1)
    click({'x': .01, 'y': .01}); want(pg.locator('.nmItem').count() == 0, 'a click elsewhere leaves the menu open')
    click(at('.wav[data-name]'), 1); want(pg.locator('.nmItem').count() >= 4, 'a right click on a face opens no menu'); click({'x': .01, 'y': .01})
    # names as you type them: from two letters on, the best next to the line, the arrow keys, a click
    key = lambda k, **m: call('cbKeys', [dict(dict(t='key', k=k, c=False, s=False, a=False), **m)])
    typed = lambda t: call('cbKeys', [dict(t='ch', c=c) for c in t])
    whole = lambda: pg.evaluate("() => OcTags.raw(document.getElementById('input'))")   # 2.6.6: with the @ of those called
    names = lambda: pg.evaluate("() => { const s = document.getElementById('suggest'); return s.offsetHeight ? [...s.children].map(e => [e.querySelector('.sn').textContent, Math.round(e.getBoundingClientRect().top), e.className === 'sel']) : []; }")
    pg.evaluate("() => { const i = document.getElementById('input'); i.value = ''; i.dispatchEvent(new Event('input')); }")
    typed('who saw @f'); want({x[0] for x in names()} == {'Faendal', 'Farkas'}, 'one letter: %r' % names())   # 2.6.6: from the @ on
    typed('a'); l = names(); want([x[0] for x in l] == ['Farkas', 'Faendal'], 'the names for @fa: %r' % l)
    want(len(l) == 2 and l[1][1] < l[0][1] and l[0][2], 'the list does not grow upwards from the best: %r' % l)
    if len(sys.argv) > 1: pg.screenshot(path=sys.argv[1] + '-names.png')
    key('ArrowUp'); want([x[2] for x in names()] == [False, True], 'the arrow key does not go up the list'); key('Enter')
    want(val() == 'who saw Faendal ' and whole() == 'who saw @Faendal ' and names() == [], 'Enter gave %r' % val()); typed('or @far'); l = names()
    want([x[0] for x in l] == ['Farkas'], 'a second name: %r' % l)
    r = pg.evaluate("() => { const r = document.querySelector('#suggest div').getBoundingClientRect(); return { x: (r.left + 30) / (innerWidth - 1), y: (r.top + r.height / 2) / (innerHeight - 1) }; }")
    click(r); want(whole() == 'who saw @Faendal or @Farkas ', 'a click on a suggestion gave %r' % whole())
    # what was sent comes back with the arrow keys; the line begun waits below it
    key('Enter'); call('cbType', {'names': [], 'obKey': 0, 'mouse': 1.0, 'typed': ['line %d' % i for i in range(30)]})
    typed('x'); key('ArrowUp'); want(val() == 'line 29', 'the newest line sent: %r' % val())
    for i in range(40): key('ArrowUp')
    want(val() == 'line 5', '25 lines are kept: %r' % val())
    for i in range(25): key('ArrowDown')
    want(val().endswith('x') and 'line' not in val(), 'the line begun is gone: %r' % val())
    k = pg.evaluate("() => window.__sent.filter(s => s.indexOf('typed\\x1f') === 0)"); want(len(k) == 1 and 'who saw @Faendal or @Farkas' in k[0], 'what was sent is not kept: %r' % k)
    # scrolled up: more lines come, what is read stays
    pg.evaluate("() => { document.getElementById('log').scrollTop = 100; }"); pg.wait_for_timeout(200)
    want(laid() > 130, 'scrolling up brought no more lines: %d' % laid())
    top = pg.evaluate("() => document.getElementById('log').scrollTop"); want(top > 300, 'the reading place jumped: %d' % top)
    call('cbWorld', dict(WORLD, rev=20)); after = pg.evaluate("() => document.getElementById('log').scrollTop"); want(abs(after - top) < 60, 'a push moved the reading place: %d to %d' % (top, after))
    # the notices' switches
    call('cbAdd', dict(id=9001, cat='world', speaker='', text='Friend request: Lydia > Ysolda', target='system', time=now)); call('cbAdd', dict(id=9002, cat='notification', speaker='', text='Lockpicking increased to 34', time=now))
    want(pg.locator('#log .nk-friends').count() == 1, 'a friend request is not known as one'); want(pg.locator('#log .n-skill').count() == 1, "the game's notifications lost their kinds")
    call('cbWorld', dict(after=20, rev=21, shows={'friends': False})); want(pg.evaluate("() => document.querySelector('#log .nk-friends').offsetHeight") == 0, 'the switch hides nothing')

    # 2.6.6: a post's words: a right click opens the post's menu (test_posts.py has the rest), a click alone does nothing; 2.6.3: blocks are a kind of notice; the
    # buttons of the line; the hotkeys' switch; the faces in the middle of their column
    call('cbWorld', dict(after=21, rev=22, shows={'friends': True, 'blocks': True})); call('cbAdd', dict(id=9003, cat='world', speaker='', text='Hulda blocked Nazeem on SkyBook.', target='system', time=now))
    want(pg.locator('#log .nk-blocks').count() == 1 and pg.locator('#noticeRows [data-notice=blocks]').count() == 1, 'a block is not a kind of notice of its own')
    pg.evaluate("() => { const l = document.getElementById('log'); l.scrollTop = l.scrollHeight; const i = document.getElementById('input'); i.value = ''; }"); pg.wait_for_timeout(150)
    chip = lambda: pg.evaluate("() => { const c = document.getElementById('replyChip'); return c.offsetWidth ? c.innerText.replace(/\\s+/g, ' ') : ''; }")
    words = pg.evaluate("() => { const L = document.getElementById('log').getBoundingClientRect(); const l = [...document.querySelectorAll('#log .msg[data-wid] .txt')].filter(e => { const r = e.getBoundingClientRect(); return r.height && r.top > L.top && r.bottom < L.bottom; }).pop(); const r = l.getBoundingClientRect(); return { x: (r.left + 20) / (innerWidth - 1), y: (r.top + r.height / 2) / (innerHeight - 1), t: l.textContent, who: l.closest('.msg').querySelector('.name').dataset.name, id: +l.closest('.msg').dataset.wid }; }")
    pick = lambda t: (pg.evaluate("t => [...document.querySelectorAll('#postMenu .pmi')].filter(e => e.firstChild.textContent === t)[0].click()", t), pg.wait_for_timeout(60))
    click(words); want(chip() == '' and not sent('clip'), 'a click alone on the words did something: %r' % chip())
    click(words, 1); pick('Copy Text'); want(sent('clip')[-1:] == [words['t']] and len(sent('clip')) == 1, 'the menu copied %r' % sent('clip')); want(chip() == '' and pg.locator('.nmItem').count() == 0, 'copying did something else too')
    click(words, 1); pick('Reply'); want(words['who'] in chip() and words['t'][:8] in chip(), 'the menu does not answer the post: %r' % chip())
    if len(sys.argv) > 1: pg.screenshot(path=sys.argv[1] + '-reply.png')
    typed('so true'); key('Enter'); s = json.loads(sent('world')[-1]); want(s.get('re') == words['id'] and s['text'] == 'so true', 'the answer went as %r' % s); want(chip() == '', 'the quote stayed')
    call('cbType', {'names': [], 'obKey': 0, 'mouse': 1.0, 'only': True})
    want(pg.locator('#youPanel .ract').count() == 0, 'buttons under your avatar still')   # 2.7.1: the line you type in has them
    want(pg.evaluate("() => getComputedStyle(document.getElementById('onlyRow')).display + document.getElementById('onlyToggle').className") == 'blocktoggle on', 'the switch for other hotkeys'); pg.evaluate("() => document.getElementById('onlyToggle').click()"); want(sent('only') == ['0'], 'its click sends %r' % sent('only'))
    pg.evaluate("() => document.getElementById('shortBtn').click()"); want(sent('filmshort') == [''], 'the film button sends nothing')
    call('cbSnap', dict(state='film', left=12, key='Enter')); want('12 s left' in pg.inner_text('#snapHint'), 'nothing says that it films'); call('cbSnap', dict(state='filmed')); want(not pg.is_visible('#snapHint'), 'the film goes on')
    pg.evaluate("() => document.getElementById('snapBtn').dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true }))"); want(sent('snap') == [''], 'the snip button sends nothing'); call('cbSnap', dict(state='cancel'))
    gap = pg.evaluate("() => { const m = [...document.querySelectorAll('#log .msg[data-wid]')].filter(e => e.offsetHeight).pop(), a = m.querySelector('.wav').getBoundingClientRect(), t = m.querySelector('.txt').getBoundingClientRect(), b = document.getElementById('log').getBoundingClientRect(); return [a.left - b.left, t.left - a.right]; }"); want(abs(gap[0] - gap[1]) < 3, 'the faces are not in the middle: %r' % gap)
    if len(sys.argv) > 1: pg.screenshot(path=sys.argv[1] + '-buttons.png')

    pb = b.new_page(viewport={'width': 1700, 'height': 950}); pb.on('pageerror', lambda e: errors.append('browser: ' + str(e)))
    pb.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pb.goto((WORK / 'browser.html').as_uri()); pb.wait_for_timeout(400)
    callb = lambda fn, d='': (pb.evaluate("([f,a]) => window[f](a)", [fn, d if isinstance(d, str) else json.dumps(d)]), pb.wait_for_timeout(40))
    callb('obInit', dict(player='Dragonborn', world=True, sn=True, backlog=LINES, closed=True)); callb('cbWorld', WORLD)
    callb('obGo', {'at': 'tab:world'}); had = pb.locator('.view.on .msg').count()
    callb('cbAdd', dict(id=9100, cat='world', speaker='Ysolda', text='while closed', target='chat|id=9100', time=now)); pb.wait_for_timeout(300)
    want('while closed' not in pb.inner_text('.view.on'), 'a closed browser draws')
    callb('obShow', dict(people=[person(n) for n in PEOPLE], world=True)); pb.wait_for_timeout(300)
    want('while closed' in pb.inner_text('.view.on'), 'an opened browser is behind'); want(had <= 100 and pb.locator('.view.on .msg').count() == 100, 'lines drawn: %d' % pb.locator('.view.on .msg').count())
    pb.locator('.wcmore').click(); pb.wait_for_timeout(200); want(pb.locator('.view.on .msg').count() == 250, 'earlier lines: %d' % pb.locator('.view.on .msg').count())
    pb.evaluate("""() => { let i = 0; window.__t = setInterval(() => { i++; cbReact(JSON.stringify({ id: 440 + i % 50, emojis: [{ e: '\\uD83D\\uDE02', who: ['Hod'] }], likes: [], dislikes: [], boosts: [], boostedBy: [] })); }, 40); }""")
    where = lambda: pb.evaluate("() => document.querySelector('#status').textContent")
    for page, sel in (('tab:world', '.msg .n'), ('tab:world', '.msg > .av'), ('book:feed', '.post .ph b'), ('book:feed', '.post .ph .av')):
        for k in range(4):
            callb('obGo', {'at': page})
            if page == 'book:feed' and pb.locator('[data-act="bookall"][data-v="1"]:not(.on)').count(): pb.locator('[data-act="bookall"][data-v="1"]').click(); pb.wait_for_timeout(100)
            r = pb.evaluate("""s => { const l = [...document.querySelectorAll('.view.on ' + s)].filter(e => { const r = e.getBoundingClientRect(); return r.top > 160 && r.bottom < 800 && r.width > 4 && document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2).closest(s) === e; }); if (!l.length) return null; const r = l[Math.floor(l.length / 2)].getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; }""", sel)
            if not r: problems.append('%s has no %s' % (page, sel)); break
            pb.mouse.move(*r); pb.mouse.down(); pb.wait_for_timeout(110); pb.mouse.up(); pb.wait_for_timeout(60)
            if '/skybook/' not in where(): problems.append('%s: a click on %s went nowhere (%s)' % (page, sel, where())); break
    b.close()

for e in errors: print('ERROR', e)
for x in problems: print('PROBLEM', x)
if errors or problems: sys.exit(1)
print('clicks on names and faces, the lines laid out, pushes of what changed and the notices\' switches work')
