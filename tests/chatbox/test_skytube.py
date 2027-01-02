"""SkyTube's shorts in Oculory's browser page (browser.html) in a real browser engine (Playwright, Chromium), fed shorts
the way the plugin sends them (2.1.0).

Run from the repository: python3 tests/chatbox/test_skytube.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
It checks that SkyTube lists the shorts, that the player steps through a short's frames at its rate with its words on
screen and its captions at their times, that the plugin is asked to play the short's sound (and to stop it when the
sound is switched off or the window hides), and that a person's SkyBook page has their shorts.
"""
import functools, http.server, threading
import json, os, pathlib, shutil, subprocess, sys, tempfile
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-skytube-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'browser.html', WORK / 'browser.html')
(WORK / 'pictures').mkdir(); (WORK / 'avatars').mkdir()
SID = 'lydia_1767000000'
d = WORK / 'shorts' / SID / 'frames'   # 2.6.0: beside the film
d.mkdir(parents=True)
for k in range(45):   # three seconds at 15 a second, each frame its own shade
    im = Image.new('RGB', (360, 640), (20 + k * 5, 40, 90)); ImageDraw.Draw(im).text((20, 20), str(k), fill=(255, 255, 255))
    im.save(d / f'f{k:04}.jpg')
shutil.copy(d / 'f0010.jpg', d / 'thumb.jpg')
SHORT = {'id': SID, 'who': 'Lydia', 'title': 'Sworn to carry snacks', 'base': f'shorts/{SID}/frames/', 'thumb': f'shorts/{SID}/frames/thumb.jpg', 'frames': 45, 'fps': 15,
         'secs': 3.0, 'text': [{'text': 'POV: your thane forgot the sweetrolls', 'style': 'pov', 'from': 0, 'to': 1.5}, {'text': 'again.', 'style': 'bold', 'from': 1.5, 'to': 3}],
         'caps': [{'w': 'I am sworn', 'from': 0.2, 'to': 1.0}, {'w': 'to carry your burdens', 'from': 1.0, 'to': 2.4}], 'tags': ['#Whiterun', '#HousecarlLife'],
         'audio': True, 'views': 1234, 'place': 'Breezehome, Whiterun', 'when': 'in the evening', 'made': 1767000000, 'line': 'I am sworn to carry your burdens.',
         'likes': 7, 'dislikes': 1, 'vote': 0, 'rating': 6, 'walk': True}
OLDER = dict(SHORT, id='lydia_1766990000', title='Older one', base=f'shorts/{SID}/frames/', thumb=f'shorts/{SID}/frames/thumb.jpg', audio=False, views=12, caps=[], text=[])
errors, problems = [], []
# over http: a page opened as a file may not look at its own canvas
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(type('Quiet', (http.server.SimpleHTTPRequestHandler,), {'log_message': lambda *a: None}), directory=str(WORK)))
threading.Thread(target=server.serve_forever, daemon=True).start()
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1600, 'height': 1000})
    pg.on('pageerror', lambda e: errors.append(str(e)))
    pg.on('console', lambda m: errors.append('console: ' + m.text) if m.type == 'error' else None)
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto('http://127.0.0.1:%d/browser.html' % server.server_port)
    pg.wait_for_timeout(500)
    pg.evaluate("a => window.obInit(a)", json.dumps({'player': 'Dragonborn', 'version': '2.1.0', 'page': {}, 'backlog': [], 'world': True, 'sn': True,
        'people': [{'name': 'Lydia', 'role': 'housecarl', 'group': 'follower'}], 'pictures': {}, 'shorts': [SHORT, OLDER],
        'key': {'mod': 1, 'code': 0, 'own': 0}, 'pause': False, 'quote': {'rows': 2, 'flare': True}}))
    pg.evaluate("a => window.obShow(a)", json.dumps({'world': True}))
    pg.wait_for_timeout(300)
    pg.evaluate("() => document.querySelector('.view.on [data-go=\"tab:skytube\"]').click()")
    pg.wait_for_timeout(300)
    if pg.evaluate("() => document.querySelectorAll('.view.on .vcard').length") != 2: problems.append('SkyTube does not list the two shorts')
    if '1.2K' not in pg.evaluate("() => document.querySelector('.view.on .vgrid').textContent"): problems.append('the views are not shown on the card')
    if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, 'skytube_grid.png'))
    before = len(pg.evaluate("() => window.__sent"))
    pg.evaluate("() => document.querySelector('.view.on .vcard').click()")
    pg.wait_for_timeout(250)
    first = pg.evaluate("() => document.querySelector('.view.on .stage canvas.fr').dataset.k")
    pov = pg.evaluate("() => document.querySelector('.view.on .stage .txs').textContent")
    pg.wait_for_timeout(500)
    cap = pg.evaluate("() => document.querySelector('.view.on .stage .cc').textContent")
    later = pg.evaluate("() => document.querySelector('.view.on .stage canvas.fr').dataset.k")
    if first == later: problems.append('the player did not move on through the frames (%s)' % later)
    # 2.2.0: never an empty picture between two frames: the canvas looked at as fast as it goes for half a second
    blank = pg.evaluate("""() => new Promise(done => { const c = document.querySelector('.view.on .stage canvas.fr'), end = performance.now() + 500; let bad = 0, n = 0;
        const look = () => { const p = c.getContext('2d', { willReadFrequently: true }).getImageData(5, 300, 1, 1).data; n++; if (!p[3] || p[2] < 60) bad++;
            if (performance.now() < end) requestAnimationFrame(look); else done([bad, n]); }; look(); })""")
    if blank[0] or blank[1] < 5: problems.append('the picture was empty %d of %d times' % tuple(blank))
    if 'POV: your thane forgot the sweetrolls' not in pov: problems.append('the words on screen did not show at the start: ' + repr(pov))
    if cap != 'I am sworn': problems.append('the caption at about 0.5 s is ' + repr(cap))
    if OUT: pg.screenshot(path=os.path.join(OUT, 'skytube_player.png'))
    pg.wait_for_timeout(1000)
    pg.wait_for_timeout(0)
    big = pg.evaluate("() => document.querySelector('.view.on .stage .txs').textContent")
    if 'again.' not in big: problems.append('the second words did not take over after 1.5 s: ' + repr(big))
    sent = pg.evaluate("() => window.__sent")[before:]
    if f'tubePlay\x1f{SID}' not in sent: problems.append('the plugin was never asked to play the short\'s sound')
    pg.wait_for_timeout(1700)   # past its end: from the start again, the sound too
    plays = [s for s in pg.evaluate("() => window.__sent")[before:] if s == f'tubePlay\x1f{SID}']
    if len(plays) < 2: problems.append('the short did not start again (with its sound) at its end')
    before = len(pg.evaluate("() => window.__sent"))
    pg.evaluate("() => document.querySelector('.view.on [data-act=\"shortSound\"]').click()")
    pg.wait_for_timeout(100)
    if 'tubeStop\x1f' not in pg.evaluate("() => window.__sent")[before:]: problems.append('switching the sound off did not stop it')
    pg.evaluate("() => document.querySelector('.view.on [data-act=\"shortSound\"]').click()")   # back on
    votes = pg.evaluate("() => document.querySelector('.view.on .rail').textContent + document.querySelector('.view.on .side').textContent")
    if '7' not in votes or 'filmed walking' not in votes: problems.append('the likes or the walking note are not shown: ' + repr(votes))
    before = len(pg.evaluate("() => window.__sent"))
    pg.evaluate("() => document.querySelector('.view.on [data-act=\"shortVote\"][data-v=\"1\"]').click()")
    pg.wait_for_timeout(100)
    if 'tubeVote\x1f{"id":"%s","v":1}' % SID not in pg.evaluate("() => window.__sent")[before:]: problems.append('a like did not reach the plugin')
    before = len(pg.evaluate("() => window.__sent"))
    pg.evaluate("() => window.obHide('')")
    pg.wait_for_timeout(150)
    if 'tubeStop\x1f' not in pg.evaluate("() => window.__sent")[before:]: problems.append('hiding the window did not stop the sound')
    pg.evaluate("a => window.obShow(a)", json.dumps({'world': True}))
    pg.wait_for_timeout(200)
    # 2.2.1: up next, the arrow keys, the creator's channel, search, a tag, and the addresses of each
    look = lambda: pg.evaluate("() => [document.querySelector('#url').value, document.querySelectorAll('.view.on .vcard, .view.on .tin .sthumb').length]")
    if 'Older one' not in pg.evaluate("() => document.querySelector('.view.on .side').textContent"): problems.append('nothing more to watch beside the player')
    pg.keyboard.press('ArrowDown'); pg.wait_for_timeout(150)
    if look()[0] != 'http://skyrim.net/skytube/lydia_1766990000': problems.append('the down arrow did not go on to the next short: %s' % look()[0])
    pg.fill('.view.on .tsearch input', 'whiterun sworn'); pg.press('.view.on .tsearch input', 'Enter'); pg.wait_for_timeout(150)
    if look() != ['http://skyrim.net/skytube/search?whiterun+sworn', 2]: problems.append('the search: %r' % look())
    for address, n in (('skytube/tag/whiterun', 2), ('skytube/liked', 0), ('skytube/friends', 0), ('skytube/trend', 2), ('skytube/@lydia', 2)):
        pg.fill('#url', address); pg.press('#url', 'Enter'); pg.wait_for_timeout(150)
        if look() != ['http://skyrim.net/' + address, n]: problems.append('%s: %r' % (address, look()))
    if OUT: pg.screenshot(path=os.path.join(OUT, 'skytube_channel.png'))
    pg.evaluate("() => document.querySelector('.view.on .chbtn .sec[data-go]').click()")
    pg.wait_for_timeout(300)
    pg.evaluate("() => { const t = document.querySelector('.view.on .ptabs [data-go$=\":shorts\"]'); if (t) t.click(); }")
    pg.wait_for_timeout(300)
    if pg.evaluate("() => document.querySelectorAll('.view.on .sthumb').length") != 2: problems.append('Lydia\'s SkyBook page has no Shorts with her two shorts')
    if OUT: pg.screenshot(path=os.path.join(OUT, 'skybook_shorts.png'))
    # 2.2.1: World in the browser: an emoji alone is big, the salt shaker the size of a letter's line, and a reply goes out as one
    for d in ({'id': 11, 'target': 'chat|id=11', 'speaker': 'Belethor', 'text': 'so salty \U0001F9C2 today'}, {'id': 12, 'target': 'chat|id=12|re=11|rew=Belethor|rwd=so%20salty', 'speaker': 'Lydia', 'text': '\U0001F480'}, {'id': 14, 'target': 'chat|id=14', 'speaker': 'Lydia', 'text': ':crabrage:'}):
        pg.evaluate("a => window.cbAdd(a)", json.dumps(dict(d, cat='world', time=1767000000000)))
    pg.fill('#url', 'world'); pg.press('#url', 'Enter'); pg.wait_for_timeout(300)
    salt = pg.evaluate("() => { const e = document.querySelector('.view.on .oemo'); return e ? e.getBoundingClientRect().width : 0; }")
    if not 10 < salt < 40: problems.append('the salt shaker is %s wide in World' % salt)
    if pg.evaluate("() => [...document.querySelectorAll('.view.on .jumbo')].map(e => e.textContent + (e.querySelector('.oemo[data-c=crabrage]') ? 'crab' : '')).join()") != '\U0001F480,crab': problems.append('an emoji alone is not big in World')
    pg.click('.view.on [data-post="11"] .txw', button='right'); pg.click('#wcMenu >> text="Reply"'); pg.wait_for_timeout(100)   # 2.6.6: by the post's menu
    pg.fill('#wcIn', '\U0001F602'); pg.press('#wcIn', 'Enter'); pg.wait_for_timeout(150)
    if 'world\x1f{"type":"chat","text":"\U0001F602","re":11}' not in pg.evaluate("() => window.__sent"): problems.append('a reply from World did not go out as one')
    if OUT: pg.screenshot(path=os.path.join(OUT, 'world.png'))
    # 2.6.4: what is typed goes to the channel that is open, and stands in it; a line that comes in leaves the words alone
    sent = lambda: [x for x in pg.evaluate("() => window.__sent") if x.split('\x1f')[0] in ('world', 'party', 'faction')][-1]
    pg.fill('#wcIn', 'half a thought')
    pg.click('.view.on [data-act=chan][data-c=party]'); pg.wait_for_timeout(150)
    if pg.input_value('#wcIn') != 'half a thought': problems.append('changing the channel lost the words in the box')
    pg.press('#wcIn', 'Enter'); pg.wait_for_timeout(100)
    if sent() != 'party\x1f{"text":"half a thought"}': problems.append('typed in Party, it went out as %r' % sent())
    pg.evaluate("a => window.cbAdd(a)", json.dumps(dict(id=31, cat='party', speaker='Dragonborn', target='p:1:you|n=Friends|mine', text='half a thought', time=1767000000000)))
    pg.fill('#wcIn', 'and more'); pg.wait_for_timeout(100)
    pg.evaluate("a => window.cbAdd(a)", json.dumps(dict(id=32, cat='party', speaker='Lydia', target='p:1|n=Friends|mine', text='I am sworn to hear it', time=1767000001000)))
    pg.wait_for_timeout(700)
    log = pg.inner_text('.view.on .log')
    if 'half a thought' not in log or 'sworn to hear it' not in log: problems.append('the party lines do not stand in the Party channel: %r' % log)
    if pg.input_value('#wcIn') != 'and more' or pg.evaluate("() => document.activeElement.id") != 'wcIn': problems.append('a line that came in touched what is being typed')
    pg.click('.view.on [data-act=wcty]'); pg.wait_for_timeout(150)
    if OUT: pg.screenshot(path=os.path.join(OUT, 'world_party.png'))
    pg.click('.view.on [data-act=wctype][data-c=trade]'); pg.wait_for_timeout(150)
    if pg.evaluate("() => document.querySelector('.view.on .chan .on').dataset.c") != 'trade' or pg.input_value('#wcIn') != 'and more': problems.append('picking Trade did not go to Trade with the words')
    pg.press('#wcIn', 'Enter'); pg.wait_for_timeout(100)
    if sent() != 'world\x1f{"type":"trade","text":"and more"}': problems.append('typed in Trade, it went out as %r' % sent())
    pg.click('.view.on [data-act=chan][data-c=all]'); pg.wait_for_timeout(150)
    pg.fill('#wcIn', 'hello'); pg.press('#wcIn', 'Enter'); pg.wait_for_timeout(100)
    if sent() != 'world\x1f{"type":"chat","text":"hello"}': problems.append('typed in World, it went out as %r' % sent())
    b.close()
problems += ['script error: ' + e for e in errors]
print('\n'.join(problems) if problems else 'SkyTube: the grid, the player (frames, words, captions, sound asked of the plugin) and SkyBook\'s shorts work')
sys.exit(1 if problems else 0)
