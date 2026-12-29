"""Oculory's browser page (browser.html): work, businesses, achievements and the Lexicon (2.3.0), fed what the plugin
feeds them, in a real browser engine (Playwright, Chromium).

Run from the repository: python3 tests/chatbox/test_pages.py [--shots DIR]
Needs: pip install playwright; playwright install chromium.
"""
import json, os, pathlib, shutil, subprocess, sys, tempfile
from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parents[2]
subprocess.run([sys.executable, str(ROOT / 'tools' / 'browser' / 'build.py'), '--check'], check=True)
subprocess.run([sys.executable, str(ROOT / 'tools' / 'lexicon' / 'make_lexicon.py'), '--check'], check=True)
OUT = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
WORK = pathlib.Path(tempfile.mkdtemp(prefix='oculory-pages-'))
shutil.copy(ROOT / 'dist' / 'Magelight' / 'Oculory' / 'browser.html', WORK / 'browser.html')
ACH = json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'achievements.json').read_text(encoding='utf-8'))
LEX = json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'lexicon.json').read_text(encoding='utf-8'))
def tier(i, n): return 2 if n <= 1 else round(3 * i / (n - 1))
def deeds(who):
    ladders = []
    for k, l in enumerate(ACH['ladders']):
        have = [0, l['steps'][0], l['steps'][min(2, len(l['steps']) - 1)] + 1, l['steps'][-1] * 2][k % 4]
        done = sum(s <= have for s in l['steps'])
        ladders.append(dict(id=l['id'], name=l['name'], what=l['what'], group=l['group'], steps=l['steps'], have=have, done=done, renown=False, tier=tier(done - 1, len(l['steps'])) if done else -1, unlock=''))
    secrets = [dict(id=s['id'], name=s['name'], what=s['what'], pct=2, renown=False) if i < 3 else dict(hint=s.get('hint', '')) for i, s in enumerate(ACH['secrets'])]
    return dict(on=True, who=who, ladders=ladders, secrets=secrets, points=12.35, renown=3.1, bonusMax=50, renownMax=25, place=2, of=61, count=80, top=[['Hulda', 91], ['Ysolda', 80]], firsts=[ladders[1]['id'] + '#1'],
                today=dict(renown=6, limit=15, points=430), streak=4)
WORKS = dict(role='Trader', place='', town='Whiterun', kind='', employer='', time='6 years', since='4E 195', atLeast=False, fortune='doing well', page='',
             before=[dict(role='Farmhand', place='Pelagia Farm', **{'for': ''}, **{'from': '4E 190'}, to='2nd of Last Seed, 4E 195', time='5 years')])
FIRMS = [dict(id='e:you', name="Dragonborn's Enterprises", town='', kind='yours', owner='Dragonborn', suggest=True, naming=False, sells=['firewood', 'ore'],
              staff=[dict(name='Hod', role='Lumberjack', place='Riverwood', town='Riverwood', time='3 weeks', since='4th of Frostfall, 4E 201', atLeast=False)]),
         dict(id='w:the bannered mare', name='The Bannered Mare', town='Whiterun', kind='place', owner='', sells=[],
              staff=[dict(name='Hulda', role='Innkeeper', place='The Bannered Mare', town='Whiterun', time='21 years', since='4E 180', atLeast=False), dict(name='Mikael', role='Bard', place='The Bannered Mare', town='Whiterun', time='4 years', since='4E 197', atLeast=False)])]
problems = []
with sync_playwright() as p:
    b = p.chromium.launch()
    pg = b.new_page(viewport={'width': 1600, 'height': 1000})
    pg.on('pageerror', lambda e: problems.append(str(e)))
    pg.on('console', lambda m: problems.append('console: ' + m.text) if m.type == 'error' and 'ERR_FILE_NOT_FOUND' not in m.text else None)
    pg.add_init_script("window.__sent=[];window.sncb=function(t){window.__sent.push(t)}")
    pg.goto((WORK / 'browser.html').as_uri())
    pg.wait_for_timeout(300)
    def call(f, d): pg.evaluate("([f, d]) => window[f](d)", [f, json.dumps(d)]); pg.wait_for_timeout(180)
    def has(text, where=''):
        for _ in range(20):   # (what came is drawn when the page has time: seconds on a busy machine)
            if text in pg.inner_text('#page .view.on'): return
            pg.wait_for_timeout(120)
        problems.append(f'{where}: no "{text}"')
    def shot(name):
        if OUT: os.makedirs(OUT, exist_ok=True); pg.wait_for_timeout(150); pg.screenshot(path=os.path.join(OUT, name + '.png'))
    def go(v): pg.evaluate("v => { const x = document.createElement('i'); x.dataset.go = v; document.querySelector('#page .view.on').appendChild(x); x.click(); x.remove(); }", v); pg.wait_for_timeout(200)
    call('obInit', dict(player='Dragonborn', world=True, sn=True, history=100, backlog=[dict(id=5, cat='world', speaker='Hod', text='WTS a load of seasoned planks for 95 gold!', target='trade|id=5', time=1767000000000)]))
    people = [dict(name=n, role=r, group=g, renown=20, flare=2) for n, r, g in (('Ysolda', 'trader in Whiterun', 'notable'), ('Hulda', 'innkeeper of the Bannered Mare', 'local'), ('Hod', 'lumberjack at Riverwood', 'worker'), ('Mikael', 'bard', 'local'))]
    call('obShow', dict(people=people, world=True))
    go('p:Ysolda')
    call('obProfile', dict(name='Ysolda', role='trader in Whiterun', group='notable', renown=20, flare=2, posts=[], work=WORKS, deeds=deeds('Ysolda')))
    has('Trader in Whiterun', 'work'); has('6 years \u00b7 since 4E 195', 'work'); has('Farmhand, Pelagia Farm', 'work'); has('Business: doing well', 'work'); has('2 of 61 in Skyrim', 'achievements'); shot('1_profile')
    go('p:Ysolda:deeds')
    has('+12.35 %', 'achievements'); has('first in Skyrim', 'achievements'); has("Skyrim's most decorated", 'achievements'); has('3 of %d found' % len(ACH['secrets']), 'achievements'); shot('2_deeds')
    if pg.evaluate("() => document.querySelectorAll('#page .view.on .ach').length") != len(ACH['ladders']) + len(ACH['secrets']): problems.append('not every ladder and secret is drawn')
    go('book:firms'); call('obFirms', dict(firms=FIRMS)); has("Dragonborn's Enterprises", 'businesses'); has('The Bannered Mare', 'businesses'); shot('3_firms')
    go('firm:e%3Ayou'); has('3 weeks \u00b7 since 4th of Frostfall, 4E 201', 'business'); has('WTS a load of seasoned planks', 'business'); shot('4_firm')
    pg.click('[data-act=firmsuggest]')
    pg.fill('form[data-form=firmname] input', 'Honest Timber'); pg.keyboard.press('Enter')
    call('obFirms', dict(firms=[dict(FIRMS[0], name='Pinewatch Trading', sever=True, suggest=False), FIRMS[1]])); has('Pinewatch Trading', 'business'); has('Named in SeverActions', 'business')   # SeverActions tells the name
    if pg.locator('.view.on form[data-form=firmname]').count(): problems.append('a business SeverActions names can still be renamed here')
    go('lex:'); call('obLexicon', LEX); has('The Lexicon'); has('Conduct', 'lexicon'); shot('5_lexicon')
    go('lex:rules'); has('do not disturb the tone', 'lexicon'); has('Boethiah, in the margin', 'lexicon'); shot('6_rules')
    pg.click('#page .view.on .lxin .lxl >> nth=0'); pg.wait_for_timeout(150); has('The same tone struck without pause', 'a blue word')
    if pg.evaluate("() => document.querySelector('#url').value") != 'skyrim.net/lexicon/spam': problems.append('the address is ' + pg.evaluate("() => document.querySelector('#url').value"))
    pg.fill('form[data-form=lexsearch] input', 'mudcrab'); pg.keyboard.press('Enter'); pg.wait_for_timeout(150); has('on \u201Cmudcrab\u201D', 'search')
    for i, e in enumerate(LEX['entries']):
        go('lex:' + e['id'])
        if '[[' in pg.inner_text('#page .view.on') or 'undefined' in pg.inner_text('#page .view.on'): problems.append('entry ' + e['id'] + ' is drawn wrong')
    sent = pg.evaluate("() => window.__sent")
    b.close()
shutil.rmtree(WORK, ignore_errors=True)
for want in ('firms\x1f', 'firmSuggest\x1f', 'firmName\x1fHonest Timber', 'lexicon\x1f'):
    if not any(s.startswith(want) for s in sent): problems.append('never sent ' + want.replace('\x1f', ' '))
print('\n'.join(problems) if problems else 'pages: work, businesses, achievements and the Lexicon work')
sys.exit(1 if problems else 0)
