#!/usr/bin/env python3
# Checks the code GCC makes of sr_3d.h's pixel loops in an ESP32 build against
# tools/check/codegen.txt, and fails when one gets worse: when it stops being a zero-overhead
# loop, or takes more instructions, more stack accesses (values that didn't fit in registers)
# or more calls, or when a function's loops change. GCC's register allocation and its choice of
# loop swing with small changes anywhere in a scanline function; this names the loop that did.
# Run after pio run:
#
#   tools/check/codegen.py [--update] [env]
#
# env is a platformio.ini env (T-Display-S3-AMOLED-touch, the one timed, by default). --update
# rewrites codegen.txt from the build, after a change that makes a loop better, or worse on
# purpose (time it on the device first). It reads the object file the scanlines are compiled
# into, not the linked firmware: there, PC-relative operands (an l32r's literal) change with
# the link layout, which changes how padding inside a function decodes, and with it the loops
# found, when the code hasn't changed at all.
import os, re, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.dirname(os.path.dirname(here))
budget_path = os.path.join(here, 'codegen.txt')
update = '--update' in sys.argv[1:]
args = [a for a in sys.argv[1:] if a != '--update']
env = args[0] if args else 'T-Display-S3-AMOLED-touch'
build = os.path.join(repo, '.pio', 'build', env, 'src')
# The compiler's own toolchain (an older one's objdump doesn't decode all of this code).
tools = os.path.join(os.path.expanduser(os.environ.get('PLATFORMIO_CORE_DIR', '~/.platformio')), 'packages', 'toolchain-xtensa-esp-elf', 'bin')
objdump = os.path.join(tools, 'xtensa-esp32s3-elf-objdump')
for path in (build, objdump):
    if not os.path.exists(path):
        sys.exit(f'codegen: no {path} (build {env} with pio run first)')

# The functions checked: the scanlines, which the pixel loops are inlined into, with the
# object file, section, offset in it and size of each.
functions = {}
for directory, _, names in os.walk(build):
    for name in names:
        if not name.endswith('.o'):
            continue
        obj = os.path.join(directory, name)
        for line in subprocess.run([objdump, '-t', obj], capture_output=True, text=True, check=True).stdout.splitlines():
            m = re.match(r'([0-9a-f]+) .{7} (\S+)\t([0-9a-f]+) (sr_3d_interpolate_scanline_\S+)$', line)
            if m and ' F ' in line and int(m.group(3), 16) > 0:
                functions[m.group(4)] = (obj, m.group(2), int(m.group(1), 16), int(m.group(3), 16))
if not functions:
    sys.exit(f'codegen: no sr_3d_interpolate_scanline_ functions in {build}')

def disassemble(obj, section, start, stop):
    out = subprocess.run([objdump, '-d', '--no-show-raw-insn', '-j', section, f'--start-address={start:#x}', f'--stop-address={stop:#x}', obj], capture_output=True, text=True, check=True).stdout
    found = []
    for line in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+):\t(\S+)\s*(.*)', line)
        # A .byte is padding the assembler put between pieces of code.
        if m and m.group(2) != '.byte':
            found.append((int(m.group(1), 16), m.group(2), m.group(3)))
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
def instructions_of(symbol):
    obj, section, start, size = functions[symbol]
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

# A function's innermost loops: its zero-overhead loops, and the natural loops of its control
# flow graph (an edge to an instruction that dominates it closes one) outside them, each with
# the pieces GCC moved out of line.
def loops(instructions):
    address = [a for a, _, _ in instructions]
    index = {a: i for i, a in enumerate(address)}
    count = len(instructions)
    successors = [[] for _ in range(count)]
    zero_overhead_ends = {}             # The loop's end: the start of its body.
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
    # Dominators, by instruction (the functions are small).
    predecessors = [[] for _ in range(count)]
    for i, s in enumerate(successors):
        for j in s:
            predecessors[j].append(i)
    everything = set(range(count))
    dominators = [everything] * count
    dominators[0] = {0}
    changed = True
    while changed:
        changed = False
        for i in range(1, count):
            incoming = [dominators[p] for p in predecessors[i]]
            new = (set.intersection(*incoming) if incoming else set()) | {i}
            if new != dominators[i]:
                dominators[i] = new
                changed = True
    # Code nothing reaches (none should be) would count as dominated by everything.
    reached = {0}
    stack = [0]
    while stack:
        for j in successors[stack.pop()]:
            if j not in reached:
                reached.add(j)
                stack.append(j)
    bodies = {}
    for i, s in enumerate(successors):
        if i not in reached:
            continue
        for header in s:
            if header in dominators[i]:
                body = bodies.setdefault(header, {header})
                stack = [i]
                while stack:
                    k = stack.pop()
                    if k not in body:
                        body.add(k)
                        stack += predecessors[k]
    def measure(kind, body):
        stack = sum(1 for k in body if re.match(r'[ls](8|16|32)[a-z]*(\.n)?$', instructions[k][1]) and re.search(r'\ba1\b', instructions[k][2]))
        calls = sum(1 for k in body if instructions[k][1].startswith('call'))
        return (kind, len(body), stack, calls)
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
    found = [(first, measure('loop', body)) for first, body in zero_overhead.items()]
    for header, body in counted.items():
        if not any(other != header and other in body for other in list(counted) + list(zero_overhead)):
            found.append((header, measure('branch', body)))
    return [loop for _, loop in sorted(found)]

found = {re.split(r'[$.]', s)[0]: loops(instructions_of(s)) for s in sorted(functions)}

def describe(loop):
    return ' '.join(str(x) for x in loop)

if update:
    with open(budget_path, 'w') as f:
        f.write('# Written by codegen.py --update: each scanline function of sr_3d.h in the ESP32 build, then\n'
                '# one line per innermost loop: zero-overhead (loop) or counted by a branch, its\n'
                '# instructions, its stack accesses and its calls. codegen.py fails when one gets worse.\n')
        for name in sorted(found):
            for loop in found[name]:
                f.write(f'{name} {describe(loop)}\n')
    print(f'codegen: {sum(len(v) for v in found.values())} loops in {len(found)} functions written')
    sys.exit(0)

budget = {}
for text in open(budget_path):
    if text.strip() and not text.startswith('#'):
        name, kind, instructions, stack, calls = text.split()
        budget.setdefault(name, []).append((kind, int(instructions), int(stack), int(calls)))

failed = False
better = False
for name in sorted(set(budget) | set(found)):
    was, now = budget.get(name), found.get(name)
    if was is None or now is None:
        print(f'{name}: {"new" if was is None else "gone"}')
        failed = True
    elif len(was) != len(now):
        print(f'{name}: {len(now)} loops (was {len(was)}): {", ".join(describe(l) for l in now)} (was {", ".join(describe(l) for l in was)})')
        failed = True
    else:
        for i, (w, n) in enumerate(zip(was, now)):
            if (n[0] == 'branch' and w[0] == 'loop') or any(n[k] > w[k] for k in (1, 2, 3)):
                print(f'{name}: loop {i + 1} worse: {describe(n)} (was {describe(w)})')
                failed = True
            elif n != w:
                print(f'{name}: loop {i + 1} better: {describe(n)} (was {describe(w)})')
                better = True
if failed:
    print('codegen: worse (time it on the device; --update if it is meant)')
elif better:
    print('codegen: better (--update to keep it)')
sys.exit(1 if failed else 0)
