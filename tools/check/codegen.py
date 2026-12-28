#!/usr/bin/env python3
# Checks the code GCC makes of the pixel loops of sr_3d.h and sr_backbuffer.h in an ESP32 build
# against tools/check/codegen.txt, and fails when one gets worse: when it stops being a
# zero-overhead loop, or takes more instructions, more stack accesses (values that didn't fit in
# registers) or more calls, or when a function's loops change. GCC's register allocation and its
# choice of loop swing with small changes anywhere in a function; this names the loop that did.
# It also prints, without failing, each function whose size changed by 5% or more: code that
# grows can slow a loop by where it places it, though the loop itself is the same.
# Run after pio run, or with --build; it refuses a build older than the sources it is of:
#
#   tools/check/codegen.py [--update] [--build] [env]
#   tools/check/codegen.py --disasm FUNCTION [--build [--flags FLAGS]] [env]
#   tools/check/codegen.py --disasm FUNCTION --obj FILE.o
#   tools/check/codegen.py [env] --against OLD [NEW] [--flags FLAGS]
#   tools/check/codegen.py --sizes REV [--match-addresses] [--flags FLAGS] [env]
#
# env is a platformio.ini env (T-Display-S3-AMOLED-touch, the one timed, by default). --update
# rewrites codegen.txt from the build, after a change that makes a loop better, or worse on
# purpose (time it on the device first). --build runs pio run -e env first, on the demo app with
# no extra flags, as CI does: the quick check before tools/ci.py after a change to a pixel loop.
# --disasm prints the instructions and innermost loops of every function in the env's object
# files whose name, up to GCC's suffixes (.constprop.0, $isra), is FUNCTION, and checks nothing.
# With --flags (PLATFORMIO_BUILD_FLAGS, as tools/board.py's) it builds those flags first, such as
# a perf build's: tools/board.py flashes the normal build back into .pio after one, so what .pio
# holds after a board run is not what ran on the board. --obj reads one object file instead, such
# as an experiment compiled with pio's command (pio run -v) and its -o changed: never compile one
# into .pio, where pio takes an object as current while its sources' content is unchanged, so a
# later check reads the experiment's code.
#
# --against prints each function whose instructions differ between two versions of the code, to
# tell without a board whether a change made code slower or only moved it. OLD and NEW are each a
# git revision, or a header to use in place of the working tree's of that name (a variant of
# sr_3d.h in a folder of its own); NEW is the working tree by default. It compiles this
# repository's sources alone, the perf suite's too (-DTEST_PERF=1, with --flags added), in
# temporary folders: 45 seconds, 10 for versions that ccache has. What only a move changes is left
# out: addresses, the padding between instructions, and an instruction's short or long form. Under
# each function are its loops whose counts differ, by the source line of the loop's test: kind,
# instructions, stack accesses and calls, as in codegen.txt, then the constants loaded again each
# time round (l32r), which slow a loop and which codegen.txt doesn't count. A perf entry that is
# slower and runs none of these functions was slowed by where its code is: time it with
# --match-addresses, below. It checks nothing.
#
# --sizes builds the git revision REV and the working tree, in temporary folders (.pio stays as it
# is), and prints every function of the linked firmware whose size differs, the biggest change
# first, and each code section's total. Functions that grow or shrink move the code after them,
# which can slow code that didn't change: it ends with tools/board.py's arguments that pad each to
# the same size in both builds, to time them without that. --flags builds both with those flags:
# -DTEST_PERF=1 for the code tools/board.py --perf times. It checks nothing.
#
# Same sizes still leave code at other addresses, as the constants (literals) the linker puts
# between functions change size too, and functions change order. --match-addresses pads from the
# addresses instead: it builds both with pads until the functions in flash that both have start
# at the same address, but for those in another order, and ends with the arguments for that and
# the functions it left elsewhere. An entry that is then no slower was slowed by placement. It
# builds the perf suite (-DTEST_PERF=1) with --flags added, and the addresses hold for those flags
# alone, so time with the ones it prints. Two or three rounds of two builds take 5 minutes.
#
# The check and --disasm read the object file the scanlines are compiled into, not the linked firmware: there,
# PC-relative operands (an l32r's literal) change with the link layout, which changes how padding
# inside a function decodes, and with it the loops found, when the code hasn't changed at all.
import argparse, bisect, collections, concurrent.futures, difflib, functools, glob, itertools, json, linecache, operator, os, re, shlex, shutil
import struct, subprocess, sys, tempfile, threading

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.dirname(os.path.dirname(here))
sys.path.insert(0, os.path.join(repo, 'tools'))
import pad_function, pio_lock, revision
budget_path = os.path.join(here, 'codegen.txt')
parser = argparse.ArgumentParser(description='Checks the ESP32 build\'s pixel loops against codegen.txt.')
parser.add_argument('env', nargs='?', default='T-Display-S3-AMOLED-touch')
parser.add_argument('--update', action='store_true', help='rewrite codegen.txt from the build')
parser.add_argument('--build', action='store_true', help='pio run -e env first')
parser.add_argument('--flags', help='with --sizes, --against, or --build and --disasm: the build\'s PLATFORMIO_BUILD_FLAGS')
parser.add_argument('--sizes', metavar='REV', help='print each function whose size differs from this git revision\'s')
parser.add_argument('--match-addresses', action='store_true', help='with --sizes: the pads that start each function at the same address in both')
parser.add_argument('--against', nargs='+', metavar=('OLD', 'NEW'), help='print each function whose instructions differ between two git revisions or headers (NEW: the working tree)')
parser.add_argument('--disasm', metavar='FUNCTION', help='print FUNCTION\'s instructions and loops')
parser.add_argument('--obj', metavar='FILE', help='with --disasm: read this object file rather than the env\'s build')
arguments = sys.argv[1:]
if '--flags' in arguments[:-1]:
    # argparse takes a lone value starting with '-' (-DTEST_PERF=1) for an option.
    at = arguments.index('--flags')
    arguments[at:at + 2] = [f'--flags={arguments[at + 1]}']
options = parser.parse_args(arguments)
update = options.update
env = options.env
if options.sizes and (options.update or options.build or options.disasm or options.obj):
    sys.exit('codegen: --sizes goes with --flags and an env alone (it always builds)')
if options.against:
    if options.update or options.build or options.disasm or options.obj or options.sizes:
        sys.exit('codegen: --against goes with --flags and an env alone (it always compiles)')
    if len(options.against) > 2:
        sys.exit('codegen: --against takes OLD and NEW (the env goes before it)')
    if os.name == 'nt':
        sys.exit('codegen: --against needs macOS or Linux (the commands in pio\'s compilation database)')
if options.match_addresses:
    if not options.sizes:
        sys.exit('codegen: --match-addresses goes with --sizes')
    if os.name == 'nt':
        sys.exit('codegen: --match-addresses needs macOS or Linux (tools/pad_function.py)')
if options.match_addresses or options.against:
    if '-DTEST_PERF=1' not in shlex.split(options.flags or ''):
        options.flags = f'-DTEST_PERF=1 {options.flags or ""}'.strip()
if options.flags is not None and not options.sizes and not options.against and not (options.build and options.disasm):
    sys.exit('codegen: --flags needs --sizes, --against, or --build and --disasm (codegen.txt is of the normal build)')
if options.obj is not None and (not options.disasm or options.build):
    sys.exit('codegen: --obj goes with --disasm, without --build')
if options.update and options.disasm:
    sys.exit('codegen: --update and --disasm don\'t go together')
if options.build or options.sizes or options.against:
    pio = os.environ.get('PIO') or os.path.expanduser('~/.platformio/penv/bin/pio')
    if not os.path.exists(pio):
        pio = shutil.which('pio') or sys.exit('codegen: no PlatformIO (PIO, ~/.platformio or pio on the PATH)')
    build_env = {k: v for k, v in os.environ.items() if k not in ('PLATFORMIO_BUILD_FLAGS', 'SR_APP')}
    if options.flags:
        build_env['PLATFORMIO_BUILD_FLAGS'] = options.flags

Function = collections.namedtuple('Function', 'section address size symbol')

# The functions of the firmware the tree's build links, by address, with pads (NAME=BYTES,
# tools/pad_function.py) in it.
def firmware_functions(tree, folder, pads=()):
    environment = dict(build_env, PLATFORMIO_BUILD_DIR=folder)
    if pads:
        # As tools/board.py builds it, for the same firmware.
        environment['PLATFORMIO_BUILD_FLAGS'] = f'{options.flags or ""} {pad_function.compiler_flag(pads)}'.strip()
    done = subprocess.run([pio, 'run', '-e', env], cwd=tree, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
    if done.returncode:
        sys.exit('\n'.join(done.stdout.splitlines()[-40:]) + f'\ncodegen: pio run -e {env} failed in {tree}')
    metadata = json.loads(output(pio, 'project', 'metadata', '-e', env, '--json-output', cwd=tree, env=environment))[env]
    for pad, symbols in pad_function.reached(pads, metadata['prog_path']).items():
        if not symbols:
            sys.exit(f'codegen: the pad {pad} is not in the firmware')
    # The chip's ROM functions are absolute symbols, not code of the firmware.
    return sorted((f for f in function_symbols(metadata, metadata['prog_path']) if f.section != '*ABS*'), key=lambda f: f.address), metadata

def progress(text):
    print(f'codegen: {text}', file=sys.stderr)

def output(*command, **settings):
    return subprocess.run(command, capture_output=True, text=True, check=True, **settings).stdout

# The functions in ELF files, objects or the firmware, that have a size.
def function_symbols(metadata, *files):
    objdump = output(metadata['cc_path'], '-print-prog-name=objdump').strip()
    for line in output(objdump, '-t', *files).splitlines():
        m = re.match(r'([0-9a-f]+) .{6}F (\S+)\t([0-9a-f]+) (?:\.hidden )?(\S+)$', line)
        if m and int(m.group(3), 16):
            yield Function(m.group(2), int(m.group(1), 16), int(m.group(3), 16), m.group(4))

# The name in the source, without the suffixes GCC gives a copy.
def source_name(symbol):
    return pad_function.base(symbol) or symbol

# The symbols of a build that a pad can name: functions compiled here, not in a library that comes
# compiled, and in one object only, as a pad goes in every function of its name.
def paddable_symbols(folder, metadata):
    objects = [os.path.join(directory, name) for directory, _, names in os.walk(folder) for name in names if name.endswith(('.c.o', '.cpp.o'))]
    symbols = [f.symbol for f in function_symbols(metadata, *objects)]
    copies = collections.Counter(symbols)
    of_name = collections.Counter(source_name(symbol) for symbol in symbols)
    return {symbol for symbol in symbols if copies[symbol] == 1 and (symbol != source_name(symbol) or of_name[symbol] == 1)}

# --match-addresses compares the code that runs from flash through the cache, where an address
# decides what it shares its cache lines' places with: IRAM's is as fast anywhere.
MATCHED_SECTION = '.flash.text'
MATCH_ROUNDS = 6                        # It settles in two or three, or goes round in circles.

# The functions of MATCHED_SECTION in both builds: their names, and of each build its functions
# there and each name's index among them. A name with several copies in a build is its symbol
# there, and one that isn't unique even so is left out.
def functions_in_both(builds):
    layouts, indices = [], []
    for build in builds:
        layout = [f for f in build if f.section == MATCHED_SECTION]
        of_name = collections.Counter(source_name(f.symbol) for f in layout)
        names = [source_name(f.symbol) if of_name[source_name(f.symbol)] == 1 else f.symbol for f in layout]
        copies = collections.Counter(names)
        layouts.append(layout)
        indices.append({name: i for i, name in enumerate(names) if copies[name] == 1})
    return [name for name in indices[0] if name in indices[1]], layouts, indices

# The longest increasing subsequence of values, as indices into them.
def longest_increasing(values):
    ends, last, before = [], [], []     # Of the subsequences of each length: the lowest end.
    for i, value in enumerate(values):
        at = bisect.bisect_left(ends, value)
        before.append(last[at - 1] if at else None)
        ends[at:at + 1], last[at:at + 1] = [value], [i]
    found = []
    i = last[-1] if last else None
    while i is not None:
        found.append(i)
        i = before[i]
    return found[::-1]

# The pads (two dictionaries, a symbol's bytes) that would start the functions of both builds at
# the same addresses, from the builds' functions with the pads given. Functions keep their
# order, so it takes those in the same order in both, as many as it can, and pads whichever build
# has one earlier, in the nearest function before it that takes a pad. What is between two such
# functions, the constants (literals) before each function included, needn't match.
def closing_pads(builds, pads, paddable):
    pads = [dict(side) for side in pads]
    names, layouts, indices = functions_in_both(builds)
    added = [0, 0]
    previous = [0, 0]
    for k in longest_increasing([indices[1][name] for name in names]):
        at = [indices[side][names[k]] for side in (0, 1)]
        gap = layouts[1][at[1]].address + added[1] - layouts[0][at[0]].address - added[0]
        early, late = (0, 1) if gap > 0 else (1, 0)
        gap = abs(gap)
        # A pad of an earlier round that is now too much shrinks before the other build grows.
        for f in layouts[late][previous[late]:at[late]]:
            back = min(gap, pads[late].get(f.symbol, 0))
            if back:
                pads[late][f.symbol] -= back
                added[late] -= back
                gap -= back
        takers = [f.symbol for f in layouts[early][previous[early]:at[early]] if f.symbol in paddable[early]]
        if gap and gap % 4 == 0 and takers:
            pads[early][takers[-1]] = pads[early].get(takers[-1], 0) + gap
            added[early] += gap
        # With nothing to pad here the gap stays, for the next function that has something.
        previous = at
    return [{symbol: count for symbol, count in side.items() if count} for side in pads]

# The functions in both builds, in the first's order: [(name, how much later the second has it)].
def shifts(builds):
    names, layouts, indices = functions_in_both(builds)
    return [(name, layouts[1][indices[1][name]].address - layouts[0][indices[0][name]].address) for name in names]

def pad_arguments(side):
    return [f'{symbol}={count}' for symbol, count in side.items()]

def print_board_command(what, was_pads, now_pads):
    # --perf adds this flag itself.
    flags = shlex.join(flag for flag in shlex.split(options.flags or '') if flag != '-DTEST_PERF=1')
    command = ['tools/board.py', env, '--perf', '--against', options.sizes] + (['--flags', flags] if flags else [])
    for option, pads in (('--pad-function-against', was_pads), ('--pad-function', now_pads)):
        for pad in pads:
            command += [option, pad]
    print(f'codegen: {what}:\n  {shlex.join(command)}')

if options.sizes:
    with tempfile.TemporaryDirectory(prefix='codegen_sizes_') as folder:
        folders = [os.path.join(folder, side) for side in ('was', 'now')]
        tree = revision.checkout(repo, options.sizes, progress)
        try:
            trees = [tree, repo]
            builds, metadata = [], []
            for what, *where in zip((options.sizes, 'the working tree'), trees, folders):
                progress(f'building {what}')
                functions, about = firmware_functions(*where)
                builds.append(functions)
                metadata.append(about)
            was, now = {}, {}
            for side, build in zip((was, now), builds):
                for f in build:
                    side.setdefault((f.section, source_name(f.symbol)), []).append(f.size)
            changes = [(sum(now.get(key, [])) - sum(was.get(key, [])), key) for key in set(was) | set(now)]
            pads = [[], []]
            for change, (section, name) in sorted(changes, key=lambda c: (-abs(c[0]), c[1])):
                before, after = was.get((section, name), []), now.get((section, name), [])
                if sorted(before) == sorted(after):
                    continue
                note = 'new' if not before else 'gone' if not after else f'{change:+d}, {change * 100 / sum(before):+.1f}%'
                if len(before) > 1 or len(after) > 1:
                    note += f'; {len(before)} copies, now {len(after)}'
                print(f'{name:<44} {sum(before):6} -> {sum(after):6} bytes ({note}) {section}')
                if len(before) == len(after) == 1:
                    # Functions start at multiples of 4: what moves the next is the sizes rounded up.
                    pad = (after[0] + 3) // 4 * 4 - (before[0] + 3) // 4 * 4
                    if pad:
                        pads[0 if pad > 0 else 1].append(f'{name}={abs(pad)}')
            for section in sorted({section for section, _ in set(was) | set(now)}):
                before, after = (sum(sum(sizes) for (s, _), sizes in side.items() if s == section) for side in (was, now))
                print(f'codegen: {section}: {before} -> {after} bytes of functions ({after - before:+d})')
            if not options.match_addresses:
                if any(pads):
                    print_board_command('to time both with these the same size (new, gone and copied functions aside)', *pads)
                sys.exit(0)

            # Pads move code in and out of the linker's reach, and with it how it shortens calls
            # and which constants it shares, so the gaps are closed again from each round's build.
            paddable = [paddable_symbols(*side) for side in zip(folders, metadata)]
            pads = [{}, {}]
            best = None
            tried = []
            while True:
                moved = shifts(builds)
                matched = sum(1 for _, shift in moved if not shift)
                progress(f'{matched} of {len(moved)} functions at the same address with {sum(map(len, pads))} padded')
                if best is None or matched > best[0]:
                    best = (matched, moved, pads)
                tried.append(pads)
                pads = closing_pads(builds, pads, paddable)
                if pads in tried or len(tried) > MATCH_ROUNDS:
                    break
                progress(f'building both with {sum(map(len, pads))} functions padded')
                builds = [firmware_functions(*where, pad_arguments(side))[0] for *where, side in zip(trees, folders, pads)]
        finally:
            shutil.rmtree(tree, ignore_errors=True)
    matched, moved, pads = best
    # Runs of functions out by as much, in the revision's order.
    for shift, run in itertools.groupby(moved, key=lambda m: m[1]):
        names = [name for name, _ in run]
        if shift:
            print(f'{names[0]:<44} {shift:+7} bytes away' + (f', and the {len(names) - 1} after it, to {names[-1]}' if len(names) > 1 else ''))
    print(f'codegen: {MATCHED_SECTION}: {matched} of {len(moved)} functions in both builds are at the same address' + (', with the pads below' if any(pads) else ''))
    if any(pads):
        print_board_command('to time both with those at the same address', *map(pad_arguments, pads))
    sys.exit(0)

# The compiler's own toolchain (an older one's objdump doesn't decode all of this code).
tools = os.path.join(os.path.expanduser(os.environ.get('PLATFORMIO_CORE_DIR', '~/.platformio')), 'packages', 'toolchain-xtensa-esp-elf', 'bin')
objdump = os.path.join(tools, 'xtensa-esp32s3-elf-objdump' + ('.exe' if os.name == 'nt' else ''))

# An object file (ELF, 32-bit, little-endian): its functions, and what its relocations refer to.
class ObjectFile:
    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as f:
            data = f.read()
        def text(at):
            return data[at:data.index(b'\0', at)].decode('latin-1')
        table, = struct.unpack_from('<I', data, 32)
        entry, count, names = struct.unpack_from('<3H', data, 46)
        # Of each section: name, type, flags, address, offset, size, link, info, alignment, entry.
        headers = [struct.unpack_from('<10I', data, table + i * entry) for i in range(count)]
        self.sections = [text(headers[names][4] + h[0]) for h in headers]
        self.strings = [bool(h[2] & 0x20) for h in headers]                         # SHF_STRINGS
        self.contents = [data[h[4]:h[4] + h[5]] if h[1] == 1 else b'' for h in headers]   # SHT_PROGBITS
        self.functions = []
        self.labels = [[] for _ in headers]                                         # (offset, name)
        symbols = []
        for header in (h for h in headers if h[1] == 2):                            # SHT_SYMTAB
            for at in range(header[4], header[4] + header[5], 16):
                name, value, size, info, _, section = struct.unpack_from('<3I2BH', data, at)
                name = text(headers[header[6]][4] + name)
                symbols.append((name, value, section))
                if name and info & 15 in (1, 2) and 0 < section < count:            # STT_OBJECT, STT_FUNC
                    self.labels[section].append((value, name))
                    if info & 15 == 2 and size:
                        self.functions.append(Function(section, value, size, name))
        for labels in self.labels:
            labels.sort()
        # By section and offset: (type, the symbol's name, its section, the offset from it).
        self.relocations = [{} for _ in headers]
        # Of the sections that load (SHF_ALLOC), not the debug information's, which has the most.
        for header in (h for h in headers if h[1] == 4 and headers[h[7]][2] & 2):   # SHT_RELA
            for at in range(header[4], header[4] + header[5], 12):
                offset, info, addend = struct.unpack_from('<2Ii', data, at)
                name, value, section = symbols[info >> 8]
                self.relocations[header[7]].setdefault(offset, []).append((info & 255, name, section, value + addend))

    # The constant (literal) at an offset of a section of them: an address as its symbol's name,
    # its section and the offset in it, or a number as the offset, with no name.
    def literal(self, section, offset):
        value, = struct.unpack_from('<I', self.contents[section], offset)
        for kind, *symbol, addend in self.relocations[section].get(offset, []):
            if kind == 1:                                                           # R_XTENSA_32
                return (*symbol, addend + value)
        return None, 0, value

    # What a relocation refers to, without where it is in the file: a constant's value, a string,
    # or a function's or a table's name and the offset in it. GCC numbers its copies of functions
    # and the statics inside them through the file, so their numbers are left out.
    def referent(self, name, section, offset):
        if 0 < section < len(self.sections) and 'literal' in self.sections[section]:
            name, section, offset = self.literal(section, offset)
            if name is None:
                return f'{offset:#x}'
        if not 0 < section < len(self.sections):
            return f'{name}+{offset:#x}' if offset else name
        if self.strings[section]:
            contents = self.contents[section]
            return repr(contents[offset:contents.index(b'\0', offset)].decode('latin-1'))
        at = bisect.bisect_right(self.labels[section], (offset, '\x7f')) - 1
        if at < 0:
            return self.sections[section]
        value, name = self.labels[section][at]
        name = re.sub(r'[$.]\d+$', '', name)
        return f'{name}+{offset - value:#x}' if offset > value else name

    # A function's bytes, what they refer to and where it runs from: with these equal, two are the
    # same code.
    def raw(self, function):
        section, start, size, _ = function
        relocations = self.relocations[section]
        return (self.sections[section].startswith('.iram1'), self.contents[section][start:start + size],
                [(at - start, kind, self.referent(*symbol)) for at in range(start, start + size) for kind, *symbol in relocations.get(at, [])])

object_file = functools.lru_cache(maxsize=None)(ObjectFile)

def disassemble(obj, section, start, stop):
    out = subprocess.run([objdump, '-d', '--no-show-raw-insn', '-j', section, f'--start-address={start:#x}', f'--stop-address={stop:#x}', obj], capture_output=True, text=True, check=True).stdout
    found = []
    for line in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+):\t(\S+)\s*(.*)', line)
        # A .byte is padding the assembler put between pieces of code.
        if m and m.group(2) != '.byte':
            found.append((int(m.group(1), 16), m.group(2), m.group(3)))
    # The loop instruction reaches 256 bytes. For a longer zero-overhead loop the assembler puts
    # code after it, up to the loop's first instruction, that sets its end from a constant: all of
    # it is one loop instruction here, with that end.
    for i in reversed(range(len(found) - 1)):
        a, op, ops = found[i]
        if op.startswith('loop') and found[i + 1][1] == 'rsr.lend':
            first = next((k for k in range(i, len(found)) if found[k][0] == target(ops)), len(found))
            load = next(at for at, name, _ in found[i:first] if name == 'l32r')
            in_file = object_file(obj)
            _, literals, offset = next(symbol for kind, *symbol in in_file.relocations[in_file.sections.index(section)][load] if kind == 20)   # R_XTENSA_SLOT0_OP
            end = in_file.literal(literals, offset)[2]
            found[i:first] = [(a, op, f'{ops.split(",")[0]}, {end:x} <the end>')]
    return found

# A branch's target: the address before its symbol (bnez a8, 4201462d <f+0x79>).
def target(operands):
    m = re.search(r'\b([0-9a-f]+) <', operands)
    return int(m.group(1), 16) if m else None

def is_branch(op):
    return op.startswith('b') and op not in ('break', 'break.n') or op in ('j', 'j.n')

ENDS = ('j', 'j.n', 'jx', 'jx.n', 'ret', 'ret.n', 'retw', 'retw.n', 'ill', 'ill.n')

# A function's instructions. objdump decodes straight through, and padding after a jump or
# return can throw it out of step for a few instructions (it takes the padding for the start
# of a longer one), so that a branch's target isn't among them: decode again from each such
# target until the two agree, and drop what that overlaps.
def instructions_of(obj, section, start, size):
    stop = start + size
    found = {a: (op, ops) for a, op, ops in disassemble(obj, section, start, stop)}
    while True:
        targets = sorted({target(ops) for op, ops in found.values()
                          if (is_branch(op) or op in ('loop', 'loopnez', 'loopgtz')) and target(ops) is not None
                          and start <= target(ops) < stop and target(ops) not in found})
        if not targets:
            break
        for t in targets:
            if t in found:
                continue
            taken = []
            resync = stop
            for a, op, ops in disassemble(obj, section, t, stop):
                if a in found and found[a] == (op, ops):
                    resync = a
                    break
                taken.append((a, op, ops))
            # Each instruction's bytes run to the next one's: drop those over [t, resync).
            addresses = sorted(found)
            for a, following in zip(addresses, addresses[1:] + [stop]):
                if a < resync and following > t:
                    del found[a]
            for a, op, ops in taken:
                found[a] = (op, ops)
    return [(a,) + found[a] for a in sorted(found)]

# A function's control flow graph: each instruction's successors, the zero-overhead loops (a loop's
# end: the start of its body), and the instructions reached from the first.
def control_flow(instructions):
    address = [a for a, _, _ in instructions]
    index = {a: i for i, a in enumerate(address)}
    count = len(instructions)
    successors = [[] for _ in range(count)]
    zero_overhead_ends = {}
    for i, (a, op, ops) in enumerate(instructions):
        if op in ('loop', 'loopnez', 'loopgtz'):
            zero_overhead_ends[target(ops)] = i + 1
    for i, (a, op, ops) in enumerate(instructions):
        following = i + 1 if i + 1 < count else None
        if op in ENDS:
            if op in ('j', 'j.n') and target(ops) in index:
                successors[i].append(index[target(ops)])
        elif is_branch(op):
            if target(ops) in index:
                successors[i].append(index[target(ops)])
            if following is not None:
                successors[i].append(following)
        elif op in ('loopnez', 'loopgtz'):
            successors[i] += [following, index[target(ops)]]
        elif following is not None:
            successors[i].append(following)
        # The last instruction of a zero-overhead loop's body goes back to its start too.
        if following is not None and address[following] in zero_overhead_ends and op not in ENDS:
            successors[i].append(zero_overhead_ends[address[following]])
    reached = {0}
    stack = [0]
    while stack:
        for j in successors[stack.pop()]:
            if j not in reached:
                reached.add(j)
                stack.append(j)
    return successors, zero_overhead_ends, reached

# A loop: 'loop' (zero-overhead) or 'branch' (counted by one), the instructions in it, as indices
# into the function's, and the one that starts it (loop) or closes it (branch).
Loop = collections.namedtuple('Loop', 'kind body control')

# A function's innermost loops: its zero-overhead loops, and the natural loops of its control
# flow graph (an edge to an instruction that dominates it closes one) outside them, each with
# the pieces GCC moved out of line.
def loops(instructions):
    successors, zero_overhead_ends, reached = control_flow(instructions)
    address = [a for a, _, _ in instructions]
    index = {a: i for i, a in enumerate(address)}
    count = len(instructions)
    # Dominators, by instruction: the bits of a number each.
    predecessors = [[] for _ in range(count)]
    for i, s in enumerate(successors):
        for j in s:
            predecessors[j].append(i)
    everything = (1 << count) - 1
    dominators = [everything] * count
    dominators[0] = 1
    changed = True
    while changed:
        changed = False
        for i in range(1, count):
            new = functools.reduce(operator.and_, (dominators[p] for p in predecessors[i]), everything if predecessors[i] else 0) | 1 << i
            if new != dominators[i]:
                dominators[i] = new
                changed = True
    bodies = {}
    for i, s in enumerate(successors):
        # Code nothing reaches (none should be) would count as dominated by everything.
        if i not in reached:
            continue
        for header in s:
            if dominators[i] >> header & 1:
                body = bodies.setdefault(header, {header})
                stack = [i]
                while stack:
                    k = stack.pop()
                    if k not in body:
                        body.add(k)
                        stack += predecessors[k]
    def branch_loop(body):
        return Loop('branch', body, max(i for i in body if any(j in body and j <= i for j in successors[i])))
    # A zero-overhead loop: the code on the way from its body's first instruction to its last,
    # never through its end (GCC can jump into the body from outside, so that its first
    # instruction needn't dominate the rest).
    zero_overhead = {}
    for end, first in zero_overhead_ends.items():
        forward = set()
        stack = [first]
        while stack:
            k = stack.pop()
            if k not in forward and address[k] != end:
                forward.add(k)
                stack += successors[k]
        body = set()
        stack = [index[end] - 1]
        while stack:
            k = stack.pop()
            if k in forward and k not in body:
                body.add(k)
                if k != first:
                    stack += predecessors[k]
        zero_overhead[first] = body
    inside = set().union(*zero_overhead.values()) if zero_overhead else set()
    # The loops counted by a branch: innermost natural loops outside them.
    counted = {h: b for h, b in bodies.items() if h not in inside}
    # A loop entered in more than one place (a Duff's device) has no header, so it isn't a
    # natural loop: find the innermost cycles of the control flow, keep those entered in more
    # than one place, and drop the loops found above that contain one.
    irreducible = [body for body in innermost_cycles(successors, predecessors, reached) if len(entries(body, predecessors)) > 1]
    found = [(first, Loop('loop', body, first - 1)) for first, body in zero_overhead.items() if not any(cycle <= body for cycle in irreducible)]
    for header, body in counted.items():
        if not any(other != header and other in body for other in list(counted) + list(zero_overhead)) and not any(cycle <= body for cycle in irreducible):
            found.append((header, branch_loop(body)))
    for body in irreducible:
        found.append((min(body), branch_loop(body)))
    return [loop for _, loop in sorted(found, key=lambda f: f[0])]

# What the check compares of a loop: its kind, instructions, stack accesses and calls.
def measure(instructions, loop):
    code = [instructions[k] for k in loop.body]
    stack = sum(1 for _, op, ops in code if re.match(r'[ls](8|16|32)[a-z]*(\.n)?$', op) and re.search(r'\ba1\b', ops))
    return (loop.kind, len(code), stack, sum(1 for _, op, _ in code if op.startswith('call')))

# The instructions of a set entered from outside it (the function's first counts as entered).
def entries(nodes, predecessors):
    return {k for k in nodes if k == 0 or any(p not in nodes for p in predecessors[k])}

# The strongly connected parts of the graph over nodes that hold a cycle (Tarjan's, iterative).
def cycles(nodes, successors):
    index, low, on_stack, stack, found = {}, {}, set(), [], []
    for root in sorted(nodes):
        if root in index:
            continue
        index[root] = low[root] = len(index)
        stack.append(root)
        on_stack.add(root)
        work = [(root, iter([j for j in successors[root] if j in nodes]))]
        while work:
            k, children = work[-1]
            descended = False
            for j in children:
                if j not in index:
                    index[j] = low[j] = len(index)
                    stack.append(j)
                    on_stack.add(j)
                    work.append((j, iter([m for m in successors[j] if m in nodes])))
                    descended = True
                    break
                if j in on_stack:
                    low[k] = min(low[k], index[j])
            if descended:
                continue
            work.pop()
            if work:
                low[work[-1][0]] = min(low[work[-1][0]], low[k])
            if low[k] == index[k]:
                part = set()
                while True:
                    m = stack.pop()
                    on_stack.discard(m)
                    part.add(m)
                    if m == k:
                        break
                if len(part) > 1 or k in successors[k]:
                    found.append(part)
    return found

# The innermost cycles: a cycle is innermost when nothing in it still cycles once the edges
# back into its entries are taken out (a natural loop's entry is its header).
def innermost_cycles(successors, predecessors, nodes):
    found = []
    pending = cycles(nodes, successors)
    while pending:
        part = pending.pop()
        heads = entries(part, predecessors)
        inner = cycles(part, {k: [j for j in successors[k] if j not in heads] for k in part})
        if inner:
            pending += inner
        else:
            found.append(part)
    return found

def describe(loop):
    return ' '.join(str(x) for x in loop)

def is_worse(was, now):
    return (now[0] == 'branch' and was[0] == 'loop') or any(n > w for w, n in zip(was[1:], now[1:]))

# A function's instructions, and the same as they are wherever it lands: (text, target) of each that
# runs, in its long form, without the nops that align loops, a constant (l32r) by its value and a
# branch's target by the place of its instruction among them. members are the instructions to
# take, as indices.
Code = collections.namedtuple('Code', 'file function instructions kept')

def in_iram(code):
    return code.file.sections[code.function.section].startswith('.iram1')

def placeless(code, members):
    relocations = code.file.relocations[code.function.section]
    kept = [code.instructions[i] for i in sorted(members) if code.instructions[i][1] not in ('nop', 'nop.n')]
    addresses = [a for a, _, _ in kept]
    found = []
    for a, op, ops in kept:
        op = op[:-2] if op.endswith('.n') else op
        to = None
        if is_branch(op) or op.startswith('loop'):
            if target(ops) is not None:
                to = bisect.bisect_left(addresses, target(ops))
                ops = re.sub(r'[0-9a-f]+ <.*', '', ops)
        elif a in relocations:
            ops = re.sub(r'[0-9a-f]+( <.*)?$', '', ops) + code.file.referent(*relocations[a][0][1:])
        elif op == 'or' and ops.split(', ')[1] == ops.split(', ')[2]:
            op, ops = 'mov', ops.rsplit(', ', 1)[0]
        found.append((f'{op} {ops}', to))
    return found

def differing(was, now):
    matcher = difflib.SequenceMatcher(None, [text for text, _ in was], [text for text, _ in now], autojunk=False)
    return max(len(was), len(now)) - sum(block.size for block in matcher.get_matching_blocks())

# The constants a loop loads from flash or IRAM (l32r) each time round, but for the address of a
# function it calls, which -mlongcalls loads right before the call.
def constants(code, loop):
    found = []
    for i in sorted(loop.body):
        a, op, ops = code.instructions[i]
        following = code.instructions[i + 1][1:] if i + 1 < len(code.instructions) else ('', '')
        if op == 'l32r' and not (following[0].startswith('callx') and following[1] == ops.split(',')[0]):
            found.append(placeless(code, [i])[0][0].split(', ', 1)[1])
    return found

# The source line of each of a function's loops: its file's name and number, and its text.
def loop_lines(code, found_loops, tree):
    if not found_loops:
        return []
    addresses = [f'{code.instructions[loop.control][0]:#x}' for loop in found_loops]
    found = []
    for line in output(objdump.replace('objdump', 'addr2line'), '-e', code.file.path, '-j', code.file.sections[code.function.section], *addresses).splitlines():
        path, number = re.match(r'(.*):(\d+|\?)', line).groups()
        path = os.path.join(tree, path)
        text = ''
        if number not in ('0', '?') and os.path.isfile(path):
            text = linecache.getline(path, int(number)).strip()
        found.append((f'{os.path.basename(path)}:{number}', text))
    return found

# How alike two loops are, from 0 to 1: the instructions both have, by name. A change to a function
# gives its values other registers, and its loops can share a line of an inlined function.
def likeness(was, now):
    if was.code == now.code:
        return 2                        # Before any that differ.
    names = [collections.Counter(text.split(' ')[0] for text, _ in loop.code) for loop in (was, now)]
    alike = sum((names[0] & names[1]).values()) / max(len(was.code), len(now.code), 1)
    return alike if alike >= 0.6 else 0

# Two functions' loops in pairs, None beside one that is like none of the other's: in order, then
# those left over by the text of their source line, as a change can move one past another.
def paired_loops(was, now):
    best = {(i, j): (0, None) for i in range(len(was) + 1) for j in range(len(now) + 1)}
    for i, j in best:
        options = [(best[before][0], before) for before in ((i - 1, j), (i, j - 1)) if before in best]
        if i and j:
            # To a power, as one good pair is better than two poor ones.
            alike = likeness(was[i - 1], now[j - 1])
            if alike:
                options.append((best[i - 1, j - 1][0] + alike ** 4 + (0.1 if was[i - 1].text == now[j - 1].text else 0), (i - 1, j - 1)))
        if options:
            best[i, j] = max(options, key=lambda option: option[0])
    pairs = []
    i, j = len(was), len(now)
    while i or j:
        before = best[i, j][1]
        pairs.append((was[before[0]] if before[0] < i else None, now[before[1]] if before[1] < j else None))
        i, j = before
    pairs.reverse()
    gone = [at for at, (_, n) in enumerate(pairs) if n is None]
    new = [at for at, (w, _) in enumerate(pairs) if w is None]
    moved = [(likeness(pairs[g][0], pairs[n][1]), g, n) for g in gone for n in new if pairs[g][0].text == pairs[n][1].text]
    taken = set()
    for alike, g, n in sorted(moved, key=lambda one: -one[0]):
        if alike and not taken & {g, n}:
            pairs[n] = (pairs[g][0], pairs[n][1])
            taken |= {g, n}
    return [pair for at, pair in enumerate(pairs) if at not in taken or pair[1] is not None]

# The working tree's files in a folder of their own, with a header in place of the library's of
# its name when one is given. The caller removes it.
def working_tree(header):
    folder = tempfile.mkdtemp(prefix='codegen_tree_')
    names = output('git', '-C', repo, 'ls-files', '-coz', '--exclude-standard').split('\0') + ['platformio_local.ini']
    for name in filter(None, names):
        if os.path.isfile(os.path.join(repo, name)):
            os.makedirs(os.path.dirname(os.path.join(folder, name)), exist_ok=True)
            shutil.copy2(os.path.join(repo, name), os.path.join(folder, name))
    if header:
        replaced = glob.glob(os.path.join(folder, 'lib', '*', os.path.basename(header)))
        if len(replaced) != 1:
            shutil.rmtree(folder)
            sys.exit(f'codegen: no header {os.path.basename(header)} in lib/ for {header} to replace (it takes the name of the one it is a version of)')
        shutil.copy2(header, replaced[0])
    return folder

# Compiles this repository's own sources in each tree, with the commands pio run would (its
# compilation database's), all at once. Gives each tree's object files.
def compile_trees(trees):
    names = [options.against[0], (options.against + ['the working tree'])[1]]
    jobs = []
    for tree in trees:
        environment = dict(build_env, PLATFORMIO_BUILD_DIR=os.path.join(tree, '.pio', 'build'))
        done = subprocess.run([pio, 'run', '-e', env, '-t', 'compiledb'], cwd=tree, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
        if done.returncode:
            sys.exit(done.stdout + f'\ncodegen: pio run -e {env} -t compiledb failed in {tree}')
        with open(os.path.join(tree, 'compile_commands.json')) as f:
            # The framework's sources have absolute paths.
            jobs += [(tree, entry) for entry in json.load(f) if not os.path.isabs(entry['file'])]
    running, failed = set(), threading.Event()
    def compile_one(job):
        tree, entry = job
        obj = os.path.join(tree, entry['output'])
        os.makedirs(os.path.dirname(obj), exist_ok=True)
        if failed.is_set():
            return None
        # The trees' folders are new each time: ccache is not to look at them, so that a revision
        # compiled before comes from it.
        process = subprocess.Popen(shlex.split(entry['command']), cwd=tree, env=dict(build_env, CCACHE_NOHASHDIR='1'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
        running.add(process)
        text, _ = process.communicate()
        running.discard(process)
        if process.returncode and not failed.is_set():
            failed.set()
            for other in list(running):
                other.kill()
            return f'{text}codegen: {entry["file"]} doesn\'t compile in {names[trees.index(tree)]}'
        return None
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        for error in pool.map(compile_one, jobs):
            if error:
                sys.exit(error)
    return [[object_file(os.path.join(tree, entry['output'])) for of, entry in jobs if of == tree] for tree in trees]

# A loop as --against compares it: its code (placeless), its counts, the constants among them, and
# the name and text of its source line.
ComparedLoop = collections.namedtuple('ComparedLoop', 'code counts constants line text')

def compared_loops(code, tree):
    found = loops(code.instructions)
    compared = []
    for loop, line in zip(found, loop_lines(code, found, tree)):
        loaded = constants(code, loop)
        compared.append(ComparedLoop(placeless(code, loop.body), (*measure(code.instructions, loop), len(loaded)), loaded, *line))
    return compared

# Prints how a function's code differs, loops included. Gives how many loops are worse and better.
def print_difference(was, now, differ, sides):
    print(f'{now.function.symbol}: {len(was.kept)} -> {len(now.kept)} instructions, {differ or "only branches"} differ')
    others = []
    totals = [0, 0]
    for w, n in paired_loops(*sides):
        if w is None or n is None:
            print(f'  {(w or n).line} {"new" if w is None else "gone"}: {describe((w or n).counts)}')
        elif w.code != n.code and w.counts == n.counts:
            others.append(n.line)
        elif w.code != n.code:
            better = not is_worse(w.counts, n.counts)
            totals[better] += 1
            loaded = [f'{sign}{constant}' for sign, a, b in (('+', n, w), ('-', w, n))
                      for constant in (collections.Counter(a.constants) - collections.Counter(b.constants)).elements()]
            print(f'  {n.line} {"better" if better else "worse"}: {describe(n.counts)} (was {describe(w.counts)})'
                  + (f', constants {" ".join(loaded)}' if loaded else ''))
    if others:
        print('  other instructions, the same counts: ' + ', '.join(line + (f' ({count} loops)' if count > 1 else '') for line, count in collections.Counter(others).items()))
    return totals

if options.against:
    trees = []
    try:
        for what in (options.against + [None])[:2]:
            trees.append(working_tree(what) if what is None or os.path.isfile(what) else revision.checkout(repo, what, progress))
        progress('compiling both')
        sides = []
        for objects in compile_trees(trees):
            sides.append({})
            for obj in objects:
                for f in obj.functions:
                    sides[-1].setdefault(source_name(f.symbol), []).append((obj, f))
        # The functions whose bytes differ, less those that are the same but for where they are.
        names = sorted(set(sides[0]) | set(sides[1]))
        changed = []
        for name in names:
            copies = [[(obj.raw(f), obj, f) for obj, f in side.get(name, [])] for side in sides]
            for copy in list(copies[0]):
                same = next((other for other in copies[1] if other[0] == copy[0]), None)
                if same:
                    copies[0].remove(copy)
                    copies[1].remove(same)
            if any(copies):
                changed.append((name, copies))
        progress(f'comparing {len(changed)} functions')
        def code_of(copy):
            _, obj, f = copy
            instructions = instructions_of(obj.path, obj.sections[f.section], f.address, f.size)
            code = Code(obj, f, instructions, None)
            return code._replace(kept=placeless(code, control_flow(instructions)[2]))
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
            codes = [(name, [list(pool.map(code_of, side)) for side in copies]) for name, copies in changed]
        differences, one_sided = [], []
        for name, (before, after) in codes:
            for was in list(before):
                same = next((now for now in after if now.kept == was.kept and in_iram(now) == in_iram(was)), None)
                if same:
                    before.remove(was)
                    after.remove(same)
            for was, now in itertools.zip_longest(before, after):
                if was is None or now is None:
                    one_sided.append((was or now, 'gone' if now is None else 'new'))
                else:
                    differences.append((differing(was.kept, now.kept), was, now))
        differences.sort(key=lambda d: (-d[0], d[2].function.symbol))
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
            sides = [pool.map(compared_loops, codes, itertools.repeat(tree)) for codes, tree in zip(list(zip(*differences))[1:], trees)]
        worse = better = 0
        for (differ, was, now), *both in zip(differences, *sides):
            if was.kept != now.kept:
                counts = print_difference(was, now, differ, both)
                worse, better = worse + counts[0], better + counts[1]
            if in_iram(was) != in_iram(now):
                print(f'{now.function.symbol}: now in {"IRAM" if in_iram(now) else "flash"}')
        for code, what in one_sided:
            print(f'{code.function.symbol}: {what}, {len(code.kept)} instructions')
    finally:
        for tree in trees:
            shutil.rmtree(tree, ignore_errors=True)
    if worse or better:
        print('codegen: a loop\'s counts are its kind, instructions, stack accesses, calls and constants loaded again (l32r)')
    print(f'codegen: {len(differences)} of {len(names)} functions differ, {len(one_sided)} are new or gone; {worse} loops worse, {better} better')
    sys.exit(0)

if options.build:
    # Held until this process exits, as the objects are read below.
    lock = pio_lock.held(repo, 'codegen.py')
    lock.__enter__()
    if subprocess.run([pio, 'run', '-e', env], cwd=repo, env=build_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
        sys.exit(f'codegen: pio run -e {env} failed (run it alone to see why)')
# The checked functions are in src; a disassembled one can be in a library's objects too.
build = os.path.abspath(options.obj) if options.obj else os.path.join(repo, '.pio', 'build', env, '' if options.disasm else 'src')
for path in (build, objdump):
    if not os.path.exists(path):
        sys.exit(f'codegen: no {path} (build {env} with pio run, or --build)')

# The functions checked, the pixel loops' own or those they are inlined into: every scanline,
# and sr_backbuffer.h's fills, lines, blits and edge walks that the perf suite times. A static
# function GCC stops emitting on its own (it inlines every call) shows as gone. Each name takes
# its variants too (sr_blit_pixmap_keyed), so that a new one shows as new rather than going
# unchecked.
CHECKED = re.compile(r'sr_3d_interpolate_scanline_\w+|sr_interpolate_scanline_\w+|'
                     r'sr_(clear|fill_rect|fill_circle|aa_rounded_rect|aa_span|'
                     r'draw_line_horizontal_noclip|draw_line_vertical_noclip|draw_line_noclip|'
                     r'draw_line_steps|draw_aa_line_clip|blit_pixmap|blit_bitmap|'
                     r'text_draw_run|edge_table_scan|interpolate_dda_pair|attribute_plane_row|bilinear_run)(_\w+)?')
# With the object file, section, offset in it and size of each.
functions = {}
near = set()                            # With --disasm: functions whose names start with it.
for directory, _, names in [os.path.split(build) + ([os.path.basename(build)],)] if options.obj else os.walk(build):
    # codegen.txt is the demo's build, its own objects and the library's (apps/shared): another
    # app's, left by a build of it (SR_APP, tools/board.py --app), aren't checked.
    parts = os.path.relpath(directory, build).split(os.sep)
    if not options.disasm and len(parts) >= 2 and parts[0] == 'apps' and parts[1] not in ('demo', 'shared'):
        continue
    for name in names:
        if not name.endswith('.o'):
            continue
        obj = os.path.join(directory, name)
        for line in subprocess.run([objdump, '-t', obj], capture_output=True, text=True, check=True).stdout.splitlines():
            m = re.match(r'([0-9a-f]+) .{7} (\S+)\t([0-9a-f]+) (\S+)$', line)
            if not m or ' F ' not in line or int(m.group(3), 16) == 0:
                continue
            base = re.split(r'[$.]', m.group(4))[0]
            if options.disasm and base.startswith(options.disasm):
                near.add(base)
            if base == options.disasm if options.disasm else CHECKED.fullmatch(base):
                # A static function of the same name in two objects gets both.
                key = m.group(4) if m.group(4) not in functions else f'{m.group(4)} ({os.path.relpath(obj, build)})'
                functions[key] = (obj, m.group(2), int(m.group(1), 16), int(m.group(3), 16))
if not functions:
    sys.exit(f'codegen: no function {options.disasm} in {build} (inlined everywhere?)'
             + (f'; these start with it: {", ".join(sorted(near)[:20])}' if near else '') if options.disasm else f'codegen: no pixel loop functions in {build}')

# A build older than the sources it is of checks, or records, the code before the change. Only
# the objects holding the checked functions count: another file's edit doesn't make them stale.
if not options.build and not options.obj:
    built = min(os.path.getmtime(obj) for obj, _, _, _ in functions.values())
    newest, newest_path = 0, None
    for top in ('lib', os.path.join('apps', 'demo'), os.path.join('apps', 'shared'), os.path.join('apps', 'content'), os.path.join('platforms', 'esp32'), os.path.join('platforms', 'common')):
        for directory, _, names in os.walk(os.path.join(repo, top)):
            for name in names:
                if name.endswith(('.h', '.c', '.cpp')):
                    path = os.path.join(directory, name)
                    if os.path.getmtime(path) > newest:
                        newest, newest_path = os.path.getmtime(path), path
    if newest > built:
        message = f'codegen: the build in .pio is older than {os.path.relpath(newest_path, repo)}: run with --build'
        if not options.disasm:
            sys.exit(message)
        print(message.replace(': run with', ', so this may not be the code it makes: run with'), file=sys.stderr)

if options.disasm:
    for symbol in sorted(functions):
        obj, section, start, size = functions[symbol]
        instructions = instructions_of(*functions[symbol])
        print(f'{symbol}: {size} bytes in {os.path.relpath(obj, repo)} {section}')
        for a, op, ops in instructions:
            print(f'  {a:8x}:  {op:<10} {ops}')
        for loop in loops(instructions):
            print(f'  innermost loop: {describe(measure(instructions, loop))} (kind, instructions, stack accesses, calls)')
    sys.exit(0)

found = {}
for s in sorted(functions):
    instructions = instructions_of(*functions[s])
    found[source_name(s)] = [measure(instructions, loop) for loop in loops(instructions)]
sizes = {}
for s in sorted(functions):
    base = re.split(r'[$.]', s)[0]
    sizes[base] = sizes.get(base, 0) + functions[s][3]

if update:
    with open(budget_path, 'w') as f:
        f.write('# Written by codegen.py --update: each pixel loop function of sr_3d.h and sr_backbuffer.h in\n'
                '# the ESP32 build, then one line per innermost loop: zero-overhead (loop) or counted by a\n'
                '# branch, its instructions, its stack accesses and its calls. codegen.py fails when one\n'
                '# gets worse. Each function\'s size in bytes, its copies summed, is a line of its own.\n')
        for name in sorted(found):
            f.write(f'{name} size {sizes[name]}\n')
            for loop in found[name]:
                f.write(f'{name} {describe(loop)}\n')
    print(f'codegen: {sum(len(v) for v in found.values())} loops in {len(found)} functions written')
    sys.exit(0)

budget = {}
budget_sizes = {}
for text in open(budget_path):
    if text.strip() and not text.startswith('#'):
        fields = text.split()
        if fields[1] == 'size':
            budget_sizes[fields[0]] = int(fields[2])
            continue
        name, kind, instructions, stack, calls = fields
        budget.setdefault(name, []).append((kind, int(instructions), int(stack), int(calls)))

failed = False
better = False
for name in sorted(set(budget_sizes) & set(sizes)):
    if abs(sizes[name] - budget_sizes[name]) * 20 >= budget_sizes[name]:
        print(f'{name}: {sizes[name]} bytes (was {budget_sizes[name]}, '
              f'{(sizes[name] - budget_sizes[name]) * 100 / budget_sizes[name]:+.0f}%)')
for name in sorted(set(budget) | set(found)):
    was, now = budget.get(name), found.get(name)
    # A function with no loop, such as a scanline that neither shades nor touches depth, writes
    # no line: there is nothing in it to check.
    if was is None and now == []:
        continue
    if was is None or now is None:
        print(f'{name}: {"new" if was is None else "gone"}')
        failed = True
    elif len(was) != len(now):
        print(f'{name}: {len(now)} loops (was {len(was)}): {", ".join(describe(l) for l in now)} (was {", ".join(describe(l) for l in was)})')
        failed = True
    else:
        for i, (w, n) in enumerate(zip(was, now)):
            if is_worse(w, n):
                print(f'{name}: loop {i + 1} worse: {describe(n)} (was {describe(w)})')
                failed = True
            elif n != w:
                print(f'{name}: loop {i + 1} better: {describe(n)} (was {describe(w)})')
                better = True
if failed:
    print('codegen: worse (--against master says what changed, constants loaded again too; then time it on the device; --update if it is meant)')
elif better:
    print('codegen: better (--against master shows constants loaded again, not counted here, which can make it slower; --update to keep it)')
else:
    print(f'codegen: {sum(len(v) for v in found.values())} loops in {len(found)} functions as codegen.txt')
sys.exit(1 if failed else 0)
