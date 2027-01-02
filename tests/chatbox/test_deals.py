"""Offer cards (2.3.0) in the chatbox (index.html) and Oculory's browser page: drawn, bought from, haggled over, sold out,
the window beside the avatar and the panel to sell something, fed what the plugin feeds them.

Run from the repository: python3 tests/chatbox/test_deals.py [--shots DIR]
Needs: pip install playwright pillow; playwright install chromium.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile, time
from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-deals-'))
for f in ('index.html', 'browser.html'): shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / f, WORK / f)
(WORK / 'pictures').mkdir()
im = Image.new('RGBA', (256, 256), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
d.polygon([(60, 170), (90, 90), (150, 70), (205, 120), (190, 185), (110, 205)], fill=(120, 96, 84, 255)); d.polygon([(90, 90), (150, 70), (140, 130)], fill=(168, 138, 120, 255))
im.save(WORK / 'pictures' / 'shop_00071CF3.png')
now = int(time.time() * 1000)
def card(id, **k):
    c = dict(id=id, seller='Ysolda', to='', byYou=False, toYou=False, whisper=False, item='Iron Ore', kind='thing', pic='shop_00071CF3.png', qty=12, left=12, price=5, state='open', passed=False, bought=0, log=[], ms=now, forYou=False)
    c.update(k); return c
problems = []
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1920, 'height': 1080})
    pg.on('pageerror', lambda e: problems.append(str(e)))
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'index.html').as_uri())
    pg.wait_for_timeout(500)
    def call(f, d): pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]); pg.wait_for_timeout(120)
    def sent(cmd): return [json.loads(s.split('\x1f', 1)[1]) for s in pg.evaluate("() => window.__sent") if s.startswith(cmd + '\x1f') and s.split('\x1f', 1)[1][:1] == '{']
    def shot(n):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.screenshot(path=os.path.join(OUT, n + '.png'))
    def want(ok, what):
        if not ok: problems.append(what)
    C = lambda i, r='#log': f'{r} .ocd[data-deal="{i}"]'
    def click(i, text, r='#log'): pg.locator(C(i, r) + ' button', has_text=text).first.click(); pg.wait_for_timeout(80)
    def text(i, r='#log'): return pg.inner_text(C(i, r))
    base = {'trade': {'on': True}, 'history': 300, 'deals': {'on': True, 'sell': True, 'side': 'drag', 'pos': {'x': -1, 'y': -1}}}
    call('cbInit', dict(base, settings={'tab': 'trade', 'layout': {'x': 0.3, 'y': 0.4, 'w': 0.28, 'h': 0.5}}, messages=[], player='Dragonborn', world=True, host='test', sn=True, role='input', open=True))
    pg.evaluate("() => window.cbFocus('{}')")
    call('cbWorld', dict(base, enabled=True, roster=[{'name': 'Ysolda', 'role': 'Trader', 'group': 'notable'}, {'name': 'Hulda', 'role': 'Innkeeper', 'group': 'local'}], you={'name': 'Dragonborn', 'flare': 3}, panel={'show': True, 'float': True, 'pos': {'x': 0.62, 'y': 0.42}}))
    call('cbDeals', {'cards': [card(1), card(2, seller='Hulda', item='Honningbrew Mead', kind='food', pic='', qty=1, left=1, price=40)]})
    call('cbMany', {'messages': [{'id': 1, 'cat': 'world', 'speaker': 'Ysolda', 'text': 'WTS 12 Iron Ore, 5 gold each. Going fast.', 'target': 'trade:ad|id=11|deal=1', 'time': now}, {'id': 2, 'cat': 'world', 'speaker': 'Hulda', 'text': 'WTS Honningbrew Mead, 40 gold.', 'target': 'trade|id=12|deal=2', 'time': now}]})
    pg.wait_for_timeout(200); shot('1_ads')
    want('12 of 12 left' in text(1) and '5 gold' in text(1) and 'Buy' in text(1), 'the ad is drawn as ' + text(1))
    want(pg.evaluate("() => document.querySelector('#log .ocd img').naturalWidth") == 256, 'no picture of the thing')
    h = pg.evaluate("() => { const r = [...document.querySelectorAll('#log .ocd')].map(e => { const b = e.getBoundingClientRect(), f = parseFloat(getComputedStyle(e).fontSize); return [b.height / f, b.width / e.closest('.msg').getBoundingClientRect().width]; }); return r; }")
    want(all(x[0] < 5.2 and x[1] > 0.7 for x in h), 'the cards are not flat and wide: %s' % h)
    # as narrow and low as it goes, at several text and avatar sizes: the taller card, whole, and one post with it fits
    def look(fs, avs): pg.evaluate("([f, a]) => { const s = document.getElementById('fontSize'), v = document.getElementById('avSize'); s.value = f; s.dispatchEvent(new Event('input')); v.value = a; v.dispatchEvent(new Event('input')); }", [fs, avs]); pg.wait_for_timeout(80)
    def box(): r = pg.locator('#box').bounding_box(); return [r['x'], r['y'], r['width'], r['height']]
    was, least = box(), []
    for fs, avs in ((5, 100), (11, 200), (18, 200), (24, 300)):
        look(fs, avs); g = pg.locator('#grip').bounding_box(); x, y = g['x'] + g['width'] / 2, g['y'] + g['height'] / 2
        pg.mouse.move(x, y); pg.mouse.down(); pg.mouse.move(x - 1500, y - 900, steps=6); pg.mouse.up(); pg.wait_for_timeout(100)
        n = box(); least.append(n)
        for step in ('', 'Buy'):
            if step: click(1, 'Buy')
            r = pg.evaluate("() => { const e = document.querySelector('#log .ocd'), f = parseFloat(getComputedStyle(e).fontSize), t = e.querySelector('.top').getBoundingClientRect(), c = e.querySelector('.ct').getBoundingClientRect(), l = document.getElementById('log'); return { under: c.top >= t.bottom - 1, cut: [...e.querySelectorAll('button,.sum,.nm')].filter(b => b.scrollWidth > b.clientWidth + 1).map(b => b.textContent), wide: l.scrollWidth - l.clientWidth, msg: e.closest('.msg').offsetHeight, log: l.clientHeight, em: e.getBoundingClientRect().height / f }; }")
            want((r['under'] or fs < 11) and not r['cut'] and r['wide'] < 2, 'narrowest at text %d, avatar %d%% %s: %s, window %s' % (fs, avs, step, r, n))
            tabs = pg.evaluate("() => [...document.querySelectorAll('.tab')].filter(t => t.offsetWidth && t.scrollWidth > t.clientWidth + 1).map(t => t.textContent)"); want(not tabs, 'tab names cut at text %d: %s' % (fs, tabs))
            want(r['msg'] <= r['log'], 'a post with its card does not fit the lowest window at text %d: %s, window %s' % (fs, r, n))
            shot('0_least_%d%s' % (fs, step))
        click(1, 'Back')
    want(all(a[2] <= b[2] and a[3] < b[3] for a, b in zip(least, least[1:])), 'the least size does not follow the text: %s' % least)
    # left at its smallest with small text, it grows with the text and goes back with it
    def drag(w, h): g = pg.locator('#grip').bounding_box(); n = box(); x, y = g['x'] + g['width'] / 2, g['y'] + g['height'] / 2; pg.mouse.move(x, y); pg.mouse.down(); pg.mouse.move(x + w - n[2], y + h - n[3], steps=6); pg.mouse.up(); pg.mouse.move(5, 5); pg.wait_for_timeout(100)
    look(5, 100); drag(10, 10); look(24, 300); up = box(); look(5, 100); want(abs(up[2] - least[3][2]) < 3 and abs(box()[2] - least[0][2]) < 3, 'the window does not grow and shrink with the text: %s %s' % (up, box()))
    look(11, 200); drag(was[2], was[3]); t = pg.locator('#inputRow').bounding_box(); n = box(); want(abs(t['x'] - n[0]) < 9 and abs(t['x'] + t['width'] - n[0] - n[2]) < 9 and 0 < n[1] + n[3] - t['y'] - t['height'] < 9, 'the line you type in is not at the bottom of the window: %s %s' % (t, n))
    # Buy: more than one: how many first, the sum done
    click(1, 'Buy')
    want('How many' in text(1) and '1 \u00d7 5 = 5 gold' in text(1), 'Buy asks: ' + text(1))
    pg.locator(C(1) + ' .ct input').first.evaluate("e => { e.value = 7; e.dispatchEvent(new Event('input')); }")
    want('7 \u00d7 5 = 35 gold' in text(1), 'the sum: ' + text(1)); shot('2_count')
    click(1, 'Buy'); want(sent('deal')[-1:] == [{'id': 1, 'act': 'take', 'n': 7}], 'Buy sent %s' % sent('deal')[-1:])
    click(2, 'Buy'); want(sent('deal')[-1:] == [{'id': 2, 'act': 'take', 'n': 1}], 'one thing is bought at once: %s' % sent('deal')[-1:])
    # Haggle: a price, then how many
    call('cbDeals', {'cards': [card(1, left=5, bought=7, log=[['Dragonborn', 'Bought 7 at 5.']])]})
    want('5 of 12 left' in text(1) and 'You bought 7.' in text(1), 'after buying: ' + text(1))
    click(1, 'Haggle'); want('Price each' in text(1), 'Haggle asks: ' + text(1))
    pg.locator(C(1) + ' .ct input').first.evaluate("e => { e.value = 3; e.dispatchEvent(new Event('input')); }")
    click(1, 'How many?'); pg.locator(C(1) + ' .ct input').first.evaluate("e => { e.value = 4; e.dispatchEvent(new Event('input')); }")
    want('4 \u00d7 3 = 12 gold' in text(1), 'the bid: ' + text(1)); shot('3_haggle')
    click(1, 'Bid'); want(sent('deal')[-1:] == [{'id': 1, 'act': 'haggle', 'n': 4, 'price': 3}], 'Haggle sent %s' % sent('deal')[-1:])
    call('cbDeals', {'cards': [card(1, left=5, yours=4, bid=3, last=True, log=[['Dragonborn', '3?'], ['Ysolda', '4 or it goes back on the shelf.']])]})
    want('last word' in text(1) and '4 gold' in text(1), 'the answer in the card: ' + text(1))
    want(pg.locator(C(1) + ' button', has_text='Haggle').is_disabled(), 'one may haggle after the last word')
    # sold out: grey, and the words over it
    call('cbDeals', {'cards': [card(1, left=0, state='sold', log=[['Hulda', 'Bought 5 at 4.']])]})
    pg.wait_for_timeout(100); shot('4_sold')
    want('SOLD OUT' in text(1) and pg.locator(C(1) + ' button').count() == 0 and 'off' in pg.get_attribute(C(1), 'class'), 'sold out: ' + text(1))
    # one for you: Deal, and the window: left of the avatar at first, right of it when there is no room
    call('cbDeals', {'cards': [card(3, seller='Hulda', item='Iron Ore', qty=4, left=4, price=6, toYou=True, whisper=True, to='Dragonborn', forYou=True)]})
    call('cbAdd', {'id': 3, 'cat': 'whisper', 'speaker': 'Hulda', 'text': 'I have just what you asked for. 4 Iron Ore, 6 gold each.', 'target': 'from|deal=3', 'time': now})
    rect = lambda q: pg.evaluate("q => { const r = document.querySelector(q).getBoundingClientRect(); return [r.left, r.top, r.right, r.bottom, r.width]; }", q)
    w, a = rect('#dealWin'), rect('#youPanel'); shot('5_window')
    want(w[4] > 100 and w[2] <= a[0] and abs(w[1] - a[1]) < 3, 'the window is not left of the avatar: %s %s' % (w, a))
    want('Hulda offers you Iron Ore' in pg.inner_text('#dealWin') and 'Deal' in text(3, '#dealWin'), 'the window: ' + pg.inner_text('#dealWin'))
    def panel(x, y): call('cbWorld', dict(base, enabled=True, roster=[], you={'name': 'Dragonborn'}, panel={'show': True, 'float': True, 'pos': {'x': x, 'y': y}}))
    def side(s, pos=None): base['deals'] = {'on': True, 'sell': True, 'side': s, 'pos': pos or {'x': -1, 'y': -1}}
    panel(0.01, 0.3); pg.wait_for_timeout(80); pg.evaluate("() => window.dispatchEvent(new Event('resize'))"); pg.wait_for_timeout(80)
    w, a = rect('#dealWin'), rect('#youPanel'); want(w[0] >= a[2], 'no room on the left: %s %s' % (w, a))
    for s, ok in (('right', lambda w, a: w[0] >= a[2]), ('top', lambda w, a: w[3] <= a[1]), ('below', lambda w, a: w[1] >= a[3])):
        side(s); panel(0.5, 0.45); pg.evaluate("() => window.dispatchEvent(new Event('resize'))"); pg.wait_for_timeout(80)
        w, a = rect('#dealWin'), rect('#youPanel'); want(ok(w, a), '%s: %s %s' % (s, w, a))
    side('drag'); panel(0.62, 0.42); pg.wait_for_timeout(80)
    w = rect('#dealWin'); pg.mouse.move(w[0] + 60, w[1] + 14); pg.mouse.down(); pg.mouse.move(w[0] - 200, w[1] - 150, steps=5); pg.mouse.up()
    v = rect('#dealWin'); want(abs(v[0] - w[0] + 260) < 4 and sent('dealPos'), 'dragging it: %s to %s' % (w, v))
    click(3, 'Deal', '#dealWin'); want(sent('deal')[-1:] == [{'id': 3, 'act': 'take', 'n': 4}] or 'How many' in text(3, '#dealWin'), 'Deal in the window: %s' % sent('deal')[-1:])
    call('cbDeals', {'cards': [card(3, seller='Hulda', qty=4, left=0, state='sold', toYou=True, forYou=False)]})
    want(not pg.is_visible('#dealWin'), 'the window stays after the deal')
    # two others: only to watch
    call('cbDeals', {'cards': [card(4, to='Hulda', whisper=True, qty=1, left=1)]})
    call('cbAdd', {'id': 4, 'cat': 'whisper', 'speaker': 'Ysolda', 'text': 'Put it aside for you.', 'target': 'npcs:Hulda|deal=4', 'time': now})
    pg.evaluate("() => document.querySelector('.tab[data-tab=world]').click()"); pg.wait_for_timeout(80)
    want(pg.locator(C(4) + ' button').count() == 0, 'buttons on an offer to somebody else')
    want('Hulda' in pg.inner_text('#log .msg:last-child') and 'deal=' not in pg.inner_text('#log'), 'the whisper line: ' + pg.inner_text('#log .msg:last-child'))
    # yours: the panel, then a bid for it
    pg.evaluate("() => document.querySelector('.tab[data-tab=trade]').click()"); pg.wait_for_timeout(80)
    pg.click('#ptBar button')
    ITEMS = [{'form': 9, 'item': 'Steel Sword', 'have': 3, 'worth': 45, 'weight': 10, 'kind': 'weapon', 'pic': ''}, {'form': 0x71CF3, 'item': 'Iron Ore', 'have': 20, 'worth': 2, 'weight': 1, 'kind': 'thing', 'pic': 'shop_00071CF3.png'},
             {'form': 11, 'item': 'Sweetroll', 'have': 5, 'worth': 4, 'weight': 0.1, 'kind': 'food', 'pic': ''}, {'form': 12, 'item': 'Iron Dagger', 'have': 1, 'worth': 10, 'weight': 2, 'kind': 'weapon', 'pic': ''}]
    ITEMS += [{'form': 100 + i, 'item': 'Old Tome %03d' % i, 'have': 1, 'worth': 1, 'weight': 1, 'kind': 'book', 'pic': ''} for i in range(300)]
    pack = lambda **k: call('cbDealItems', dict({'items': ITEMS, 'held': {'worn': 3, 'favourite': 4, 'improved': 5}, 'favourites': False, 'stolen': False, 'most': 12}, **k))
    pack(); shot('6_sell')
    S = '#sellBox '; row = lambda t: pg.locator(S + '.sr', has_text=t).first; on = lambda: pg.locator(S + '.sr.on .sn').all_inner_texts()
    want('304 things' in pg.inner_text('#sellBox') and '3 worn' in pg.inner_text('#sellBox') and '4 favourites' in pg.inner_text('#sellBox') and '5 improved' in pg.inner_text('#sellBox'), 'the list: ' + pg.inner_text('#sellBox')[-200:])
    n = pg.locator(S + '.sr').count(); want(n < 200, 'all %d rows are drawn at once' % n)
    pg.evaluate("() => { const l = document.querySelector('#sellBox .sl'); l.scrollTop = l.scrollHeight; }"); pg.wait_for_timeout(120); want(pg.locator(S + '.sr').count() > n, 'no more rows on scrolling')
    pg.evaluate("() => { document.querySelector('#sellBox .sl').scrollTop = 0; }")
    row('Steel Sword').click(); want(on() == ['Steel Sword (3)'], 'a click picks %s' % on())
    row('Sweetroll').click(modifiers=['Control']); want(sorted(on()) == ['Steel Sword (3)', 'Sweetroll (5)'], 'Ctrl and a click pick %s' % on())
    row('Sweetroll').click(modifiers=['Control']); want(on() == ['Steel Sword (3)'], 'Ctrl and a second click keep %s' % on())
    row('Steel Sword').click(); row('Iron Ore').click(modifiers=['Shift']); want(len(on()) == 4 and 'Sell 4 selected' in pg.inner_text('#sellBox'), 'Shift and a click pick %s' % on())
    row('Iron Dagger').click(); want(on() == ['Iron Dagger'], 'a plain click afterwards leaves %s' % on()); row('Sweetroll').locator('.sc').click(); want(len(on()) == 2, 'the box in front picks %s' % on())
    pg.fill('#sellFind', 'tome 01'); pg.wait_for_timeout(60); want(pg.locator(S + '.sr').count() == 10, 'finding by name: %d' % pg.locator(S + '.sr').count())
    pg.press('#sellFind', 'Control+a'); want('Sell 12 selected' in pg.inner_text('#sellBox'), 'Ctrl+A: ' + pg.inner_text('#sellBox .sf')); shot('6_sell_find')
    pg.fill('#sellFind', ''); pg.locator(S + '.sk', has_text='Food').click(); want(pg.locator(S + '.sr').count() == 1, 'the kind'); pg.locator(S + '.sk', has_text='All').click()
    pg.locator(S + '.sk', has_text='By worth').click(); want(pg.locator(S + '.sr .sn').first.inner_text() == 'Iron Dagger', 'by name comes first ' + pg.locator(S + '.sr .sn').first.inner_text())
    for _ in range(3): pg.locator(S + '.stools .sk').click()
    pg.locator(S + '.slink', has_text='favourites').click(); want(sent('dealItems')[-1:] == [{'favourites': True}], 'favourites sent %s' % sent('dealItems')); pack(favourites=True); want('favourites are in it' in pg.inner_text('#sellBox'), 'favourites in the list')
    # the arrow keys, then Enter: numbers and prices for all of them, and one post
    row('Steel Sword').click(); pg.focus('#sellFind'); pg.keyboard.press('Shift+ArrowDown'); pg.keyboard.press('Shift+ArrowDown'); want(len(on()) == 3, 'Shift and the arrows pick %s' % on())
    pg.keyboard.press('Enter'); pg.wait_for_timeout(60); L = S + '.sli'
    want(pg.locator(L).count() == 3 and 'Steel Sword' in pg.inner_text(L + ' >> nth=0'), 'the page of prices: ' + pg.inner_text('#sellBox'))
    pg.locator(L).nth(0).locator('input').nth(0).fill('2'); pg.locator(L).nth(0).locator('input').nth(1).fill('50'); pg.locator(L).nth(1).locator('button', has_text='+').first.click()
    want('100' in pg.inner_text(L + ' >> nth=0') and 'All of it: 115 gold' in pg.inner_text('#sellBox'), 'the sum: ' + pg.inner_text('#sellBox')); shot('7_sell2')
    pg.locator(L).nth(0).locator('input').nth(0).fill('99'); want('150' in pg.inner_text(L + ' >> nth=0'), 'more than there are: ' + pg.inner_text(L + ' >> nth=0')); pg.locator(L).nth(0).locator('input').nth(0).fill('2')
    pg.locator(L).nth(2).locator('.sx').click(); want(pg.locator(L).count() == 2, 'one taken out')
    pg.locator(S + 'button', has_text='Offer it').click(); got = sent('dealNew')[-1:]
    want(got == [{'items': [{'form': 9, 'n': 2, 'price': 50}, {'form': 12, 'n': 1, 'price': 11}], 'to': '', 'whisper': False}] and pg.locator('#sellBox').count() == 0, 'yours sent %s' % got)
    # more than a post takes: the rest come after; a double click goes straight to the price; to one person in a whisper
    pg.click('#ptBar button'); pack(); pg.fill('#sellFind', 'tome 0'); pg.press('#sellFind', 'Control+a'); pg.press('#sellFind', 'Enter'); want('the other 88 come next' in pg.inner_text('#sellBox') and pg.locator(L).count() == 12, 'a hundred at once: ' + pg.inner_text('#sellBox')[-160:])
    pg.locator(S + 'button', has_text='Offer it').click(); want(len(sent('dealNew')[-1]['items']) == 12 and pg.locator(L).count() == 12 and '76' in pg.inner_text('#sellBox .sheld'), 'the next twelve')
    pg.keyboard.press('Escape'); want(pg.locator(S + '.sr').count() > 0, 'Escape goes back to the list'); pg.keyboard.press('Escape'); want(pg.locator('#sellBox').count() == 0, 'Escape closes it')
    pg.click('#ptBar button'); pack(); row('Iron Dagger').dblclick(); pg.wait_for_timeout(60); want(pg.locator(L).count() == 1, 'a double click'); pg.keyboard.press('Escape'); pg.keyboard.press('Escape')
    call('cbDeals', {'cards': [card(5, seller='Dragonborn', byYou=True, item='Steel Sword', kind='weapon', pic='', qty=2, left=2, price=45, bidder='Ysolda', bid=31, bidQty=1, forYou=True, log=[['Ysolda', '31?']])]})
    want('Ysolda bids 31g for Steel Sword' in pg.inner_text('#dealWin') and '31 gold' in text(5, '#dealWin'), 'a bid for yours: ' + pg.inner_text('#dealWin'))
    click(5, 'Haggle', '#dealWin'); click(5, 'Ask', '#dealWin'); got = sent('deal')[-1]
    want(got['act'] == 'haggle' and 31 <= got['price'] <= 45, 'your price: %s' % got); shot('8_bid')
    # 2.8.0: its own line: there with the box closed and open, Shift+Enter goes to it and back, and it stays when another comes
    want(pg.is_visible('#dealSay') and pg.get_attribute('#dealSay', 'placeholder') == 'Shift+Enter to answer Ysolda', 'the line: %s' % pg.get_attribute('#dealSay', 'placeholder'))
    pg.focus('#input'); pg.wait_for_timeout(250); pg.keyboard.press('Shift+Enter'); want(pg.evaluate("() => document.activeElement.id") == 'dealSay', 'Shift+Enter goes to %s' % pg.evaluate("() => document.activeElement.id"))
    pg.keyboard.type('make it 4'); call('cbDeals', {'cards': [card(6, seller='Hulda', toYou=True, whisper=True, to='Dragonborn', forYou=True)]})
    want('Ysolda bids' in pg.inner_text('#dealWin') and pg.input_value('#dealSay') == 'make it 4' and pg.evaluate("() => document.activeElement.id") == 'dealSay', 'another offer took the line: ' + pg.inner_text('#dealWin'))
    pg.keyboard.type('0'); shot('8_line'); pg.keyboard.press('Enter'); want(sent('dealSay')[-1:] == [{'id': 5, 'text': 'make it 40'}] and pg.input_value('#dealSay') == '', 'the line sent %s' % sent('dealSay'))
    pg.keyboard.press('Shift+Enter'); want(pg.evaluate("() => document.activeElement.id") == 'input', 'Shift+Enter does not go back')
    pg.evaluate("() => window.cbBlur('')"); pg.wait_for_timeout(100); want(pg.is_visible('#dealSay'), 'the line hides with the box closed'); shot('8_closed')
    pg.evaluate("() => window.cbFocus(JSON.stringify({ deal: true }))"); pg.wait_for_timeout(100); want(pg.evaluate("() => document.activeElement.id") == 'dealSay', 'opened for the line, the cursor is in %s' % pg.evaluate("() => document.activeElement.id"))
    want('dealUp\x1f1' in pg.evaluate("() => window.__sent"), 'the plugin is not told that the window is up')
    # typed in the game (the page draws the cursor itself)
    pg.evaluate("() => { window.cbBlur(''); window.cbType(JSON.stringify({ deal: true })); }"); pg.wait_for_timeout(260)
    pg.evaluate("() => window.cbKeys(JSON.stringify('45 gold'.split('').map(c => ({ t: 'ch', c: c }))))"); want(pg.input_value('#dealSay') == '45 gold', 'typed in the game: %r, the chat line %r' % (pg.input_value('#dealSay'), pg.input_value('#input')))
    pg.evaluate("() => window.cbKeys(JSON.stringify([{ t: 'key', k: 'Enter' }]))"); want(sent('dealSay')[-1]['text'] == '45 gold', 'sent in the game: %s' % sent('dealSay')[-1:])
    pg.evaluate("() => { window.cbType('0'); window.cbFocus('{}'); }"); pg.evaluate("() => document.body.classList.remove('feed')"); pg.wait_for_timeout(80)
    call('cbDeals', {'cards': [card(6, seller='Hulda', toYou=True, state='over', forYou=False)]})
    # 2.6.0: several things in one post: a small button each, its card under them, SOLD OUT on the button; a request; work
    call('cbDeals', {'cards': [card(21, item='Iron Dagger', kind='weapon', pic='', qty=2, left=2, price=12, **{'with': [21, 22, 23]}), card(22, item='Sweetroll', kind='food', pic='', qty=5, left=5, price=6), card(23, item='Steel Helmet', kind='armour', qty=1, left=1, price=140),
                               card(24, want=True, seller='Hulda', item='Sweetroll', kind='food', pic='', qty=6, left=6, price=7, have=4), card(25, want=True, seller='Hulda', item='Wheat', kind='herb', pic='', qty=3, left=3, price=5, have=0),
                               card(26, service='room', kind='room', seller='Hulda', item='A room for the night', pic='', qty=1, left=1, price=10), card(27, service='training', kind='training', item='Speech training', pic='', qty=1, left=1, price=0)]})
    call('cbMany', {'messages': [dict(id=20 + i, cat='world', speaker=w, text=t, target='trade|id=%d|deal=%d' % (120 + i, d), time=now) for i, (w, t, d) in enumerate([('Ysolda', 'WTS. Pick one, or be bold and pick two.', 21), ('Hulda', 'WTB sweetrolls, 7 gold each', 24),
                                    ('Hulda', 'WTB wheat, 5 gold', 25), ('Hulda', 'Rooms at the Bannered Mare, 10 gold a night!', 26), ('Ysolda', 'Speech lessons, ask me.', 27)])]})
    G = '#log .ocg'
    want(pg.locator(G + ' .gb').count() == 3 and pg.locator(G + ' .ocd').count() == 0, 'three things are %d buttons' % pg.locator(G + ' .gb').count())
    pg.locator(G + ' .gb', has_text='Sweetroll').click(); pg.wait_for_timeout(80); shot('10_several')
    want('5 of 5 left' in text(22, G) and pg.locator(G + ' .ocd').count() == 1, 'the card under the buttons: ' + pg.inner_text(G))
    pg.locator(G + ' .gb', has_text='Dagger').click(); want('2 of 2 left' in text(21, G) and pg.locator(G + ' .ocd').count() == 1, 'the first thing has its card too: ' + pg.inner_text(G))
    click(21, 'Buy', G); click(21, 'Buy', G); want(sent('deal')[-1:] == [{'id': 21, 'act': 'take', 'n': 1}], 'buying from the row sent %s' % sent('deal')[-1:])
    call('cbDeals', {'cards': [card(23, item='Steel Helmet', kind='armour', qty=1, left=0, price=140, state='sold')]})
    want('SOLD OUT' in pg.locator(G + ' .gb', has_text='Helmet').inner_text() and pg.locator(G + ' .ocd').count() == 1, 'sold out on its button: ' + pg.inner_text(G)); shot('11_several_sold')
    want('Pays 7 gold' in text(24) and '6 wanted' in text(24), 'a request: ' + text(24))
    click(24, 'Sell'); want('How many' in text(24), 'Sell asks how many: ' + text(24))
    pg.locator(C(24) + ' .ct input').first.evaluate("e => { e.value = 9; e.dispatchEvent(new Event('input')); }"); click(24, 'Sell'); want(sent('deal')[-1:] == [{'id': 24, 'act': 'take', 'n': 4}], 'no more than you have: %s' % sent('deal')[-1:])
    want('none to spare' in text(25) and pg.locator(C(25) + ' button').all_inner_texts() == ['Whisper'], 'nothing to sell: ' + text(25))
    click(26, 'Rent'); want(sent('deal')[-1:] == [{'id': 26, 'act': 'take'}], 'Rent sent %s' % sent('deal')[-1:])
    want('Train' in text(27) and 'Ask for the price' in text(27), 'lessons: ' + text(27)); click(27, 'Whisper'); want('Ysolda' in (pg.get_attribute('#input', 'placeholder') or ''), 'Whisper: ' + str(pg.get_attribute('#input', 'placeholder')))
    call('cbDeals', {'cards': [card(26, service='room', kind='room', seller='Hulda', item='A room for the night', pic='', price=10, state='yours', bought=1)]}); want('YOURS TONIGHT' in text(26), 'rented: ' + text(26)); shot('12_work')
    under = pg.evaluate("() => [...document.querySelectorAll('#log .msg.hasdeal')].filter(m => { const c = m.querySelector('.ocg,.ocd').getBoundingClientRect(), t = m.querySelector('.txt').getBoundingClientRect(); return c.top < t.bottom - 2; }).length"); want(not under, 'a card stands over its words, %s times' % under)
    # kept to Trade: in World a trade post is only its words, a whisper to you keeps its card
    seen = lambda i: pg.is_visible(C(i)) if pg.locator(C(i)).count() else None
    tab = lambda n: (pg.evaluate("n => document.querySelector('.tab[data-tab=' + n + ']').click()", n), pg.wait_for_timeout(80))
    base['trade'] = {'on': True, 'inWorld': True}
    call('cbWorld', dict(base, enabled=True, roster=[], you={'name': 'Dragonborn'}, shows={'cards': True})); tab('world'); want(seen(24) and pg.is_visible(G), 'cards in World')
    call('cbWorld', dict(base, enabled=True, roster=[], you={'name': 'Dragonborn'}, shows={'cards': False})); want(not seen(24) and not pg.is_visible(G) and seen(3), 'cards kept out of World: %s %s %s' % (seen(24), pg.is_visible(G), seen(3)))
    want('WTB sweetrolls' in pg.inner_text('#log'), 'the words of a trade post are gone too'); tab('trade'); want(seen(24) and pg.is_visible(G), 'cards in Trade')
    want(pg.locator('#noticeRows [data-notice=cards]').count() == 1, 'no switch for it on the gear page')
    pg.evaluate("() => document.querySelector('#noticeRows [data-notice=cards]').click()"); want('show\x1fcards:1' in pg.evaluate("() => window.__sent"), 'the switch sends nothing'); tab('world'); want(seen(24), 'cards back in World'); tab('trade')
    wide = pg.evaluate("() => [...document.querySelectorAll('#log .ocg, #log .ocg .gb')].filter(e => e.scrollWidth > e.clientWidth + 1).length"); want(not wide, 'buttons wider than their row')
    # the browser page: the same card on a post
    pg2 = b.new_page(viewport={'width': 1500, 'height': 950}); pg2.on('pageerror', lambda e: problems.append('browser: ' + str(e)))
    pg2.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg2.goto((WORK / 'browser.html').as_uri()); pg2.wait_for_timeout(300)
    ev = lambda f, d: (pg2.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]), pg2.wait_for_timeout(200))
    ev('obInit', dict(player='Dragonborn', world=True, sn=True, backlog=[dict(id=1, cat='world', speaker='Ysolda', text='WTS 12 Iron Ore, 5 gold each.', target='trade:ad|id=11|deal=1', time=now)])); ev('cbDeals', {'cards': [card(1)]}); ev('obShow', dict(people=[], world=True))
    pg2.evaluate("() => { const x = document.createElement('i'); x.dataset.go = 'tab:world'; document.querySelector('#page .view.on').appendChild(x); x.click(); }"); pg2.wait_for_timeout(300)
    if OUT: pg2.screenshot(path=os.path.join(OUT, '9_browser.png'))
    pg2.locator('.view.on .ocd button', has_text='Buy').first.click(); want('How many' in pg2.inner_text('.view.on .ocd'), 'the card in Oculory')
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
print('\n'.join(problems) if problems else 'offer cards: bought, haggled, sold out, the window and selling work')
sys.exit(1 if problems else 0)
