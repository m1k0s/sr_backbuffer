#!/usr/bin/env python3
# What CI (.github/workflows/build.yml) reads in a tree, so that nothing is run again for a change
# that can't alter its result:
#
#   tools/ci_inputs.py OLD NEW           the files that CI reads and that differ between two commits
#                                        or trees; exit status 1 if there are any
#   tools/ci_inputs.py --docs OLD NEW    the same for the docs job alone, which reads comments
#   tools/ci_inputs.py --record TREE RUN BRANCH
#                                        records in ci_passed.txt that RUN passed TREE
#   tools/ci_inputs.py --check           checks this file's rules: that nothing build.yml runs is
#                                        in UNREAD, and that comments are left out as they should be
#
# CI reads every file but those in UNREAD, and of the C sources in FREE_COMMENTS all but their
# comments. A file that neither names counts, this one too, so a change to the rules is tested by a
# full run. A tree's fingerprint is a hash of what CI reads in it: trees with the same one pass or
# fail alike.
#
# tools/ci.py and tools/verify.sh record each tree that passes with its fingerprint, and ci.py runs
# nothing for a fingerprint that has passed. tools/land.py lands a branch if the merge changes
# nothing that CI reads on master, or if the merged tree's fingerprint has passed. build.yml skips
# its jobs on master by the same comparison.
#
# Comments can still fail a check: clang's -Wdocumentation, Doxygen (the docs job) and arduino.sh
# read them. tools/precommit.sh runs all three on the Mac, so comments are free only in the files
# that it compiles there. In a part of them that only another platform compiles, a wrong comment
# waits for the next full run.
#
# ci_passed.txt is in the git common directory, which every worktree shares. A line is the tree, the
# run (its number, or verify.sh), the time, the branch and the fingerprint (none in older lines).
import argparse, hashlib, os, re, subprocess, sys, time

# Files that no job of build.yml reads, but for the docs job's guides (DOCS). What an app ships in
# resources/ is read whatever its name.
UNREAD = re.compile(r'''^(?!apps/[^/]+/resources/)(
    .*\.md
    |(docs|\.claude|\.zed|unity_exporter(?!/native/|/package/Runtime/|/package/package\.json$)|tools/(icons|fonts))/.*
    |LICENSE|compile_flags\.txt|\.(clangd|editorconfig|mailmap)
    |tools/(board|boards|ci|debian|issues|land|land_wiki|loc|qemu|retro)\.py
    |tools/(precommit\.sh|verify\.sh|verify\.bat)
    |tools/(assets/convert_corpus|docs/perfetto_picture)\.py
    |tools/ci/(?!check_workflows\.py$).*
    |\.github/workflows/(backup|board|follow_github|wiki)\.yml
    )$''', re.VERBOSE)

# The C sources that tools/precommit.sh compiles on the Mac.
FREE_COMMENTS = re.compile(r'^(lib|apps|external|platforms/(common|macos|posix)|platforms/desktop/platform_[^/]*|tools/check)'
                           r'(/.*)?\.[chm]$')

# What the docs job makes its pages from (tools/docs/doxygen2md.py).
DOCS = re.compile(r'^((lib|platforms/(common|esp32/lib/sr_esp32(_board)?))/.*\.(h|dox)|docs/.*\.md|LICENSE|tools/docs/doxygen2md\.py)$')

# A comment, or a string or character constant, in which // and /* start none.
TOKEN = re.compile(rb'//(?:\\\r?\n|[^\n])*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.DOTALL)
# Trailing spaces and blank lines, but for the blank line that ends a macro after a backslash.
BLANK = re.compile(rb'(?<!\\)[ \t\r]*\n(?:[ \t\r]*\n)*')


def git(*args, data=None):
    result = subprocess.run(['git', *args], input=data, capture_output=True)
    if result.returncode != 0:
        sys.exit(f"{os.path.basename(sys.argv[0])}: git {' '.join(args)} failed:\n{result.stderr.decode('utf-8', 'replace').strip()}")
    return result.stdout


def without_comments(source):
    code = TOKEN.sub(lambda token: b' ' if token.group().startswith(b'/') else token.group(), source)
    return BLANK.sub(b'\n', code).strip()


def listing(tree):
    """{path: (mode, blob)} of every file in a tree."""
    found = {}
    for entry in git('ls-tree', '-r', '-z', '--full-tree', tree).decode('utf-8', 'surrogateescape').split('\0'):
        if entry:
            about, path = entry.split('\t', 1)
            mode, _, blob = about.split()
            found[path] = (mode, blob)
    return found


def code_hashes(blobs):
    """{blob: a hash of its source without comments}."""
    blobs = sorted(set(blobs))
    contents = git('cat-file', '--batch', data='\n'.join(blobs).encode() + b'\n') if blobs else b''
    hashes, at = {}, 0
    for blob in blobs:
        # "<blob> blob <size>", a newline, the content and another newline.
        end = contents.index(b'\n', at)
        size = int(contents[at:end].split()[2])
        hashes[blob] = hashlib.sha256(without_comments(contents[end + 1:end + 1 + size])).hexdigest()
        at = end + size + 2
    return hashes


def changed(old, new):
    """The files that CI reads and that differ between two commits or trees, sorted."""
    before, after = listing(old), listing(new)
    paths = [path for path in sorted(before.keys() | after.keys())
             if before.get(path) != after.get(path) and not UNREAD.search(path)]
    # Files in both, with the same mode, that may differ in their comments alone.
    maybe = [path for path in paths if FREE_COMMENTS.search(path) and path in before and path in after
             and before[path][0] == after[path][0]]
    hashes = code_hashes(blob for path in maybe for blob in (before[path][1], after[path][1]))
    same = {path for path in maybe if hashes[before[path][1]] == hashes[after[path][1]]}
    return [path for path in paths if path not in same]


def docs_changed(old, new):
    """The files that the docs job reads and that differ, and those gone, which a guide may link to."""
    before, after = listing(old), listing(new)
    return [path for path in sorted(before.keys() | after.keys())
            if before.get(path) != after.get(path) and (DOCS.search(path) or path not in after)]


def fingerprint(tree):
    files = {path: entry for path, entry in listing(tree).items() if not UNREAD.search(path)}
    hashes = code_hashes(blob for path, (_, blob) in files.items() if FREE_COMMENTS.search(path))
    total = hashlib.sha256()
    for path, (mode, blob) in sorted(files.items()):
        read = hashes[blob] if FREE_COMMENTS.search(path) else blob
        total.update(f'{mode} {read} {path}\0'.encode('utf-8', 'surrogateescape'))
    return total.hexdigest()


def passed_file():
    common = git('rev-parse', '--path-format=absolute', '--git-common-dir').decode().strip()
    return os.path.join(common, 'ci_passed.txt')


def passed_run(tree):
    """What passed a tree's fingerprint ('run 123' or 'verify.sh'), or None, and whether it was that
    very tree."""
    try:
        with open(passed_file()) as f:
            records = [line.split() for line in f if line.strip()]
    except OSError:
        records = []

    def first(field, value):
        run = next((record[1] for record in records if record[field:field + 1] == [value]), None)
        return f'run {run}' if run and run.isdigit() else run
    exact = first(0, tree)
    return (exact, True) if exact else (first(4, fingerprint(tree)), False)


def record(tree, run, branch):
    with open(passed_file(), 'a') as f:
        f.write(f"{tree} {run} {time.strftime('%Y-%m-%dT%H:%M:%S')} {branch} {fingerprint(tree)}\n")
    print(f'recorded: tree {tree[:12]} passed (tools/land.py lands a branch whose merge has what CI reads in it)')


def named(paths, most=3):
    """The first few paths, to put in a message."""
    more = len(paths) - most
    return ', '.join(paths[:most]) + (f' and {more} more' if more > 0 else '')


def check():
    # Each script that build.yml or a script that CI reads names or, in Python, imports.
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    os.chdir(repo)
    problems = []
    for path in git('ls-files', '-z').decode('utf-8', 'surrogateescape').split('\0'):
        if UNREAD.search(path) or not re.search(r'^(tools|platforms|\.github)/.*\.(py|sh|bat|yml)$|^platformio\.ini$', path):
            continue
        with open(path, encoding='utf-8') as f:
            lines = [line for line in f if not re.match(r'\s*(#|;|rem\b)', line)]
        used = set()
        for line in lines:
            if not path.endswith('.py'):
                used.update(name.replace('\\', '/') for name in re.findall(r'[\w.\\/-]+\.(?:py|sh|bat)\b', line))
            elif re.match(r'\s*(import|from)\s', line):
                used.update(f'{folder}/{module}.py' for module in re.findall(r'\w+', line)
                            for folder in ('tools', os.path.dirname(path)))
        problems += [f'{path} uses {name}, which UNREAD says CI never reads' for name in sorted(used)
                     if UNREAD.search(name) and os.path.isfile(name)]

    same = [(b'int a; // one\nint b;\n', b'int a;\n\n/* two\n   lines */\nint b;   ///< three\n'),
            (b'f(); // a \\\n still a comment\ng();', b'f();\ng();'),
            (b'char c = \'"\'; /* " */ int d;', b'char c = \'"\';   int d;')]
    different = [(b's = "// a";', b's = "// b";'), (b's = "/*"; x(); /* */', b's = "/*"; y(); /* */'),
                 (b'a\nb', b'a b'), (b"c = '\\''; x(); // '", b"c = '\\''; y(); // '"),
                 (b'#define A x \\\n\ny;', b'#define A x \\\ny;')]
    problems += [f'the comments in {a!r} and {b!r} should be all that differs' for a, b in same
                 if without_comments(a) != without_comments(b)]
    problems += [f'{a!r} and {b!r} should differ without their comments' for a, b in different
                 if without_comments(a) == without_comments(b)]
    if problems:
        sys.exit('ci_inputs.py:\n  ' + '\n  '.join(problems))
    print('ci_inputs.py: CI runs nothing in UNREAD, and comments are left out as they should be')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(allow_abbrev=False)
    parser.add_argument('trees', nargs='*', metavar='OLD NEW', help='two commits or trees to compare')
    parser.add_argument('--docs', action='store_true', help='compare what the docs job reads')
    parser.add_argument('--record', nargs=3, metavar=('TREE', 'RUN', 'BRANCH'), help='record that RUN passed TREE')
    parser.add_argument('--check', action='store_true', help="check this file's rules")
    args = parser.parse_args()
    if bool(args.record) + args.check + bool(args.trees) != 1 or len(args.trees) not in (0, 2) or args.docs and not args.trees:
        parser.error('give two trees to compare, --record or --check')
    if args.check:
        check()
    elif args.record:
        record(*args.record)
    else:
        differing = (docs_changed if args.docs else changed)(*args.trees)
        print('\n'.join(differing) if differing else f"nothing that {'the docs job' if args.docs else 'CI'} reads differs")
        sys.exit(1 if differing else 0)
