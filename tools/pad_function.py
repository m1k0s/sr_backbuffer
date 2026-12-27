#!/usr/bin/env python3
# Stands in for GCC's assembler to pad functions with never-run bytes, for tools/board.py
# --pad-function, which puts it in the compiler's way with -B:
#
#   tools/pad_function.py NAME=BYTES [NAME=BYTES ...] -- the assembler's arguments
#
# The bytes go after the function's last instruction and count in its size, so the code after it
# lands where it would if the function were that much longer. A symbol there, PREFIX, the
# function's full name and the bytes, tells board.py that the pad is in the firmware it flashed.
import os, re, subprocess, sys, tempfile

PREFIX = 'sr_function_pad.'


def base(symbol):
    # The name in the source, without the suffixes GCC gives a copy (.constprop.0, $isra$0).
    return re.split(r'[$.]', symbol)[0]


def padded(text, pads):
    # The assembly with each pad whose function it defines, or None when it defines none.
    sizes = {m.group(1): m.start() for m in re.finditer(r'^\t\.size\t([^\s,]+), \.-\1$', text, re.M)
             if re.search(rf'^\t\.type\t{re.escape(m.group(1))}, @function$', text, re.M)}
    found = {}
    for name, count in pads.items():
        symbols = [name] if name in sizes else [s for s in sizes if base(s) == name]
        if len(symbols) > 1:
            sys.exit(f'pad_function.py: {name} has {len(symbols)} copies, pad one: {", ".join(sorted(symbols))}')
        if symbols:
            # Aligned, so that the linker still shortens the function as it does without the pad:
            # what it takes out must end at an alignment, or it goes back in as filler, and the
            # code after moves by up to 12 bytes more than the pad.
            found[sizes[symbols[0]]] = f'\t.align\t4\n{PREFIX}{symbols[0]}.{count}:\n\t.fill\t{count}, 1, 0\n'
    for at in sorted(found, reverse=True):
        text = text[:at] + found[at] + text[at:]
    return text if found else None


def main():
    split = sys.argv.index('--')
    pads = {name: int(count) for name, count in (pad.rsplit('=', 1) for pad in sys.argv[1:split])}
    arguments = sys.argv[split + 1:]
    # The driver names itself; asked without -B or what it exports for its own children, it
    # gives the assembler it would have run.
    env = {k: v for k, v in os.environ.items() if k not in ('COMPILER_PATH', 'GCC_EXEC_PREFIX')}
    assembler = subprocess.run([os.environ['COLLECT_GCC'], '-print-prog-name=as'], env=env, check=True,
                               capture_output=True, text=True).stdout.strip()
    with tempfile.TemporaryDirectory() as folder:
        for i, argument in enumerate(arguments):
            if argument.endswith('.s') and os.path.isfile(argument) and arguments[i - 1] != '-o':
                with open(argument, encoding='latin-1', newline='') as f:
                    text = padded(f.read(), pads)
                if text is not None:
                    arguments[i] = os.path.join(folder, os.path.basename(argument))
                    with open(arguments[i], 'w', encoding='latin-1', newline='') as f:
                        f.write(text)
        return subprocess.run([assembler] + arguments).returncode


if __name__ == '__main__':
    sys.exit(main())
