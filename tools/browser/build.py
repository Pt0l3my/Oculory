#!/usr/bin/env python3
"""Builds Oculory's browser page (dist/Magelight/Oculory/browser.html) from its parts in web/browser/.

The parts go in name order: the window's markup and styles (*.html) as they are, the scripts (*.js) together in one
<script> block. The badges' sigils and the flare marks are copied from the chatbox's page, so both pages draw names
the same way. web/cosmetics.js (how the Flare shop's wares are drawn) goes into both pages: a <script> of its own
in the browser page, and between the chatbox's <!--@COSMETICS--> markers.
Run from the repository: python3 tools/browser/build.py [--check]
--check: fails if either page differs from what this would write (the tests run it).
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
PARTS = ROOT / 'web' / 'browser'
CHATBOX = ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html'
OUT = ROOT / 'dist' / 'Magelight' / 'Oculory' / 'browser.html'
COSMETICS = ROOT / 'web' / 'cosmetics.js'
DEALS = ROOT / 'web' / 'deals.js'   # 2.3.0: the offer cards, in both pages too
HALL = ROOT / 'web' / 'halllink.js'   # 2.5.0: codes of the Hall of Echoes as links
CURSES = ROOT / 'web' / 'curses.js'   # 2.4.0: what a curse does to a face and a name
TAGS = ROOT / 'web' / 'tags.js'   # 2.6.6: people called in the line you type
EMOJIS = ROOT / 'web' / 'emojis.js'   # 2.7.1: emojis of your own: how they are drawn, and the panel's tab where they are made
GAMES = ROOT / 'web' / 'gamecards.js'   # 2.8.0: what a host's post is about, as a card under it
LEXPOP = ROOT / 'web' / 'lexpop.js'   # 2.3.0: the Lexicon quoted in chat, and its window
LINKS = ROOT / 'web' / 'links.js'   # 2.8.2: Oculory browser hyperlinks and Discord-style site previews


def shared():
    return COSMETICS.read_text(encoding='utf-8') + DEALS.read_text(encoding='utf-8') + LEXPOP.read_text(encoding='utf-8') + CURSES.read_text(encoding='utf-8') + HALL.read_text(encoding='utf-8') + GAMES.read_text(encoding='utf-8') + TAGS.read_text(encoding='utf-8') + EMOJIS.read_text(encoding='utf-8') + LINKS.read_text(encoding='utf-8')


MARK = re.compile(r'<!--@COSMETICS-->.*?<!--/@COSMETICS-->', re.S)


def cosmetics_block():
    return '<!--@COSMETICS-->\n<script>\n' + shared() + '</script>\n<!--/@COSMETICS-->'


def chatbox_page():
    text = CHATBOX.read_text(encoding='utf-8')
    if not MARK.search(text):
        sys.exit('build.py: the chatbox page has no <!--@COSMETICS--> markers')
    return MARK.sub(lambda m: cosmetics_block(), text, count=1)


def chatbox_object(text, name):
    m = re.search(r'\n  var ' + name + r' = (\{.*?\n  \}|\[.*?\n  \]);', text, re.S)
    if not m:
        sys.exit('build.py: ' + name + ' not found in the chatbox page')
    return m.group(1)


def build():
    chatbox = chatbox_page()
    html, js = [], []
    for p in sorted(PARTS.iterdir()):
        if p.suffix == '.html':
            html.append(p.read_text(encoding='utf-8'))
        elif p.suffix == '.js':
            js.append(p.read_text(encoding='utf-8'))
    script = '\n'.join(js)
    for name in ('BADGE_ICON', 'FLARE_MARK', 'PI', 'EMOJI_PICK'):   # 2.6.6: the posts' icons and the emoji panel's lists too
        script = script.replace('/*@CHATBOX:' + name + '@*/{}', chatbox_object(chatbox, name))
    if '/*@CHATBOX:' in script:
        sys.exit('build.py: a chatbox marker was left in the page')
    return ''.join(html) + '<script>\n' + shared() + '</script>\n<script>\n"use strict";\n{\n' + script + '\n}\n</script>\n</body>\n</html>\n'


if __name__ == '__main__':
    page, box = build(), chatbox_page()
    if '--check' in sys.argv:
        if not OUT.exists() or OUT.read_text(encoding='utf-8') != page:
            sys.exit('browser.html is not up to date: run python3 tools/browser/build.py')
        if CHATBOX.read_text(encoding='utf-8') != box:
            sys.exit('index.html\'s cosmetics are not up to date: run python3 tools/browser/build.py')
        print('browser.html and the chatbox\'s cosmetics are up to date')
    else:
        if CHATBOX.read_text(encoding='utf-8') != box:
            CHATBOX.write_text(box, encoding='utf-8', newline='\n')
            print('updated the cosmetics in', CHATBOX.relative_to(ROOT))
        OUT.write_text(page, encoding='utf-8', newline='\n')
        print('built', OUT.relative_to(ROOT), len(page), 'bytes')
