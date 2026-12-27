"""Lints every Oculory prompt for what SkyrimNet's template engine refuses but a plain Inja parse accepts.

1.17.0's undress prompt failed in game ("expected statement, got '{'") on a JSON example written as plain text. A
literal brace goes out as {{ "{" }} (an expression every Inja reads; {% raw %} is SkyrimNet's alone, not the tests').
Run from the repository: python3 tests/prompts/lint_prompts.py
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
PROMPTS = ROOT / 'dist' / 'SKSE' / 'Plugins' / 'SkyrimNet' / 'external' / 'community.oculory' / 'prompts'
problems = []
for path in sorted(PROMPTS.rglob('*.prompt')):
    text = path.read_text(encoding='utf-8')
    text = re.sub(r'\{#.*?#\}', lambda m: '\n' * m.group(0).count('\n'), text, flags=re.S)                    # comments
    text = re.sub(r'\{% raw %\}.*?\{% endraw %\}', lambda m: '\n' * m.group(0).count('\n'), text, flags=re.S)  # raw blocks
    text = re.sub(r'\{\{.*?\}\}|\{%.*?%\}', '', text)                                                          # tags
    for n, line in enumerate(text.split('\n'), 1):
        if re.search(r'\{\s*"', line):
            problems.append(f'{path.relative_to(ROOT)}:{n}: a literal JSON brace (write it as {{{{ "{{" }}}})')
print('\n'.join(problems) if problems else f'prompts: {len(list(PROMPTS.rglob("*.prompt")))} checked, nothing SkyrimNet would refuse')
sys.exit(1 if problems else 0)
