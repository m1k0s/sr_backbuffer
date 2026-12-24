#!/usr/bin/env python3
# Checks a trace that a desktop app (--trace FILE, platforms/desktop/desktop_trace.c) or a board
# (tools/board.py --trace) wrote, and prints what is in it:
#
#   tools/check/check_trace.py FILE [--frames N]
#
# The file must be JSON; on each thread, the runs of the probes nest, in the order of their times,
# and each that begins ends; every thread is named; the app's has frames (--frames: exactly N); and
# the counters go up and down by the blocks allocated and freed. Exit status 1, saying what is wrong,
# if not.
import argparse, collections, json, sys


def check(events, frames):
    names, open_runs, last = {}, collections.defaultdict(list), collections.defaultdict(float)
    runs, blocks, counters = collections.Counter(), [], collections.defaultdict(list)
    for number, event in enumerate(events):
        where = f'event {number}, {event}'
        phase, thread = event['ph'], event['tid']
        if phase == 'M':
            names[thread] = event['args']['name']
            continue
        time = event['ts']
        if phase == 'C':
            (value,) = event['args'].values()
            series = counters[event['name']]
            assert not series or time >= series[-1][0], f'{where}: before the last value'
            series.append((time, value))
            continue
        assert thread in names, f'{where}: on a thread with no name'
        assert time >= last[thread], f'{where}: before the last on its thread'
        last[thread] = time
        if phase == 'B':
            assert event['args']['function'] and event['args']['file'] == event['loc'], f'{where}: no source'
            open_runs[thread].append(event['name'])
        elif phase == 'E':
            assert open_runs[thread] and open_runs[thread][-1] == event['name'], f'{where}: ends a run that is not open'
            open_runs[thread].pop()
            runs[names[thread], event['name']] += 1
        elif phase == 'i':
            size = event['args']['bytes']
            blocks.append((time, size if event['name'] == 'allocate' else -size))
        else:
            raise AssertionError(f'{where}: an unknown phase')
    assert not any(open_runs.values()), f'runs that never end: {dict(open_runs)}'
    count = runs['app', 'frame']
    assert count > 0 if frames is None else count == frames, f'{count} frames, not {frames or "any"}'
    change = sum(size for _, size in blocks)
    for name in ('allocated', 'allocated_change'):
        series = counters[name]
        assert len(series) == len(blocks) + 1, f'{len(series)} values of {name} for {len(blocks)} blocks'
        assert series[-1][1] - series[0][1] == change, f'{name} changes by {series[-1][1] - series[0][1]}, the blocks by {change}'
    print(f'{count} frames on {len(names)} threads ({", ".join(names.values())}), {sum(runs.values())} runs of '
          f'{len({name for _, name in runs})} probes, {len(blocks)} blocks')


if __name__ == '__main__':
    sys.stdout.reconfigure(line_buffering=True)
    parser = argparse.ArgumentParser()
    parser.add_argument('file')
    parser.add_argument('--frames', type=int)
    args = parser.parse_args()
    try:
        with open(args.file, encoding='utf-8') as f:
            check(json.load(f)['traceEvents'], args.frames)
    except (AssertionError, KeyError, ValueError) as error:
        sys.exit(f'check_trace.py: {args.file}: {type(error).__name__}: {error}')
