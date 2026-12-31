"""Emojis of your own (2.7.1), in the chatbox while it types in the game, and on Oculory's World page.

Run from the repository: python3 tests/chatbox/test_emojis.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
In both: one is made in the panel's tab Yours (a picture asked for, the name taken from its file, a meaning by hand or
suggested, a kind, what it counts as), a name refused, one changed, one deleted (asked twice); it goes into the line by a
click, is drawn in posts (alone: large), as a reaction and in the tab of its kind, and stands there as its name when it is
gone or copied. Pages that did not ask take no notice of the plugin's answers. 2.8.0: many at once (asked for, dropped, read,
looked through and named, some left out, kept in one go), many deleted, a line to look for one, what they mean asked later."""
import json, pathlib, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
SHOTS = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else ''
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-emojis-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
PICS = WORK / 'pictures' / 'emojis'
PICS.mkdir(parents=True)
def frog(name, size, green, tear):   # a face of our own to try it with
    im = Image.new('RGBA', (512, 512)); d = ImageDraw.Draw(im)
    for x in (120, 392): d.ellipse((x - 80, 40, x + 80, 200), fill=green); d.ellipse((x - 48, 70, x + 48, 166), fill='white'); d.ellipse((x - 20, 100, x + 24, 144), fill='#15120c')
    d.ellipse((20, 120, 492, 470), fill=green); d.arc((150, 300, 362, 430), 200, 340, fill='#15120c', width=16)
    if tear: d.ellipse((90, 210, 140, 300), fill='#6fc3ff')
    im.resize(size, Image.LANCZOS).save(PICS / name)
frog('sadfrog_5.png', (128, 128), '#5fae54', True); frog('draft_1.png', (128, 128), '#d08a3a', False); frog('draft_2.png', (128, 128), '#7a5fd0', False)
im = Image.new('RGBA', (128, 48)); d = ImageDraw.Draw(im); d.rounded_rectangle((0, 8, 127, 40), 16, fill='#c9a35a'); d.ellipse((8, 0, 56, 47), fill='#8a5a2a'); im.save(PICS / 'cart_6.png')
OWN = [dict(c='sadfrog', f='sadfrog_5.png', m='a frog in tears, sorry for itself', k='faces', r=-1, was=['cryfrog']), dict(c='cart2', f='cart_6.png', m='a carriage', k='things', r=2, was=[])]
problems, errors = [], []
now = int(time.time() * 1000)
ROSTER = [dict(name=n, role='of the channel', group='notable', color='#c9a35a') for n in ('Ysolda', 'Lydia', 'Belethor')]
BACK = [dict(id=i, cat='world', speaker=w, text=t, target=g, time=now - 60000 + i) for i, (w, t, g) in enumerate([
    ('Ysolda', 'my carriage :cart2: broke down again :Sad_Frog:', 'chat|id=101'), ('Lydia', ':sadfrog:', 'chat|id=102'), ('Belethor', 'an old one :cryfrog: and :sweetroll: at 12:300:45, :nosuch:', 'chat|id=103')], 1)]
REACT = dict(id=101, emojis=[dict(e=':sadfrog:', who=['Lydia', 'Belethor'])], boosts=[], boostedBy=[], myBoosts=[], likes=0, dislikes=2)
def want(ok, what):
    if not ok: problems.append(what)
def shot(pg, name):
    if SHOTS: pathlib.Path(SHOTS).mkdir(parents=True, exist_ok=True); pg.screenshot(path=str(pathlib.Path(SHOTS) / (name + '.png')))

with sync_playwright() as p:
    b = p.chromium.launch()
    def page(name, w, h, who=''):
        pg = b.new_page(viewport={'width': w, 'height': h}); pg.on('pageerror', lambda e: errors.append(who + str(e))); pg.on('console', lambda m: errors.append(who + m.text) if m.type == 'error' and 'ERR_FILE_NOT_FOUND' not in m.text else None)
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
        pg.goto((WORK / name).as_uri()); pg.wait_for_timeout(250)
        return pg
    call = lambda f, d='': (pg.evaluate("([f,a]) => window[f](a)", [f, d if isinstance(d, str) else json.dumps(d)]), pg.wait_for_timeout(40))
    sent = lambda c: [x.split('\x1f', 1)[1] for x in pg.evaluate("() => window.__sent") if x.startswith(c + '\x1f')]
    press = lambda t, root: (pg.evaluate("([t, r]) => { const e = [...document.querySelectorAll(r + ' .oce-b, ' + r + ' .oce-o')].filter(e => e.textContent === t)[0]; if (!e) throw new Error('no ' + t); e.click(); }", [t, root]), pg.wait_for_timeout(40))
    says = lambda root: pg.evaluate("r => { const e = document.querySelector(r + ' .oce-w'); return e ? e.textContent : ''; }", root)
    put = lambda root, i, t: pg.evaluate("([r, i, t]) => { const e = document.querySelector(r + ' input[data-id=' + i + ']'); e.value = t; e.dispatchEvent(new Event('input', { bubbles: true })); }", [root, i, t])
    val = lambda root, i: pg.evaluate("([r, i]) => document.querySelector(r + ' input[data-id=' + i + ']').value", [root, i])
    drawn = lambda s: pg.evaluate("s => [...document.querySelectorAll(s)].filter(e => e.naturalWidth > 0 && e.offsetWidth > 4).map(e => e.dataset.own)", s)

    def making(root, box, who):   # the same tab in both pages
        press('+ Add an emoji', root); press('Add it', root); want(not sent('emojisave'), who + 'kept without a picture')
        press('Choose a picture...', root); want(sent('emojipick') == [''], who + 'no picture is asked for')
        call('cbEmojiDraft', dict(why='That is not a picture.')); want(says(root) == 'That is not a picture.', who + 'not told why: %r' % says(root))
        press('Paste', root); want(sent('emojipaste') == [''], who + 'the clipboard is not asked')
        call('cbEmojiDraft', dict(f='draft_1.png', w=128, h=128, code='toadking')); want(val(root, 'code') == 'toadking', who + 'the name from the file: %r' % val(root, 'code'))
        put(root, 'code', '7 King Toad!'); want(val(root, 'code') == 'kingtoad', who + 'a name with other signs: %r' % val(root, 'code'))
        press('Suggest', root); want(sent('emojilook') == ['draft_1.png'], who + 'nothing is suggested'); call('cbEmojiLook', dict(f='draft_9.png', meaning='another', why='')); want(val(root, 'm') == '', who + 'the answer for another picture is taken')
        call('cbEmojiLook', dict(f='draft_1.png', code='orangetoad', meaning='a toad very pleased with itself', kind='memes', why='')); want(val(root, 'm') == 'a toad very pleased with itself' and val(root, 'code') == 'kingtoad', who + 'the suggestion')
        press('Gesture', root); press('Like', root); shot(pg, who.strip(': ') + 'form'); press('Add it', root)
        want([json.loads(x) for x in sent('emojisave')] == [dict(f='draft_1.png', code='kingtoad', meaning='a toad very pleased with itself', kind='hands', react=1, was='')], who + 'kept as %r' % sent('emojisave'))
        call('cbEmojiSaved', dict(ok=False, why='Oculory has a :kingtoad: of its own. Another name?', code='')); want('Another name' in says(root), who + 'a name refused')
        press('Add it', root); shutil.copy(PICS / 'draft_1.png', PICS / 'kingtoad_7.png'); call('cbEmojis', OWN + [dict(c='kingtoad', f='kingtoad_7.png', m='a toad very pleased with itself', k='hands', r=1, was=[])]); call('cbEmojiSaved', dict(ok=True, why='', code='kingtoad'))
        want(drawn(root + ' .oce-c img') == ['sadfrog', 'kingtoad', 'cart2'], who + 'the tab has %r' % drawn(root + ' .oce-c img')); shot(pg, who.strip(': ') + 'yours')
        # changed: another picture and name; deleted: asked twice
        pg.evaluate("r => document.querySelectorAll(r + ' .oce-c')[1].querySelector('.oce-p').dispatchEvent(new MouseEvent('click', { bubbles: true }))", root); pg.wait_for_timeout(40); want(val(root, 'code') == 'kingtoad', who + 'the pencil')
        call('cbEmojiDraft', dict(f='draft_2.png', code='x')); press('Another picture...', root); call('cbEmojiDraft', dict(f='draft_2.png', code='violet')); want(val(root, 'code') == 'kingtoad', who + 'another picture renames it'); put(root, 'code', 'toadqueen'); press('Save', root)
        want(json.loads(sent('emojisave')[-1])['was'] == 'kingtoad' and json.loads(sent('emojisave')[-1])['f'] == 'draft_2.png', who + 'changed as %r' % sent('emojisave')[-1])
        shutil.copy(PICS / 'draft_2.png', PICS / 'toadqueen_8.png'); call('cbEmojis', OWN + [dict(c='toadqueen', f='toadqueen_8.png', m='', k='hands', r=1, was=['kingtoad'])]); call('cbEmojiSaved', dict(ok=True, code='toadqueen', why=''))
        pg.evaluate("r => document.querySelectorAll(r + ' .oce-c')[1].dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true }))", root); pg.wait_for_timeout(40); press('Delete', root); want(not sent('emojidel'), who + 'deleted without asking'); press('Click again to delete it', root)
        want(sent('emojidel') == ['toadqueen'], who + 'deleted: %r' % sent('emojidel')); call('cbEmojis', OWN)
        call('cbEmojiSaved', dict(ok=True, code='x', why='')); call('cbEmojiDraft', dict(f='draft_1.png', code='x')); want(pg.locator(root + ' .oce-f, ' + root + ' input').count() == 0, who + 'a page that did not ask opens the form')

    def crowd(root, who):   # 2.8.0: many at once
        many = lambda: [x for x in sent('emojimany') if x != 'drop']
        want('drop' in sent('emojimany'), who + 'the window is not told to take files'); n0 = len(many())
        press('+ Add many...', root); shot(pg, who.strip(': ') + 'many_ask'); press('Choose files...', root); press('Choose a folder...', root); press('Paste', root); want(many()[n0:] == ['files', 'folder', 'paste'], who + 'asked: %r' % many())
        call('cbEmojiDraft', dict(why='There are no files in the clipboard.')); want('no files' in says(root), who + 'not told why: %r' % says(root))
        call('cbEmojiMany', dict(state='reading', done=12, of=50)); want('Reading 12 of 50' in pg.inner_text(root), who + 'how far it is'); shot(pg, who.strip(': ') + 'many_reading')
        press('Stop', root); want(many()[-1] == 'stop', who + 'not stopped')
        call('cbEmojiMany', dict(state='none', items=[], left='3 damaged', room=998)); want(says(root) == 'No picture to use in there: 3 damaged.', who + 'nothing in it: %r' % says(root))
        items = [dict(f='many_1_%d.png' % i, code='toad%d' % i, have='sadfrog' if i == 1 else '') for i in range(50)]
        for x in items: shutil.copy(PICS / ('draft_1.png' if x['f'][7] in '02468' else 'draft_2.png'), PICS / x['f'])
        call('cbEmojiMany', dict(state='check', items=items, left='2 damaged, 1 there twice', room=998)); shot(pg, who.strip(': ') + 'many_check')
        text = pg.inner_text(root); want('50 pictures' in text and 'Left out: 2 damaged, 1 there twice.' in text and '1 of 2' in text and 'You have it: :sadfrog:' in text, who + 'the list says %r' % text[:300])
        want(pg.locator(root + ' .oce-k').count() == 40 and pg.locator(root + ' .oce-k.no').count() == 1, who + 'pictures on the first page')
        put(root, 'n0', '9 Fine Toads'); want(val(root, 'n0') == 'finetoads', who + 'a name: %r' % val(root, 'n0')); put(root, 'n3', 'toad2'); want('A number goes behind it' in pg.inner_text(root), who + 'the same name twice')
        pg.evaluate("r => document.querySelectorAll(r + ' .oce-k')[2].click()", root); pg.wait_for_timeout(40); want(pg.locator(root + ' .oce-k.no').count() == 2, who + 'a click does not leave one out')
        press('\u203a', root); want(pg.locator(root + ' .oce-k').count() == 10, who + 'the second page'); press('None', root); press('All', root); press('Only new ones', root); press('\u2039', root); want(val(root, 'n0') == 'finetoads' and pg.locator(root + ' .oce-k.no').count() == 1, who + 'all, none, the new ones')
        press('Meme', root); press('Dislike', root); press('Add 49', root); sentone = json.loads(sent('emojibatch')[-1])
        want(len(sentone['items']) == 49 and sentone['items'][0] == dict(f='many_1_0.png', code='finetoads') and sentone['kind'] == 'memes' and sentone['react'] == -1 and sentone['look'] is True, who + 'kept as %r' % dict(sentone, items=len(sentone['items'])))
        lots = OWN + [dict(c='toad%d' % i, f='many_1_%d.png' % i, m='' if i % 2 else 'toad number %d' % i, k='memes', r=2, was=[]) for i in range(49)] + [dict(c='hat%d' % i, f='draft_2.png', m='a hat', k='things', r=2, was=[]) for i in range(150)]
        call('cbEmojis', lots); call('cbEmojiMany', dict(state='saved', n=49, why='')); call('cbEmojiAsking', dict(left=24, why='')); text = pg.inner_text(root)
        want('49 are there now.' in text and '24 to go' in text and pg.locator(root + ' .oce-k').count() == 0, who + 'after it: %r' % text[:300]); shot(pg, who.strip(': ') + 'many_there')
        call('cbEmojiAsking', dict(left=0, why='the vision model gives no answer')); want('no answer' in says(root), who + 'not told: %r' % says(root)); press('Let the vision model say it', root); want(sent('emojimeanings') == [''], who + 'their meanings are not asked for'); call('cbEmojiAsking', dict(left=0, why=''))
        want(pg.locator(root + ' .oce-c').count() == 1 + 49 + 96, who + 'drawn at once: %d' % pg.locator(root + ' .oce-c').count()); press('55 more', root); want(pg.locator(root + ' .oce-c').count() == 201, who + 'the rest')
        put(root, 'find', 'number 4'); want(pg.locator(root + ' .oce-c').count() == 9, who + 'looked for: %d' % pg.locator(root + ' .oce-c').count())
        press('Delete some...', root); press('All shown', root); want('9 chosen' in pg.inner_text(root), who + 'chosen'); pg.evaluate("r => document.querySelectorAll(r + ' .oce-c')[0].click()", root); pg.wait_for_timeout(40); shot(pg, who.strip(': ') + 'many_delete'); n1 = len(sent('emojidel'))
        press('Delete 8', root); want(len(sent('emojidel')) == n1, who + 'deleted without asking'); press('Click again to delete 8', root); want(sorted(json.loads(sent('emojidel')[-1])) == ['toad14', 'toad24', 'toad34', 'toad40', 'toad42', 'toad44', 'toad46', 'toad48'], who + 'deleted: %r' % sent('emojidel')[-1])
        put(root, 'find', ''); call('cbEmojis', OWN)
        call('cbEmojiMany', dict(state='reading', done=1, of=3)); call('cbEmojiMany', dict(state='check', items=items[:3], left='', room=1)); want('room for 1' in says(root), who + 'dropped unasked, and too many: %r' % says(root)); press('Cancel', root); want(many()[-1] == 'leave' and pg.locator(root + ' .oce-k').count() == 0, who + 'given up')

    # ---- the chatbox
    pg = page('index.html', 1600, 900)
    call('cbInit', dict(settings={'tab': 'world', 'layout': {'x': .2, 'y': .08, 'w': .45, 'h': .7}, 'style': {'fontSize': 15}}, messages=BACK, player='Dragonborn', world=True, host='test', sn=True, role='feed', emojis=OWN, open=True))
    call('cbWorld', dict(rev=1, enabled=True, reactions=True, roster=ROSTER, you={'name': 'Dragonborn', 'hype': {'left': 50, 'daily': 50}}, trade={'on': False})); call('cbReact', REACT)
    call('cbType', {'names': [], 'obKey': 0, 'mouse': 1.0}); pg.wait_for_timeout(250)
    want(drawn('[data-wid="101"] .txt img') == ['cart2', 'sadfrog'], 'chatbox: drawn in a post: %r' % drawn('[data-wid="101"] .txt img')); want(pg.locator('[data-wid="102"] .jumbo, [data-wid="102"].jumbo').count() == 1, 'chatbox: alone it is not large')
    want(drawn('[data-wid="103"] .txt img') == ['cryfrog'] and pg.locator('[data-wid="103"] .semo').count() == 2 and '12:300:45, :nosuch:' in pg.inner_text('[data-wid="103"] .txt'), 'chatbox: a name it had, and words that are none')
    want(drawn('[data-wid="101"] .rxrow img') == ['sadfrog'], 'chatbox: as a reaction'); want(pg.evaluate("() => document.querySelector('[data-wid=\"101\"] .rxrow .rx').className").find('dislike') > 0, 'chatbox: what it counts as'); shot(pg, "chatbox_posts")
    tab = lambda t: pg.evaluate("t => [...document.querySelectorAll('#emoTabs span')].filter(e => e.textContent === t)[0].dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true }))", t)
    pg.evaluate("() => document.getElementById('emoBtn').dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true }))"); tab('Yours'); pg.wait_for_timeout(60)
    making('#emoGrid', '#input', 'chatbox: '); crowd('#emoGrid', 'chatbox: ')
    # the game's own keys and mouse: a click in a field, typing, Escape out of the form alone
    R = lambda s: pg.evaluate("s => { const r = document.querySelector(s).getBoundingClientRect(); return [(r.left + r.right) / 2, (r.top + r.bottom) / 2]; }", s)
    keys = lambda *k: call('cbKeys', list(k)); K = dict(c=False, s=False, a=False)
    def click(s): x, y = R(s); at = dict(x=x / 1599, y=y / 899); keys(dict(t='pos', hw=True, **at)); keys(dict(K, t='md', b=0, **at), dict(K, t='mu', b=0, **at))
    typed = lambda t: keys(*[dict(t='ch', c=c) for c in t])
    click('#emoGrid .oce-b'); click('#emoGrid input[data-id=code]'); typed('my Elk9'); want(val('#emoGrid', 'code') == 'myelk9', 'chatbox: typed in the game: %r' % val('#emoGrid', 'code')); keys(dict(K, t='key', k='Tab')); typed('a proud elk'); want(val('#emoGrid', 'm') == 'a proud elk', 'chatbox: the next field: %r' % val('#emoGrid', 'm'))
    keys(dict(K, t='key', k='Escape')); want(pg.locator('#emoGrid input').count() == 0 and pg.is_visible('#emoPick'), 'chatbox: Escape leaves more than the form'); want(not sent('world'), 'chatbox: typed into the chat')
    click('#emoGrid .oce-c img'); want(pg.input_value('#input') == ':sadfrog: ' and not pg.is_visible('#emoPick'), 'chatbox: into the line: %r' % pg.input_value('#input'))
    pg.evaluate("() => document.getElementById('emoBtn').dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true }))"); tab('Faces'); pg.wait_for_timeout(60); want(pg.evaluate("() => document.querySelector('#emoGrid > span img').dataset.own") == 'sadfrog', 'chatbox: not in the tab of its kind')
    want(pg.evaluate("() => { const o = []; document.querySelectorAll('#emoTabs span').forEach(e => { if (e.scrollWidth > e.offsetWidth + 1) o.push(e.textContent); }); return o; }") == [], 'chatbox: a tab is cut off'); keys(dict(K, t='key', k='Escape'))
    call('cbEmojis', OWN[1:]); want(drawn('[data-wid="101"] .txt img') == ['cart2'] and ':sadfrog:' in pg.inner_text('[data-wid="101"] .txt'), 'chatbox: gone, its name does not stand there')

    # ---- Oculory's World page
    pg = page('browser.html', 1500, 900, 'browser: ')
    call('obInit', dict(player='Dragonborn', version='t', page={}, backlog=BACK, emojis=OWN, world=True, sn=True, people=[], pictures={}, shorts=[], key=dict(mod=1, code=0, own=0), pause=False, quote=dict(rows=2, flare=True, style='discord', fold=False)))
    call('obShow', dict(world=True)); call('cbWorld', dict(rev=1, enabled=True, reactions=True, roster=ROSTER, you={'name': 'Dragonborn'}, boosts=[], trade={'on': True})); call('cbReact', REACT)
    pg.fill('#url', 'world'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300)
    want(drawn('[data-post="101"] .txw img') == ['cart2', 'sadfrog'] and pg.locator('[data-post="102"] .txw.jumbo').count() == 1 and drawn('[data-post="103"] .txw img') == ['cryfrog'], 'browser: drawn in posts'); want('sadfrog' in drawn('[data-post="101"] .rx img'), 'browser: as a reaction'); shot(pg, 'browser_posts')
    pg.evaluate("() => [...document.querySelectorAll('[data-act=wcpanel]')].pop().click()"); pg.wait_for_timeout(80); pg.click('#wcPanel nav button:text-is("Yours")'); pg.wait_for_timeout(60)
    making('#wcPanel .g', '#wcIn', 'browser: '); crowd('#wcPanel .g', 'browser: ')
    pg.click('#wcPanel .oce-b'); pg.click('#wcPanel input[data-id=code]'); pg.keyboard.type('my Elk9'); pg.keyboard.press('Tab'); pg.keyboard.type('a proud elk'); want(val('#wcPanel', 'code') == 'myelk9' and val('#wcPanel', 'm') == 'a proud elk', 'browser: typed: %r' % val('#wcPanel', 'code'))
    call('cbAdd', dict(id=60, cat='world', speaker='Ysolda', text='a new one', target='chat|id=160', time=now)); pg.wait_for_timeout(500); want(pg.locator('#wcPanel input[data-id=code]').count() == 1, 'browser: a post that came in closes the form'); pg.keyboard.press('Escape'); want(pg.locator('#wcPanel .oce-c').count() == 2, 'browser: Escape leaves more than the form')
    pg.click('#wcPanel .oce-c >> nth=0', position=dict(x=12, y=24)); want(pg.input_value('#wcIn') == ':sadfrog: ', 'browser: into the line: %r' % pg.input_value('#wcIn'))
    call('cbEmojis', OWN[1:]); pg.wait_for_timeout(500); want(':sadfrog:' in pg.inner_text('[data-post="101"] .txw').lower().replace('_', ''), 'browser: gone, its name does not stand there: %r' % pg.inner_text('[data-post="101"] .txw'))
    b.close()
for x in problems: print('PROBLEM', x)
for x in errors: print('ERROR', x)
print('emojis of your own work in the chatbox and on the World page' if not problems and not errors else '%d problems, %d errors' % (len(problems), len(errors)))
sys.exit(bool(problems or errors))
