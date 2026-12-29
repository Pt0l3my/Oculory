"""A lock taken again by the thread that has it stops the game ("resource deadlock would occur"). Looks through src/ for it:
a std::scoped_lock, lock_guard or unique_lock on a mutex inside the scope of another on the same mutex, and calls made in
such a scope to functions of the same file that take it. Work handed to another thread or a later frame does not count.

Run from the repository: python3 tools/check/locks.py
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
LOCK = re.compile(r'std::(?:scoped_lock|lock_guard|unique_lock|shared_lock)(?:<[^;{]*?>)?\s+(\w+)\s*[({]\s*([\w:.\->]+)\s*[)}]')
FUNC = re.compile(r'(?:^|\n)[ \t]*(?:(?:static|inline|constexpr|virtual|explicit)\s+)*[\w:<>,*&\s]+?[ \t*&](\w+)\s*\(([^;{}]*)\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?\{')
CALL = re.compile(r'(?<![\w:.>])(\w*::)?(\w+)\s*\(')
KEYWORDS = {'if', 'for', 'while', 'switch', 'return', 'catch', 'sizeof', 'else', 'do'}


def bare(text):
    """The text with comments and strings blanked, every character where it was."""
    out, i, n = list(text), 0, len(text)
    def blank(a, b):
        for k in range(a, b):
            if out[k] != '\n': out[k] = ' '
    while i < n:
        if text.startswith('//', i):
            j = text.find('\n', i); j = n if j < 0 else j; blank(i, j); i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i); j = n if j < 0 else j + 2; blank(i, j); i = j
        elif text.startswith('R"', i) and re.match(r'R"([^(\s]{0,16})\(', text[i:i + 20]):
            tag = re.match(r'R"([^(\s]{0,16})\(', text[i:i + 20]).group(1)
            j = text.find(')' + tag + '"', i); j = n if j < 0 else j + len(tag) + 2; blank(i, j); i = j
        elif text[i] == '"' or (text[i] == "'" and not (i and text[i - 1].isalnum())):
            q, j = text[i], i + 1
            while j < n and text[j] != q and text[j] != '\n': j += 2 if text[j] == '\\' else 1
            blank(i, min(j + 1, n)); i = j + 1
        else: i += 1
    return ''.join(out)


def scopes(text):
    """opening brace -> closing brace, and for each place the braces open there"""
    ends, stack = {}, []
    for i, c in enumerate(text):
        if c == '{': stack.append(i)
        elif c == '}' and stack: ends[stack.pop()] = i
    return ends


def later(text, brace):
    """Whether the block at `brace` is a lambda's (it runs when it is called, not here)."""
    head = text[max(0, brace - 400):brace].rstrip()
    m = re.search(r'\[[^\[\]]*\]\s*(?:\([^()]*(?:\([^()]*\)[^()]*)*\))?\s*(?:mutable\s*)?(?:->\s*[\w:<>]+\s*)?$', head)
    if not m: return False
    before = head[:m.start()].rstrip()
    return not re.search(r'(Safely\s*\([^;]*,|(?:any_of|none_of|all_of|find_if|erase_if|count_if|sort|for_each|remove_if)\s*\([^;]*,)$', before)


def main():
    found = []
    for path in sorted((ROOT / 'src').rglob('*.cpp')):
        raw = path.read_text(encoding='utf-8'); text = bare(raw); ends = scopes(text); opens = sorted(ends)
        line = lambda at: raw.count('\n', 0, at) + 1
        lambdas = [(b, ends[b]) for b in opens if later(text, b)]
        def around(at):   # the innermost block, and the innermost lambda
            inner = max((b for b in opens if b < at < ends[b]), default=None)
            lam = max((b for b, e in lambdas if b < at < e), default=None)
            return inner, lam
        spaces = {''} | set(re.findall(r'(?<!using )namespace\s+(\w+)', text))
        locks = []
        for m in LOCK.finditer(text):
            block, lam = around(m.start())
            if block is None: continue
            end = ends[block]
            un = re.compile(r'\b' + m.group(1) + r'\.unlock\s*\(').search(text, m.end(), end)
            locks.append((m.start(), un.start() if un else end, m.group(2), lam))
        funcs = {}
        for m in FUNC.finditer(text):
            if m.group(1) in KEYWORDS: continue
            b = m.end() - 1
            if b in ends: funcs.setdefault(m.group(1), []).append((b, ends[b]))
        takes = {}   # function -> the mutexes it takes itself (all of its overloads)
        for name, bodies in funcs.items():
            sets = [{mx for at, _, mx, lam in locks if b < at < e and (lam is None or lam < b)} for b, e in bodies]
            takes[name] = set.intersection(*sets) if sets else set()
        for _ in range(4):   # and those it takes through what it calls
            for name, bodies in funcs.items():
                if len(bodies) != 1: continue
                b, e = bodies[0]
                for c in CALL.finditer(text[b:e]):
                    if c.group(1) and c.group(1)[:-2] not in spaces: continue
                    callee = c.group(2)
                    if callee == name or callee not in takes: continue
                    lam = around(b + c.start())[1]
                    if lam is None or lam < b: takes[name] = takes[name] | takes[callee]
        for at, end, mx, lam in locks:
            for at2, _, mx2, lam2 in locks:
                if at < at2 < end and mx2 == mx and lam2 == lam: found.append(f'{path.relative_to(ROOT)}:{line(at2)}: {mx} is taken again (line {line(at)} has it)')
            for c in CALL.finditer(text[at:end]):
                if c.group(1) and c.group(1)[:-2] not in spaces: continue
                callee, pos = c.group(2), at + c.start()
                if mx in takes.get(callee, ()) and around(pos)[1] == lam: found.append(f'{path.relative_to(ROOT)}:{line(pos)}: {callee}() takes {mx}, which line {line(at)} has')
    for f in sorted(set(found)): print(f)
    print('locks: ' + (f'{len(set(found))} to look at' if found else 'none is taken twice'))
    return 1 if found else 0


if __name__ == '__main__': sys.exit(main())
