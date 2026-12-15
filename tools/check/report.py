# Merges the lcov files coverage.sh writes (one per configuration) and prints, for
# sr_backbuffer.h and sr_3d.h, the lines that run in some configuration, the functions
# that run in none and the stretches of two lines or more that run in none inside the rest.
#
#   python3 report.py <repo> <lcov file> ...
#
# A function is counted once however many translation units have a copy of it (a static
# inline function in a header has one in each). A line that only some configurations compile
# counts as covered if it runs in one of them.
import collections
import re
import sys

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)

repo = sys.argv[1].rstrip('/') + '/'
lines = collections.defaultdict(dict)                       # file -> line -> most runs
functions = collections.defaultdict(dict)                   # file -> line -> most runs
names = collections.defaultdict(dict)                       # file -> line -> name

for path in sys.argv[2:]:
    current = None
    line_of = {}
    for record in open(path):
        record = record.strip()
        if record.startswith('SF:'):
            current = record[3:]
            line_of = {}
        elif record.startswith('DA:'):
            number, count = map(int, record[3:].split(',')[:2])
            lines[current][number] = max(lines[current].get(number, 0), count)
        elif record.startswith('FN:'):
            number, name = record[3:].split(',', 1)
            line_of[name] = int(number)
            functions[current].setdefault(int(number), 0)
            short = re.sub(r'^.*:', '', name)
            mangled = re.match(r'_ZL(\d+)(.*)', short)
            names[current][int(number)] = mangled.group(2)[:int(mangled.group(1))] if mangled else short
        elif record.startswith('FNDA:'):
            count, name = record[5:].split(',', 1)
            number = line_of[name]
            functions[current][number] = max(functions[current][number], int(count))

for path in sorted(lines):
    relative = path.replace(repo, '')
    covered = sum(1 for count in lines[path].values() if count > 0)
    unrun = sorted(number for number, count in functions[path].items() if count == 0)
    print('%s: %d of %d lines run (%.1f%%), %d of %d functions' % (relative, covered, len(lines[path]), 100.0 * covered / len(lines[path]),
          len(functions[path]) - len(unrun), len(functions[path])))
    print('  functions no configuration runs: ' + (', '.join('%s (line %d)' % (names[path][number], number) for number in unrun) or 'none'))

    # Stretches of uncovered lines, each labelled with the function it is in (the nearest
    # function start before it), leaving out the functions that never run.
    starts = sorted(functions[path])
    stretches = []
    for number in sorted(number for number, count in lines[path].items() if count == 0):
        if stretches and number == stretches[-1][1] + 1:
            stretches[-1][1] = number
        else:
            stretches.append([number, number])
    source = open(path).read().split('\n')
    print('  stretches of two lines or more that no configuration runs:')
    for first, last in stretches:
        start = max((s for s in starts if s <= first), default=None)
        if start in unrun or last - first < 1:
            continue
        text = ' | '.join(line.strip() for line in source[first - 1:min(last, first + 1)])
        print('    %5d-%-5d %-36s %s' % (first, last, names[path].get(start, '?'), text[:110]))
