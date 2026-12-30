"""Quests, challenges and the Hall of Echoes (2.5.0): the two pages and the front page in Oculory (browser.html), the codes as
links, "Enter" on a contest's post, /enter and /quests in the chatbox (index.html), and friends writing on SkyBook pages.

Run from the repository: python3 tests/chatbox/test_games.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-games-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
(WORK / 'pictures' / 'hall').mkdir(parents=True)
for i in range(1, 6):
    im = Image.new('RGB', (640, 420), 'hsl(%d,35%%,28%%)' % (i * 63)); d = ImageDraw.Draw(im); d.ellipse((180, 80, 460, 400), fill='hsl(%d,45%%,55%%)' % (i * 90 % 360)); im.save(WORK / 'pictures' / 'hall' / ('p%d.png' % i))
G = {t['id']: t for k in ('quests', 'events', 'challenges') for t in json.loads((ROOT / 'dist/SKSE/Plugins/Oculory/games.json').read_text(encoding='utf-8'))[k]}
now = int(time.time() * 1000)
def fill(t): return t['what'].replace('{n}', str(t['n'] if 'n' in t else ''))
def quest(i, host, kind='prince', **k):
    t = G[i]; return dict(dict(id=i, name=t['name'], what=fill(t), n=t['n'], have=1, mine=False, only=t['only'], type=t.get('type', ''), host=host, kind=kind, week=t.get('every') == 'week', event=i.startswith('e_'), said='I want to see this done.', until='until tonight', left=9, over=False, points=t['points'], renown=t['renown'], done=[], count=0, top=[]), **k)
def entry(who, text='', pic='', cap='', you=False, l=3, d=1, h=0): return dict(who=who, you=you, text=text, cap=cap, pic=pic, id='', post=0, likes=l, dislikes=d, hype=h)
def contest(i, host, entries, **k):
    t = G[i]; return dict(dict(key=i, name=t['name'], what=t['what'], judge=t.get('judge', ''), theme='', medium=t['medium'], host=host, kind='prince', week=t.get('every') == 'week', event=False, said='Show me what you have.', until='until tonight', left=7, judging=False, points=t['points'], renown=t['renown'], post=501, pic='', entries=entries), **k)
def hall(n, i, host, w, others=(), **k):
    t = G[i]; return dict(dict(n=n, medium=t['medium'], name=t['name'], theme='', week=False, event=False, host=host, kind='prince', at=40.0 - (30 - n), why='It made me laugh, and nothing does.', post=0, count=5, robbed='', winner=dict(w, shows='', said='Come closer next time.'), others=[dict(o, shows='', said='No.') for o in others], comments=[], later={}, vote=0), **k)
HALL = [hall(27, 'meme', 'Sheogorath', entry('Nazeem', pic='hall/p1.png', cap='WHEN YOU SEE THE CLOUD DISTRICT', l=9, h=2), [entry('Farkas', pic='hall/p2.png', l=11, d=0), entry('Hulda', 'Mead, again.')], robbed='Farkas', theme='cheese', comments=[dict(who='Ysolda', you=False, text='Farkas had it. See H26.', at=40)]),
        hall(26, 'w_letter_host', 'Peryite', entry('Belethor', 'Everything is for sale, my friend. Even this complaint.'), week=True), hall(25, 'meme', 'Sheogorath', entry('Dragonborn', pic='hall/p3.png', you=True)), hall(24, 'meme', 'Paarthurnax', entry('Nazeem', pic='hall/p4.png'), kind='dragon')]
GAMES = dict(on=True, now=40.6, quests=[quest('likes', 'Dibella', 'divine', have=2, done=['Lydia', 'Hod'], count=2), quest('w_quests', 'Azura', mine=True, have=3, done=['Dragonborn'], count=1), quest('e_guilds', 'Hircine', sides=['the Companions', 'the Thieves Guild'], sum=[12, 9]),
             quest('e_riddle', 'Hermaeus Mora', riddle='What has a neck and no head?', post=502), quest('e_crabs', 'Peryite', top=[['Nazeem', 14], ['Dragonborn', 6]], have=6), quest('e_wager', 'Sanguine', over=True, done=['Hulda'], count=1)],
             contests=[contest('meme', 'Sheogorath', [entry('Hulda', pic='hall/p5.png', cap='ONE MORE ROUND', l=6, h=1), entry('Dragonborn', pic='hall/p2.png', you=True)], theme='bad advice'), contest('w_letter_host', 'Peryite', [entry('Alvor', 'You never answer.')], post=503)],
             favour=[dict(host='Sheogorath', champion='Nazeem', top=[['Nazeem', 9]], you=4), dict(host='Azura', champion='', top=[], you=0)], hall=HALL)
CODES = {str(e['n']): dict(who=e['winner']['who'], name=e['name'], host=e['host'], pic=e['winner']['pic'], text=e['winner']['cap'] or e['winner']['text'], likes=e['winner']['likes']) for e in HALL}
BRIEF = dict(on=True, open=[dict(post=501, name='Meme of the Day', host='Sheogorath', medium='meme', until='until tonight', n=2, **{'in': False})], codes=CODES)
ROSTER = [{'name': n, 'role': 'Townsfolk', 'group': 'local'} for n in ('Nazeem', 'Farkas', 'Hulda', 'Ysolda', 'Belethor', 'Alvor')] + [{'name': 'Sheogorath', 'role': 'Prince of Madness', 'group': 'divine'}]
LINES = [dict(id=100 + i, cat='world', speaker='Alvor', text='Good steel, fair prices.', target='chat|id=%d' % (400 + i), time=now) for i in range(4)] + [dict(id=1, cat='world', speaker='Sheogorath', text='Show me what you have. One each.', target='chat|id=501', time=now), dict(id=2, cat='world', speaker='Farkas', text='H27 was mine, and so was h25. Not H99, not H2700.', target='chat|id=504', time=now)]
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
    def forget(pg): pg.evaluate("() => { window.__sent.length = 0 }")
    def shot(pg, n, full=False):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, n + '.png'), full_page=full)
    world = dict(enabled=True, mods=True, roster=ROSTER, you={'name': 'Dragonborn', 'flare': 3})
    # ---- the chatbox
    pg = page('index.html', {'width': 1920, 'height': 1080})
    call(pg, 'cbInit', dict(settings={'tab': 'world', 'layout': {'x': 0.02, 'y': 0.1, 'w': 0.4, 'h': 0.8}}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input', open=True, history=300, names=[r['name'] for r in ROSTER]))
    pg.evaluate("() => window.cbFocus('{}')"); call(pg, 'cbWorld', world); call(pg, 'cbMany', {'messages': LINES}); call(pg, 'cbGames', BRIEF)
    codes = pg.locator('#log a.hcode').all_inner_texts(); want(codes == ['H27', 'h25'], 'the codes: %s' % codes)
    chip = pg.locator('#log .enterchip'); want(chip.count() == 1 and 'Enter' in chip.inner_text(), 'no Enter on the contest')
    pg.locator('#log a.hcode').first.hover(); pg.wait_for_timeout(200); want('Nazeem' in pg.inner_text('.hctip'), 'no preview'); shot(pg, 'chat')
    pg.locator('#log a.hcode').first.click(); want(sent(pg, 'hall') == ['27'], 'the link sent %s' % sent(pg, 'hall'))
    chip.click(); pg.wait_for_timeout(200); want('Sheogorath' in pg.inner_text('#replyChip'), 'Enter does not answer the post: %r' % pg.inner_text('#replyChip'))
    call(pg, 'cbMany', {'messages': [dict(id=3, cat='world', speaker='Hulda', text='And h26?', target='chat|id=505', time=now)]}); want(pg.locator('#log a.hcode').count() == 3, 'a new line\'s code is no link')
    box = pg.locator('#input'); box.click()
    box.fill('/enter You smell like a wet skeever'); shot(pg, 'enter'); box.press('Enter'); pg.wait_for_timeout(150); want(sent(pg, 'enter') == ['You smell like a wet skeever'], '/enter sent %s' % sent(pg, 'enter'))
    pg.evaluate("() => window.cbFocus('{}')"); pg.wait_for_timeout(300); box.fill('/quests'); box.press('Enter'); pg.wait_for_timeout(150); want(len(sent(pg, 'quests')) == 1 and not sent(pg, 'send'), '/quests sent %s, %s' % (sent(pg, 'quests'), pg.evaluate("() => window.__sent.slice(-6)")))
    call(pg, 'cbDraft', {'text': 'H27 '}); want(box.input_value() == 'H27 ', 'Share wrote %r' % box.input_value())
    # ---- Oculory
    pb = page('browser.html', {'width': 1500, 'height': 950})
    call(pb, 'obInit', dict(player='Dragonborn', world=True, sn=True, backlog=LINES)); call(pb, 'obShow', dict(people=[], world=True)); call(pb, 'cbWorld', world); call(pb, 'cbGames', BRIEF)
    want(sent(pb, 'games') != [], 'the front page asks for nothing'); call(pb, 'obGames', GAMES); pb.wait_for_timeout(200); want(pb.locator('.today .ask').count() == 6 and pb.locator('.view.on .hl').count() == 3, 'the front page: %d, %d' % (pb.locator('.today .ask').count(), pb.locator('.view.on .hl').count())); shot(pb, 'home')
    call(pb, 'obGo', {'at': 'tab:games'}); t = pb.inner_text('.view.on'); shot(pb, 'games')
    for w in ('Well Liked', '2 of 3', 'Done by Lydia', 'Done', 'the Companions against the Thieves Guild: 12 to 9', 'neck and no head', 'ONE MORE ROUND', 'Champion: Nazeem', 'Just over'): want(w.lower() in t.lower().replace('\n', ' '), 'the page of quests lacks %r' % w)
    if OUT: pb.evaluate("() => { const e = document.querySelector('.view.on .gmf'); e.scrollIntoView() }"); shot(pb, 'games_end')
    f = pb.locator('.gm.con form input').first; f.fill('Dear Peryite'); f.press('Enter'); want(json.loads(sent(pb, 'world')[-1]) == {'type': 'chat', 'text': 'Dear Peryite', 're': 503}, 'an entry sent %s' % sent(pb, 'world'))
    pb.locator('[data-act=answerpost]').first.click(); want(json.loads(sent(pb, 'draft')[-1])['re'] == 501, 'Enter with a picture sent %s' % sent(pb, 'draft'))
    call(pb, 'obGo', {'at': 'tab:hall'}); want(pb.locator('.view.on .hlg .hl').count() == 4 and 'Most wins' in pb.inner_text('.view.on'), 'the Hall'); shot(pb, 'hall')
    pb.locator('.view.on .hlf button', has_text='Of the week').click(); want(pb.locator('.view.on .hlg .hl').count() == 1, 'the filter for weeks'); pb.locator('.view.on .hlf button', has_text='Day and week').click()
    pb.locator('.view.on .hlf select').first.select_option('Sheogorath'); pb.wait_for_timeout(100); want(pb.locator('.view.on .hlg .hl').count() == 2, 'the filter for hosts: %d' % pb.locator('.view.on .hlg .hl').count())
    call(pb, 'obGo', {'at': 'hall:27'}); t = pb.inner_text('.view.on'); shot(pb, 'entry')
    for w in ('made me laugh', 'liked Farkas', 'Mead, again.', 'Come closer next time.'): want(w in t, 'the entry lacks %r' % w)
    want(pb.locator('.view.on .cmt a.hcode').count() == 1, 'the code in a comment is no link'); forget(pb)
    pb.locator('[data-act=hallvote]').first.click(); f = pb.locator('[data-form=hallsay] input'); f.fill('Robbed!'); f.press('Enter'); pb.locator('[data-act=hallshare]').click()
    want([json.loads(x) for x in sent(pb, 'hallVote')] == [{'n': 27, 'v': 1}] and [json.loads(x) for x in sent(pb, 'hallSay')] == [{'n': 27, 'text': 'Robbed!'}] and json.loads(sent(pb, 'draft')[-1]) == {'text': 'H27 '}, 'vote, comment, share: %s' % pb.evaluate("() => window.__sent"))
    call(pb, 'obGames', dict(GAMES, on=False, quests=[], contests=[], hall=[])); call(pb, 'obGo', {'at': 'tab:games'}); want('switched off' in pb.inner_text('.view.on'), 'off is not said')
    # ---- a friend's page
    call(pb, 'cbFriends', dict(on=True, friends=[{'name': 'Hulda'}], incoming=[], outgoing=[], today=40)); call(pb, 'obGo', {'at': 'p:Hulda'})
    call(pb, 'obProfile', dict(name='Hulda', role='Innkeeper', posts=[], champion='Sanguine', friends={'list': ['Dragonborn', 'Ysolda']}, wall=[dict(id=2, who='Ysolda', text='You owe me a drink.', ago=0, under=[dict(who='Hulda', text='I owe everyone a drink.')]), dict(id=1, who='Dragonborn', text='Best mead in Whiterun.', ago=1, under=[])]))
    t = pb.inner_text('.view.on'); shot(pb, 'wall'); want('You owe me a drink' in t and 'Champion of Sanguine' in t, 'her page: %r' % t[:400]); forget(pb)
    pb.locator('[data-form=wall] input').first.fill('Morning!'); pb.locator('[data-form=wall] input').first.press('Enter'); f = pb.locator('[data-form=wall][data-id="1"] input'); f.fill('Truly.'); f.press('Enter')
    want([json.loads(x) for x in sent(pb, 'wall')] == [{'to': 'Hulda', 'text': 'Morning!', 'id': 0}, {'to': 'Hulda', 'text': 'Truly.', 'id': 1}], 'her page sent %s' % sent(pb, 'wall'))
    want(pb.locator('[data-form=wall][data-id="2"]').count() == 0, 'you can answer in others\' threads')
    # ---- 2.6.0: in the chatbox nothing is written under a face: notices and other lines begin where the posts' words do
    pn = page('index.html', {'width': 760, 'height': 700}); call(pn, 'cbWorld', world)
    call(pn, 'cbMany', {'messages': LINES[:2] + [dict(id=900, cat='world', speaker='', text='Friend request: Farkas > Hulda', target='system', time=now), dict(id=901, cat='party', speaker='', text='Hulda has joined.', target='sys', time=now), dict(id=902, cat='sn_npc', speaker='Hulda', text='What can I get you?', target='', time=now)]})
    pn.evaluate("() => window.cbFocus('{}')"); pn.evaluate("() => document.querySelector('[data-tab=world]').click()"); pn.wait_for_timeout(150)
    for avs in (50, 100, 220):
        at = pn.evaluate("""v => { document.documentElement.style.setProperty('--avs', v / 100); const x = s => { const e = document.querySelector(s); return e ? Math.round(e.getBoundingClientRect().left + parseFloat(getComputedStyle(e).paddingLeft)) : null; };
          return [x('.msg.cat-world:not(.wt-system)'), x('.msg.wt-system'), x('.msg.ptsys')]; }""", avs)
        want(None not in at and max(at) - min(at) <= 2, 'lines begin at %s with faces at %d %%' % (at, avs))
    pad = pn.evaluate("() => ['.msg.cat-world:not(.wt-system)', '.msg.cat-sn_npc'].map(s => getComputedStyle(document.querySelector(s)).paddingLeft)")
    want(pad[0] == pad[1], 'other lines among posts are padded %s' % pad)
    # ---- Flare: what cannot be bought, a sale
    CAT = json.loads((ROOT / 'dist/SKSE/Plugins/Oculory/flare_shop.json').read_text(encoding='utf-8')); mine = [i for i in CAT['items'] if i.get('unlock')]
    call(pb, 'obFlare', dict(catalog=CAT, state=dict(points=5000, owned=['e_win_1'], worn={}, discount=20, off=30, times=2), you=dict(tier=9, badges=[])))
    call(pb, 'obGo', {'at': 'tab:flare'}); pb.locator('.view.on', has_text='Only earned').get_by_text('Only earned', exact=True).first.click(); pb.wait_for_timeout(200); want(pb.locator('.view.on .flgrid > *').count() == len(mine), 'earned wares: %d of %d' % (pb.locator('.view.on .flgrid > *').count(), len(mine)))
    t = pb.inner_text('.view.on'); want('30% less' in t and 'counts double' in t and 'Only earned' in t, 'the shop: %r' % t[:300]); pb.set_viewport_size({'width': 1500, 'height': 2300}); shot(pb, 'earned')
    # 2.6.0: the drawings fill their cards (a button's content is laid out at its own width in the game's engine), nothing lies over them
    call(pb, 'obFlare', dict(catalog=CAT, state=dict(points=1105, owned=[], worn={}, discount=20), you=dict(tier=1, badges=['college'])))
    for v in ('Featured', 'Backgrounds'):
        pb.locator('.view.on .flnav').get_by_text(v, exact=True).click(); pb.wait_for_timeout(200)
        bad = pb.evaluate("""() => [...document.querySelectorAll('.view.on .flcard')].map(c => { const w = c.clientWidth, p = c.querySelector('.flpv'), g = c.querySelector('.pbg'); return [c.tagName, p.offsetWidth, w, g ? g.offsetWidth : 99, !!p.querySelector('.fllock'), c.querySelector('b').textContent]; }).filter(x => x[0] === 'BUTTON' || x[1] !== x[2] || x[3] < 80 || x[4])""")
        want(not bad, 'the shop, %s: %s' % (v, bad[:4])); pb.set_viewport_size({'width': 1500, 'height': 900}); shot(pb, 'shop_' + v.lower())
    drawn = pb.evaluate("l => l.filter(i => i.kind === 'badge' && !OcCos.badgeHtml({ badge: [i.style, ...i.colors] })).map(i => i.style)", mine); want(not drawn, 'badges without a drawing: %s' % drawn)
    # ---- 2.6.0: a page drawn again keeps what has not changed, its pictures above all (it blinked at every picture taken)
    pm = page('browser.html', {'width': 1300, 'height': 900}); call(pm, 'obInit', dict(player='Dragonborn', world=True, sn=True, backlog=[dict(id=600 + i, cat='world', speaker='Hulda', text='Post %d' % i, target='chat|id=%d|pic=hall/p%d.png' % (700 + i, i % 5 + 1), time=now + i) for i in range(6)]))
    call(pm, 'obShow', dict(people=[], world=True)); call(pm, 'cbWorld', world)
    for at in ('tab:home', 'tab:world', 'tab:skybook'):
        call(pm, 'obGo', {'at': at}); pm.wait_for_timeout(250)
        n = pm.evaluate("() => { window.__was = [...document.querySelectorAll('.view.on img')]; return __was.length; }")
        call(pm, 'cbAdd', dict(id=800 + len(at), cat='world', speaker='Alvor', text='New one, ' + at, target='chat|id=%d' % (900 + len(at)), time=now + 99)); pm.wait_for_timeout(350)
        kept, seen = pm.evaluate("t => [__was.filter(i => i.isConnected).length, document.querySelector('.view.on').textContent.includes(t)]", 'New one, ' + at)
        want(kept >= n - 1 and (seen or at != 'tab:world'), '%s drawn again: %d of %d pictures kept, new post %s' % (at, kept, n, seen))
    look = "() => document.querySelector('.view.on').innerHTML"
    call(pm, 'obGo', {'at': 'tab:world'}); patched = pm.evaluate(look); pm.evaluate("() => [...document.querySelectorAll('.tab')].find(t => t.classList.contains('on')).dispatchEvent(new MouseEvent('auxclick', { bubbles: true, button: 1 }))"); pm.wait_for_timeout(100)
    call(pm, 'obGo', {'at': 'tab:world'}); fresh = pm.evaluate(look); want(patched == fresh, 'a patched page is not the page drawn afresh: %d and %d letters' % (len(patched), len(fresh)))
    # ---- 2.6.0: the front page shows what is asked today and who is on duty, with their pages a click away
    call(pm, 'obGames', GAMES); call(pm, 'obMods', dict(on=True, divine='Mara', prince='Peryite', motd=dict(divine='Somebody is waiting for a word from you. You know who. Write it.', prince='Everything in its place. And wash your hands.'), log=[], silent=[], cursed=[], book=[])); call(pm, 'obGo', {'at': 'tab:home'}); pm.wait_for_timeout(250)
    t = pm.inner_text('.view.on .today'); want('wash your hands' in t and 'You have 2 of 3' in t and 'Mara' in t and 'Peryite' in t and 'Special event' in t and 'This week' in t, 'the front page today: %r' % t[:300]); shot(pm, 'front')
    pm.locator('.view.on .sites').get_by_text('The moderators').click(); pm.wait_for_timeout(200); want('Mara' in pm.inner_text('.view.on') and 'moderating today' in pm.inner_text('.view.on').lower(), 'the button to the moderators')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
print('\n'.join(problems) if problems else 'quests, challenges, the Hall of Echoes and friends\' pages')
sys.exit(1 if problems else 0)
