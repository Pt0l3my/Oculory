"""The red number on your avatar, clicked (2.2.0): the list of what waits, and answering it there; the photo and selfie buttons.

Run from the repository: python3 tests/chatbox/test_notices.py [--shots DIR]
Needs: pip install playwright; playwright install chromium.
"""
import os
import json, os, pathlib, shutil, sys, tempfile
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-notices-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html', WORK / 'index.html')
problems, errors = [], []
FL = {i['id']: i for i in json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'flare_shop.json').read_text(encoding='utf-8'))['items']}
COS = {'frame': [FL['frame_gold']['style'], *FL['frame_gold'].get('colors', [])], 'adorn': [FL['adorn_crown']['style'], *FL['adorn_crown'].get('colors', [])]}


def check(ok, what):
    print(('ok   ' if ok else 'BAD  ') + what)
    if not ok: problems.append(what)


with sync_playwright() as p:
    b = p.chromium.launch()
    for floats in (True, False):
        pg = b.new_page(viewport={'width': 1920, 'height': 1080})
        pg.on('pageerror', lambda e: errors.append(str(e)))
        pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
        pg.goto((WORK / 'index.html').as_uri())
        pg.wait_for_timeout(600)
        call = lambda f, d: (pg.evaluate("([f, a]) => window[f](a)", [f, json.dumps(d)]), pg.wait_for_timeout(80))
        call('cbMediaPrefs', dict(editor=False, **{k: 'chat' for k in ('selfie', 'photo', 'snip', 'short', 'meme', 'upload')}))   # 2.8.3: without the studio, which asks first
        call('cbInit', {'settings': {'style': {'avatarSize': 300, 'yourAvatarSize': 100}}, 'messages': [], 'player': 'Dragonborn', 'world': True, 'host': 'test', 'sn': True, 'role': 'single'})
        call('cbWorld', {'enabled': True, 'roster': [{'name': n, 'flare': f} for n, f in (('Lydia', 4), ('Ysolda', 2), ('Belethor', 0))], 'panel': {'show': True, 'float': floats}})
        label = 'floating' if floats else 'in the box'
        if floats: check(pg.evaluate("() => getComputedStyle(document.documentElement).getPropertyValue('--avs').trim()") == '3.00', 'an avatar size of 300 % is taken')
        asks = [{'id': 1, 'name': 'Lydia', 'day': 3}, {'id': 2, 'name': 'Belethor', 'day': 3}]
        call('cbFriends', {'on': True, 'pop': False, 'incoming': asks, 'friends': [], 'outgoing': []})
        notices = {'n': 4, 'requests': 2, 'whispers': 1, 'posts': 1, 'friends': 0, 'invites': 0, 'list': [
            {'kind': 'whisper', 'who': 'Ysolda', 'text': 'Do you still have that mammoth tusk?', 'ms': 1, 'fresh': True, 'id': 0, 'n': 11},
            {'kind': 'post', 'who': 'Belethor', 'text': '@Dragonborn everything is for sale, my friend. Everything!', 'ms': 1, 'fresh': True, 'id': 7, 'n': 12},
            {'kind': 'friend', 'who': 'Lydia', 'text': 'accepted your friend request.', 'ms': 1, 'fresh': False, 'id': 0, 'n': 13}]}
        call('cbNotices', notices)
        if not pg.evaluate("() => document.body.classList.contains('open')"):
            pg.evaluate("() => window.cbFocus('{}')")
            pg.wait_for_timeout(200)
        check(pg.locator('.nbadge').inner_text() == '4', label + ': the number is 4')
        # 2.7.1: nothing of a frame or an adornment lies over it
        over = lambda: pg.evaluate("() => { const n = document.querySelector('.nbadge'), r = n.getBoundingClientRect(), z = e => { let k = 0; for (; e && e !== n.parentElement; e = e.parentElement) { const s = getComputedStyle(e).zIndex; if (s !== 'auto') k = Math.max(k, +s); } return k; }; return [...n.parentElement.querySelectorAll('.cos-fr,.cos-ad,.cos-ft')].filter(e => { const q = e.getBoundingClientRect(); return q.left < r.right && q.right > r.left && q.top < r.bottom && q.bottom > r.top && z(e) >= z(n); }).length; }")
        call('cbWorld', {'enabled': True, 'roster': [], 'panel': {'show': True, 'float': floats}, 'you': {'name': 'Dragonborn', 'flare': 3, 'cos': COS}})
        check(pg.locator('#youPanel .cos-fr').count() > 0 and over() == 0, label + ': a frame lies over the number: %r' % over())
        call('cbWorld', {'enabled': True, 'roster': [{'name': n, 'flare': f} for n, f in (('Lydia', 4), ('Ysolda', 2), ('Belethor', 0))], 'panel': {'show': True, 'float': floats}, 'you': {'name': 'Dragonborn'}})
        check(pg.locator('#youPanel .ract').count() == 0, label + ': no buttons under the avatar')   # 2.7.1: the line you type in has them
        for title, cmd in (('quickBtn', 'snapquick'), ('selfieBtn', 'selfie')):
            pg.evaluate("() => { window.__sent.length = 0; }")
            pg.evaluate("i => document.getElementById(i).click()", title); pg.wait_for_timeout(40)
            check(any(x.startswith(cmd) for x in pg.evaluate("() => window.__sent")), label + ': %s asks for one' % title)
            call('cbSnap', {'state': 'cancel'})   # 2.8.3: one at a time: the next waits until this one is there or given up
        pg.locator('.nbadge').click()
        pg.wait_for_timeout(120)
        on = lambda: pg.evaluate("() => { var c = document.getElementById('noteCard'); return !!(c && c.classList.contains('on')); }")
        check(on(), label + ': a click opens the list')
        check(not pg.evaluate("() => { var c = document.getElementById('youCard'); return !!(c && c.classList.contains('on')); }"), label + ': your card stays away')
        check(pg.locator('#noteCard .nr').count() == 5 and pg.locator('#noteCard .nr.old').count() == 1, label + ': five rows, the read one dimmed')
        # 2.7.1: they go off the number once the list has been open for a moment, by their numbers, and stay marked as new while it is open
        check(not any(x.startswith('noticesSeen') for x in pg.evaluate("() => window.__sent")), label + ': opening it alone tells nothing yet')
        pg.wait_for_timeout(1300)
        seen = [x for x in pg.evaluate("() => window.__sent") if x.startswith('noticesSeen')]
        check(len(seen) == 1 and json.loads(seen[0].split('\x1f', 1)[1]) == [11, 12], label + ': what was looked at is told: %r' % seen)
        call('cbNotices', dict(notices, n=2, whispers=0, posts=0, list=[dict(x, fresh=False) for x in notices['list']]))
        check(pg.locator('.nbadge').inner_text() == '2' and pg.locator('#noteCard .nr.old').count() == 1, label + ': the two requests are left on the number, the new ones still look new')
        call('cbNotices', notices)
        r = pg.evaluate("() => { var c = document.getElementById('noteCard').getBoundingClientRect(); return [c.left, c.top, c.right, c.bottom]; }")
        check(r[0] >= 0 and r[1] >= 0 and r[2] <= 1920 and r[3] <= 1080, label + ': the list is on the screen')
        if OUT:
            os.makedirs(OUT, exist_ok=True)
            pg.screenshot(path=os.path.join(OUT, 'notices_' + ('float' if floats else 'box') + '.png'))
        pg.evaluate("() => { window.__sent.length = 0; }")
        pg.locator('#noteCard .nr', has_text='sent you a friend request').first.locator('button', has_text='Accept').click()
        sent = ''.join(pg.evaluate("() => window.__sent"))
        check('friendAnswer' in sent and 'Lydia' in sent and 'true' in sent, label + ': Accept is sent: ' + sent[:90])
        check(on() and pg.locator('#noteCard .nr').count() == 4, label + ': the answered one goes, the list stays')
        pg.evaluate("() => { window.__sent.length = 0; }")
        pg.locator('#noteCard .nr', has_text='sent you a friend request').first.locator('button', has_text='Decline').click()
        sent = ''.join(pg.evaluate("() => window.__sent"))
        check('friendAnswer' in sent and 'Belethor' in sent and 'false' in sent, label + ': Decline is sent')
        pg.locator('#noteCard button', has_text='Mark as read').click()
        check('noticesSeen' in ''.join(pg.evaluate("() => window.__sent")), label + ': Mark as read is sent')
        pg.locator('#noteCard .nr', has_text='whispered').locator('button', has_text='Reply').click()
        pg.wait_for_timeout(80)
        check(not on() and 'Ysolda' in (pg.locator('#input').get_attribute('placeholder') or ''), label + ': Reply whispers back to them')
        pg.locator('.nbadge').click()
        pg.keyboard.press('Escape')
        check(not on() and pg.evaluate("() => document.body.classList.contains('open')"), label + ': Escape closes the list, not the box')
        # 2.2.1: the salt shaker is Oculory's own drawing (pouring), in a message, as a reaction and in the reaction menu
        call('cbAdd', {'id': 901, 'cat': 'world', 'speaker': 'Belethor', 'target': 'chat|id=901', 'text': 'so salty \U0001F9C2 lol \U0001F602', 'time': 1})
        call('cbReact', {'id': 901, 'likes': [], 'dislikes': ['Nazeem', 'Lydia'], 'boosts': [], 'boostedBy': [], 'mine': 0, 'myEmoji': '', 'own': False,
                         'emojis': [{'e': '\U0001F9C2', 'who': ['Nazeem', 'Lydia']}], 'myBoosts': []})
        salt = pg.evaluate("() => { var m = document.querySelector('[data-wid=\"901\"]'); return m ? [m.querySelectorAll('.txt .emo > svg').length, m.querySelectorAll('.rx.dislike .re > svg').length, m.querySelector('.txt').textContent] : null; }")
        check(salt and salt[0] == 1 and salt[1] == 1 and '\U0001F602' in salt[2], 'the salt shaker is drawn in the message and the reaction, counted a dislike: %r' % (salt,))
        if os.environ.get('SHOT'): pg.locator('[data-wid="901"]').screenshot(path=os.environ['SHOT'])
        # 2.2.1: nothing but emojis is drawn big; a reply with an emoji and with a meme from the emoji panel
        call('cbWorld', {'enabled': True, 'on': True, 'roster': [{'name': 'Lydia', 'role': 'housecarl', 'group': 'follower'}], 'reactions': True})
        call('cbAdd', {'id': 902, 'cat': 'world', 'speaker': 'Lydia', 'target': 'chat|id=902|re=901|rew=Belethor|rwd=so salty', 'text': '\U0001F480\U0001F480 :sweetroll:', 'time': 1})
        call('cbAdd', {'id': 903, 'cat': 'world', 'speaker': 'Lydia', 'target': 'trade|id=903', 'text': 'my sword \U0001F525', 'time': 1})
        big = pg.evaluate("() => ['902', '903'].map(i => document.querySelector('[data-wid=\"' + i + '\"] .txt').classList.contains('jumbo'))")
        check(big == [True, False], label + ': only a message of nothing but emojis is big: %r' % big)
        call('cbAdd', {'id': 904, 'cat': 'world', 'speaker': 'Farkas', 'target': 'chat|id=904', 'text': ':crabsmug:', 'time': 1})
        crab = pg.evaluate("() => { var t = document.querySelector('[data-wid=\"904\"] .txt'); return [t.classList.contains('jumbo'), !!t.querySelector('.semo svg path')]; }")
        check(crab == [True, True], label + ': a mudcrab alone is drawn, and big: %r' % crab)
        chip = lambda: pg.evaluate("() => { var c = document.getElementById('replyChip'); return c.style.display === 'none' ? '' : c.textContent; }")
        said = lambda: [json.loads(x.split('\x1f', 1)[1]) for x in pg.evaluate("() => window.__sent") if x.startswith('world\x1f')]
        reply = lambda: (pg.evaluate("() => { const e = document.querySelector('[data-wid=\"903\"] .txt'); e.dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true, button: 2 })); [...document.querySelectorAll('#postMenu .pmi')].filter(x => x.firstChild.textContent === 'Reply')[0].click(); }"), pg.wait_for_timeout(80))   # 2.6.6: by the post's menu
        pg.evaluate("() => { window.__sent.length = 0; }")
        reply()
        check('Lydia' in chip(), label + ': the reply shows whom it answers: %r' % chip())
        pg.fill('#input', '\U0001F602'); pg.press('#input', 'Enter'); pg.wait_for_timeout(60)
        check(said() == [{'type': 'trade', 'text': '\U0001F602', 're': 903}] and not chip(), label + ': an emoji goes out as the reply: %r' % said())
        reply(); pg.press('#input', 'Escape'); pg.wait_for_timeout(60)
        check(not chip() and pg.evaluate("() => document.body.classList.contains('open')"), label + ': Escape drops the reply, not the box')
        pg.evaluate("() => { window.__sent.length = 0; }")
        reply()
        pg.evaluate("() => { document.getElementById('emoBtn').dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true })); }")
        pg.evaluate("() => { [].slice.call(document.querySelectorAll('#emoTabs span')).filter(t => t.textContent === 'Memes')[0].dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true })); }")
        pg.wait_for_timeout(60)
        check(any(x.startswith('memes') for x in pg.evaluate("() => window.__sent")), label + ': the Memes tab asks for the memes')
        call('cbMemes', [{'f': 'nazeem_smug.jpg', 'd': 'Nazeem with a smug little grin', 'w': 'Nazeem', 'i': 'smug'}, {'f': 'lydia_rage.jpg', 'd': 'Lydia in pure rage', 'w': 'Lydia', 'i': 'rage_closeup'}])
        pg.fill('#emoGrid input', 'smug naz'); pg.wait_for_timeout(60)
        check(pg.evaluate("() => document.querySelectorAll('#emoGrid .mm').length") == 1, label + ': the search finds one meme')
        pg.evaluate("() => { window.__sent = window.__sent.filter(x => x.indexOf('world') !== 0); }")
        pg.press('#emoGrid input', 'Enter'); pg.wait_for_timeout(60)
        check(said() == [{'type': 'trade', 'text': '', 'pic': 'nazeem_smug.jpg', 're': 903}] and not chip(), label + ': the meme goes out as the reply: %r' % said())
        # 2.8.3: with the studio on (as it is from the start), it opens there first, and still goes out as the reply
        call('cbMediaPrefs', dict(editor=True, selfie='ask', photo='ask', snip='ask', short='ask', meme='chat', upload='chat'))
        pg.evaluate("() => { window.__sent.length = 0; }"); reply()
        pg.evaluate("() => document.getElementById('memeBtn').dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true }))"); pg.wait_for_timeout(60)
        call('cbMemes', [{'f': 'nazeem_smug.jpg', 'd': 'Nazeem with a smug little grin', 'w': 'Nazeem', 'i': 'smug'}]); pg.evaluate("() => document.querySelector('#emoGrid .mm').click()"); pg.wait_for_timeout(60)
        check(said() == [] and pg.is_visible('#msCaption'), label + ': the meme opens in the studio')
        pg.evaluate("() => document.getElementById('msChatBtn').click()"); pg.wait_for_timeout(60)
        check(said() == [{'type': 'trade', 'text': '', 'pic': 'nazeem_smug.jpg', 're': 903}] and not chip(), label + ': the meme goes out of the studio as the reply: %r' % said())
        call('cbMediaPrefs', dict(editor=False, **{k: 'chat' for k in ('selfie', 'photo', 'snip', 'short', 'meme', 'upload')}))
        # 2.6.4: the Photos tab: your own pictures, small copies, newest first; a click answers the post with one
        pg.evaluate("() => { window.__sent.length = 0; }")
        reply()
        pg.evaluate("() => { if (!document.getElementById('emoPick').classList.contains('on')) document.getElementById('emoBtn').dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true })); }")
        pg.evaluate("() => { [].slice.call(document.querySelectorAll('#emoTabs span')).filter(t => t.textContent === 'Photos')[0].dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true })); }")
        pg.wait_for_timeout(60)
        check(any(x.startswith('photos') for x in pg.evaluate("() => window.__sent")), label + ': the Photos tab asks for your photos')
        call('cbPhotos', {'photos': [{'f': 'player_snap_%d.jpg' % (1767000000000 - i), 'd': 'Hulda behind her bar' if i == 3 else '', 'ms': 1767000000000 - i} for i in range(70)], 'more': False})
        shown = pg.evaluate("() => [document.querySelectorAll('#emoGrid .mm').length, document.querySelector('#emoGrid .mm img').getAttribute('src'), document.querySelector('#emoGrid .older').textContent]")
        check(shown == [60, 'pictures/snapthumbs/player_snap_1767000000000.jpg', 'Older photos: 10 more'], label + ': sixty photos, then the older: %r' % shown)
        pg.evaluate("() => document.querySelector('#emoGrid .older').click()")
        check(pg.evaluate("() => document.querySelectorAll('#emoGrid .mm').length") == 70, label + ': the older ones come on a click')
        call('cbSnap', {'state': 'attach', 'file': 'player_snap_1766999999997.jpg'}); call('cbSnap', {'state': 'ready', 'file': 'player_snap_1766999999997.jpg', 'desc': 'Hulda'})
        pg.fill('#emoGrid input', 'hulda'); pg.wait_for_timeout(60)
        pg.evaluate("() => { window.__sent.length = 0; }")
        pg.evaluate("() => document.querySelector('#emoGrid .mm').click()"); pg.wait_for_timeout(60)
        check(said() == [{'type': 'trade', 'text': '', 'pic': 'player_snap_1766999999997.jpg', 're': 903}] and not chip(), label + ': the photo goes out as the reply: %r' % said())
        check(not pg.is_visible('#snapTray'), label + ': the same photo waiting by the input is gone with it')
        # 2.2.1: a posted picture written over by NR: the page takes the new file
        call('cbAdd', {'id': 77, 'cat': 'world', 'speaker': 'Lydia', 'target': 'chat|id=77|pic=selfie_lydia_1.jpg|cap=sworn|pd=Lydia', 'text': 'look', 'time': 1767000000000})
        src = lambda: pg.evaluate("() => { var i = document.querySelector('.memepic img'); return i && i.getAttribute('src'); }")
        before = src()
        call('cbPicNew', {'selfie_lydia_1.jpg': '1_selfie_lydia_1.jpg'})
        check(before == 'pictures/selfie_lydia_1.jpg' and src() == 'pictures/fresh/1_selfie_lydia_1.jpg', label + ': a rewritten picture is shown anew: %s' % src())
        pg.close()
    b.close()
for e in errors: print('ERROR', e)
print('all right' if not problems and not errors else '%d problem(s)' % (len(problems) + len(errors)))
sys.exit(1 if problems or errors else 0)
