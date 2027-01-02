"""The gods' curses and the moderators (2.4.0): what a curse does to faces and names in the chatbox (index.html) and in Oculory
(browser.html), the notices on a SkyBook page, reporting from both, and the moderators' page.

Run from the repository: python3 tests/chatbox/test_curses.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
"""
import json, os, pathlib, re, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-curses-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
now = int(time.time() * 1000)
# the book as the plugin has it: { "id", "God", "Name", Kind, "what", "worse" }
BOOK = [dict(id=m[0], god=m[1], name=m[2], kind=m[3], what=m[4].replace('\\"', '"'), worse=m[5].replace('\\"', '"')) for m in
        re.findall(r'\{\s*"([a-z-]+)",\s*"([^"]+)",\s*"([^"]+)",\s*(\w+),\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"', (ROOT / 'src' / 'CurseCore.h').read_text(encoding='utf-8'))]
assert len(BOOK) == 80, len(BOOK)
def cu(i, hours=8): c = next(x for x in BOOK if x['id'] == i); return dict(id=i, name=c['name'], god=c['god'], kind=c['kind'], what=c['what'], why='posting the same thing over and over', worse=False, posts=4, hours=hours, left=24 - hours)
ON = {'Hulda': 'citizen', 'Lydia': 'somebody', 'Farkas': 'it-looks-back', 'Ysolda': 'going-off', 'Belethor': 'that-picture', 'Nazeem': 'not-my-face', 'Hod': 'engaged-again', 'Gerdur': 'early-obituary', 'Mikael': 'matchmaker', 'Alvor': 'friend-of-nobody', 'Sven': 'open-season', 'Faendal': 'tusks'}
(WORK / 'avatars').mkdir()
def face(k):   # a drawn stand-in for a portrait
    im = Image.new('RGB', (128, 128), 'hsl(%d,35%%,35%%)' % (k * 37 % 360)); d = ImageDraw.Draw(im)
    d.ellipse((20, 78, 108, 170), fill='hsl(%d,50%%,55%%)' % (k * 71 % 360)); d.ellipse((38, 26, 90, 86), fill='#d9b08c'); d.ellipse((50, 48, 58, 56), fill='#222'); d.ellipse((70, 48, 78, 56), fill='#222'); d.arc((52, 56, 76, 74), 20, 160, fill='#722', width=3)
    im.save(WORK / 'avatars' / ('f%d.png' % k)); return 'avatars/f%d.png' % k
ROSTER = [{'name': n, 'role': 'Townsfolk', 'group': 'local', 'color': '#7fc8ff', 'avatar': face(i), 'curse': cu(c)} for i, (n, c) in enumerate(ON.items())]
ROSTER += [{'name': 'Adrianne', 'role': 'Blacksmith', 'group': 'local', 'avatar': face(20)}, {'name': 'Stendarr', 'role': 'god of mercy', 'group': 'divine'}]
LINES = [dict(id=i + 1, cat='world', speaker=n, text='A fine day.', target='chat|id=%d' % (i + 11), time=now) for i, n in enumerate([*ON, 'Adrianne', 'Stendarr'])]
problems = []
def want(ok, what):
    if not ok: problems.append(what)
with sync_playwright() as p:
    b = p.chromium.launch()
    def page(name, size):
        pg = b.new_page(viewport=size); pg.on('pageerror', lambda e: problems.append(name + ': ' + str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}"); pg.goto((WORK / name).as_uri()); pg.wait_for_timeout(400); return pg
    def call(pg, f, d): pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]); pg.wait_for_timeout(200)
    def sent(pg, cmd): return [s.split('\x1f', 1)[1] for s in pg.evaluate("() => window.__sent") if s.startswith(cmd + '\x1f')]
    def shot(pg, n):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, n + '.png'))
    pg = page('index.html', {'width': 1920, 'height': 1080})
    call(pg, 'cbInit', dict(settings={'tab': 'world', 'layout': {'x': 0.02, 'y': 0.1, 'w': 0.4, 'h': 0.8}}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input', open=True, history=300, names=[r['name'] for r in ROSTER]))
    pg.evaluate("() => window.cbFocus('{}')")
    you = {'name': 'Dragonborn', 'flare': 3, 'curse': cu('going-off', 20)}
    world = dict(enabled=True, mods=True, roster=ROSTER, you=you, panel={'show': True, 'float': True, 'pos': {'x': 0.6, 'y': 0.4}})
    call(pg, 'cbWorld', world); call(pg, 'cbMany', {'messages': LINES}); shot(pg, 'chat')
    t = pg.inner_text('#log')
    want('Citizen 4,417' in t and 'Somebody' in t and 'Hulda' not in t and 'Lydia' not in t, 'the chat names them: %r' % t)
    for n, c in (('Hulda', 'cu-citizen'), ('Lydia', 'cu-somebody'), ('Ysolda', 'cu-going-off'), ('Belethor', 'cu-that-picture')):
        want(pg.locator('#log .wav[data-name="%s"].%s' % (n, c)).count() == 1, n + ' does not wear ' + c)
    want(pg.locator('#log .wav[data-name="Farkas"] .cu-eyeball').count() == 1, 'no eye looks back')
    want(pg.locator('#log .wav[data-name="Sven"] .cu-draw').count() == 1 and pg.locator('#log .wav[data-name="Faendal"] .cu-draw').count() == 1, 'nothing is drawn on them')
    eye = lambda: pg.evaluate("() => document.querySelector('#log .cu-eyeball').style.getPropertyValue('--ex')")
    pg.mouse.move(1800, 500); pg.wait_for_timeout(120); right = eye(); pg.mouse.move(2, 500); pg.wait_for_timeout(120); want(right.endswith('px') and right != eye(), 'the eye does not follow: %s %s' % (right, eye()))
    want(pg.evaluate("n => { const i = document.querySelector('#log .wav[data-name=\"Nazeem\"] img'); return i && i.src.split('/').pop() }", '') not in (None, 'f5.png'), 'Nazeem still has his own face')
    pg.mouse.move(1500, 100); pg.locator('#log .wav[data-name="Ysolda"]').hover(); pg.wait_for_timeout(500)
    t = pg.inner_text('#nameCard'); want('Cursed by Namira: ' in t and '16 hours to go' in t, 'her card says %r' % t); shot(pg, 'card')
    pg.mouse.move(1500, 100); pg.locator('#youPanel .av').first.hover(); pg.wait_for_timeout(500); want('Cursed by Namira' in pg.inner_text('#youCard'), 'your card: %r' % pg.inner_text('#youCard')); shot(pg, 'you')
    pg.mouse.move(1500, 100); pg.locator('#log .wname', has_text='Adrianne').first.click(button='right'); pg.wait_for_timeout(200)
    pg.get_by_text('Report to the Gods', exact=True).click(); want([json.loads(x)['name'] for x in sent(pg, 'report')] == ['Adrianne'], 'the name menu sent %s' % sent(pg, 'report'))
    pg.evaluate("() => { window.__sent.length = 0 }"); box = pg.locator('#input'); box.click(); box.fill('/report Belethor keeps lying about me'); shot(pg, 'typed'); box.press('Enter'); pg.wait_for_timeout(150)
    want([json.loads(x) for x in sent(pg, 'report')] == [{'name': 'Belethor', 'why': 'keeps lying about me'}] and not sent(pg, 'send'), '/report sent %s, %s' % (sent(pg, 'report'), sent(pg, 'send')))
    call(pg, 'cbWorld', dict(world, mods=False)); pg.locator('#log .wname', has_text='Adrianne').first.click(button='right'); pg.wait_for_timeout(200); want(pg.get_by_text('Report to the Gods', exact=True).count() == 0, 'reports with the moderators off')

    pb = page('browser.html', {'width': 1500, 'height': 950})
    call(pb, 'obInit', dict(player='Dragonborn', world=True, sn=True, backlog=LINES)); call(pb, 'obShow', dict(people=[dict(name=n, role='of the channel', group='notable') for n in ('Farkas', 'Nazeem')], world=True)); call(pb, 'cbWorld', world)
    call(pb, 'obGo', {'at': 'tab:world'}); shot(pb, 'world'); t = pb.inner_text('.view.on'); want('Citizen 4,417' in t, 'Oculory\'s chat: %r' % t[:300])
    for n, words in (('Hod', 'is engaged to'), ('Gerdur', 'In loving memory of Gerdur'), ('Mikael', 'is in a relationship with'), ('Alvor', 'None who would admit it'), ('Farkas', 'Cursed by Hermaeus Mora')):
        c = next(r for r in ROSTER if r['name'] == n)['curse']
        call(pb, 'obGo', {'at': 'p:' + n}); call(pb, 'obProfile', dict(name=n, posts=[], role='Townsfolk', curse=c, friends={'list': ['Adrianne']})); pb.wait_for_timeout(200)
        t = pb.inner_text('.view.on'); want(words in t and 'Cursed by ' + c['god'] in t, n + '\'s page: %r' % t[:500]); shot(pb, 'page_' + n)
    pb.evaluate("() => { window.__sent.length = 0 }"); pb.locator('.view.on .btns button', has_text='Report').first.click(); call(pb, 'obCases', dict(on=True, divine='Stendarr', prince='Clavicus Vile', active=[], resolved=[], sanctions={})); pb.wait_for_timeout(200)   # 2.9.0: a case in the Resolution Center, about them
    want(pb.input_value('.rc-form select[name=accused]') == 'Farkas', 'the report is about %r' % pb.input_value('.rc-form select[name=accused]'))
    pb.fill('.rc-form textarea[name=why]', 'keeps howling at night'); shot(pb, 'report'); pb.click('.rc-form button[type=submit]'); pb.wait_for_timeout(100)
    want([(x['accused'], x['why']) for x in map(json.loads, sent(pb, 'caseFile'))] == [('Farkas', 'keeps howling at night')], 'the page sent %s' % sent(pb, 'caseFile'))
    call(pb, 'obTold', {'text': 'Stendarr and Clavicus Vile will look at what Farkas wrote.'}); want(pb.locator('.told').count() == 1, 'no answer shown'); shot(pb, 'told')
    call(pb, 'obGo', {'at': 'tab:mods'}); want(sent(pb, 'mods') == [''], 'the page asks for nothing')
    call(pb, 'obMods', dict(on=True, divine='Stendarr', prince='Clavicus Vile', silent=[{'who': 'nazeem', 'hours': 3}], book=BOOK, cursed=[dict(cu(c), who=n) for n, c in ON.items()],
        log=[dict(ago=0, god='Clavicus Vile', who='Nazeem', what='silence', why='keeps coming back to Ysolda only to hurt her'), dict(ago=0, god='Stendarr', who='Hod', what='warning', why='keeps posting the same thing over and over'), dict(ago=2, god='Clavicus Vile', who='Hulda', what='curse: Citizen 4,417', why='told where Lydia is'), dict(ago=3, god='Stendarr', who='Alvor', what='nothing', why='was reported')]))
    pb.wait_for_timeout(200); shot(pb, 'mods'); t = pb.inner_text('.view.on')
    want('Clavicus Vile' in t and 'Nazeem \u00b7 3 hours' in t and pb.locator('.mdcurse').count() == 80, 'the moderators\' page: %r' % t[:400])
    pb.locator('.mdgods button', has_text='Sheogorath').click(); pb.wait_for_timeout(100); want(3 <= pb.locator('.mdcurse').count() < 12, 'one god\'s curses: %d' % pb.locator('.mdcurse').count()); pb.locator('.mdbook').scroll_into_view_if_needed(); shot(pb, 'mods_book')
    call(pb, 'obMods', dict(on=False, divine='', prince='', silent=[], book=[], cursed=[], log=[])); pb.wait_for_timeout(1700); want('switched off' in pb.inner_text('.view.on'), 'off is not said')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
print('\n'.join(problems) if problems else 'curses and moderators: faces, names, notices, reports and the page')
sys.exit(1 if problems else 0)
