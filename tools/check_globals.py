#!/usr/bin/env python3
"""The globals gate (STXC F4): every mutable global is safe to share.

Every variable with static or thread storage duration that the program can
change (namespace-scope variables, static data members, static locals) must
be one of:
  atomic       its type is an atomic (std::atomic, std::atomic_ref'd
               storage does not count; stxlib's atomic words do);
  sync         its type is itself a synchronisation object (Mutex,
               RecursiveMutex, ConditionVariable, OnceFlag), which is the
               lock, not the data;
  thread       thread_local, and trivially destructible: a scalar, pointer
               or array of them, or a type a static_assert in the same file
               proves trivially destructible (__is_trivially_destructible
               or std::is_trivially_destructible_v naming the type);
  guarded      marked with a thread-safety GUARDED_BY (or PT_GUARDED_BY),
               which Clang's analysis then checks (STXC F1);
  before       written only before threads start: constinit, with the
               comment `globals: before threads (<flag>)` on the line or
               the line above, naming the constant-initialised flag whose
               check stops a write after threads have started.
Constants (constexpr, and const objects that are not pointers to change)
are not globals for this purpose.

Anything else is a finding. A shrink-only allowance file carries the sites
known and being fixed: each line is `<path> <name>`; a run fails on a
finding not in it, and on a line that no longer matches a finding (stale:
remove it, or run --write-allowance, which only ever drops lines).

The reader is lexical, not a compiler: it strips comments, strings and
preprocessor lines, follows braces to tell namespace, class and function
scopes apart, and reads each declaration statement there. It does not see
variables made by macros, and reads a declaration with parenthesised
initialisation `T name(args);` at namespace scope as a function
declaration (house style initialises with braces). It never runs the
preprocessor, so both sides of an #if are read.

Usage:
  python3 -B tools/check_globals.py [--allowance FILE] [--write-allowance]
      [--exclude GLOB ...] PATH...

Exit status: 0 no finding (and no stale allowance line); 1 findings;
2 usage errors.
Output: `GLOBAL <path>:<line> <name>: <declaration>` per finding,
`STALE <path> <name>` per stale allowance line, then
`SUMMARY <files> files, <globals> globals: <findings> findings, <allowed> allowed`.
"""
from __future__ import annotations

import argparse
import fnmatch
from dataclasses import dataclass
from pathlib import Path
import re
import sys

SOURCE_SUFFIXES = {'.cpp', '.hpp', '.h', '.cc', '.inc', '.mm'}
ATOMIC = re.compile(r'\b(?:std::)?atomic\b|\bAtomic[A-Z]\w*|\bAtomicWord\b|\batomic_flag\b')
SYNC = re.compile(r'\b(?:stxlib::)?(?:Mutex|RecursiveMutex|ConditionVariable|OnceFlag)\b')
GUARDED = re.compile(r'\b\w*(?:PT_)?GUARDED_BY\s*\(')
SCALAR = re.compile(r'^(?:(?:unsigned|signed|const|volatile|static|thread_local|constinit|inline|long|short)\s+)*'
                    r'(?:bool|char|char8_t|char16_t|char32_t|wchar_t|int|long|short|unsigned|float|double|'
                    r'(?:std::|stxlib::)?(?:u?int(?:8|16|32|64|ptr|max)_t|size_t|ptrdiff_t|uintptr_t|'
                    r'[ui](?:8|16|32|64)|f32|f64|usize|isize|uptr|byte))\b')
BEFORE = re.compile(r'globals:\s*before threads\s*\(([^)]+)\)')
KEYWORD_START = re.compile(r'^(?:using|typedef|friend|static_assert|template|namespace|extern\s+template|'
                           r'return|case|default|goto|break|continue|if|for|while|do|switch|public|private|'
                           r'protected|class|struct|union|enum|concept|requires|operator|explicit|virtual|'
                           r'~|#)\b')


@dataclass(frozen=True)
class Global:
    path: str
    line: int
    name: str
    text: str
    kind: str  # atomic, sync, thread, guarded, before, or '' (a finding)


def strip(text: str) -> str:
    """Comments, string and character literals and preprocessor lines blanked, newlines kept."""
    out: list[str] = []
    index = 0
    length = len(text)
    at_line_start = True
    while index < length:
        char = text[index]
        if at_line_start and char in ' \t':
            out.append(char)
            index += 1
            continue
        if at_line_start and char == '#':
            # A preprocessor line, with its continuations.
            while index < length and text[index] != '\n':
                if text[index] == '\\' and index + 1 < length and text[index + 1] == '\n':
                    out.append('\n')
                    index += 2
                    continue
                index += 1
            continue
        at_line_start = False
        if text.startswith('//', index):
            while index < length and text[index] != '\n':
                index += 1
            continue
        if text.startswith('/*', index):
            end = text.find('*/', index + 2)
            end = length if end < 0 else end + 2
            out.append(''.join('\n' if c == '\n' else ' ' for c in text[index:end]))
            index = end
            continue
        raw = re.match(r'(?:u8|u|U|L)?R"([^(\s]*)\(', text[index:index + 40])
        if raw:
            close = ')' + raw.group(1) + '"'
            end = text.find(close, index + raw.end())
            end = length if end < 0 else end + len(close)
            out.append('""' + ''.join('\n' for c in text[index:end] if c == '\n'))
            index = end
            continue
        if char in '"\'':
            # A digit separator (1'000) is not a literal.
            if char == "'" and re.search(r"(?<![\w])\d[\w']*$", text[max(0, index - 64):index]):
                out.append(' ')
                index += 1
                continue
            quote = char
            end = index + 1
            while end < length and text[end] != quote and text[end] != '\n':
                end += 2 if text[end] == '\\' else 1
            out.append(quote + quote)
            # An unterminated literal stops before its newline, which is kept.
            index = end + 1 if end < length and text[end] == quote else end
            continue
        if char == '\n':
            at_line_start = True
        out.append(char)
        index += 1
    return ''.join(out)


TRAILING = re.compile(r'(?:\s+|\bconst\b|\bnoexcept\b(?:\([^()]*\))?|\boverride\b|\bfinal\b|\bmutable\b|'
                      r'\[\[[^\]]*\]\]|\b[A-Z][A-Z0-9_]*\b(?:\([^()]*\))?)$')


def scope_kind(head: str) -> str:
    """What a `{` opens, from the text since the last statement end."""
    head = ' '.join(head[-400:].split())
    if re.search(r'\bnamespace\b[^;]*$', head) or re.search(r'\bextern ""$', head):
        return 'namespace'
    if re.search(r'(?:^|\s)(?:else|do|try)$', head) or head in ('else', 'do', 'try'):
        return 'function'
    # Peel the qualifiers a function's declarator may end with.
    tail = head
    for _ in range(12):
        peeled = TRAILING.sub('', tail)
        if peeled == tail:
            break
        tail = peeled
    tail = re.sub(r'->\s*[\w:<>,\s*&]+$', '', tail).rstrip()
    if tail.endswith(')'):
        return 'function'
    if re.search(r'\)\s*:\s*\w', head) and re.search(r'[)}]$', head):
        return 'function'
    if re.search(r'\benum\b', head):
        return 'enum'
    if re.search(r'\b(?:class|struct|union)\b', head) and '=' not in head:
        return 'class'
    return 'init'


def declared_name(statement: str) -> str | None:
    """The name a variable declaration statement declares, or None when it is not one."""
    text = re.sub(r'\[\[[^\]]*\]\]', ' ', statement)
    text = re.sub(r'\b[A-Z][A-Z0-9_]*(?:\s*\([^()]*\))?', lambda m: ' ' if m.group(0).isupper() or '(' in m.group(0)
                  else m.group(0), text)
    text = ' '.join(text.replace('__extension__', ' ').split())
    if not text or text.startswith(('@', '-', '+')) or KEYWORD_START.match(text) \
            or re.search(r'\b(?:operator|typedef|using)\b', text):
        return None
    head = re.split(r'=|\{', text, maxsplit=1)[0]
    if re.search(r'[|+/%^!~]|(?<!-)-(?!>)', head):
        return None  # an expression (the other side of an #if read as a statement), not a declaration
    if '(' in head:
        # A function declaration, or a function pointer (`T (*name)(...)`)
        # whose `(*` is the first parenthesis (not one in a parameter list).
        pointer = re.search(r'\(\s*\*\s*(\w+)\s*\)\s*\(', head)
        if not pointer or '(' in head[:pointer.start()]:
            return None
        return pointer.group(1)
    head = re.sub(r'<[^<>]*(?:<[^<>]*>[^<>]*)*>', ' ', head)
    head = re.sub(r'\[[^\]]*\]', ' ', head)
    words = re.findall(r'[A-Za-z_]\w*', head)
    if len(words) < 2:
        return None
    return words[-1]


def is_constant(statement: str, name: str) -> bool:
    text = re.sub(r'<[^<>]*(?:<[^<>]*>[^<>]*)*>', lambda m: m.group(0).replace('const', 'CONST_'), statement)
    head = re.split(r'=|\{', text, maxsplit=1)[0]
    if re.search(r'\bconstexpr\b', head):
        return True
    if not re.search(r'\bconst\b', head):
        return False
    # `const T* name` is a pointer that changes; `T* const name` and `const T name` do not.
    before = head[:head.rfind(name)] if name in head else head
    if '*' in before:
        return bool(re.search(r'\*\s*const\s*$', before.rstrip()))
    return True


def classify(statement: str, name: str, lines_above: str, file_text: str) -> str:
    head = re.split(r'=|\{', statement, maxsplit=1)[0]
    if GUARDED.search(statement):
        return 'guarded'
    if ATOMIC.search(head):
        return 'atomic'
    if SYNC.search(head):
        return 'sync'
    if re.search(r'\bthread_local\b', head):
        bare = re.sub(r'\b(?:static|thread_local|constinit|inline)\b', ' ', head).strip()
        if '*' in bare or SCALAR.match(bare):
            return 'thread'
        type_words = re.findall(r'[A-Za-z_][\w:]*', bare)
        for word in type_words[:-1]:
            short = word.split('::')[-1]
            if re.search(r'(?:__is_trivially_destructible|is_trivially_destructible_v)\s*[(<]\s*[\w:]*\b'
                         + re.escape(short) + r'\b', file_text):
                return 'thread'
        return ''
    if re.search(r'\bconstinit\b', head) and BEFORE.search(lines_above):
        return 'before'
    return ''


def globals_of(path: Path, shown: str) -> list[Global]:
    raw = path.read_text(encoding='utf-8', errors='replace')
    raw_lines = raw.split('\n')
    text = strip(raw)
    found: list[Global] = []
    stack: list[str] = ['namespace']
    statement_start = 0
    head_start = 0
    index = 0
    depth_paren = 0
    while index < len(text):
        char = text[index]
        if char == '(':
            depth_paren += 1
        elif char == ')':
            depth_paren = max(0, depth_paren - 1)
        elif char == '{':
            kind = scope_kind(text[head_start:index])
            current = stack[-1]
            if kind == 'init' or depth_paren > 0:
                # A braced initialiser or a lambda body inside a statement: skip to its close.
                depth = 1
                index += 1
                while index < len(text) and depth > 0:
                    if text[index] == '{':
                        depth += 1
                    elif text[index] == '}':
                        depth -= 1
                    index += 1
                continue
            if current == 'function' and kind == 'class':
                kind = 'class'
            stack.append(kind if current != 'function' or kind == 'class' else 'function')
            statement_start = head_start = index + 1
        elif char == '}':
            if len(stack) > 1:
                stack.pop()
            statement_start = head_start = index + 1
        elif char == ';' and depth_paren == 0:
            scope = stack[-1]
            statement = text[statement_start:index]
            flat = ' '.join(statement.split())
            interesting = False
            if scope == 'namespace':
                interesting = bool(flat) and not re.search(r'\bextern\b', flat)
            elif scope == 'class':
                interesting = bool(re.match(r'(?:inline\s+)?static\b(?!_)|(?:inline\s+)?thread_local\b', flat)) \
                    or bool(re.match(r'(?:inline\s+)?static\s+inline\b', flat))
            elif scope == 'function':
                interesting = bool(re.match(r'(?:static|thread_local)\b(?!_)', flat)) \
                    and not re.match(r'static_(?:assert|cast)\b', flat)
            if interesting:
                name = declared_name(flat)
                if name and not is_constant(flat, name):
                    offset = statement_start + len(statement) - len(statement.lstrip())
                    line = text.count('\n', 0, offset) + 1
                    above = '\n'.join(raw_lines[max(0, line - 3):line + max(1, statement.count('\n'))])
                    kind = classify(flat, name, above, raw)
                    found.append(Global(shown, line, name, flat[:120], kind))
            statement_start = head_start = index + 1
        index += 1
    return found


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description='The globals gate (STXC F4).')
    parser.add_argument('paths', nargs='+')
    parser.add_argument('--root', default='.')
    parser.add_argument('--allowance')
    parser.add_argument('--write-allowance', action='store_true')
    parser.add_argument('--exclude', action='append', default=[])
    parser.add_argument('--list', action='store_true', help='print every global with its kind')
    arguments = parser.parse_args(argv)
    root = Path(arguments.root).resolve()
    files: list[Path] = []
    for item in arguments.paths:
        path = Path(item)
        if not path.is_absolute():
            path = root / path
        if path.is_dir():
            files.extend(sorted(p for p in path.rglob('*') if p.suffix in SOURCE_SUFFIXES and p.is_file()))
        elif path.is_file():
            files.append(path)
        else:
            print('check_globals: no such path ' + item, file=sys.stderr)
            return 2
    every: list[Global] = []
    for path in files:
        shown = path.resolve().relative_to(root).as_posix() if path.resolve().is_relative_to(root) else str(path)
        if any(fnmatch.fnmatch(shown, pattern) for pattern in arguments.exclude):
            continue
        every.extend(globals_of(path, shown))
    allowed: set[tuple[str, str]] = set()
    allowance_path = Path(arguments.allowance) if arguments.allowance else None
    if allowance_path and allowance_path.is_file():
        for line in allowance_path.read_text(encoding='utf-8').splitlines():
            line = line.split('#', 1)[0].strip()
            if line:
                parts = line.split()
                allowed.add((parts[0], parts[1]))
    findings = [g for g in every if not g.kind]
    finding_keys = {(g.path, g.name) for g in findings}
    if arguments.list:
        for item in every:
            print(f'{item.kind or "FINDING"} {item.path}:{item.line} {item.name}: {item.text}')
    status = 0
    reported = 0
    for item in findings:
        if (item.path, item.name) in allowed:
            continue
        print(f'GLOBAL {item.path}:{item.line} {item.name}: {item.text}')
        reported += 1
        status = 1
    stale = sorted(allowed - finding_keys)
    if arguments.write_allowance and allowance_path:
        kept = sorted(allowed & finding_keys)
        header = ('# The globals gate\'s allowance (tools/check_globals.py): known sites being fixed.\n'
                  '# Shrink-only: a run fails on a line that no longer matches a finding.\n')
        allowance_path.write_text(header + ''.join(f'{p} {n}\n' for p, n in kept), encoding='utf-8')
        stale = []
    for path, name in stale:
        print(f'STALE {path} {name}')
        status = 1
    print(f'SUMMARY {len(files)} files, {len(every)} globals: {reported} findings, '
          f'{len(findings) - reported} allowed')
    return status


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
