#!/usr/bin/env python3
"""Builds Oculory's browser page (dist/Magelight/Oculory/browser.html) from its parts in web/browser/.

The parts go in name order: the window's markup and styles (*.html) as they are, the scripts (*.js) together in one
<script> block. The badges' sigils and the flare marks are copied from the chatbox's page, so both pages draw names
the same way. Run from the repository: python3 tools/browser/build.py [--check]
--check: fails if the built page differs from the one in dist (the tests run it).
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
PARTS = ROOT / 'web' / 'browser'
CHATBOX = ROOT / 'dist' / 'Magelight' / 'Oculory' / 'index.html'
OUT = ROOT / 'dist' / 'Magelight' / 'Oculory' / 'browser.html'


def chatbox_object(text, name):
    m = re.search(r'\n  var ' + name + r' = (\{.*?\n  \});', text, re.S)
    if not m:
        sys.exit('build.py: ' + name + ' not found in the chatbox page')
    return m.group(1)


def build():
    chatbox = CHATBOX.read_text(encoding='utf-8')
    html, js = [], []
    for p in sorted(PARTS.iterdir()):
        if p.suffix == '.html':
            html.append(p.read_text(encoding='utf-8'))
        elif p.suffix == '.js':
            js.append(p.read_text(encoding='utf-8'))
    script = '\n'.join(js)
    for name in ('BADGE_ICON', 'FLARE_MARK'):
        script = script.replace('/*@CHATBOX:' + name + '@*/{}', chatbox_object(chatbox, name))
    if '/*@CHATBOX:' in script:
        sys.exit('build.py: a chatbox marker was left in the page')
    return ''.join(html) + '<script>\n"use strict";\n{\n' + script + '\n}\n</script>\n</body>\n</html>\n'


if __name__ == '__main__':
    page = build()
    if '--check' in sys.argv:
        if not OUT.exists() or OUT.read_text(encoding='utf-8') != page:
            sys.exit('browser.html is not up to date: run python3 tools/browser/build.py')
        print('browser.html is up to date')
    else:
        OUT.write_text(page, encoding='utf-8', newline='\n')
        print('built', OUT.relative_to(ROOT), len(page), 'bytes')
