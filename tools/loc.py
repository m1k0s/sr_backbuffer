#!/usr/bin/env python3
"""Lines of code by area, and how many of them Claude wrote.

  tools/loc.py                  by original author
  tools/loc.py --last           by the commit that last changed each line
  tools/loc.py --files          one row per file as well
  tools/loc.py REV              at another revision (default HEAD)

Counts non-blank lines that aren't only a comment; Markdown counts every non-blank line. Leaves
out external/ (vendored Nuklear, demo.c with it) and binary files. Generated files and test data
(fonts, meshes, golden hashes, the Linux icon, the Doxygen config) count apart from the code.

A line is Claude's when the commit it is blamed on has a Co-Authored-By trailer naming Anthropic.
By default git blame skips those commits (--ignore-revs-file): a line they edited goes back to
the commit it came from, matched by similarity, and only lines they added stay theirs. A line
rewritten past recognition stays with its rewriter, so the original-author share for Claude is
an upper bound. Blame follows code moved or copied between files in the same commit (-M -C).
Runs on any platform with git and Python 3.
"""

import argparse
import collections
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SKIPPED = re.compile(r'^external/|\.(webp|png|ico|icns|jpg|bin|xbm|pbxproj|xcscheme|plist|'
                     r'entitlements|storyboard|xib)$')
GENERATED = re.compile(r'^(apps/content/|apps/[^/]+/meshes/|tools/check/golden/)|^tools/check/codegen\.txt$|'
                       r'^platforms/linux/src/app_icon\.h$|\.dox$|'
                       r'^unity_exporter/(native/generated|package/Runtime/Generated)/')
MESH_MARK = 'exported by unity_exporter'

# Areas in the order they print, each with the path prefixes it takes. Anything else is config.
AREAS = [
    ('lib: sr_backbuffer', ('lib/backbuffer/',)),
    ('lib: sr_3d', ('lib/sr_3d/',)),
    ('lib: sr_3d_scene', ('lib/sr_3d_scene/',)),
    ('lib: Nuklear backend', ('lib/nuklear/',)),
    ('demo app + tests', ('apps/',)),
    ('platforms', ('platforms/',)),
    ('tools / CI', ('tools/', '.github/')),
    ('Unity exporter', ('unity_exporter/',)),
    ('config', ()),
]
DOCS = 'docs (.md)'
DATA = 'generated / data'

C_LIKE = {'.c', '.h', '.cpp', '.m', '.cs', '.js', '.ts', '.json', '.mk'}
BATCH = {'.bat', '.cmd'}


def git(*args):
    result = subprocess.run(['git', *args], cwd=ROOT, capture_output=True, text=True,
                            encoding='utf-8', errors='replace')
    if result.returncode != 0:
        sys.exit(f'git {" ".join(args)}: {result.stderr.strip()}')
    return result.stdout


def claude_commits(rev):
    out = git('log', '--format=%H %(trailers:key=Co-Authored-By,valueonly,separator=%x2C)', rev)
    return {line[:40] for line in out.splitlines() if 'anthropic' in line.lower()}


def code_flags_c(lines):
    """Whether each line holds code, for languages with // and /* */ comments."""
    flags = []
    in_block = False
    for text in lines:
        code = False
        quote = None
        i = 0
        while i < len(text):
            if in_block:
                if text.startswith('*/', i):
                    in_block = False
                    i += 2
                else:
                    i += 1
                continue
            ch = text[i]
            if quote:
                code = True
                if ch == '\\':
                    i += 2
                    continue
                if ch == quote:
                    quote = None
            elif text.startswith('//', i):
                break
            elif text.startswith('/*', i):
                in_block = True
                i += 2
                continue
            elif ch in '"\'':
                quote = ch
                code = True
            elif not ch.isspace():
                code = True
            i += 1
        flags.append(code)
    return flags


def code_flags(path, lines):
    """Whether each line holds code, by the file's extension."""
    ext = os.path.splitext(path)[1].lower()
    if ext in C_LIKE:
        return code_flags_c(lines)
    flags = []
    for text in lines:
        stripped = text.strip()
        if not stripped:
            flags.append(False)
        elif ext == '.md':
            flags.append(True)
        elif ext in BATCH:
            lower = stripped.lower()
            flags.append(not (lower == 'rem' or lower.startswith('rem ') or
                              stripped.startswith('::')))
        else:
            flags.append(not stripped.startswith('#'))
    return flags


def area(path, lines):
    if GENERATED.search(path) or any(MESH_MARK in line for line in lines[:5]):
        return DATA
    if path.endswith('.md'):
        return DOCS
    for name, prefixes in AREAS:
        if path.startswith(prefixes):
            return name
    return AREAS[-1][0]


def blame(path, rev, ignore_file):
    """Returns (area, Counter of 'you' and 'claude' code lines) for one file."""
    args = ['blame', '--line-porcelain', '-w', '-M', '-C']
    if ignore_file:
        args += ['--ignore-revs-file', ignore_file]
    out = git(*args, rev, '--', path)
    shas = []
    lines = []
    for line in out.split('\n'):
        if line.startswith('\t'):
            lines.append(line[1:])
        elif re.match(r'^[0-9a-f]{40} \d+ \d+', line):
            shas.append(line[:40])
    return path, area(path, lines), shas, code_flags(path, lines)


def row(name, counts, width):
    total = counts['you'] + counts['claude']
    share = f'{100 * counts["claude"] / total:3.0f}%' if total else ''
    return f'{name:<{width}}{total:>8}{counts["you"]:>10}{counts["claude"]:>9}  {share}'


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter,
                                     epilog='\n'.join(__doc__.split('\n')[2:]))
    parser.add_argument('rev', nargs='?', default='HEAD')
    parser.add_argument('--last', action='store_true',
                        help='blame the commit that last changed each line')
    parser.add_argument('--files', action='store_true', help='one row per file as well')
    options = parser.parse_args()

    claude = claude_commits(options.rev)
    paths = [p for p in git('ls-tree', '-r', '--name-only', options.rev).splitlines()
             if not SKIPPED.search(p)]

    ignore_file = None
    if not options.last:
        with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f:
            f.write(''.join(sha + '\n' for sha in sorted(claude)))
            ignore_file = f.name
    try:
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as pool:
            results = list(pool.map(lambda p: blame(p, options.rev, ignore_file), paths))
    finally:
        if ignore_file:
            os.unlink(ignore_file)

    by_area = collections.defaultdict(collections.Counter)
    by_file = []
    for path, name, shas, flags in results:
        counts = collections.Counter(you=0, claude=0)
        for sha, code in zip(shas, flags):
            if code:
                counts['claude' if sha in claude else 'you'] += 1
        by_area[name] += counts
        by_file.append((path, counts))

    order = [name for name, _ in AREAS] + [DOCS, DATA]
    width = max(len(name) for name in order) + 2
    if options.files:
        width = max(width, max(len(p) for p, _ in by_file) + 2)
        for path, counts in sorted(by_file):
            if counts['you'] + counts['claude']:
                print(row(path, counts, width))
        print()
    who = 'last changed' if options.last else 'original author'
    print(f'Lines of code by {who}, at {options.rev}:')
    print(f'{"":<{width}}{"lines":>8}{"you":>10}{"Claude":>9}')
    code = collections.Counter(you=0, claude=0)
    for name in order:
        if name in by_area:
            print(row(name, by_area[name], width))
            if name not in (DOCS, DATA):
                code += by_area[name]
    print()
    print(row('code', code, width))
    print(row('all', sum(by_area.values(), collections.Counter(you=0, claude=0)), width))


if __name__ == '__main__':
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
